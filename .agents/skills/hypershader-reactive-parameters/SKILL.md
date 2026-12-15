---
name: hypershader-reactive-parameters
description: Use for hypershader native parameter automation, shader replacement and preset-switch crashes, audio/data-driven uniforms, optional Sight inputs or GPU texture lease consumers. Not for numerical solver design, training inference models, native audio DSP, general OBS dock styling or build-only work.
---

# hypershader reactive parameters and inputs

1. Read DEVELOPMENT.md, docs/NATIVE-SHADER-API.md and the relevant native shader contract. Keep shader settings, declared controls, uniforms, defaults, presets and runtime binding consistent. Run the actual settings verifier; preserve native OBS effect syntax. Reuse existing native properties as automation targets rather than creating another control transport.
2. Respect the render path: no synchronous network, model inference, blocking worker refresh or routine allocation churn. In src/interop/data_driver.cpp, retain generation fences across UUID/source changes and copy bounded published state. Keep provider missing, disabled, stale, wrong version or mismatched geometry explicit; use deterministic fallback instead of requiring neural plugins.
3. For shared subject mattes, read docs/sight-matte-contract.md, src/interop/sight_client.h and actual GPU ABI headers. Use an exact source-scoped provider, verify ordering/identity/freshness and hold source/graphics ownership across lease acquisition and release. Do not retain borrowed textures after release, upload inside acquire or confuse valid zero foreground with unavailable. CPU geometry fallback remains independent.
4. Exercise native settings, actual libobs compilation and rendered pixels on controlled inputs; follow DEVELOPMENT.md for private compile vs explicit Apply. For interop run scripts/verify-sight-interop.sh and relevant actual GPU probes such as scripts/verify-sight-matte-gpu.sh with correct local module/model fixtures. Test provider absence, stale generation, fallback, teardown and parameter changes. Never infer GPU parity from CPU-only or compile-only tests.

5. For shader replacement, preset switching and load-time crashes:
   - Separate requested shader identity, compiled effect identity and
     queued job identity. Give the requested path one synchronized owner;
     asynchronous completion must not overwrite a newer request.
   - Snapshot mutable path data under its owning lock before using it in
     UI actions. Reject superseded jobs using request generations under
     the actual publication and graphics ownership contract.
   - Keep role categories independent of curated external-plugin flags;
     browsing must retain the selected path and ID. Check all three native
     roles and the Qt manager with the probes in DEVELOPMENT.md.
   - Keep property refresh deferred. Do not compare an unowned mutable
     path or synchronously rebuild the active property tree.
   - Reproduce through the real preset modified callback, compile receipt,
     rendered output, property rebuild and teardown. Include the relevant
     optional upstream filter chain in an isolated host where available.
   - Compare failures against the pre-change build. A plausible lifetime
     defect is not proof of the original crash's root cause.

   See the shader-switch investigation in docs/voronoi-assembly.md and
   run scripts/verify-voronoi-switch.sh as described in DEVELOPMENT.md.

Done: intended automation changes visible rendering and optional provider loss stays bounded and safe. Native compiled effect and actual rendered output are separate verification gates.

For provenance and designed behavioral cases see SOURCES.md and EVALS.md.
