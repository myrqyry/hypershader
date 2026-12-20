# TinyExpr
Upstream https://github.com/codeplea/tinyexpr
Commit ba2e32bbcc2d1e644a7e132d24c2f542821cabe0 (Zlib).
The license is unchanged. Local adaptations use size_t token lengths and bound the int error offset for strict 64-bit Clang builds. The expression type is opaque in the public header; its flexible array remains in the C17 implementation, so C++ callers do not depend on a compiler extension. Original upstream C SHA256: d98452135db9fbd7c233b23e66103450d785df5251067799ddf3cc6bbd96611a.
SHA256:
- tinyexpr.c 855f393a35b7bdaf251171a9c77e21b17d8f1f6f9f545b28a2b6da438356bd77
- tinyexpr.h c16cad3cc9d3dba23da41aac27321b152920b31338f38545789be7f29343e3a4
- LICENSE aceec33bbb71b99e691681f24fb92f61de7ac6240ca81075863c58ad76d882c9
Only used on the control path to bake finite bounded LFO curves.
