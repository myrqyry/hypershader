# hypershader Native Graph Studio

Optional Qt6 shader graph authoring, available as a standalone application and as a native tab inside the existing hypershader OBS dock. The renderer and web builder remain independent.

- [QtNodes](https://github.com/paceholder/nodeeditor) 3.2.2, BSD-3-Clause,
  pinned at d76d1ba072b06ff6170a0764fea64739dabe0df8. Linked statically in
  the standalone tool; its full notice accompanies installation.
- The CrystalNodes-inspired pointer lighting and dotted background are original
  Qt painting code. No Unreal code or materials were imported.
- Spkgen provides the design inspiration for the separate native [Particle Studio](../../docs/PARTICLE-STUDIO.md) tab. No Spkgen code, SPARK, or Urho3D is included.

## Native OBS integration

Build the existing plugin with `ENABLE_QT=ON`, `ENABLE_FRONTEND_API=ON`
and `HYPERSHADER_NATIVE_GRAPH=ON`. The last option is opt-in to keep ordinary
and headless builds independent of QtNodes. The build fetches the pinned
dependency; `FETCHCONTENT_SOURCE_DIR_QTNODES` may point to a verified local
checkout. The compiler/catalog sources are embedded in the module as Qt
resources; the full QtNodes notice ships in data/licenses/QtNodes.txt.

Open the usual hypershader dock from OBS's Docks menu, then select **Graph**.
The catalog loads lazily. The local Node.js 20+ executable must be available
on the OBS process PATH; the editor reports a missing compiler and supports
retry. No subprocess runs when the graph tab is unused. Build/validate and
document validation run through a bounded asynchronous QProcess, with trusted
bundled source and separate JSON graph input. Neither the OBS render thread
nor the UI waits for that process. The canvas inherits the host palette,
with event-driven cursor lighting and no continuously running timer.

Use Graph > Open/Save/Export, edit node values, or select **Build + validate**.
The generated code is preserved in draft recovery, then transferred to the
existing Builder tab for private-source native validation. Unsaved previous
code is preserved atomically before replacement. A pending native revision
or AI generation is not superseded. No live shader instance is changed
until the user selects a target and presses Apply. The existing native
revision/rollback and feedback mechanism is reused. Use Save graph for
persistent editable graph documents; the recovered code draft is not a
replacement for the graph document.

### Multipass Pipeline tab

The same optional OBS build adds a separate **Pipeline** tab for
declarative filter pipelines. It uses the shared repository CLI in a
bounded asynchronous local subprocess: open/edit/save pipeline JSON,
inspect pass dependencies and buffer budgets, select a live pass to
create a resolution variant, evaluate typed module helpers on CPU,
convert supported effects, and build into the existing private native
validation workflow. It does not replace the single-pass Graph editor
or apply automatically. See [Pipeline authoring](../../docs/PIPELINE-AUTHORING.md).
The standalone application remains the single-pass editor.

### Native live preview

Click **Preview** to compile the current graph into a private 320 × 180
hypershader source and display it in the Graph tab. Time-based shader
animations render continuously through the actual OBS display pipeline.
Click Preview again after editing to refresh the compiled snapshot;
there is no compile-per-keystroke or auto-apply. Preview uses a private
procedural source, not the selected scene source's inputs or transition
A/B textures, so effects requiring those inputs may differ from live output.
The render callback draws directly to an OBS display (no production pixel
readback or browser rendering). Leaving the tab, closing the dock, or choosing
Graph > Stop preview retires the display callback and source and removes
its temporary managed revision. A late compiler result cannot reopen a
hidden preview. Linux X11/EGL is qualified; Windows has a native-window
path but is untested, and Wayland/macOS report unavailable. Preview output
is SDR, not an HDR reference monitor.


Test on Linux with the actual OBS GUI and module:

```sh
scripts/verify-graph-dock-obs.sh /path/to/built/hypershader.so
```

This probe uses a separate temporary OBS configuration and a test-only
module to exercise lazy initialization, native graph controls, asynchronous
generation, recovery, real validation, explicit Apply to one of two
sources, pixel output, preview window pixel refresh, continuous time-driven animation, revision cleanup, pending cancellation and dock hide/reopen. No user OBS profile is modified.

## Standalone build and run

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
groups and labels are not persisted in that portable format. Scalar, integer,
vector and boolean parameter edits use the same undo stack as structural
edits in the native Shader Graph and Particles editors and standalone studio.
Rapid consecutive numeric updates to the same parameter coalesce within a
300 ms interval (including curve samples); distinct parameters, boolean
clicks and structural edits remain separate. Undo/Redo resolves the original
node ID/type and expected authored value, including a previously absent key.
Replacing a document clears the stack. These are draft edits: preview and
Build + validate / explicit Apply remain separate. A stale parameter replay
is skipped and logged, rather than overwriting another edit. Imported graphs
are checked for size,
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
part of painting or OBS rendering. The embedded version instead uses asynchronous QProcess signals (see above).

## Verification and follow-on

The test script runs malformed-document checks, a real QtNodes scene import,
parameter edit, duplicate/undo/redo, shared-format export and native libobs
effect compilation. Linux Qt 6.4.2 tested; Windows/macOS builds, physical GPU
performance and non-Linux dock embedding are not yet qualified. The Linux OBS 32.2 dock probe verifies the real native apply/render path and native display preview with actual captured window pixels. Physical GPU performance, preview input binding, automatic graph recompilation and other platform backends remain unqualified.

Next: a typed particle-specific graph schema (emission zones, rate/bursts,
velocity, forces, lifetime curves, renderer and audio/vision bindings), compiled
to an immutable execution recipe with explicit resource limits, rather than
running graph logic on every OBS frame. Keep particle state and editor state
separate; qualify GPU state update and rendering before enabling it in OBS.
