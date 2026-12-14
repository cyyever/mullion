"""Host checks for unity.py. These fixtures need neither the Editor nor a Wine."""
from contextlib import nullcontext
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch
import xml.etree.ElementTree as ET

import unity


class UnityTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.out = Path(temp.name)
        self.metadata = dict(graphics_commit="test", project="URP", scene=None, test_filter=None)

    def results(self, cases, api="Direct3D11", result="Passed", total=None):
        suite = ET.Element("test-suite", result=result, total=str(len(cases) if total is None else total),
                           unity="6000.1.17f1", renderer="GPU", graphics=api, scripting="Mono2x",
                           threading="LegacyJobified", resolution="1280x720")
        for name, status in cases:
            ET.SubElement(suite, "test-case", fullname=name, result=status)
        ET.ElementTree(suite).write(self.out / "results.xml")

    def test_inventory(self):
        files = map(Path, ["URP/Assets/Scene With Spaces.unity", "URP/Packages/manifest.json",
                           "URP/Assets/Scene.unity.meta", "HDRP/Packages/manifest.json", "Other/Assets/Unused.unity"])
        self.assertEqual(unity.inventory(list(files)), {"URP": ["Assets/Scene With Spaces.unity"], "HDRP": []})

    def test_fallback(self):
        log = ("[Physics::Module] Initialized fallback backend.\r\n"
               "kGfxThreadingModeSplitJobs is not supported on Direct3D 11. Reverting to kGfxThreadingModeClientWorkerJobs instead.\r\n"
               "GfxDevice: creating device client; kGfxThreadingModeClientWorkerJobs\r\n"
               "    Version:  Direct3D 11.0 [level 11.1]\r\n")
        info = unity.graphics_log(log)
        self.assertEqual((info["api"], info["mode"]), ("d3d11", "ClientWorkerJobs"))
        self.assertEqual(info["fallbacks"], [dict(requested="SplitJobs", selected="ClientWorkerJobs", backend="Direct3D 11")])
        self.assertEqual(unity.graphics_log(log.splitlines()[0])["fallbacks"], [])

    def test_count_cases(self):
        self.results([("a", "Passed"), ("b", "Skipped")])
        with patch("builtins.print"):
            result = unity.report(self.out, "d3d11", self.metadata)
        self.assertEqual((result["cases"], result["passed"], result["skipped"]), (2, 1, 1))

    def test_reject_api_fallback(self):
        self.results([("a", "Passed")])
        with self.assertRaisesRegex(ValueError, "Direct3D12"):
            unity.report(self.out, "d3d12", self.metadata)

    def test_reject_backend_mismatch(self):
        self.results([("a", "Passed")])
        with self.assertRaisesRegex(ValueError, "IL2CPP"):
            unity.report(self.out, "d3d11", dict(self.metadata, requested_backend="IL2CPP"))

    def test_requested_split_must_take_effect(self):
        (self.out / "player.json").write_text(json.dumps(self.metadata))
        (self.out / "Tests.exe").touch()
        args = SimpleNamespace(player=self.out, out=self.out / "run", api="d3d12", jobs="split", seconds=10,
                               fail_on_fallback=False)

        def finish(command, env, seconds, log):
            self.assertIn("-force-d3d12", command)
            self.assertEqual(command[command.index("-force-gfx-jobs") + 1], "split")
            log.write_text("Version: Direct3D 12 [level 12.0]")
            self.results([("a", "Passed")], api="Direct3D12")
            (self.out / "results.xml").rename(log.parent / "results.xml")
            return 0

        runtime = SimpleNamespace(session=lambda _: nullcontext(([], "wine", {})), finish=finish, faults=lambda _: [])
        with self.assertRaisesRegex(SystemExit, "NativeGraphicsJobsSplitThreading, got LegacyJobified"):
            unity.execute(args, runtime)
        self.assertFalse((args.out / "summary.json").exists())

    def test_build_uses_isolated_project(self):
        root = self.out / "Projects"
        project = root / "URP"
        scene = "Assets/Example.unity"
        for folder in ("Assets", "ProjectSettings", "Packages"):
            (project / folder).mkdir(parents=True)
        (project / scene).touch()
        args = SimpleNamespace(project="URP", scene=scene, editor="Unity", backend="IL2CPP", api="d3d12", out=self.out / "player")

        def editor(command, env, check):
            staged = Path(command[command.index("-projectPath") + 1])
            self.assertNotEqual(staged, project)
            self.assertTrue((staged / scene).exists())
            self.assertTrue((staged / "Assets/Mullion/SceneBenchmark.cs").is_file())
            self.assertEqual(command[command.index("-testFilter") + 1], unity.BENCHMARK)
            settings = command[command.index("-testSettingsFile") + 1]
            self.assertEqual(json.loads(settings.read_text()), {"playerGraphicsAPI": "Direct3D12", "scriptingBackend": "IL2CPP"})
            player = Path(env["MULLION_UNITY_PLAYER"])
            player.touch()
            (player.parent / "Tests_Data").mkdir()

        with patch.object(unity, "PROJECTS", root), patch.object(unity, "catalog", return_value=("test", {"URP": [scene]})):
            with patch.object(unity.subprocess, "run", side_effect=editor), patch("builtins.print"):
                unity.build(args)
        self.assertEqual(list(root.iterdir()), [project])
        self.assertFalse((project / "Assets/Mullion").exists())
        self.assertEqual(json.loads((args.out / "player.json").read_text())["scene"], scene)

    def test_incomplete_or_failed(self):
        for cases, total, status in [([], 0, "Passed"), ([("a", "Passed")], 2, "Passed"),
                                     ([("a", "Skipped")], 1, "Passed"), ([("a", "Failed")], 1, "Failed"),
                                     ([("a", "Passed")], 1, "Failed")]:
            self.results(cases, result=status, total=total)
            with self.subTest(cases=cases, status=status), patch("builtins.print"), self.assertRaises(ValueError):
                unity.report(self.out, "d3d11", self.metadata)

    def test_benchmark(self):
        self.results([(unity.BENCHMARK, "Passed")])
        self.metadata["scene"] = "Assets/Example.unity"
        data = self.out / "frame-ms.txt"
        for samples in ("1\n" * 599, "1\n" * 599 + "NaN", "1\n" * 599 + "0"):
            data.write_text(samples)
            with self.assertRaises(ValueError):
                unity.report(self.out, "d3d11", self.metadata)
        data.write_text("\n".join(map(str, range(600, 0, -1))))
        result = unity.report(self.out, "d3d11", self.metadata)
        self.assertEqual(result["frame_ms"], {"p50": 300, "p95": 570, "p99": 594})
        self.assertNotIn("cases", result)

    def save(self, name):
        path = self.out / name
        path.mkdir()
        summary = unity.report(self.out, "d3d11", self.metadata)
        (path / "summary.json").write_text(json.dumps(dict(summary, fallbacks=[])))
        (self.out / "results.xml").rename(path / "results.xml")
        return path

    def test_missing_pass(self):
        self.results([("a", "Passed")])
        old = self.save("old")
        self.results([("b", "Passed")])
        with self.assertRaisesRegex(ValueError, "missing or skipped"):
            unity.compare(old, self.save("new"), None)

    def test_frame_regression(self):
        self.metadata["scene"] = "Assets/Example.unity"
        for name, frame in (("old", "10"), ("new", "11")):
            self.results([(unity.BENCHMARK, "Passed")])
            (self.out / "frame-ms.txt").write_text((frame + "\n") * 600)
            self.save(name)
        with patch("builtins.print"), self.assertRaisesRegex(ValueError, "regression"):
            unity.compare(self.out / "old", self.out / "new", 5)
        with patch("builtins.print"):
            unity.compare(self.out / "old", self.out / "new", 10)


if __name__ == "__main__":
    unittest.main()
