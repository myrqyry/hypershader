#!/usr/bin/env python3
"""Build an offline, private A/B review room from existing native shader audits.

No rendering, installation, asset copying, network service or model invocation.
A matching effect hash is not proof that included files, inputs or the native
module still produce the same pixels. Use a fresh native capture for that.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
from urllib.parse import quote

ROLES = ("filter", "source", "transition")
HASH = re.compile(r"[0-9a-f]{64}")
SLUG = re.compile(r"[A-Za-z0-9_.-]{1,160}")
MARKER = "<!-- hypershader-review-room:v1 -->"
TEMPLATE = Path(__file__).with_name("shader-review-room.html")


def contained(root, relative):
    path = (root / relative).resolve()
    if not path.is_relative_to(root.resolve()):
        raise ValueError(f"path escapes its root: {relative}")
    return path


def asset(root, relative, output):
    path = contained(root, relative)
    return quote(os.path.relpath(path, output.parent), safe="/") if path.is_file() else None


def without_comments(source):
    """Remove comments while preserving all non-comment bytes and line breaks."""
    result = bytearray()
    i = 0
    quote_byte = None
    while i < len(source):
        if quote_byte is not None:
            result.append(source[i])
            if source[i] == 92 and i + 1 < len(source):
                i += 1
                result.append(source[i])
            elif source[i] == quote_byte:
                quote_byte = None
            i += 1
        elif source[i] in (34, 39):
            quote_byte = source[i]
            result.append(source[i])
            i += 1
        elif source[i:i + 2] == b"//":
            i += 2
            while i < len(source) and source[i] not in (10, 13):
                i += 1
        elif source[i:i + 2] == b"/*":
            i += 2
            while i < len(source) and source[i:i + 2] != b"*/":
                if source[i] in (10, 13):
                    result.append(source[i])
                i += 1
            i += 2 if i < len(source) else 0
        else:
            result.append(source[i])
            i += 1
    return bytes(result)


def captured_source(shader_root, shader, expected_hash):
    """Recover captured bytes from local git history when the audit omitted them."""
    try:
        repo = Path(subprocess.run(
            ["git", "-C", str(shader_root), "rev-parse", "--show-toplevel"],
            check=True, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
        ).stdout.decode().strip())
        relative = (shader_root / shader).resolve().relative_to(repo.resolve()).as_posix()
        commits = subprocess.run(
            ["git", "-C", str(repo), "log", "--all", "--format=%H", "--", relative],
            check=True, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
        ).stdout.decode().splitlines()
        for commit in commits:
            result = subprocess.run(
                ["git", "-C", str(repo), "show", f"{commit}:{relative}"],
                check=False, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
            )
            if result.returncode == 0 and hashlib.sha256(result.stdout).hexdigest() == expected_hash:
                return result.stdout
    except (OSError, subprocess.SubprocessError, UnicodeError, ValueError):
        pass
    return None


def load_archive(role, archive, shader_root, output):
    if role not in ROLES:
        raise ValueError("unknown audit role")
    archive = archive.resolve()
    rows = json.loads((archive / "results.json").read_text(encoding="utf-8"))
    provenance = json.loads((archive / "provenance.json").read_text(encoding="utf-8"))
    notes_path = archive / "review-notes.json"
    notes = json.loads(notes_path.read_text(encoding="utf-8")) if notes_path.is_file() else {}
    if not isinstance(rows, list) or not isinstance(provenance, dict) or not isinstance(notes, dict):
        raise ValueError("invalid audit metadata")
    result = []
    seen = set()
    for row in rows:
        slug, shader, old_hash = row["slug"], row["shader"], row["sha256"]
        if (not isinstance(slug, str) or not SLUG.fullmatch(slug) or slug in {".", ".."}
                or slug in seen or not isinstance(shader, str) or Path(shader).is_absolute()
                or not isinstance(old_hash, str) or not HASH.fullmatch(old_hash)):
            raise ValueError("invalid or duplicate audit entry")
        seen.add(slug)
        effect = contained(shader_root, shader)
        current_source = effect.read_bytes() if effect.is_file() else None
        current = hashlib.sha256(current_source).hexdigest() if current_source is not None else None
        captured = None if current in (None, old_hash) else captured_source(shader_root, shader, old_hash)
        state = ("missing" if current is None else "match" if current == old_hash
                 else "comment" if captured is not None and without_comments(captured) == without_comments(current_source)
                 else "changed")
        still_suffixes = ("", "-dry", "-peak") if role != "transition" else ("-start", "-early", "-mid", "-late", "-end")
        media = {"Animated capture": asset(archive, f"clips/{slug}.webp", output)}
        labels = {"": "Rendered still", "-dry": "Dry reference", "-peak": "Peak still",
                  "-start": "Start", "-early": "Early", "-mid": "Midpoint", "-late": "Late", "-end": "End"}
        for suffix in still_suffixes:
            media[labels[suffix]] = asset(archive, f"stills/{slug}{suffix}.png", output)
        recorded = notes.get(slug, [])
        if not isinstance(recorded, list):
            recorded = []
        result.append({
            "role": role, "archive": archive.name, "slug": slug, "shader": shader,
            "label": row.get("label") or slug.removeprefix("transition-").replace("_", " "),
            "state": state, "capturedHash": old_hash, "currentHash": current,
            "captureStatus": row.get("status", "unknown"), "mode": provenance.get("mode", "unknown"),
            "moduleHash": provenance.get("module_sha256", "unknown"),
            "metrics": {k: row[k] for k in ("delta_mean", "motion", "start_diff", "end_diff", "webp_frames") if k in row},
            "hints": row.get("hints") or [], "notes": recorded,
            "media": {name: url for name, url in media.items() if url is not None},
        })
    return result


def render(entries):
    payload = json.dumps(entries, ensure_ascii=False, allow_nan=False).replace("<", "\\u003c").replace(">", "\\u003e").replace("&", "\\u0026")
    template = TEMPLATE.read_text(encoding="utf-8")
    if template.count("__AUDIT_DATA__") != 1:
        raise ValueError("invalid review room template")
    return template.replace("__AUDIT_DATA__", payload)


def write_room(output, entries, replace=False):
    output = output.expanduser().absolute()
    html = render(entries)
    if output.exists():
        if not replace or output.is_symlink() or not output.is_file():
            raise FileExistsError(f"refusing to overwrite {output}")
        with output.open(encoding="utf-8") as current:
            if current.readline().strip() != MARKER:
                raise ValueError("only a generated review room can be refreshed")
        with tempfile.NamedTemporaryFile(mode="w",encoding="utf-8",dir=output.parent,delete=False) as temp:
            temp.write(html)
            name = temp.name
        try:
            os.replace(name, output)
        finally:
            Path(name).unlink(missing_ok=True)
    else:
        with output.open("x", encoding="utf-8") as f:
            f.write(html)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--audit",action="append",required=True,metavar="ROLE=DIR",
                        help="existing native audit directory; repeat for multiple roles/runs")
    parser.add_argument("--shader-root",type=Path,default=Path(__file__).resolve().parents[1]/"data/shaders/root")
    parser.add_argument("--output",type=Path,required=True,help="private standalone HTML; no assets are copied")
    parser.add_argument("--refresh",action="store_true",help="replace only an existing generated review room")
    args = parser.parse_args()
    output = args.output.expanduser().absolute()
    if not args.shader_root.is_dir():
        parser.error("shader root must exist")
    entries = []
    for spec in args.audit:
        role, sep, directory = spec.partition("=")
        if not sep or not directory:
            parser.error("--audit must be ROLE=DIR")
        entries.extend(load_archive(role,Path(directory).expanduser(),args.shader_root,output))
    if not entries:
        parser.error("no audit entries")
    write_room(output,entries,args.refresh)
    counts = {s:sum(e["state"]==s for e in entries) for s in ("match","comment","changed","missing")}
    print(f"Generated {len(entries)} captures: {counts}; {sum(not e['media'] for e in entries)} missing all media")
    print(output)

if __name__ == "__main__":
    main()
