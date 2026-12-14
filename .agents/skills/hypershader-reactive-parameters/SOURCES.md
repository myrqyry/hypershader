# Source lineage

Current fca6d2b scoped GPU matte consumption with CPU geometry fallback; existing property/native shader paths and Lobster-inspired optional automation.

Source paths are relative to the repository root and were checked to exist when authored:

- `DEVELOPMENT.md`
- `docs/NATIVE-SHADER-API.md`
- `src/interop/data_driver.cpp`
- `docs/sight-matte-contract.md`
- `src/interop/sight_client.h`
- `src/interop/sight_matte_gpu_v1.h`
- `scripts/verify-sight-interop.sh`
- `scripts/verify-sight-matte-gpu.sh`

Status: project-local candidate. Prior code evidence is historical, not a new behavioral skill evaluation.


## Shader replacement ownership

Commit 0862173 separates requested-path ownership from asynchronous
compiler completion and introduces generation-based stale-job rejection.

References:
- src/filter-hypershader.c
- src/hypershader_data.h
- src/hyper_ui.c
- scripts/verify-voronoi-switch.cpp
- scripts/verify-voronoi-switch.sh
- docs/voronoi-assembly.md

The patched and staged module passed the native switch fixture with
Emulens, Sight Unified Tracking and the local face model on NVIDIA.
The original reported crash was not independently reproduced.
