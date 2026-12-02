#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
binary="$(realpath "${1:?path to built hypershader-native-graph}")"
node "$repo/scripts/verify-native-graph-bridge.js"
work="$(mktemp -d /tmp/hs-native-graph-check.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/data/shaders"
ln -s "$repo/data/stdlib" "$work/data/stdlib"
cat > "$work/fixture.hsgraph" <<'JSON'
{"version":1,"name":"Native graph fixture","nodes":[{"id":"node_12","type":"input_color","position":{"x":2,"y":3},"values":{"r":0.25,"g":0.5,"b":0.75,"a":1}},{"id":"node_17","type":"output_color","position":{"x":300,"y":0},"values":{}}],"edges":[{"from":{"nodeId":"node_12","port":"output"},"to":{"nodeId":"node_17","port":"color"}}]}
JSON
QT_QPA_PLATFORM=offscreen timeout 25 "$binary" --self-test "$work/fixture.hsgraph" "$work/data/shaders/native.effect"
python3 - "$work/data/shaders/native.effect.hsgraph" <<'PY'
import json,sys
with open(sys.argv[1]) as f: g=json.load(f)
assert g["name"]=="Native graph fixture"
assert len(g["nodes"])==2 and len(g["edges"])==1
assert g["nodes"][0]["id"]=="node_12" and g["nodes"][0]["values"]["r"]==.625
print("PASS: exported shared graph ID, name, edge and edited value")
PY
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-shader-builder-obs.cpp" -o "$work/verify" $(pkg-config --libs libobs)
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 25 "$work/verify" "$work/data/shaders/native.effect"
