# TinyExpr
Upstream https://github.com/codeplea/tinyexpr
Commit ba2e32bbcc2d1e644a7e132d24c2f542821cabe0 (Zlib).
Header and license are unchanged. Local C source adaptation uses size_t token lengths and bounds the int error offset for strict 64-bit Clang builds. Original upstream C SHA256: d98452135db9fbd7c233b23e66103450d785df5251067799ddf3cc6bbd96611a.
SHA256:
- tinyexpr.c 4c85939f17140292a3b546fda06d4c993f75e176a1fa74f0041a8734dd66b134
- tinyexpr.h 6644032507c078167a7ec6e134b6f5bd2147f4d96d955923285dac8c6feb16d8
- LICENSE aceec33bbb71b99e691681f24fb92f61de7ac6240ca81075863c58ad76d882c9
Only used on the control path to bake finite bounded LFO curves.
