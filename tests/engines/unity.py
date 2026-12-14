#!/usr/bin/env python3
"""Build Unity Graphics Play Mode tests or time one of their scenes on Mullion. See docs/TESTING.md."""
import argparse
from collections import Counter
import json
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

HERE = Path(__file__).resolve().parent
GRAPHICS = HERE / "unity-graphics"
PROJECTS = GRAPHICS / "Tests/SRPTests/Projects"
APIS = {"d3d11": "Direct3D11", "d3d12": "Direct3D12"}
JOBS = {"legacy": "LegacyJobified", "native": "NativeGraphicsJobs", "split": "NativeGraphicsJobsSplitThreading"}
BENCHMARK = "MullionSceneBenchmark.FrameTimes"
FALLBACK = re.compile(r"kGfxThreadingMode(\w+) is not supported on (.+?)\. Reverting to kGfxThreadingMode(\w+)")


def revision():
    if not (GRAPHICS / ".git").exists():
        sys.exit("Initialize the pinned Graphics checkout with git submodule update --init --depth 1 tests/engines/unity-graphics")
    expected = subprocess.check_output(["git", "rev-parse", "HEAD:tests/engines/unity-graphics"], cwd=HERE.parents[1], text=True).strip()
    actual = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=GRAPHICS, text=True).strip()
    if expected != actual:
        sys.exit(f"Graphics checkout is {actual}, expected {expected}")
    return actual


def inventory(files):
    projects = {p.parts[0]: [] for p in files if p.parts[1:] == ("Packages", "manifest.json")}
    for path in files:
        if path.parts[0] in projects and path.parts[1:2] == ("Assets",) and path.suffix == ".unity":
            projects[path.parts[0]].append(Path(*path.parts[1:]).as_posix())
    return projects


def catalog():
    commit = revision()
    paths = subprocess.check_output(["git", "ls-tree", "-r", "--name-only", "-z", commit, "--", "."], cwd=PROJECTS)
    projects = inventory([Path(os.fsdecode(path)) for path in paths.split(b"\0") if path])
    if not projects:
        sys.exit("No SRP test projects found")
    return commit, projects


def build(args):
    commit, projects = catalog()
    if args.project not in projects:
        sys.exit("Unknown project. See unity.py inventory")
    if args.scene and args.scene not in projects[args.project]:
        sys.exit("Unknown scene. See unity.py inventory --scenes")
    source = PROJECTS / args.project
    out = args.out.resolve()
    player = out / "Tests.exe"
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, MULLION_UNITY_PLAYER=str(player), MULLION_UNITY_SCENE=args.scene or "")
    # Keep the relative file: package links working without editing the project's build settings or Assets.
    with tempfile.TemporaryDirectory(dir=PROJECTS, prefix="Mullion-") as directory:
        project = Path(directory)
        for name in ("Assets", "Packages", "ProjectSettings"):
            shutil.copytree(source / name, project / name)
        hooks = project / "Assets/Mullion"
        hooks.mkdir()
        for name in ("Mullion.UnityTests.asmdef", "Standalone.cs"):
            shutil.copy2(HERE / "unity" / name, hooks)
        if args.scene:
            shutil.copy2(HERE / "unity/SceneBenchmark.cs", hooks)
        command = [args.editor, "-batchmode", "-projectPath", project, "-buildTarget", "Win64", "-runTests",
                   "-testPlatform", "StandaloneWindows64", "-logFile", out / "editor.log"]
        test_filter = BENCHMARK if args.scene else args.filter
        if test_filter:
            command.extend(["-testFilter", test_filter])
        settings = {}
        if args.backend:
            settings["scriptingBackend"] = args.backend
        if args.api:
            settings["playerGraphicsAPI"] = APIS[args.api]
        if settings:
            path = out / "TestSettings.json"
            path.write_text(json.dumps(settings))
            command.extend(["-testSettingsFile", path])
        subprocess.run(command, env=env, check=True)
    if not player.is_file() or not (out / "Tests_Data").is_dir():
        sys.exit(f"Missing test Player. See {out / 'editor.log'}")
    metadata = dict(graphics_commit=commit, project=args.project, scene=args.scene, test_filter=test_filter,
                    requested_backend=args.backend, build_api=args.api)
    (out / "player.json").write_text(json.dumps(metadata, indent=2) + "\n")
    print(player)


def graphics_log(text):
    # Ignore unrelated startup messages such as "Physics ... Initialized fallback backend".
    versions = re.findall(r"Version:\s*Direct3D\s*(11|12)\b", text)
    modes = re.findall(r"GfxDevice: creating device[^\n]*?kGfxThreadingMode(\w+)", text)
    return dict(api="d3d" + versions[-1] if versions else None, mode=modes[-1] if modes else None,
                fallbacks=[dict(requested=a, backend=b, selected=c) for a, b, c in FALLBACK.findall(text)])


def report(out, api, metadata):
    root = ET.parse(out / "results.xml").getroot()
    cases = list(root.iter("test-case"))
    counts = Counter(case.get("result") for case in cases)
    if root.get("graphics") != APIS[api] or not root.get("threading"):
        raise ValueError(f"Expected {APIS[api]} with a threading mode, got {root.get('graphics')} / {root.get('threading')}")
    if metadata.get("requested_backend") and root.get("scripting") != metadata["requested_backend"]:
        raise ValueError(f"Expected {metadata['requested_backend']}, got {root.get('scripting')}")
    for case in cases:
        if case.get("result") != "Passed":
            print(case.get("result"), case.get("fullname"), case.findtext("failure/message") or case.findtext("reason/message") or "")
    if (root.get("result") != "Passed" or not counts["Passed"] or set(counts) - {"Passed", "Skipped"}
            or int(root.get("total", len(cases))) != len(cases)):
        raise ValueError(f"Unsuccessful or incomplete NUnit run ({root.get('result')}, {dict(counts)})")
    summary = dict(metadata, unity=root.get("unity"), api=api, scripting=root.get("scripting"), threading=root.get("threading"),
                   renderer=root.get("renderer"), resolution=root.get("resolution"))
    if metadata["scene"]:
        if len(cases) != 1 or cases[0].get("fullname") != BENCHMARK:
            raise ValueError("Expected only the scene benchmark")
        samples = sorted(float(line) for line in (out / "frame-ms.txt").read_text().splitlines())
        if len(samples) != 600 or not all(math.isfinite(value) and value > 0 for value in samples):
            raise ValueError("Expected 600 positive, finite frame intervals")
        summary.update(frames=len(samples), warmup=120,
                       frame_ms={f"p{p}": samples[math.ceil(p * len(samples) / 100) - 1] for p in (50, 95, 99)})
    else:
        summary.update(cases=len(cases), passed=counts["Passed"], skipped=counts["Skipped"])
    return summary


def execute(args, run):
    player = args.player.resolve()
    metadata = json.loads((player / "player.json").read_text())
    if not (player / "Tests.exe").is_file():
        sys.exit(f"No Tests.exe in {player}")
    if metadata.get("build_api") and metadata["build_api"] != args.api:
        sys.exit(f"Player built specifically for {metadata['build_api']}")
    out = args.out.resolve()
    args.benchmark = bool(metadata["scene"])
    if args.benchmark and (args.validate or args.validate_shaders):
        sys.exit("Disable validation for timing runs")
    out.mkdir(parents=True, exist_ok=False)
    log = out / "player.log"
    with run.session(args) as (_, wine, base):
        if wine is None:
            sys.exit("Wine unavailable")
        env = dict(base, MULLION_UNITY_OUT="Z:" + str(out).replace("/", "\\"), MULLION_UNITY_SCENE=metadata["scene"] or "")
        command = [wine, player / "Tests.exe", "-force-" + args.api, "-screen-fullscreen", "0", "-logFile", "-"]
        if args.jobs:
            command.extend(["-force-gfx-jobs", args.jobs])
        if args.benchmark:
            command.extend(["-screen-width", "1280", "-screen-height", "720"])
        status = run.finish(command, env, args.seconds, log)
    text = log.read_text(errors="replace")
    faults = run.faults(text.splitlines())
    if status != 0 or faults:
        reason = "timeout" if status is None else f"exit {status}"
        sys.exit(f"Player failed ({reason}, {len(faults)} GPU faults). See {log}")
    summary = report(out, args.api, metadata)
    startup = graphics_log(text)
    summary["fallbacks"] = startup["fallbacks"]
    if startup["api"] and startup["api"] != args.api:
        sys.exit(f"Player log reports {startup['api']}, expected {args.api}")
    expected = JOBS[args.jobs] if args.jobs else args.expect_threading
    if expected and summary["threading"] != expected:
        sys.exit(f"Expected {expected}, got {summary['threading']}. See {log}")
    if args.fail_on_fallback and summary["fallbacks"]:
        sys.exit(f"Graphics Jobs fallback detected {summary['fallbacks']}")
    (out / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(json.dumps(summary))


def compare(before, after, limit):
    baseline, candidate = [json.loads((path / "summary.json").read_text()) for path in (before, after)]
    for key in ("graphics_commit", "project", "test_filter", "scene", "unity", "scripting", "api", "renderer", "resolution", "threading"):
        if baseline[key] != candidate[key]:
            raise ValueError(f"{key} changed from {baseline[key]} to {candidate[key]}")
    if candidate["fallbacks"] and candidate["fallbacks"] != baseline["fallbacks"]:
        raise ValueError(f"New Graphics Jobs fallback {candidate['fallbacks']}")
    if baseline["scene"]:
        change = {p: 100 * (candidate["frame_ms"][p] - old) / old for p, old in baseline["frame_ms"].items()}
        print("Frame time change", " ".join(f"{p} {value:+.2f}%" for p, value in change.items()))
        if limit is not None and max(change.values()) > limit:
            raise ValueError(f"Frame time regression exceeds {limit}%")
    else:
        def passed(path):
            return Counter(case.attrib["fullname"] for case in ET.parse(path / "results.xml").iter("test-case")
                           if case.get("result") == "Passed")

        old, new = passed(before), passed(after)
        if old - new:
            raise ValueError(f"Previously passing cases missing or skipped {dict(old - new)}")
        print(f"{sum(old.values())} previously passing cases still pass")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest="action", required=True)
    listing = actions.add_parser("inventory", help="count tracked SRP projects and scene files without an Editor")
    listing.add_argument("--scenes", action="store_true", help="include project-relative scene paths")
    check = actions.add_parser("check", help="inspect existing Windows Player logs for Graphics Jobs fallback")
    check.add_argument("logs", nargs="+", type=Path)
    check.add_argument("--api", choices=APIS, help="also require this graphics API")
    comparison = actions.add_parser("compare", help="check for lost passes and changes in frame time for the same workload")
    comparison.add_argument("before", type=Path)
    comparison.add_argument("after", type=Path)
    comparison.add_argument("--max-regression", type=float, help="fail if any frame time percentile rises by more than this percent")
    editor = actions.add_parser("build", help="build a Windows x64 test Player in a new directory")
    editor.add_argument("project")
    editor.add_argument("--editor", required=True, type=Path, help="Unity Editor executable with Windows Build Support")
    editor.add_argument("--out", required=True, type=Path)
    editor.add_argument("--backend", choices=("Mono2x", "IL2CPP"), help="override the project's scripting backend")
    editor.add_argument("--api", choices=APIS, help="build for one API when the project chooses reference images at build time")
    selection = editor.add_mutually_exclusive_group()
    selection.add_argument("--filter", help="Unity Test Framework testFilter for official Play Mode cases")
    selection.add_argument("--scene", help="build only the frame benchmark for this Assets/...unity scene")
    player = actions.add_parser("run", help="run a previously built Player under the Mullion test Wine on macOS")
    # Windows hosts can build IL2CPP Players. Only the Wine runner needs the Mac test harness.
    if sys.platform == "darwin":
        sys.path.insert(0, str(HERE.parent))
        import run
        run.arguments(player)
    player.add_argument("--player", required=True, type=Path, help="directory produced by build")
    player.add_argument("--out", required=True, type=Path, help="new directory for this run")
    player.add_argument("--api", choices=APIS, required=True)
    threading = player.add_mutually_exclusive_group()
    threading.add_argument("--expect-threading", help="require a specific SystemInfo.renderingThreadingMode")
    threading.add_argument("--jobs", choices=JOBS, help="request and verify a Graphics Jobs mode in a development Player")
    player.add_argument("--fail-on-fallback", action="store_true", help="reject an explicit Graphics Jobs fallback")
    player.add_argument("--seconds", type=int, default=900)
    args = parser.parse_args()
    if args.action == "inventory":
        commit, projects = catalog()
        for project, scenes in sorted(projects.items()):
            print(project, len(scenes))
            if args.scenes:
                for scene in scenes:
                    print("   ", scene)
        print(f"{commit}  {len(projects)} SRP projects, {sum(map(len, projects.values()))} scene files")
    elif args.action == "check":
        failed = False
        for log in args.logs:
            info = graphics_log(log.read_text(errors="replace"))
            print(log.name, json.dumps(info))
            if not info["api"] or not info["mode"] or info["fallbacks"] or (args.api and info["api"] != args.api):
                failed = True
        sys.exit(int(failed))
    elif args.action == "compare":
        if args.max_regression is not None and (not math.isfinite(args.max_regression) or args.max_regression < 0):
            parser.error("--max-regression must be a nonnegative finite percentage")
        compare(args.before, args.after, args.max_regression)
    elif args.action == "build":
        build(args)
    elif sys.platform != "darwin":
        parser.error("Use a Mac with Mullion to run the Windows Player")
    else:
        execute(args, run)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, ET.ParseError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
