"""Shared CI packaging regression tests against real project assets."""
import importlib.util
from pathlib import Path
import tempfile
import unittest
from types import SimpleNamespace
import shutil
import subprocess
import sys

spec = importlib.util.spec_from_file_location("driver", Path(__file__).resolve().parents[1] / ".github/scripts/ci-driver.py")
driver = importlib.util.module_from_spec(spec)
spec.loader.exec_module(driver)

def stage_data(destination, excluded_dirs=()):
    paths = subprocess.check_output(
        ["git", "-C", str(driver.ROOT), "ls-tree", "-rz", "--name-only", "HEAD", "data"])
    for raw in paths.split(b"\0"):
        if not raw:
            continue
        path = Path(raw.decode())
        if path.name == "AGENTS.md" or set(path.parts[:-1]).intersection(excluded_dirs):
            continue
        output = destination / path.relative_to("data")
        output.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(driver.ROOT / path, output)


class PackageTests(unittest.TestCase):
    def test_layout_and_payload(self):
        for version in ("32.2.0", "33.0.3"):
            with self.subTest(version=version), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                stage = root / "stage"
                (stage / "bin/64bit").mkdir(parents=True)
                (stage / "bin/64bit/hypershader.so").write_bytes(b"module fixture")
                (stage / "hypershader.so").write_bytes(b"module fixture")
                data = stage / "data"
                stage_data(data, {"platform", "transitions"})
                package = root / "package"
                driver.prepare_payload(stage, package, "linux-x86_64", version)
                prefix = package / "hypershader"
                module = prefix / ("bin/64bit/hypershader.so" if version == "32.2.0" else "hypershader.so")
                self.assertEqual(module.read_bytes(), b"module fixture")
                self.assertEqual((prefix / "LICENSE").read_bytes(), (driver.ROOT / "LICENSE").read_bytes())
                self.assertTrue((prefix / "data/shaders/root/template.effect").is_file())
                self.assertTrue((prefix / "data/shaders/root/gen_seven_channel_carrier.effect").is_file())
                self.assertFalse((prefix / "data/shaders/platform").exists())
                self.assertTrue((prefix / "data/shaders/tests/gpu_frame_graph.effect").is_file())
                self.assertFalse((prefix / "data/shaders/tests/sight_presence_probe.effect").exists())
                withheld = data / "shaders/tests/sight_presence_probe.effect"
                original = withheld.read_bytes()
                withheld.write_bytes(original+b"\nchanged")
                with self.assertRaises(RuntimeError):
                    driver.prepare_payload(stage, root / "bad-excluded", "linux-x86_64", version)
                withheld.write_bytes(original)

                if version == "33.0.3" and sys.platform.startswith("linux"):
                    dest = root / "installed"
                    result = subprocess.run(["bash", str(driver.ROOT / "install.sh"), str(prefix), str(dest)], capture_output=True, text=True)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertEqual((dest / "hypershader.so").read_bytes(), module.read_bytes())
                    self.assertFalse((dest / "bin/64bit/hypershader.so").exists())
                    self.assertEqual((dest / "LICENSE").read_bytes(), (prefix / "LICENSE").read_bytes())
                    driver.verify_assets(dest / "data", "linux-x86_64")
                # Linux must reject even a genuine, pinned other-platform file.
                variant = Path("shaders/platform/windows/gen_seven_channel_carrier.effect")
                (data / variant).parent.mkdir(parents=True)
                shutil.copy2(driver.ROOT / "data" / variant, data / variant)
                with self.assertRaisesRegex(RuntimeError, "Installed asset mismatch"):
                    driver.prepare_payload(stage, root / "bad-platform", "linux-x86_64", version)
                (data / variant).unlink()

                required = data / "shaders/root/gen_seven_channel_carrier.effect"
                original = required.read_bytes()
                required.unlink()
                with self.assertRaisesRegex(RuntimeError, "Installed asset mismatch"):
                    driver.prepare_payload(stage, root / "bad-missing", "linux-x86_64", version)
                required.write_bytes(original)
                (data / "unexpected").write_text("unexpected")
                with self.assertRaises(RuntimeError):
                    driver.prepare_payload(stage, root / "bad", "linux-x86_64", version)

    def test_native_hook_and_staging_use_same_linux_asset_map(self):
        # Check the contract at the shared engine boundary without its SDK.
        def verify(payload, module, target, version, assets, notice):
            prefix = payload / module
            root = prefix / "data"
            self.assertEqual(assets, {name: p.read_bytes() for name, p in driver.files(root).items()})
            self.assertEqual(notice, (prefix / "LICENSE").read_bytes())
            return prefix / "bin/64bit/hypershader.so" if version == "32.2.0" else prefix / "hypershader.so"

        spec = importlib.util.spec_from_file_location("ci_native", driver.ROOT / ".github/scripts/ci-native.py")
        hook = importlib.util.module_from_spec(spec)
        sentinel = object()
        previous = sys.modules.get("native_caller", sentinel)
        sys.modules["native_caller"] = SimpleNamespace(verify_payload=verify)
        try:
            spec.loader.exec_module(hook)
        finally:
            if previous is sentinel:
                sys.modules.pop("native_caller", None)
            else:
                sys.modules["native_caller"] = previous
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            stage = root / "install"
            (stage / "bin/64bit").mkdir(parents=True)
            (stage / "bin/64bit/hypershader.so").write_bytes(b"module fixture")
            (stage / "hypershader.so").write_bytes(b"module fixture")
            stage_data(stage / "data", {"platform", "transitions"})
            for version in ("32.2.0", "33.0.3"):
                with self.subTest(version=version):
                    binary = hook.stage(driver.ROOT, stage, root / version, "linux-x86_64", version)
                    self.assertTrue(binary.is_file())

    def test_source_archive_omits_development_guidance(self):
        import tarfile
        with tempfile.TemporaryDirectory() as tmp:
            archive = Path(tmp) / "hypershader-source.tar.gz"
            driver.source_export(driver.ROOT, archive, "hypershader")
            with tarfile.open(archive) as source:
                names = {m.name for m in source if m.isfile()}
            self.assertFalse(any(set(n.split("/")) & {".agents", ".meristem", "AGENTS.md", "ACTIVE_WORK.md"} for n in names))
            self.assertIn("hypershader/LICENSE", names)
            self.assertIn("hypershader/data/shaders/root/template.effect", names)
            self.assertIn("hypershader/data/shaders/platform/windows/gen_seven_channel_carrier.effect", names)
            self.assertIn("hypershader/data/shaders/platform/macos/gen_seven_channel_carrier.effect", names)

    def test_windows_debug_symbols_excluded(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            stage = root / "stage/hypershader"
            (stage / "bin/64bit").mkdir(parents=True)
            (stage / "hypershader.dll").write_bytes(b"module fixture")
            (stage / "bin/64bit/hypershader.dll").write_bytes(b"module fixture")
            (stage / "bin/64bit/hypershader.pdb").write_bytes(b"symbols")
            stage_data(stage / "data")
            package = root / "package"
            driver.prepare_payload(root / "stage", package, "windows-x64", "33.0.3")
            self.assertEqual((package / "hypershader/hypershader.dll").read_bytes(), b"module fixture")
            self.assertFalse(list(package.rglob("*.pdb")))
            self.assertFalse((package / "hypershader/bin").exists())
            self.assertTrue((package / "hypershader/data/shaders/platform/windows/gen_seven_channel_carrier.effect").is_file())

if __name__ == "__main__":
    unittest.main()
