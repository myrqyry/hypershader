# Pinned Anime4K reference weights

Unmodified original GLSL files and upstream license retrieved from
[SegaraRai/anime4k-wgpu](https://github.com/SegaraRai/anime4k-wgpu)
tree 526f5808fb98927b32a1a4bc897023ba78c41f00, under anime4k-glsl.
The original shader author is bloc97 (MIT, 2019–2021).

| Original relative path | Git blob SHA-1 |
| --- | --- |
| Restore/Anime4K_Restore_CNN_S.glsl | 209bfbb6bd31331b09a7090e91f65be6f8b68dcf |
| Restore/Anime4K_Restore_CNN_Soft_S.glsl | 8da70b580debd7f6a6f3abdf553821755cb33fcd |
| Upscale/Anime4K_Upscale_CNN_x2_S.glsl | 355f5b50dda8673a44e8acc54775b3256c60ee78 |
| LICENSE | 140b2c983100845a3ad52e12d20573459d0f484c |

Only the original MIT-licensed GLSL models and their notices are
imported. No Rust/wgpu runtime, WGSL converter implementation, other
dependencies or weights are copied. Native effect and CPU test reference
generation are project-owned code in scripts/generate-anime4k.py.
