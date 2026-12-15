#!/usr/bin/env python3
"""Exercise the candidate archive boundary using real Git repositories."""
import pathlib
import sys
import subprocess
import tarfile
import tempfile
import unittest

SCRIPT = pathlib.Path(__file__).resolve().with_name("stage-release-source.py")


class ReleaseSourceTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = pathlib.Path(self.tmp.name)
        self.repo = self.root / "repo"
        self.repo.mkdir()
        self.git("init", "-q")
        self.git("config", "user.email", "test@example.invalid")
        self.git("config", "user.name", "Test")
        self.write("data/shaders/old.effect", "old history")
        self.commit()
        self.git("rm", "data/shaders/old.effect")
        self.write("data/shaders/current.effect", "candidate")
        self.write("data/models/unreviewed.onnx", "model")
        self.write("src/main.c", "source")
        self.write(".gitignore", "data/shaders/local.effect\n")
        self.commit()
        entries = []
        for decision, path in [
            ("include", "data/shaders/current.effect"),
            ("exclude", "data/models/unreviewed.onnx"),
        ]:
            entries.append(f"{decision} {self.git('rev-parse', 'HEAD:'+path).strip()} {path}")
        self.write("scripts/release-assets.txt", "\n".join(entries)+"\n")
        self.commit()
        self.write("data/shaders/local.effect", "ignored")
        self.write("data/shaders/current.effect", "uncommitted edit")
        self.output = self.root / "candidate.tar"

    def git(self, *args):
        return subprocess.check_output(["git", "-C", str(self.repo), *args], text=True)

    def write(self, path, content):
        p = self.repo / path
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(content)

    def commit(self):
        self.git("add", "-A")
        self.git("commit", "-qm", "fixture")

    def stage(self):
        return subprocess.run([sys.executable, str(SCRIPT), "--repo", str(self.repo),
                               "--output", str(self.output)], capture_output=True, text=True)

    def test_exports_only_pinned_committed_assets_and_no_history(self):
        result = self.stage()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        with tarfile.open(self.output) as archive:
            names = archive.getnames()
            self.assertIn("src/main.c", names)
            self.assertIn("data/shaders/current.effect", names)
            self.assertEqual(archive.extractfile("data/shaders/current.effect").read(), b"candidate")
            for path in ("data/shaders/local.effect", "data/shaders/old.effect",
                         "data/models/unreviewed.onnx", ".git"):
                self.assertNotIn(path, names)

    def test_archive_is_independent_of_checkout_line_endings(self):
        # Windows git can convert archived text even when no checkout is read.
        self.git("config", "core.autocrlf", "false")
        path = "data/shaders/current.effect"
        self.write(path, "candidate\nsecond line\n")
        # Force LF in the committed object, even on a CRLF runner.
        (self.repo / path).write_bytes(b"candidate\nsecond line\n")
        self.git("add", path)
        oid = self.git("rev-parse", ":" + path).strip()
        manifest = self.repo / "scripts/release-assets.txt"
        lines = manifest.read_text().splitlines()
        manifest.write_text("\n".join("include " + oid + " " + path if line.endswith(" " + path) else line for line in lines) + "\n")
        self.git("add", "scripts/release-assets.txt")
        self.git("commit", "-qm", "text fixture")
        self.git("config", "core.autocrlf", "true")
        result = self.stage()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        with tarfile.open(self.output) as archive:
            self.assertEqual(archive.extractfile(path).read(), b"candidate\nsecond line\n")

    def test_archive_command_does_not_scale_with_file_count(self):
        import json
        import os
        self.git("restore", "data/shaders/current.effect")
        for i in range(400):
            self.write("src/" + str(i) + "_" + "x" * 100 + ".c", "fixture")
        self.commit()
        trace = self.root / "git-trace.jsonl"
        result = subprocess.run(
            [sys.executable, str(SCRIPT), "--repo", str(self.repo),
             "--output", str(self.output)],
            env={**os.environ, "GIT_TRACE2_EVENT": str(trace)},
            capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        # Git reports the actual subprocess arguments on all supported hosts.
        # Measure their Windows command-line encoding even on Linux.
        events = [json.loads(line) for line in trace.read_text(encoding="utf-8").splitlines()]
        commands = [e["argv"] for e in events
                    if e.get("event") == "start" and "archive" in e.get("argv", [])]
        self.assertEqual(len(commands), 1, commands)
        self.assertLess(len(subprocess.list2cmdline(commands[0])), 30000)
        with tarfile.open(self.output) as archive:
            self.assertEqual(sum(m.isfile() and m.name.startswith("src/") for m in archive), 401)

    def test_new_tracked_asset_fails_closed(self):
        self.write("data/shaders/current.effect", "candidate")
        self.write("data/shaders/new.effect", "unclassified")
        self.commit()
        result = self.stage()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("unclassified", result.stderr)
        self.assertFalse(self.output.exists())

    def test_changed_tracked_asset_fails_closed(self):
        self.commit()
        result = self.stage()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("changed", result.stderr)
        self.assertFalse(self.output.exists())

    def test_existing_output_is_not_overwritten(self):
        self.output.write_bytes(b"keep")
        self.assertNotEqual(self.stage().returncode, 0)
        self.assertEqual(self.output.read_bytes(), b"keep")


if __name__ == "__main__":
    unittest.main()
