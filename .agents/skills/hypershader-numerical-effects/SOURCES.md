# Source lineage

Project-local procedural candidate distilled from verified HyperShader work.

## Implementation evidence

- 8d681ff: bounded offline harmonic reconstruction and independent residual.
- 60cc996: progressive native GPU harmonic graph export.
- 3572238: dense constraint compression after rendered-output failure.
- 55185aa: affine run encoding and conservative generated-effect budget.
- e86661e: texture-backed constraints and malformed-input bypass.
- 607c295: GPU residual evaluation and arithmetic convergence stopping.
- 1bfb883: tiled reduction and paired GPU draw measurements.
- 52dad83: atomic atlas publication and asynchronous same-path reload.

## Canonical references

- [Curve format and solver](../../../docs/diffusion-curves.md)
- [Native graph contract](../../../docs/TWO-BUFFER-GRAPH.md)
- [Development checks](../../../DEVELOPMENT.md)
- [CPU solver](../../../tools/diffusion_harmonic.py)
- [GPU exporter](../../../tools/diffusion_gpu.py)
- [Native regression](../../../scripts/verify-diffusion-gpu.sh)
- [GPU timing harness](../../../scripts/benchmark-diffusion-gpu.cpp)

The underlying implementation and native fixtures were qualified on Linux
with Mesa and RTX 2070 SUPER. This does not constitute a behavioral
evaluation of the skill itself or cross-platform qualification.
