#include "d3d12_pipeline.hpp"
#include "d3d12_device.hpp"
#include "mullion_qos.hpp"
#include "mullion_shader_cache.hpp"
#include "log/log.hpp"
#include "thread.hpp"
#include "util_env.hpp"
#include <atomic>
#include <cstring>
#include <memory>
#include <shared_mutex>
#include <unordered_map>
#include <unordered_set>
#include <utility>

// every pipeline a program creates is written to its shader cache with everything it is
// made of (its description, shaders and root signature), and the first device of a later run fills archive gaps on
// background threads as it starts, which leaves their converted functions in the cache and their Metal pipelines in
// the pipeline archive: a pipeline the program creates during play is then made from those, not compiled. The
// records live in the cache's table, so they go with its AIRCONV_VERSION. Fossilize's replay, for Metal
namespace mullion::replay {

struct Recorder {
  WMT::CacheWriter writer;
  mullion::mutex mutex;
  std::unordered_set<Sha1Digest> keys;
  std::unordered_set<Sha1Digest> shaders;
  uint32_t part = 0;
  std::vector<Sha1Digest> current;
};

namespace {

constexpr char kRecordMagic[] = "REPLAYPS";
constexpr char kListMagic[] = "REPLAYLS";
constexpr char kShaderMagic[] = "REPLAYSH";
constexpr uint32_t kFormat = 2;
// a list part holds this many keys: each new pipeline writes the part it lands in again, not the whole list
constexpr uint32_t kPart = 256;

thread_local bool replaying = false;

Sha1Digest
RecordKey(const Sha1Digest &pipeline) {
  Sha1HashState h;
  h.update(kRecordMagic, sizeof(kRecordMagic));
  h.update(pipeline);
  return h.final();
}

Sha1Digest
PartKey(uint32_t part) {
  Sha1HashState h;
  h.update(kListMagic, sizeof(kListMagic));
  h.update(part);
  return h.final();
}

Sha1Digest
ShaderKey(const Sha1Digest &shader) {
  Sha1HashState h;
  h.update(kShaderMagic, sizeof(kShaderMagic));
  h.update(shader);
  return h.final();
}

struct ReplayCache {
  mullion::shared_mutex shader_mutex;
  std::unordered_map<Sha1Digest, std::shared_ptr<const std::string>> shaders;
  mullion::shared_mutex rootsig_mutex;
  std::unordered_map<Sha1Digest, Com<ID3D12RootSignature>> root_signatures;

  std::shared_ptr<const std::string>
  GetShader(WMT::CacheReader &reader, const Sha1Digest &digest) {
    {
      std::shared_lock lock(shader_mutex);
      if (auto it = shaders.find(digest); it != shaders.end())
        return it->second;
    }
    auto stored = reader.get(ShaderKey(digest));
    if (!stored)
      return nullptr;
    auto bytes = std::make_shared<std::string>(stored.getBytes(nullptr, 0), '\0');
    stored.getBytes(bytes->data(), bytes->size());
    std::unique_lock lock(shader_mutex);
    return shaders.try_emplace(digest, std::move(bytes)).first->second;
  }

  Com<ID3D12RootSignature>
  GetRootSignature(MTLD3D12Device *device, const void *blob, size_t size) {
    auto digest = Sha1HashState::compute(blob, size);
    {
      std::shared_lock lock(rootsig_mutex);
      if (auto it = root_signatures.find(digest); it != root_signatures.end())
        return it->second;
    }
    Com<ID3D12RootSignature> created;
    if (FAILED(device->CreateRootSignature(0, blob, size, __uuidof(ID3D12RootSignature), (void **)&created)))
      return nullptr;
    std::unique_lock lock(rootsig_mutex);
    return root_signatures.try_emplace(digest, created).first->second;
  }
};

struct Writer {
  std::string bytes;
  template <typename T>
  void
  put(const T &value) {
    bytes.append(reinterpret_cast<const char *>(&value), sizeof(T));
  }
  void
  blob(const void *data, size_t size) {
    put(uint64_t(data ? size : 0));
    if (data && size)
      bytes.append(reinterpret_cast<const char *>(data), size);
  }
  void
  text(const char *s) {
    blob(s, s ? strlen(s) + 1 : 0);
  }
};

struct Reader {
  const char *at, *end;
  bool ok = true;
  template <typename T>
  T
  get() {
    T value{};
    if (size_t(end - at) < sizeof(T)) {
      ok = false;
      return value;
    }
    memcpy(&value, at, sizeof(T));
    at += sizeof(T);
    return value;
  }
  // zero-copy view directly into the record buffer, which outlives Make()
  const char *
  blob(size_t *size = nullptr) {
    auto length = get<uint64_t>();
    if (!ok || std::cmp_less(end - at, length)) {
      ok = false;
      return nullptr;
    }
    if (size)
      *size = length;
    if (!length)
      return nullptr;
    const char *data = at;
    at += length;
    return data;
  }
};

std::string
Serialize(
    const PipelineStateStream &stream, MTLD3D12RootSignature *signature, Recorder &recorder, WMT::CacheWriter &writer
) {
  Writer w;
  w.put(kFormat);
  bool compute = stream.desc_cs.CS.pShaderBytecode;
  w.put(uint8_t(compute));
  const char *blob = nullptr;
  UINT blob_size = signature ? signature->GetBlob((const void **)&blob) : 0;
  // a signature the shaders embed is theirs to give again
  bool embedded = compute ? !stream.desc_cs.pRootSignature : !stream.desc_graphics.pRootSignature;
  w.blob(embedded ? nullptr : blob, blob_size);

  // Deduplicate raw shader bytecodes into REPLAYSH entries keyed by ShaderDigest.
  auto put_shader = [&](D3D12_SHADER_BYTECODE code) {
    const bool present = code.pShaderBytecode && code.BytecodeLength;
    w.put(uint8_t(present));
    if (!present)
      return;
    const size_t length = ShaderContainerLength(code.pShaderBytecode, code.BytecodeLength);
    auto digest = ShaderDigest(code.pShaderBytecode, length);
    w.put(digest);
    bool write_shader = false;
    {
      std::scoped_lock lock(recorder.mutex);
      write_shader = recorder.shaders.insert(digest).second;
    }
    if (write_shader)
      writer.set(ShaderKey(digest), WMT::MakeDispatchData(reinterpret_cast<uintptr_t>(code.pShaderBytecode), length));
  };

  if (compute) {
    auto desc = stream.desc_cs;
    desc.pRootSignature = nullptr;
    desc.CS = {};
    desc.CachedPSO = {};
    w.put(desc);
    put_shader(stream.desc_cs.CS);
    return std::move(w.bytes);
  }
  auto &g = stream.desc_graphics;
  auto desc = g;
  desc.pRootSignature = nullptr;
  desc.VS = desc.PS = desc.DS = desc.HS = desc.GS = {};
  desc.StreamOutput.pSODeclaration = nullptr;
  desc.StreamOutput.pBufferStrides = nullptr;
  desc.InputLayout.pInputElementDescs = nullptr;
  desc.CachedPSO = {};
  w.put(desc);
  for (auto code : {g.VS, g.PS, g.DS, g.HS, g.GS, stream.desc_as, stream.desc_ms})
    put_shader(code);
  for (UINT i = 0; i < g.StreamOutput.NumEntries; i++) {
    auto entry = g.StreamOutput.pSODeclaration[i];
    w.text(entry.SemanticName);
    entry.SemanticName = nullptr;
    w.put(entry);
  }
  w.blob(g.StreamOutput.pBufferStrides, g.StreamOutput.NumStrides * sizeof(UINT));
  for (UINT i = 0; i < g.InputLayout.NumElements; i++) {
    auto element = g.InputLayout.pInputElementDescs[i];
    w.text(element.SemanticName);
    element.SemanticName = nullptr;
    w.put(element);
  }
  w.put(uint8_t(stream.depth_bounds));
  w.put(uint8_t(stream.depth_stencil2.has_value()));
  if (stream.depth_stencil2)
    w.put(*stream.depth_stencil2);
  return std::move(w.bytes);
}

// a recorded pipeline, made again: false when the record is not whole or not of a supported format.
// Legacy format 1 records (inline shader blobs) are read seamlessly and migrated in place to format 2.
bool
Make(
    MTLD3D12Device *device, WMT::CacheReader &reader, ReplayCache &replay_cache, const Sha1Digest &key,
    const std::string &bytes
) {
  Reader r{.at = bytes.data(), .end = bytes.data() + bytes.size()};
  const auto format = r.get<uint32_t>();
  if ((format != 1 && format != kFormat) || !r.ok)
    return false;
  bool compute = r.get<uint8_t>();
  size_t signature_size = 0;
  const char *signature_blob = r.blob(&signature_size);
  if (!r.ok)
    return false;
  Com<ID3D12RootSignature> signature;
  if (signature_blob && !(signature = replay_cache.GetRootSignature(device, signature_blob, signature_size)))
    return false;
  PipelineStateStream stream{};
  std::vector<std::shared_ptr<const std::string>> kept_shaders;
  auto code = [&](D3D12_SHADER_BYTECODE &into) {
    if (format == 1) {
      size_t size = 0;
      into.pShaderBytecode = r.blob(&size);
      into.BytecodeLength = size;
      return;
    }
    if (!r.get<uint8_t>()) {
      into = {};
      return;
    }
    auto digest = r.get<Sha1Digest>();
    if (!r.ok)
      return;
    auto shader_bytes = replay_cache.GetShader(reader, digest);
    if (!shader_bytes) {
      r.ok = false;
      return;
    }
    into.pShaderBytecode = shader_bytes->data();
    into.BytecodeLength = shader_bytes->size();
    kept_shaders.push_back(std::move(shader_bytes));
  };
  auto migrate_if_legacy = [&] {
    if (format != 1 || !device->recorder || !device->recorder->writer)
      return;
    auto writer = device->recorder->writer;
    auto upgraded = Serialize(stream, static_cast<MTLD3D12RootSignature *>(signature.ptr()), *device->recorder, writer);
    auto digest = Sha1HashState::compute(upgraded.data(), upgraded.size());
    upgraded.append(reinterpret_cast<const char *>(digest.data), sizeof(digest));
    writer.set(RecordKey(key), WMT::MakeDispatchData(upgraded.data(), upgraded.size()));
  };
  if (compute) {
    stream.desc_cs = r.get<D3D12_COMPUTE_PIPELINE_STATE_DESC>();
    code(stream.desc_cs.CS);
    stream.desc_cs.pRootSignature = signature.ptr();
  } else {
    auto &g = stream.desc_graphics;
    g = r.get<D3D12_GRAPHICS_PIPELINE_STATE_DESC>();
    for (auto into : {&g.VS, &g.PS, &g.DS, &g.HS, &g.GS, &stream.desc_as, &stream.desc_ms})
      code(*into);
    std::vector<D3D12_SO_DECLARATION_ENTRY> outputs(g.StreamOutput.NumEntries);
    for (auto &entry : outputs) {
      const char *name = r.blob();
      entry = r.get<D3D12_SO_DECLARATION_ENTRY>();
      entry.SemanticName = name;
    }
    g.StreamOutput.pSODeclaration = outputs.data();
    size_t strides_size = 0;
    const char *strides_raw = r.blob(&strides_size);
    if (strides_size != g.StreamOutput.NumStrides * sizeof(UINT))
      return false;
    std::vector<UINT> strides(g.StreamOutput.NumStrides);
    if (strides_size)
      memcpy(strides.data(), strides_raw, strides_size);
    g.StreamOutput.pBufferStrides = strides.empty() ? nullptr : strides.data();
    std::vector<D3D12_INPUT_ELEMENT_DESC> elements(g.InputLayout.NumElements);
    for (auto &element : elements) {
      const char *name = r.blob();
      element = r.get<D3D12_INPUT_ELEMENT_DESC>();
      element.SemanticName = name;
    }
    g.InputLayout.pInputElementDescs = elements.data();
    stream.depth_bounds = r.get<uint8_t>();
    if (r.get<uint8_t>())
      stream.depth_stencil2 = r.get<D3D12_DEPTH_STENCIL_DESC2>();
    g.pRootSignature = signature.ptr();
    if (!r.ok || r.at != r.end)
      return false;
    migrate_if_legacy();
    Com<ID3D12PipelineState> made;
    if (FAILED(stream.Create(device, __uuidof(ID3D12PipelineState), (void **)&made)) || !made)
      return false;
    // its Metal pipeline is compiled here, and goes to the archive
    return static_cast<MTLD3D12GraphicsPipelineState *>(made.ptr())->WaitForPrebuiltPipelines();
  }
  if (!r.ok || r.at != r.end)
    return false;
  migrate_if_legacy();
  Com<ID3D12PipelineState> made;
  if (FAILED(stream.Create(device, __uuidof(ID3D12PipelineState), (void **)&made)) || !made)
    return false;
  return static_cast<MTLD3D12ComputePipelineState *>(made.ptr())->WaitPipeline();
}

} // namespace

void
Record(MTLD3D12Device *device, const PipelineStateStream &stream, ID3D12RootSignature *signature, const Sha1Digest &key) {
  if (replaying || !device->recorder)
    return;
  auto &recorder = *device->recorder;
  auto writer = recorder.writer;
  {
    std::scoped_lock lock(recorder.mutex);
    if (!recorder.keys.insert(key).second)
      return;
  }
  auto bytes = Serialize(stream, static_cast<MTLD3D12RootSignature *>(signature), recorder, writer);
  auto digest = Sha1HashState::compute(bytes.data(), bytes.size());
  bytes.append(reinterpret_cast<const char *>(digest.data), sizeof(digest));
  // the record before the list that names it, in the writer's order
  writer.set(RecordKey(key), WMT::MakeDispatchData(bytes.data(), bytes.size()));
  std::scoped_lock lock(recorder.mutex);
  recorder.current.push_back(key);
  writer.set(PartKey(recorder.part),
             WMT::MakeDispatchData(recorder.current.data(), recorder.current.size() * sizeof(Sha1Digest)));
  if (recorder.current.size() >= kPart) {
    recorder.part++;
    recorder.current.clear();
  }
}

void
Prebuild(MTLD3D12Device *device) {
  auto &cache = device->GetShaderCache();
  auto reader = cache.getReader();
  if (!reader)
    return;
  // device creation holds the singleton lock. devices sharing the same store append to one list
  // for its lifetime, loaded before the first device is published
  static std::unordered_map<ShaderCache *, Recorder> recorders;
  auto [entry, first] = recorders.try_emplace(&cache);
  auto &recorder = entry->second;
  if (!first) {
    if (recorder.writer)
      device->recorder = &recorder;
    return;
  }
  auto keys = std::make_shared<std::vector<Sha1Digest>>();
  Sha1Digest part[kPart];
  size_t count = kPart;
  while (auto stored = reader.get(PartKey(recorder.part))) {
    auto size = stored.getBytes(part, sizeof(part));
    if (!size || size > sizeof(part) || size % sizeof(Sha1Digest)) {
      WARN("pipeline replay: invalid list part ", recorder.part, " of ", size, " bytes, leaving the store alone");
      return;
    }
    count = size / sizeof(Sha1Digest);
    keys->insert(keys->end(), part, part + count);
    recorder.part++;
  }
  if (count < kPart) {
    recorder.part--;
    recorder.current.assign(part, part + count);
  }
  recorder.writer = cache.getWriter();
  if (recorder.writer)
    device->recorder = &recorder;
  if (keys->empty())
    return;
  recorder.keys.reserve(keys->size());
  recorder.keys.insert(keys->begin(), keys->end());
  // a quarter of the CPUs, at background QoS
  int threads = std::max<int>(1, mullion::thread::hardware_concurrency() / 4);
  auto next = std::make_shared<std::atomic<size_t>>(0);
  auto made = std::make_shared<std::atomic<size_t>>(0), failed = std::make_shared<std::atomic<size_t>>(0);
  auto running = std::make_shared<std::atomic<int>>(threads);
  auto replay_cache = std::make_shared<ReplayCache>();
  WARN("pipeline replay: checking ", keys->size(), " recorded pipelines on ", threads, " threads");
  Com<MTLD3D12Device> held = device;
  for (int i = 0; i < threads; i++) {
    mullion::thread([=]() mutable {
      SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
      WMTSetThreadQoS(0);
      replaying = true;
      auto start = std::chrono::steady_clock::now();
      size_t reopened;
      {
        std::shared_lock lock(held->archive_lock);
        // the last shard is the new writer, even after losing every file from an earlier run
        auto archives = held->PipelineArchives();
        reopened = archives.empty() ? 0 : archives.size() - 1;
      }
      for (size_t at; (at = next->fetch_add(1)) < keys->size();) {
        auto &key = (*keys)[at];
        // a marker saves replay work only. the first draw still asks Metal and compiles on a miss
        if (reopened &&
            (held->InArchive(key, reopened) ||
             held->InArchive(SamplerVariantKey(key, held->UnusedSamplerEmulations()), reopened)))
          continue;
        auto stored = reader.get(RecordKey(key));
        bool ok = false;
        if (stored) {
          std::string bytes(stored.getBytes(nullptr, 0), '\0');
          stored.getBytes(bytes.data(), bytes.size());
          if (bytes.size() > sizeof(Sha1Digest)) {
            size_t body = bytes.size() - sizeof(Sha1Digest);
            if (!memcmp(Sha1HashState::compute(bytes.data(), body).data, bytes.data() + body, sizeof(Sha1Digest))) {
              bytes.resize(body);
              ok = Make(held.ptr(), reader, *replay_cache, key, bytes);
            }
          }
        }
        (ok ? made : failed)->fetch_add(1);
      }
      if (running->fetch_sub(1) == 1)
        WARN(
            "pipeline replay: made ", made->load(), " pipelines, ", failed->load(), " failed, ",
            keys->size() - made->load() - failed->load(), " already marked, in ",
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count(),
            " ms"
        );
    }).detach();
  }
}

} // namespace mullion::replay
