#!/usr/bin/env python3
"""Isolated installer integration tests (no user OBS state)."""
import contextlib
import mmap
import pathlib
import subprocess
import tempfile
import unittest

INSTALLER = pathlib.Path(__file__).resolve().parents[1] / "install.sh"


class InstallerTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = pathlib.Path(self.tmp.name)
        self.payload = self.root / "payload"
        self.destination = self.root / "destination"
        for rel, content in {
            "bin/64bit/hypershader.so": b"module",
            "bin/64bit/libsample.so": b"dependency",
            "data/shaders/root/example.effect": b"shader",
            "data/stdlib/example.glsl": b"include",
            "data/locale/en-US.ini": b"locale",
        }.items():
            p = self.payload / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(content)

    def install(self, source):
        return subprocess.run(
            ["bash", str(INSTALLER), str(source), str(self.destination)],
            cwd=self.root, capture_output=True, text=True,
        )

    def assert_payload(self):
        for p in self.payload.rglob("*"):
            if p.is_file():
                self.assertEqual((self.destination / p.relative_to(self.payload)).read_bytes(), p.read_bytes())
        self.assertEqual((self.destination / "hypershader.so").read_bytes(), b"module")

    def test_structured_payload_copies_nested_resources_and_both_modules(self):
        result = self.install(self.payload)
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assert_payload()

    def test_cmake_build_uses_install_rules(self):
        source = self.root / "source"
        source.mkdir()
        (source / "CMakeLists.txt").write_text(
            'cmake_minimum_required(VERSION 3.16)\nproject(test NONE)\n'
            f'install(DIRECTORY "{self.payload}/" DESTINATION .)\n'
        )
        build = self.root / "build"
        subprocess.run(["cmake", "-S", str(source), "-B", str(build)], check=True, capture_output=True)
        result = self.install(build)
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assert_payload()

    def test_missing_module_does_not_create_destination(self):
        (self.payload / "bin/64bit/hypershader.so").unlink()
        result = self.install(self.payload)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(self.destination.exists())

    def test_modern_only_preserves_dependencies_and_rejects_legacy_upgrade(self):
        (self.payload / "bin/64bit/hypershader.so").rename(self.payload / "hypershader.so")
        self.assertEqual(self.install(self.payload).returncode, 0)
        self.assert_payload()
        self.assertFalse((self.destination / "bin/64bit/hypershader.so").exists())
        old = self.destination / "bin/64bit/hypershader.so"
        old.write_bytes(b"old")
        (self.payload / "hypershader.so").write_bytes(b"new")
        result = self.install(self.payload)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(old.read_bytes(), b"old")
        self.assertEqual((self.destination / "hypershader.so").read_bytes(), b"module")

    def test_upgrade_replaces_mapped_files_without_modifying_old_inode(self):
        self.assertEqual(self.install(self.payload).returncode, 0)
        paths = ["bin/64bit/hypershader.so", "hypershader.so", "bin/64bit/libsample.so", "data/shaders/root/example.effect"]
        local = self.destination / "data/shaders/root/local.effect"
        local.write_bytes(b"local only")
        with contextlib.ExitStack() as stack:
            old = {}
            for rel in paths:
                path = self.destination / rel
                file = stack.enter_context(path.open("rb"))
                mapped = stack.enter_context(mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ))
                old[rel] = (path.stat().st_ino, mapped, mapped[:])
            (self.payload / "bin/64bit/hypershader.so").write_bytes(b"newmod")
            (self.payload / "bin/64bit/libsample.so").write_bytes(b"new library")
            (self.payload / "data/shaders/root/example.effect").write_bytes(b"newfx!")
            result = self.install(self.payload)
            self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
            for rel, (inode, mapped, contents) in old.items():
                path = self.destination / rel
                self.assertNotEqual(path.stat().st_ino, inode, rel)
                self.assertEqual(mapped[:], contents, rel)
            self.assertEqual((self.destination / paths[0]).read_bytes(), b"newmod")
            self.assertEqual((self.destination / paths[1]).read_bytes(), b"newmod")
            self.assertEqual((self.destination / paths[2]).read_bytes(), b"new library")
            self.assertEqual((self.destination / paths[3]).read_bytes(), b"newfx!")
            self.assertEqual(local.read_bytes(), b"local only")

    def test_conflicting_directory_does_not_publish_any_files(self):
        self.assertEqual(self.install(self.payload).returncode, 0)
        module = self.destination / "bin/64bit/hypershader.so"
        original_inode = module.stat().st_ino
        outside = self.root / "outside"
        outside.mkdir()
        (outside / "new.effect").write_bytes(b"untouched")
        (self.destination / "data/new").symlink_to(outside, target_is_directory=True)
        new = self.payload / "data/new/new.effect"
        new.parent.mkdir()
        new.write_bytes(b"incoming")
        (self.payload / "bin/64bit/hypershader.so").write_bytes(b"newmod")
        result = self.install(self.payload)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(module.stat().st_ino, original_inode)
        self.assertEqual(module.read_bytes(), b"module")
        self.assertEqual((outside / "new.effect").read_bytes(), b"untouched")
        self.assertFalse(list(self.destination.glob(".install.*")))

    def test_headless_embedding_module_preserves_desktop_install(self):
        self.assertEqual(self.install(self.payload).returncode, 0)
        old = self.destination / "bin/64bit/hypershader.so"
        modern = self.destination / "hypershader.so"
        source = self.root / "headless.c"
        source.write_text("int hypershader_headless_abi(void) { return 1; }\n")
        module = self.payload / "bin/64bit/hypershader.so"
        subprocess.run(["cc", "-shared", "-fPIC", str(source), "-o", str(module)], check=True)
        result = self.install(self.payload)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("headless", result.stderr)
        self.assertEqual(old.read_bytes(), b"module")
        self.assertEqual(modern.read_bytes(), b"module")

    def test_mismatched_modules_fail_before_install(self):
        (self.payload / "hypershader.so").write_bytes(b"stale")
        result = self.install(self.payload)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(self.destination.exists())


if __name__ == "__main__":
    unittest.main()
