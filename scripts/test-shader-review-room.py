#!/usr/bin/env python3
"""Offline manifest and output safety checks; no native render or private capture needed."""
import hashlib
import importlib.util
import json
from pathlib import Path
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
        self.digest=hashlib.sha256(b"original").hexdigest()
        (self.shader/"match.effect").write_bytes(b"original")
        (self.shader/"changed.effect").write_bytes(b"new")
        (self.audit/"clips"/"match.webp").write_bytes(b"fixture")
        self.rows=[{"slug":s,"shader":s+".effect","sha256":self.digest,"status":"captured","label":"</script><script>bad()</script>"} for s in ["match","changed","missing"]]
        (self.audit/"provenance.json").write_text(json.dumps({"mode":"synthetic fixture"}))
        self.write_rows()
    def write_rows(self):
        (self.audit/"results.json").write_text(json.dumps(self.rows))
    def load(self):
        return mod.load_archive("filter",self.audit,self.shader,self.output)
    def test_manifest_status_and_media(self):
        rows=self.load()
        self.assertEqual([r["state"] for r in rows],["match","changed","missing"])
        self.assertEqual(rows[0]["media"],{"Animated capture":"audit/clips/match.webp"})
        self.assertEqual(rows[1]["media"],{})
        self.assertEqual(rows[2]["currentHash"],None)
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
