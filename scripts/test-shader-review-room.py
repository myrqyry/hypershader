#!/usr/bin/env python3
"""Offline manifest and output safety checks; no native render or private capture needed."""
import hashlib
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("review_room",Path(__file__).with_name("generate-shader-review-room.py"))
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

class ReviewRoomTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root=Path(self.tmp.name)
        self.shader=self.root/"shaders";self.shader.mkdir()
        self.audit=self.root/"audit";self.audit.mkdir()
        (self.audit/"clips").mkdir();(self.audit/"stills").mkdir()
        self.output=self.root/"review.html"
        originals={
            "match":b"original",
            "changed":b"float value = 1.0;\n",
            "comment":b"// captured label\nfloat value = 1.0;\n",
            "missing":b"removed later",
        }
        for slug,source in originals.items():
            (self.shader/(slug+".effect")).write_bytes(source)
        subprocess.run(["git","init","-q",str(self.root)],check=True)
        subprocess.run(["git","-C",str(self.root),"config","user.name","Review fixture"],check=True)
        subprocess.run(["git","-C",str(self.root),"config","user.email","review@example.invalid"],check=True)
        subprocess.run(["git","-C",str(self.root),"add","shaders"],check=True)
        subprocess.run(["git","-C",str(self.root),"commit","-qm","captured sources"],check=True)
        (self.shader/"changed.effect").write_bytes(b"float value = 2.0;\n")
        (self.shader/"comment.effect").write_bytes(b"// current label\nfloat value = 1.0;\n")
        (self.shader/"missing.effect").unlink()
        (self.audit/"clips"/"match.webp").write_bytes(b"fixture")
        self.rows=[{"slug":slug,"shader":slug+".effect","sha256":hashlib.sha256(source).hexdigest(),
                   "status":"captured","label":"</script><script>bad()</script>"}
                  for slug,source in originals.items()]
        (self.audit/"provenance.json").write_text(json.dumps({"mode":"synthetic fixture"}))
        self.write_rows()
    def write_rows(self):
        (self.audit/"results.json").write_text(json.dumps(self.rows))
    def load(self):
        return mod.load_archive("filter",self.audit,self.shader,self.output)
    def test_manifest_status_and_media(self):
        rows=self.load()
        self.assertEqual([r["state"] for r in rows],["match","changed","comment","missing"])
        self.assertEqual(rows[0]["media"],{"Animated capture":"audit/clips/match.webp"})
        self.assertEqual(rows[1]["media"],{})
        self.assertEqual(rows[2]["media"],{})
        self.assertEqual(rows[3]["currentHash"],None)
    def test_comment_classifier_preserves_code_and_string_content(self):
        self.assertEqual(mod.without_comments(b'float x; // old\n'),mod.without_comments(b'float x; // new\n'))
        self.assertNotEqual(mod.without_comments(b'float x; // old\n'),mod.without_comments(b'float y; // old\n'))
        self.assertNotEqual(mod.without_comments(b'float x;\n'),mod.without_comments(b'float  x;\n'))
        self.assertEqual(mod.without_comments(b'const char *s="//"; /* a */\n'),
                         mod.without_comments(b'const char *s="//"; /* b */\n'))

    def test_script_data_is_escaped_and_refresh_scoped(self):
        mod.write_room(self.output,self.load())
        text=self.output.read_text()
        self.assertNotIn("</script><script>bad()",text)
        self.assertIn(r"\u003c/script",text)
        with self.assertRaises(FileExistsError):mod.write_room(self.output,self.load())
        mod.write_room(self.output,self.load(),replace=True)
        self.output.write_text("personal file")
        with self.assertRaises(ValueError):mod.write_room(self.output,self.load(),replace=True)
        self.assertEqual(self.output.read_text(),"personal file")
    def test_path_escape_and_duplicate_rejected(self):
        self.rows[0]["shader"]="../secret.effect";self.write_rows()
        with self.assertRaises(ValueError):self.load()
        self.rows[0]["shader"]="match.effect";self.rows.append(self.rows[0]);self.write_rows()
        with self.assertRaises(ValueError):self.load()
    def test_symlink_escape_rejected(self):
        outside=self.root/"outside";outside.write_bytes(b"not shader data")
        (self.shader/"outside.effect").symlink_to(outside)
        self.rows[0]["shader"]="outside.effect";self.write_rows()
        with self.assertRaises(ValueError):self.load()

if __name__=="__main__":unittest.main()
