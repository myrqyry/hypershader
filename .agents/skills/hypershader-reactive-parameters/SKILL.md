---
name: hypershader-reactive-parameters
description: Use for HyperShaderFX native parameter automation, shader preset changes, audio/data-driven uniforms, optional Sight inputs or GPU texture lease consumers. Not for training inference models, native audio DSP, or general OBS dock styling.
---

# HyperShader reactive parameters and inputs

1. Read DEVELOPMENT.md, docs/NATIVE-SHADER-API.md and the relevant native shader contract. Keep shader settings, declared controls, uniforms, defaults, presets and runtime binding consistent. Run the actual settings verifier; preserve native OBS effect syntax. Reuse existing native properties as automation targets rather than creating another control transport.
2. Respect the render path: no synchronous network, model inference, blocking worker refresh or routine allocation churn. In src/interop/data_driver.cpp, retain generation fences across UUID/source changes and copy bounded published state. Keep provider missing, disabled, stale, wrong version or mismatched geometry explicit; use deterministic fallback instead of requiring neural plugins.
3. For shared subject mattes, read docs/sight-matte-contract.md, src/interop/sight_client.h and actual GPU ABI headers. Use an exact source-scoped provider, verify ordering/identity/freshness and hold source/graphics ownership across lease acquisition and release. Do not retain borrowed textures after release, upload inside acquire or confuse valid zero foreground with unavailable. CPU geometry fallback remains independent.
4. Exercise native settings, actual libobs compilation and rendered pixels on controlled inputs; follow DEVELOPMENT.md for private compile vs explicit Apply. For interop run scripts/verify-sight-interop.sh and relevant actual GPU probes such as scripts/verify-sight-matte-gpu.sh with correct local module/model fixtures. Test provider absence, stale generation, fallback, teardown and parameter changes. Never infer GPU parity from CPU-only or compile-only tests.

Done: intended automation changes visible rendering and optional provider loss stays bounded and safe. Native compiled effect and actual rendered output are separate verification gates.

For provenance and designed behavioral cases see SOURCES.md and EVALS.md.
