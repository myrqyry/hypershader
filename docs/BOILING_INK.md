# Boiling Ink

Original native filter with four deterministic analytic displacement poses
(8 fps by default), pixel-space amplitude, detail, seed, edge isolation,
warm paper tint and static grain. No live SVG turbulence, feedback buffers
or third-party assets. Source alpha remains intact; zero amount bypasses.
The source changes each frame normally; only the displacement pose is held.
Use with existing ink/print effects; the shader is not a freehand editor.

Verification: static checks and isolated Linux libobs/OpenGL loader audit
passed all 39 shipped effects. The new effect compiled, changed real pixels,
preserved exact zero-amount and neutral output, and responded to paper warmth.
This is an existing headless module loading the new effect data, not a fresh
cross-platform release or hardware throughput benchmark.
