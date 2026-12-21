"""Plugin requirements for the shared native and Linux CI adapters."""
import importlib.util
from pathlib import Path
from native_caller import verify_payload

spec = importlib.util.spec_from_file_location("project_payload", Path(__file__).with_name("ci-driver.py"))
driver = importlib.util.module_from_spec(spec)
spec.loader.exec_module(driver)
MODULE = "hypershader"
LINUX_BUILD_CONFIG = "RelWithDebInfo"
SOURCE_PACKAGE = True


def configure(root, work, target, version):
    return ["-DHYPERSHADER_EXTERNAL_SDK=ON", "-DHYPERSHADER_BUILD_OBS_FROM_SOURCE=OFF",
            "-DENABLE_QT=OFF", "-DENABLE_FRONTEND_API=OFF", "-DAUTO_ENABLE_ONNX_RUNTIME=OFF",
            "-DUSE_ONNX_RUNTIME=OFF", "-DUSE_LITERT=OFF"]


def stage(root, installed, payload, target, version):
    if target == "windows-x64" and "experimental:c11atomics" not in (installed.parent / "build/hypershader.vcxproj").read_text():
        raise RuntimeError("Generated Visual Studio project lacks C11 atomics")
    binary = driver.prepare_payload(installed, payload, target, version)
    # The package verifier must use the same target inventory as staging.
    expected_assets = {name: path.read_bytes() for name, path in driver.package_assets(target).items()}
    verified = verify_payload(payload, MODULE, target, version,
                              expected_assets, (root / "LICENSE").read_bytes())
    if verified != binary:
        raise ValueError("Unexpected staged binary")
    return verified


def linux_test(root, work, build, binary, prefix, env, minimum, config):
    driver.verify_catalog(binary, binary.parent.parent.parent / "data" if binary.parent.name == "64bit" else binary.parent / "data", prefix, work, env, minimum)


def source_export(root, archive, public_name):
    driver.source_export(root, archive, public_name)
