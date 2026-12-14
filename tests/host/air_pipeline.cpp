#include "../../src/airconv/metallib_writer.hpp"
#include "../../src/airconv/transforms/guard_out_of_bounds.hpp"
#include "../../src/airconv/transforms/merge_minmax_branches.hpp"
#include "../../src/airconv/transforms/merge_sample_branches.hpp"
#include "../../src/airconv/transforms/simdgroup_implicit_membarrier.hpp"
#include "llvm/Analysis/MemorySSA.h"
#include "llvm/AsmParser/Parser.h"
#include "llvm/Bitcode/BitcodeReader.h"
#include "llvm/IR/PassManager.h"
#include "llvm/IR/Verifier.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/raw_ostream.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>

static void
require(bool ok, const char *message) {
  if (!ok) {
    llvm::errs() << "FAIL: " << message << "\n";
    std::exit(1);
  }
}

static std::unique_ptr<llvm::Module>
parseIR(llvm::StringRef ir, llvm::LLVMContext &context) {
  llvm::SMDiagnostic diag;
  auto mod = llvm::parseAssemblyString(ir, diag, context);
  if (!mod)
    diag.print("air_pipeline", llvm::errs());
  require(mod && !llvm::verifyModule(*mod, &llvm::errs()), "invalid test IR");
  return mod;
}

static void
testWriteInPlaceMatchesConstWrite(llvm::LLVMContext &context) {
  const char *fixtures[] = {
    // Fragment shader
    R"(
      target triple = "air64-apple-macosx15.0.0"
      define <4 x float> @frag(<4 x float> %c) {
        ret <4 x float> %c
      }
      !air.version = !{!0}
      !0 = !{i32 2, i32 7, i32 0}
      !air.fragment = !{!1}
      !1 = !{ptr @frag, !2, !2}
      !2 = !{}
    )",
    // Compute kernel
    R"(
      target triple = "air64-apple-macosx15.0.0"
      define void @kern(ptr addrspace(1) %buf) {
        store i32 42, ptr addrspace(1) %buf
        ret void
      }
      !air.version = !{!0}
      !0 = !{i32 2, i32 9, i32 0}
      !air.kernel = !{!1}
      !1 = !{ptr @kern, !2, !2}
      !2 = !{}
    )",
    // Vertex shader with vertex_input attributes
    R"(
      target triple = "air64-apple-macosx15.0.0"
      define <4 x float> @vert(<4 x float> %pos) {
        ret <4 x float> %pos
      }
      !air.version = !{!0}
      !0 = !{i32 2, i32 7, i32 0}
      !air.vertex = !{!1}
      !1 = !{ptr @vert, !2, !3}
      !2 = !{}
      !3 = !{!4}
      !4 = !{i32 0, !"air.vertex_input", !"air.location_index", i32 0, i32 1, !"air.arg_type_name", !"float4", !"air.arg_name", !"pos"}
    )",
  };

  for (const char *ir : fixtures) {
    auto modConst = parseIR(ir, context);
    auto modInPlace = parseIR(ir, context);

    llvm::SmallVector<char, 0> expected;
    llvm::raw_svector_ostream os(expected);
    auto err1 = mullion::metallib::write(*modConst, os);
    require(!err1, "metallib::write failed");

    llvm::SmallVector<char, 0> actual;
    auto err2 = mullion::metallib::writeInPlace(*modInPlace, actual, /*verifyInput=*/false);
    require(!err2, "metallib::writeInPlace failed");

    require(expected.size() == actual.size(), "writeInPlace size differs from write");
    require(std::equal(expected.begin(), expected.end(), actual.begin()), "writeInPlace bytes differ from write");

    // Verify embedded Darwin-wrapped bitcode parses cleanly back into LLVM IR.
    mullion::metallib::MTLBHeader header{};
    require(actual.size() >= sizeof(header), "metallib smaller than header");
    std::memcpy(&header, actual.data(), sizeof(header));
    require(header.BitcodeOffset + header.BitcodeSize <= actual.size(), "metallib bitcode bounds invalid");
    auto parsed = llvm::parseBitcodeFile(
        llvm::MemoryBufferRef(llvm::StringRef(actual.data() + header.BitcodeOffset, header.BitcodeSize), "MTLB"),
        context);
    require(bool(parsed), "metallib embedded bitcode failed to parse");
  }
}

static void
testWriteInPlaceNoPartialOutputOnError(llvm::LLVMContext &context) {
  auto mod = parseIR(R"(
    target triple = "air64-apple-macosx15.0.0"
    define void @f() null_pointer_is_valid { ret void }
    !air.kernel = !{!0}
    !0 = !{ptr @f, !1, !1}
    !1 = !{}
  )", context);
  llvm::SmallVector<char, 0> bytes;
  bytes.append({'P', 'R', 'E'});
  auto err = mullion::metallib::writeInPlace(*mod, bytes, /*verifyInput=*/true);
  require(bool(err), "expected unsupported attribute error");
  llvm::consumeError(std::move(err));
  require(bytes.size() == 3 && bytes[0] == 'P' && bytes[1] == 'R' && bytes[2] == 'E',
          "writeInPlace left partial bytes on error");
}

static void
testTransformPassEarlyExits(llvm::LLVMContext &context) {
  llvm::LoopAnalysisManager LAM;
  llvm::FunctionAnalysisManager FAM;
  llvm::CGSCCAnalysisManager CGAM;
  llvm::ModuleAnalysisManager MAM;
  llvm::PassBuilder PB;
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

  // Compute shader without TGSM (addrspace 3): SimdgroupImplicitMemBarrierPass must
  // return PreservedAnalyses::all() without computing MemorySSAAnalysis.
  auto modNoTGSM = parseIR(R"(
    define void @kern(ptr addrspace(1) %p) "mullion.guard-cbuffer-loads" {
      %v = load i32, ptr addrspace(1) %p
      store i32 %v, ptr addrspace(1) %p
      ret void
    }
    !air.kernel = !{!0}
    !0 = !{ptr @kern, !1, !1}
    !1 = !{}
  )", context);
  auto *F = modNoTGSM->getFunction("kern");
  require(F != nullptr, "missing @kern");

  auto paBarrier = llvm::air::SimdgroupImplicitMemBarrierPass().run(*F, FAM);
  require(paBarrier.areAllPreserved(), "SimdgroupImplicitMemBarrierPass did not preserve all on TGSM-free kernel");
  require(FAM.getCachedResult<llvm::MemorySSAAnalysis>(*F) == nullptr,
          "SimdgroupImplicitMemBarrierPass computed MemorySSA on TGSM-free kernel");

  auto paSample = llvm::air::MergeSampleBranchesPass(true).run(*F, FAM);
  require(paSample.areAllPreserved(), "MergeSampleBranchesPass did not preserve all on metadata-free function");

  auto paMinMax = llvm::air::MergeMinMaxBranchesPass(true).run(*F, FAM);
  require(paMinMax.areAllPreserved(), "MergeMinMaxBranchesPass did not preserve all on metadata-free function");

  auto paGuard = llvm::air::GuardOutOfBoundsPass().run(*F, FAM);
  require(paGuard.areAllPreserved(), "GuardOutOfBoundsPass did not preserve all when no guarded accesses exist");
  require(!F->hasFnAttribute("mullion.guard-cbuffer-loads"), "GuardOutOfBoundsPass did not strip attribute");
}

static void
benchMetallibWrite(llvm::LLVMContext &context) {
  std::string ir = R"(
    target triple = "air64-apple-macosx15.0.0"
    define void @kern(ptr addrspace(1) %dst, ptr addrspace(1) %src, i32 %n) {
    entry:
      %p0 = getelementptr i32, ptr addrspace(1) %src, i32 %n
      %v0 = load i32, ptr addrspace(1) %p0
  )";
  for (int i = 1; i <= 200; ++i) {
    ir += "  %v" + std::to_string(i) + " = add i32 %v" + std::to_string(i - 1) + ", " + std::to_string(i) + "\n";
  }
  ir += R"(
      %out = getelementptr i32, ptr addrspace(1) %dst, i32 %n
      store i32 %v200, ptr addrspace(1) %out
      ret void
    }
    !air.version = !{!0}
    !0 = !{i32 2, i32 9, i32 0}
    !air.kernel = !{!1}
    !1 = !{ptr @kern, !2, !2}
    !2 = !{}
  )";

  constexpr int iters = 100;
  // Measure const write (clones module + verifies input)
  double const_ms = 0.0;
  {
    auto mod = parseIR(ir, context);
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iters; ++i) {
      llvm::SmallVector<char, 0> out;
      llvm::raw_svector_ostream os(out);
      auto err = mullion::metallib::write(*mod, os);
      require(!err, "metallib::write failed in bench");
    }
    const_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  }

  // Measure in-place write (no CloneModule, no redundant verifyModule)
  // Pre-parse modules outside the timed region so only writeInPlace is measured.
  std::vector<std::unique_ptr<llvm::Module>> mods;
  mods.reserve(iters);
  for (int i = 0; i < iters; ++i)
    mods.push_back(parseIR(ir, context));

  double inplace_ms = 0.0;
  {
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iters; ++i) {
      llvm::SmallVector<char, 0> out;
      auto err = mullion::metallib::writeInPlace(*mods[i], out, /*verifyInput=*/false);
      require(!err, "metallib::writeInPlace failed in bench");
    }
    inplace_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  }

  llvm::outs() << "bench_metallib iters=" << iters
               << " const_write_ms=" << llvm::format("%.3f", const_ms)
               << " inplace_write_ms=" << llvm::format("%.3f", inplace_ms)
               << " speedup=" << llvm::format("%.2fx", const_ms / inplace_ms) << "\n";
}

int
main(int argc, char **argv) {
  llvm::LLVMContext context;
  testWriteInPlaceMatchesConstWrite(context);
  testWriteInPlaceNoPartialOutputOnError(context);
  testTransformPassEarlyExits(context);
  if (argc > 1 && std::strcmp(argv[1], "--bench") == 0)
    benchMetallibWrite(context);
  llvm::outs() << "passed: AIR pipeline in-place writer and transform early-exit invariants\n";
  return 0;
}
