# Testing

This document describes how Mullion's tests are built, written, run and reported. The rules for when a change needs a
test are in [CODE.md 6.1](CODE.md#6-tests), and what a pull request reports is in [CONTRIBUTING.md
3](../CONTRIBUTING.md#3-showing-that-it-works). The suite is being reworked, and this document follows it:
what it says of a command is what the command does today.

## 1. What each check shows

Each kind of check establishes something different, and none stands in for another.

- A host test checks code that runs without the GPU, such as parsing, arithmetic or ownership. It does not show
  that the GPU path is correct.
- A shader conversion check shows that the converter produced valid output. A shader that compiles has not been
  shown to compute the right result.
- A Direct3D test runs the API on the GPU and reads the result back. It shows what was rendered or computed, not
  what a window displayed.
- A presentation test shows what reached the screen through the presentation path it names.
- A conformance run executes another project's Direct3D tests against Mullion
  ([section 9](#9-conformance-coverage-and-faults)).
- A performance run measures time, and means something only when the output it measured was correct
  ([section 10](#10-performance)).

What a contributor without a Mac can build and run: nothing, since every part builds with Xcode's Metal toolchain, on
macOS. The pull request then lists the checks still missing, as [CONTRIBUTING.md
3.6](../CONTRIBUTING.md#3-showing-that-it-works) describes, and they are run on a Mac: the draft's description lists
them under what was not run.

## 2. Building the tests

The tests build with the rest of Mullion, as described in the [README](../README.md#building), with the test options
added: `-Denable_tests=true`, and `-Db_ndebug=false` for the assertions of 2.1. The Direct3D tests also need Microsoft's
shader compilers ([section 4](#4-shader-compilers-and-generated-shaders)).

**2.1 Build with assertions enabled.** Correctness runs use a build in which assertions are compiled in, in every
component the change reaches. The effective build options are what count, not the name of the build directory. Meson
controls assertions with its [`b_ndebug`](https://mesonbuild.com/Builtin-options.html) option, separately from the build
type.

**2.2 Build every variant the change reaches.** A change is built for each ABI it reaches ([CODE.md
7.4](CODE.md#7-form)). A combination that is not built is reported as not built.

**2.3 Build first, then run.** Building and installing finish before tests run, and nothing replaces the libraries under
test while they run. A test that loads a library from a build in progress shows nothing about either build.

## 3. A clean environment

Tests run in a Wine installation and a Wine prefix used for nothing else. Both start without other graphics libraries or
DLL overrides, and every addition is recorded: the Mullion build, the shader compilers and the fixtures. Mullion is
installed into the Wine installation as well as the prefix, so a fresh prefix alone is not a clean environment:
`tests/run.py` installs the build's libraries into the Wine it is given before it runs anything (`--no-install` leaves
that Wine as it is), and makes the prefix when it is missing (`--prefix`, by default `tests-prefix` in the build).

An arm64 Wine runs Windows programs on macOS only with the 4KB-page entitlement, which a Wine built and signed ad hoc
cannot have: macOS ends such a Wine's processes. The tests then run in a signed Wine of another product, such as
CrossOver's or MetalSharp's, without changing its files: `tests/run.py --clone` copies the Wine once, with the whole app
bundle it is in (macOS honours the entitlement only in the bundle whose provisioning profile grants it) and each of its
binaries' signatures, and installs the build into the copy (in `tests-wine` of the first build, or the directory
`--clone` names). A Wine that keeps its Direct3D libraries apart from `lib/wine` (MetalSharp's
`lib/mullion`, CrossOver's `lib/dxmt`) has the build installed there too, since it loads them from there.

What needs no such Wine still runs without one. An x86_64 Wine runs under Rosetta with no entitlement, and runs an
x86_64 build's tests (`build-win64.txt`). A test program of an architecture the Wine does not run (an arm64 build's in
an x86_64 Wine, x86_64 programs in an arm64 Wine without FEX) is not run, and the tests of the host's own still run when
macOS ends the Wine: the run lists each test it did not run, with why, apart from its results.

A result is traced to the source that produced it by what the pull request states, since the runner does not record what
it loaded yet: the source revision and any local changes, the build options, the Wine version, and for each test
executable, library and shader compiler loaded, its resolved path, its content hash and the build that produced it, with
the effective DLL overrides and runtime options.

## 4. Shader compilers and generated shaders

Tests compile HLSL with Microsoft's compilers: the DXBC compiler, available through
[Winetricks](https://github.com/Winetricks/winetricks), and the DXIL compiler from
[DirectXShaderCompiler](https://github.com/microsoft/DirectXShaderCompiler). A compiler counts as present when it
matches the architecture of the test process, loads, and compiles every profile the tests use: `tests/compilers.py`,
described below, fetches them for arm64, x64 and x86. A missing compiler is missing coverage, never a pass.

`tests/compilers.py <build>/tests-compilers` downloads both, once, from Microsoft's releases (DXC's release and the
Windows SDK's `Redist\D3D`, at the versions and SHA-256 hashes it pins), for arm64, x64 and x86. `run.py` puts those of
the machines the Wine runs into the prefix: from `--compilers <directory>` when given, which replaces the prefix's,
or else from the first build's `tests-compilers` and a Wine's own `share/wine/shadercompilers`, for what the prefix
lacks. A test whose compiler the prefix lacks for its architecture is listed as not run, with the compiler it needs;
Wine's own `d3dcompiler_47` does not count, as it compiles fewer of the tests' shaders.

The LLVM IR Mullion generates passes the LLVM verifier before it is optimized or compiled for Metal ([CODE.md
4.1](CODE.md#4-shaders)): the converter runs the verifier itself on every module it makes. A failure that follows
unverified output is read only after the output passes. A change to cached shader output is tested without the cache,
with output reused by a second process, and with output stored by an older version rejected ([CODE.md
4.2](CODE.md#4-shaders)).

## 5. Writing a test

**5.1 State the contract.** A test opens with a comment naming the API and version, the behaviour it checks, and the
section of the specification that defines it, with a link: the [D3D11.3 functional
specification](https://microsoft.github.io/DirectX-Specs/d3d/archive/D3D11_3_FunctionalSpec.htm) for Direct3D 10 and 11,
and the [DirectX specifications](https://microsoft.github.io/DirectX-Specs/) for Direct3D 12. Where the specification
leaves a behaviour undefined, the test says so and does not check it.

**5.2 Take expected results from the contract.** Expected values come from the specification, its reference
implementation, or a recorded observation on Windows that names the runtime and the device. They never come from what
Mullion produces.

**5.3 Choose inputs that can tell cases apart.** Inputs cover every decision the code makes, and sizes below, at and
above each internal limit: a batch, a SIMD group, a threadgroup, a page, the end of a buffer. Two quantities that are
often equal differ in at least one case. A change to lifetime also tests release, cleanup and reuse, and a change to
order uses values that show which operation came last. Generated inputs record their seed.

**5.4 Observe the result itself.** A test reads back what was written and reports each wrong value with its location.
Each location the test expects to change starts with a value it cannot be expected to hold, so a missing write cannot
pass as a correct one. A checksum alone does not do, since reordered or cancelling errors keep it. A presentation test
names the presentation path it uses and checks the pixels that path displayed.

**5.5 Register every variant.** A test is registered for each API version, shader front end, ABI and capability it
applies to, with its time limit and whether it can share the GPU with other tests: a test directory's `meson.build`
names each test once, with its extra sources and its suites, and registers it for each shader front end with its time
limit, and a test of the `timing` suite never runs beside another. `d3d12_test.hpp` has what a test is written with:
`front_end` gives the compiler of its variant, `step` names what it is doing, `expect` makes each check and `verdict`
prints its last line. Every registered variant appears when the tests are listed.

## 6. Running tests and reading results

A run lists the tests and configurations it needs, runs them, and accounts for each one: `tests/run.py --build <build>
--wine <wine>` runs every test the build declares, or those whose names begin with the names given after it (`--exact`
takes whole names, where a test's name in its source also takes its runs per front end, `_dxil` and `_dxbc`, and `--suite`
a suite). An unknown test name, a missing binary or an empty selection stops the run with
an error.

A test passes when it observed the expected result, completed, and raised no unexpected Metal validation or device
error. A test of error handling declares the error it expects, and checks the outputs, the cleanup and the completion
state the API defines for it, with the test process exiting normally. Results are reported as passed, failed, skipped,
unsupported, crashed, timed out or not run because setup failed: the runner's own verdicts are passed, failed and
skipped, and what a test said last tells a crash or a test that outlived its time from wrong results. Each test's line
has the family it ran as, its verdict, its time and what it said, and the last lines count the verdicts and how many of
them the list of known failures has. The run's exit status is zero only when nothing differs from that list. A required
test that did not run leaves the run incomplete.

The suite's own failure handling is tested too: missing inputs, unknown tests, contradictory results, interrupted
processes, stale builds, a changed failure report and a failure followed by a passing retry: `tests/host` has the tests
of the runner's own parts, its lock, its memory admission and its installer among them.

**6.1 Run under validation.** Correctness runs enable Metal's [API
validation](https://developer.apple.com/documentation/xcode/validating-your-apps-metal-api-usage).
[DEBUGGING.md](DEBUGGING.md) describes captures and other tools for reading a failure.
Tests that use `ExecuteIndirect` can hang under `--validate` on Metal 4, at 100% CPU with no error: Metal's shader
validation faults while decoding a report ([#165](https://github.com/dttdrv/mullion/issues/165)). Such a test is not
slow, and more time does not help. `--family native-metal3 --validate` validates its Metal 3 path, and
`MTL_DEBUG_LAYER=1` alone validates API use on Metal 4.
On macOS 27.2, shader validation also zeroes a shader's program-scope constants in a pipeline that supports indirect
command buffers, on either Metal version, so a test can fail only under validation: look for `Invalid load` at an
address it never bound. `MTL_SHADER_VALIDATION_GLOBAL_MEMORY=0` avoids it, and turns off the checks of memory loads.

**6.2 Give every skip its reason.** A skip names what is missing and where. An optional capability the configuration
lacks is a skip. Support that the API version, feature level or reported tier requires is never skipped: when it is
missing, the test fails. A capability Mullion reports and then fails to provide is a failure as well, and a support
check does not hide it.

## 7. Failing controls and repeats

**7.1 A control fails for the defect.** A failing control runs the same test with the same expectations on the code
without the change, or with the repaired behaviour deliberately broken in isolation. It reaches the changed operation
and gives the wrong result the defect causes. A crash or a timeout counts only when it is traced to that defect, and a
build, compiler, fixture or loader failure does not count: `tests/breaks/<test>[.<n>].patch` is a maintained fault, a
change to the source that its test must notice. `tests/faults.py` copies the source, applies one, builds it and runs the
test, and the fault is caught when the test gives an answer it does not give without it.

**7.2 Repeat what can vary.** New tests, and tests of timing, lifetime, threading or order, run several times, in fresh
processes and, where it applies, repeatedly within one process: `--repeat <n>` runs each test that many times, and with
`--jobs` a test that failed beside others runs once more alone and is listed. Every attempt is reported. A failure
followed by a passing retry is still a failure, and a run repeated alone can help find interference but does not replace
the first result. Passing a fixed number of repeats does not show that a race is absent.

## 8. Native GPU

Tests use the physical GPU's Metal capabilities on macOS 27.2 with Metal 4. GPU family simulation and Metal 3
matrices are not supported. M2 capability fallbacks remain tested on the actual device.

The pinned `tests/engines/directx-shader-compiler` submodule supplies Microsoft's original integer execution cases.
`d3d12_dxc_official_dxil` compiles the four UnaryIntOpTable shaders and checks their 36 expected values on the
Apple GPU through Mullion. Initialize the submodule before configuring tests.

## 9. Conformance, coverage and faults

**9.1 Known failures stay failures.** A known failure is listed with its test and case, its configuration, what it
reported, its cause and the issue that tracks it: `tests/known.txt` has a line for each, `<family> <test> <what it said>
-- <cause>`, where a failure says how many results were wrong and gives a digest of them. `--known` names another list,
and `--record` writes a run's own in that form. A run compares its results with that list. A changed report from a
listed test, a new failure, an unexpected pass and a missing result each show as a difference. A change that fixes a
listed failure removes it. A crash, a timeout or a test that stopped early is never a known failure, since it hides the
cases after it. The list compared against is an identified, reviewed baseline, and a change to it, or to an expected
result, needs evidence independent of the run being compared. "No new failures" and "every test passed" are reported as
different results.

**9.2 Conformance runs account for every case.** The [Wine](https://gitlab.winehq.org/wine/wine) and
[vkd3d-proton](https://github.com/HansKristian-Work/vkd3d-proton) Direct3D tests run against Mullion from pinned
revisions, with any patches kept and explained: `tests/conformance.py` builds Wine's tests from a Wine source tree and
its build (`--wine-source`, `--wine-build`) and vkd3d-proton's from a checkout (`--vkd3d-proton`), runs each test
function in a process of its own, and prints every verdict that differs from the one `tests/conformance` records.
`--update` records the run, and `--conformance-family` runs the suites as an older GPU family. Each upstream check keeps
its own result, a test that ran only partly is reported as partial, and an absent or empty suite fails the run.

**9.3 Coverage and fault scores are measurements, not proof.** Coverage states what was counted and what it was counted
against. A deliberate fault is caught only when a test gives the wrong answer the fault causes. Faults that survive, do
not build or give no answer are reported as such: `tests/faults.py <test or patch>` prints for each fault that it was
caught, was not caught or does not build.

**9.4 Fuzzing the converter.** `tests/fuzz.py --build build --wine <Wine with the build's libraries>` writes random
integer programs as compute shaders, runs them through Mullion (`tests/d3d11/d3d11_shader_fuzz.cpp` runs a batch in one
process) and compares every word with an exact reference of Direct3D's rules, and with three forms of each program that
must agree with it: its inputs through `^ zero`, its body in a function, and in a loop that runs once. There is no WARP
on a Mac to compare with, so the reference and the forms are the oracles; a form that alone differs points at the
construct it adds. Microsoft's compiler folds some expressions by rules of its own, so the generator keeps those out
(the script's comment says which). A wrong program is kept in `--out` with its inputs and the words it wrote, and
`MULLION_FUZZ_DISASSEMBLE=1` puts its DXBC beside it for `build/src/airconv/darwin/airconv -S`. 3,000 programs take
about a minute; what it found is in [workarounds.md](workarounds.md#in-the-shader-converter).

**9.5 Other translation layers.** `tests/lanes.py --lane mullion=<Wine> --lane dxvk=<Wine>:<DXVK's DLLs> d3d11_` runs
the build's tests through each lane, the lane's DLLs beside a copy of each test's program, and lists first the tests
Mullion alone fails. On the M6 (macOS 27.3) every D3D10 and D3D11 test Mullion fails, DXVK-MacOS fails with the same
count of wrong results (`d3d11_fullscreen` aside), which puts those failures in the Apple GPU, the tests' expectations
or what both share, not Mullion's D3D11. That DXVK reaches Metal through `winemetal.dll` as Mullion does, so a fault
of the bridge would show in both; D3D12 needs a lane of its own (VKD3D-Proton, D3DMetal).

**9.6 D3DMetal, case by case.** `tests/compare/compare.py` runs the cases of `tests/compare/compare.cpp` on Mullion in
a Wine and on Apple's D3DMetal, which [d3dmetal-native](https://github.com/utmapp/d3dmetal-native) loads into an
ordinary macOS process, and prints what differs: the HRESULT of a step, a value the case asked for (a feature, a
format's support) and the bytes it read back, located to the texel. The program is one source built twice, for Windows
and, when `-Dd3dmetal_native` names a d3dmetal-native source tree, for macOS with that project's headers, as D3DMetal's
COM methods take the Microsoft x64 calling convention and a 16-bit `WCHAR`. D3DMetal is x86_64 only, so the comparison
needs an x86_64 build and Wine. `--d3dmetal` names the Game Porting Toolkit's `D3DMetal.framework`, loaded as it ships.
The cases' shaders are compiled once, by Microsoft's compilers in the Wine (`--compilers`, as for `run.py`), and both
sides run the same bytes through each front end.
D3DMetal answers no timestamp query, so the GPU time of both sides comes from Metal: `tests/compare/metal_spy.c`, loaded
into both processes, records when the GPU started and finished each command buffer they commit, how many encoders the
process ended and how much memory Metal had allocated for it. Neither side is the
reference; the specification is. Where a case can, it judges each texel it read back by the specification's rules
(`tests/compare/judge.hpp` for arithmetic, the suite's `clear_values.hpp` for clears), and the run sorts each difference
by that verdict: Mullion outside the specification where D3DMetal is within it, both outside it (a shared bug, or a
wrong reference), D3DMetal outside it, both within it with different bytes, or open, where the specification does not
decide or the case has no reference. Generated cases take their domains from the same references: every format each
implementation offers for a render-target or UAV clear, against every value `clear_values.hpp` tries. A difference read
and found allowed goes in `tests/compare/settled.json` with the rule that allows it. The run fails on any other Mullion
deviation, shared deviation, open difference, failed step or value, and on a law, such as a round trip that returns its
input, that does not hold on Mullion; D3DMetal's own deviations, differences the specification allows and
capabilities are reported and pass.

## 10. Performance

A performance run starts from the work the change removes ([CODE.md 5.1](CODE.md#5-performance)) and compares the same
source with and without the change, after both have shown correct output: `tests/perf/perf_probe.py run` measures a
build's scenes into a file, `compare` sets two such files side by side, and `tests/run.py --benchmark` runs the
benchmarks the tests declare. Inputs, build options, the machine's load, shader compilers, cache state and warm-up match
between the two, and runs alternate between them. Timed runs have validation off, record any other diagnostics that were
on, and last long enough to measure the effect claimed. Every repetition is kept, with CPU submission time, GPU time and
total time reported separately, along with the number of runs, their spread and their slowest cases. Shader compilation
and steady execution are measured separately. A run excluded from the result stays in the report with its reason.

### Synthetic Unity workloads

Run the nine D3D11 regression tests with `tests/run.py --build "$BUILD" --wine "$WINE" --suite unity --fresh`.
With the same test Wine and prefix, run either performance probe separately.

```sh
WINEPREFIX="$BUILD/tests-prefix" "$WINE/bin/wine" "$BUILD/tests/perf/d3d11_perf_probe.exe" unity_frame 200 30
WINEPREFIX="$BUILD/tests-prefix" "$WINE/bin/wine" "$BUILD/tests/perf/d3d12_perf_probe.exe" unity_frame 200 30
```

Use an absolute build path for `WINEPREFIX`. The D3D11 probe checks background, opaque geometry and blended UI
pixels after timing. Take a new baseline for the full-screen post passes and composite. Earlier versions drew
small quads for those passes. Compare each probe against its own baseline. D3D12 also runs compute passes and
uses HDR targets. Its `gpu` metric measures serialized submission to completion, while `gputs` and D3D11's
`gpu` use timestamp queries.

### Unity Graphics on the Windows Player

`tests/engines/unity.py` runs the pinned [Unity Graphics](https://github.com/Unity-Technologies/Graphics) SRP projects
on demand. The normal build skips this large checkout. From the Mullion root, use Git LFS and the submodule commit
recorded by this checkout. The inventory reads Git tree entries, so it works before pulling LFS objects.

```sh
GIT_LFS_SKIP_SMUDGE=1 git submodule update --init --depth 1 tests/engines/unity-graphics
python3 tests/engines/unity.py inventory --scenes
git -C tests/engines/unity-graphics lfs pull
```

The inventory counts projects with a package manifest and scene files under their Assets directories. Count actual
Play Mode cases from each Player's NUnit report. A scene can generate several cases or none. Keep counts for different
APIs separate.

Set `EDITOR` to a licensed matching Unity Editor executable with Windows Build Support, `BUILD` to the Meson build
and `WINE` to a Wine installation as in section 6. Choose a project from the inventory. Unity imports a temporary
copy next to the original project to preserve local package links. Its test assemblies supply the tests and
reference images. The [Test Framework build hook](https://docs.unity3d.com/Packages/com.unity.test-framework@1.4/api/UnityEditor.TestTools.TestPlayerBuildModifierAttribute.html)
leaves a standalone Player for Wine. Use new output directories for each build and run.

```sh
python3 tests/engines/unity.py build UniversalGraphicsTest_Foundation --editor "$EDITOR" --out build/urp
python3 tests/engines/unity.py run --build "$BUILD" --wine "$WINE" --clone --player build/urp --api d3d11 --out build/urp-11
python3 tests/engines/unity.py run --build "$BUILD" --wine "$WINE" --clone --player build/urp --api d3d12 --out build/urp-12
```

`build --filter` passes a test filter to Unity. When reference images depend on the target API at build time,
build separate Players with `build --api d3d11` and `build --api d3d12`. The project supplies its scripting backend
unless overridden with `--backend Mono2x` or `--backend IL2CPP`. For [Windows IL2CPP](https://docs.unity3d.com/6000.1/Documentation/Manual/scripting-backends-il2cpp.html),
build on Windows and copy the whole output directory to the Mac. The runner checks the actual scripting backend
against the requested one.

`run` saves the Player log, NUnit XML and a JSON summary for a successful run. A wrong graphics API, GPU fault,
missing result, failed or entirely skipped suite fails the run. The test Player is a development build. To isolate
the effect of Graphics Jobs on D3D12, run the same Player with `--jobs legacy` and `--jobs split` into separate
directories and inspect both summaries. The runner requires the requested mode to take effect.
Use `--expect-threading NativeGraphicsJobsSplitThreading` to require Split Jobs on D3D12 or `--fail-on-fallback`
to reject explicit Graphics Jobs fallback messages. D3D11 supports legacy jobs. The actual mode comes from
`SystemInfo.renderingThreadingMode`. Check existing Windows logs without building a Player with
`python3 tests/engines/unity.py check Player.log`. The check fails for a missing API or threading mode, an
explicit job fallback or a mismatch with the optional `--api`.

For frame timing, set `SCENE` to an inventory path relative to the project such as `Assets/...unity`. Pick a
self-contained scene with an active camera, verify its graphics tests first, then build with `--scene "$SCENE"`
in place of `--filter`. This selects only Mullion's timing test on that Unity scene. Run the same Player on both
builds with the same API. It requests a 1280×720 window with VSync off, warms up for 120 frames (recording the
warm-up maximum frame interval), saves 600 wall-clock frame intervals in `frame-ms.txt`, records `FrameTimingManager`
CPU/GPU breakdowns and a post-run screenshot hash in `frame-metrics.json` (failing on a blank frame). Use
`--repeats N` to run multiple iterations and aggregate medians and spread.

`python3 tests/engines/unity.py compare BEFORE AFTER` checks that previously passing cases still pass, or reports
frame time (and CPU/GPU breakdown) changes between two timing runs. Add `--max-regression 5` to fail on an increase
above 5% in any percentile. By default, the comparison rejects changed APIs, threading modes and scripting backends;
pass `--allow-mode-diff` to compare across APIs or threading modes (such as D3D11 `ClientWorkerJobs` vs D3D12 `Split`).
Repeat and alternate runs before drawing conclusions. `python3 tests/engines/test_unity.py` checks the runner using
local fixtures.

## 11. What a pull request reports

A pull request reports the evidence [CONTRIBUTING.md 3](../CONTRIBUTING.md#3-showing-that-it-works) asks for, as the
runner printed it: the command, the line of every test that did not pass, and the counts the run ended with.
### Compile changed HLSL fixtures

The fork's **HLSL compiler checks** workflow runs the Windows SDK's FXC and DXC on push and pull requests. For each changed D3D11 or D3D12 test source it compiles named raw string arrays used in direct `compile(source, "entry", "stage")` calls, including literal macro lists. D3D11 bare stages use shader model 5.0. D3D12 bare stages use the test's registered DXIL (6.0) and DXBC (5.1) front ends in the Meson test table. Explicit profiles select the corresponding compiler, with warnings treated as errors. Changes to a shared test header check its direct callers. Changes to the common test helpers or Meson registrations run the sample fixtures. Changes to the pinned DXC corpus or its adapter also compile all four Microsoft integer cases used by `d3d12_dxc_official`.

On Windows with both compilers on PATH, run `python tests/lint_hlsl.py --base <commit>` or pass individual fixture paths. With no arguments it runs two sample fixtures and the pinned XML cases. Generated C++ strings, compile calls with runtime arguments, transitive includes and dynamically configured shared shaders such as `shader_groups.hpp` and `buffer_loads.hpp`, standalone files without profile metadata, and Unity's submodule shaders fall outside this check. The log reports unresolved direct calls. Compilation checks syntax and types; GPU results are covered by the normal test runner.
