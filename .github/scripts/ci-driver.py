"""Caller-owned hypershader build/test/package adapter for obs-plugin-ci."""
import os
import plistlib
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import re

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_VERSION = "32.2.0"


def run(*args, env=None):
    print("+", *args, flush=True)
    subprocess.run([str(a) for a in args], check=True, env=env)

def files(root):
    paths = list(root.rglob("*"))
    if any(p.is_symlink() for p in paths):
        raise RuntimeError(f"Unexpected symlink in {root}")
    return {p.relative_to(root).as_posix(): p for p in paths if p.is_file()}

def assets(selection="include"):
    # The release manifest is authoritative, not an arbitrary data directory.
    expected = {}
    for line in (ROOT / "scripts/release-assets.txt").read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        decision, oid, path = line.split(maxsplit=2)
        if decision not in ("include", "exclude") or not path.startswith("data/"):
            raise RuntimeError(f"Invalid asset entry: {line}")
        blob = subprocess.check_output(["git", "-C", str(ROOT), "rev-parse", "HEAD:" + path], text=True).strip()
        if blob != oid:
            raise RuntimeError(f"Unreviewed asset revision: {path}")
        if decision == selection:
            expected[path.removeprefix("data/")] = ROOT / path
    return expected

def package_assets(target, selection="include"):
    pinned = assets(selection)
    if target == "linux-x86_64":
        # Linux's CMake install omits platform variants and the transitions
        # directory. The full source archive still checks and ships its pins.
        pinned = {name: path for name, path in pinned.items()
                  if not {"platform", "transitions"}.intersection(Path(name).parts[:-1])}
    return pinned


def verify_assets(data, target, *, staging=False):
    expected = package_assets(target)
    actual = files(data)
    # The CMake install can contain an explicitly withheld test fixture.
    # It is never admitted to the published payload. Unknown or modified
    # files still fail, including a modified withheld fixture.
    withheld = package_assets(target, "exclude") if staging else {}
    permitted = expected | {n: p for n, p in withheld.items() if n in actual}
    if set(actual) != set(permitted) or any(actual[n].read_bytes() != permitted[n].read_bytes() for n in permitted):
        raise RuntimeError(f"Installed asset mismatch: {set(actual) ^ set(permitted)}")

def remove_withheld(data, target):
    for name in package_assets(target, "exclude"):
        path = data / name
        if path.exists():
            path.unlink()
    verify_assets(data, target)

def prepare_payload(stage, package, target, version):
    if version not in ("32.2.0", "33.0.3"):
        raise ValueError("Unsupported package layout version")
    if target == "linux-x86_64":
        binary = stage / "hypershader.so"
        legacy = stage / "bin/64bit/hypershader.so"
        if legacy.read_bytes() != binary.read_bytes():
            raise RuntimeError("Linux legacy and modern staged binaries differ")
        data = stage / "data"
    elif target == "windows-x64":
        binary = stage / "hypershader/hypershader.dll"
        legacy = stage / "hypershader/bin/64bit/hypershader.dll"
        if legacy.read_bytes() != binary.read_bytes():
            raise RuntimeError("Windows legacy and modern staged binaries differ")
        data = stage / "hypershader/data"
    elif target in ("macos-arm64", "macos-x86_64"):
        bundle = stage / "hypershader.plugin"
        data = bundle / "Contents/Resources"
        verify_assets(data, target, staging=True)
        binary = bundle / "Contents/MacOS/hypershader"
        if not binary.is_file() or not binary.stat().st_size:
            raise RuntimeError("Missing native module")
        info = plistlib.loads((bundle / "Contents/Info.plist").read_bytes())
        if info.get("CFBundleExecutable") != "hypershader" or info.get("CFBundlePackageType") != "BNDL":
            raise RuntimeError("Invalid plugin bundle metadata")
        files(bundle)
        shutil.copytree(bundle, package / bundle.name)
        remove_withheld(package / bundle.name / "Contents/Resources", target)
        result = package / bundle.name / "Contents/MacOS/hypershader"
        shutil.copy2(ROOT / "LICENSE", package / bundle.name / "Contents/Resources/LICENSE")
        return result
    else:
        raise RuntimeError(f"Unsupported target {target}")
    verify_assets(data, target, staging=True)
    if not binary.is_file() or not binary.stat().st_size:
        raise RuntimeError("Missing native module")
    dest = package / "hypershader"
    module = dest / ("bin/64bit" if version == DEFAULT_VERSION else "") / binary.name
    module.parent.mkdir(parents=True)
    shutil.copy2(binary, module)
    shutil.copytree(data, dest / "data")
    remove_withheld(dest / "data", target)
    shutil.copy2(ROOT / "LICENSE", dest / "LICENSE")
    return module

def source_export(root, archive, public_name):
    candidate = archive.parent / "candidate.tar"
    run(sys.executable, ROOT / "scripts/stage-release-source.py", "--output", candidate)
    # Re-root the already reviewed committed source inventory, omit agent guidance.
    with tarfile.open(candidate) as src, tarfile.open(archive, "w:gz") as dest:
        for member in src.getmembers():
            if any(part in ("AGENTS.md", "ACTIVE_WORK.md", ".meristem", ".agents") for part in member.name.split("/")):
                continue
            stream = src.extractfile(member) if member.isfile() else None
            member.name = public_name + "/" + member.name
            dest.addfile(member, stream)
    candidate.unlink()

def verify_catalog(binary, data, prefix, work, env, minimum):
    # Use the exact source-built SDK, never the host or installed user plugin.
    env = env.copy()
    if not (prefix / "lib/pkgconfig/libobs.pc").is_file():
        raise RuntimeError("Missing pinned SDK pkg-config metadata")
    env["PKG_CONFIG_PATH"] = str(prefix / "lib/pkgconfig")
    env["LD_LIBRARY_PATH"] = str(prefix / "lib")
    env["LIBGL_ALWAYS_SOFTWARE"] = "1"
    env["HS_AUDIT_LOG"] = str(work / "shader-audit.log")
    # Software rendering must cover the whole catalog, not stop at the older time budget.
    env.setdefault("HS_AUDIT_TIMEOUT", "480")
    run("bash", ROOT / "scripts/verify-elastic-whip.sh", binary, data, env=env)
    run("bash", ROOT / "scripts/verify-stdlib-loader.sh", binary, data,
        env={**env, "STDLIB_TEST_MODES": "colors mesh postprocess"})
    run("bash", ROOT / "scripts/verify-shipped-shaders.sh", binary, data, env=env)
    log = (work / "shader-audit.log").read_text(errors="replace")
    expected = {p.name for p in (data / "shaders/root").glob("*.effect")}
    expected.update(p.name for p in (data / "shaders/root/beauty-studio").glob("*.effect"))
    expected.update(p.name for p in (data / "shaders/root/tessera").glob("*.effect"))
    expected.update(p.name for p in (data / "shaders/root/aurelia").glob("*.effect"))
    rows = re.findall(r"^SHIPPED (\S+) .*? PASS=1(?: |$)", log, re.M)
    total = re.findall(r"^SHIPPED_TOTAL (\d+) PASS=1$", log, re.M)
    if len(rows) != len(expected) or set(rows) != expected or total != [str(len(expected))] or len(rows) < minimum:
        raise RuntimeError("Incomplete native shader render audit")
    print(f"Verified {len(rows)} shipped effect render contracts")
    run("bash", ROOT / "scripts/verify-beauty-gpu.sh", env=env)
    run("bash", ROOT / "scripts/verify-optical-halation-gpu.sh", data, env=env)
    run("bash", ROOT / "scripts/test-milkdrop-catalog.sh", env=env)
    run("bash", ROOT / "scripts/verify-milkdrop-source.sh",
        env={**env, "HYPERSHADER_MODULE": str(binary), "HYPERSHADER_DATA": str(data)})
    run("bash", ROOT / "scripts/verify-palette-vote.sh", data / "shaders/root/filter.palette_vote.effect", env=env)
    run("bash", ROOT / "scripts/verify-stream-restoration.sh", binary, data, env=env)
    env["HS_FINISH_LOG"] = str(work / "reference-finish.log")
    run("bash", ROOT / "scripts/verify-reference-finish.sh", binary, data, env=env)
    run("python3", ROOT / "scripts/generate-anime4k.py", "--check", env=env)
    env["HS_ANIME_LOG"] = str(work / "anime4k-upscale.log")
    run("bash", ROOT / "scripts/verify-anime4k-upscale.sh", binary, data, env=env)
    run("python3", ROOT / "scripts/test-ravu-import.py", env=env)
    run("bash", ROOT / "scripts/verify-ravu-local.sh", binary, data, env=env)
    run("bash", ROOT / "scripts/verify-aurelia-gpu.sh", env=env)
    run("bash", ROOT / "scripts/verify-latent-gpu.sh", env=env)
    run("bash", ROOT / "scripts/verify-latent-gpu.sh", "cel", env=env)
    run("bash", ROOT / "scripts/verify-latent-gpu.sh", "numo", env=env)
    run("bash", ROOT / "scripts/verify-latent-gpu.sh", "diffusion", env=env)
    run("python3", ROOT / "scripts/generate-tessera.py", "--check", env=env)
    run("bash", ROOT / "scripts/verify-tessera.sh", env=env)
    run("bash", ROOT / "scripts/verify-twigl-native.sh", binary, data, env=env)
    run("bash", ROOT / "scripts/verify-mpv-import.sh", binary, env=env)
    run("bash", ROOT / "scripts/verify-precision.sh", binary, env=env)
