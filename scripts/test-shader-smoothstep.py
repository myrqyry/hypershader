#!/usr/bin/env python3
"""Literal smoothstep edges must be strictly ordered in native OBS shaders."""
import re
import unittest
from pathlib import Path

DATA = Path(__file__).resolve().parents[1] / "data"
NUMBER = r"[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?"
LITERAL_EDGES = re.compile(
    rf"\bsmoothstep\s*\(\s*({NUMBER})[fF]?\s*,\s*({NUMBER})[fF]?\s*,"
)
COMMENTS = re.compile(r"//[^\n]*|/\*.*?\*/", re.S)


class SmoothstepEdges(unittest.TestCase):
    def test_edges(self):
        paths = sorted((DATA / "shaders/root").rglob("*.effect"))
        paths += sorted((DATA / "stdlib").rglob("*.glsl"))
        self.assertTrue(paths)
        errors = []
        for path in paths:
            code = COMMENTS.sub(lambda m: "\n" * m[0].count("\n") + " ", path.read_text())
            for m in LITERAL_EDGES.finditer(code):
                if float(m[1]) >= float(m[2]):
                    errors.append(f"{path.relative_to(DATA)}:{code.count(chr(10), 0, m.start()) + 1}: {m[1]} >= {m[2]}")
        self.assertFalse(errors, "\n" + "\n".join(errors))


if __name__ == "__main__":
    unittest.main()
