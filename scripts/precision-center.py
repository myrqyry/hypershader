#!/usr/bin/env python3
"""Convert decimal camera coordinates to exact HyperShader Q10.70 words."""
import argparse
from fractions import Fraction
import json

def words(value):
    if len(value) > 128:
        raise ValueError("coordinate too long")
    n = Fraction(value)
    if not -4 <= n <= 4:
        raise ValueError("fractal center must be in [-4, 4]")
    scaled = int(n * (1 << 70)) % (1 << 80)
    return [(scaled >> (20*i)) & ((1 << 20)-1) for i in range(4)]

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("x")
    p.add_argument("y")
    a = p.parse_args()
    try:
        coords = {f"param_center_{axis}{i}": w
                  for axis, value in (("x", a.x), ("y", a.y))
                  for i, w in enumerate(words(value))}
    except (ValueError, ZeroDivisionError, OverflowError) as e:
        p.error(str(e))
    print(json.dumps({"param_center_preset": 3, "param_precision_mode": 1, **coords}, indent=2))

if __name__ == "__main__":
    main()
