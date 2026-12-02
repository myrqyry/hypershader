# HyperShader Native Graph Studio

Optional, standalone Qt6 shader graph authoring. No change to OBS's native plugin,
render thread, existing web builder, or runtime dependency list.

- [QtNodes](https://github.com/paceholder/nodeeditor) 3.2.2, BSD-3-Clause,
  pinned at d76d1ba072b06ff6170a0764fea64739dabe0df8. Linked statically in
  the standalone tool; its full notice accompanies installation.
- The CrystalNodes-inspired pointer lighting and dotted background are original
  Qt painting code. No Unreal code or materials were imported.
- Spkgen provides the design reference for a future typed particle authoring
  domain; no Spkgen code, SPARK, or Urho3D is included.

## Build and run

Requires Qt6 Widgets/OpenGL development files, CMake, a C++17 compiler,
Git, and Node.js (modern JavaScript support; tested with Node 24). CMake
fetches the pinned QtNodes dependency. Use a separate build directory.

```sh
cmake -S tools/native-graph -B build-native-graph -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-native-graph -j2
./build-native-graph/hypershader-native-graph
scripts/verify-native-graph.sh ./build-native-graph/hypershader-native-graph
cmake --install build-native-graph --prefix ~/.local --component NativeGraphStudio
```

Right-click the canvas to search the categorized catalog; drag output ports
to inputs; edit fallback values in embedded scalar, integer, vector, and
boolean widgets. Numeric ports share a compatibility class, as in the web
builder. Captions show the concrete type. Fit, zoom, move, connect,
disconnect, select, delete, structural undo/redo and in-process duplication
are provided. Clipboard graph fragments remain in-process; arbitrary
system clipboard JSON is not handed to QtNodes' scene deserializer.
The pointer light can be disabled and is only repainted by pointer/view
events, not a continuous animation timer.

Open, save and export use the existing version 1 .hsgraph document (node IDs,
positions, types, fallback values and edges; name preserved). QtNodes-specific
groups and labels are not persisted in that portable format; parameter edits
are not yet part of structural undo. Imported graphs are checked for size,
IDs, types, values, ports, occupancy, cycles and a single Final Output before
the live graph is replaced. An intermediate detached Qt graph validates
the actual adapter. Unknown types or invalid graphs fail visibly. Exports
are validated by the same boundary before using the existing shader generator.
Place exported effects in a shader directory with the expected stdlib
relative path (as with the existing builder). Compile/validate in OBS before
applying. There is no live OBS mutation or native pixel preview in this tool.

Qt 6.4's QJSEngine does not parse the existing object-spread syntax; the editor
therefore invokes the same trusted local JavaScript sources through a bounded
Node subprocess (no shell, no network, no user code evaluation). Compilation
and validation are explicit, synchronously bounded editor operations, not
part of painting or OBS rendering. A future embedded version must dispatch
these operations to workers instead of waiting on the OBS UI thread.

## Verification and follow-on

The test script runs malformed-document checks, a real QtNodes scene import,
parameter edit, duplicate/undo/redo, shared-format export and native libobs
effect compilation. Linux Qt 6.4.2 tested; Windows/macOS builds, physical GPU
performance and an OBS dock embedding are not yet qualified.

Next: a typed particle-specific graph schema (emission zones, rate/bursts,
velocity, forces, lifetime curves, renderer and audio/vision bindings), compiled
to an immutable execution recipe with explicit resource limits, rather than
running graph logic on every OBS frame. Keep particle state and editor state
separate; qualify GPU state update and rendering before enabling it in OBS.
