# Canny graph retirement

The legacy HyperShader MediaPipe Canny mode was never available through
mp_graph_available. Its optional LiteRT loader could load a model with
no shader-visible result, and the unreachable frame branch returned
success even when inference failed. The independent CPU Canny
implementation had no caller anywhere in the tracked source tree.

Remove the unused CPU implementation, its normal and MSVC CMake source
entries, the unreachable LiteRT Canny model/tensors/loader/run branch,
and the disabled graph-picker item. Preserve enum value 6 as a reserved
unsupported legacy value, with privacy still 7. No saved scene is
rewritten and no user model file is deleted. Reject unsupported and
None graph processing before invoking an inference backend.

For full Canny preprocessing, use Live Latent Lab Sight's Preprocessors
filter. Its existing native Canny, PyraCanny and Scribble paths and
ControlNet guide pipeline remain unchanged. HyperShader's deterministic
GPU Sobel, Prewitt, Laplacian and outline helpers remain unchanged.
No new edge texture ABI or shader effect is introduced by retirement.

Qualification: focused native properties red/green (retired 0->1, mesh
and privacy unchanged), real ONNX face runtime with 468 bounded landmarks,
rejection of reserved Canny ID and other unsupported graphs, actual
native rendered face/mask filter, Sight preprocessors unit and real OBS
test. The broad filter UI fixture still fails old catalog size and
absent motion-preset expectations on both pre-change and updated
staged builds; not a regression introduced here. LiteRT-enabled build,
physical GPU and non-Linux qualification not performed.
