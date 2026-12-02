#!/usr/bin/env bash
# Offline provision of the reviewed Linux FastNoise2/FastSIMD source pair.
# Never alters the supplied repositories or an existing installation.
set -euo pipefail
if [[ $# != 3 || "$(uname -s)" != Linux ]]; then
  echo "Usage (Linux): $0 FASTNOISE2_GIT_CHECKOUT FASTSIMD_GIT_CHECKOUT NEW_OUTPUT_DIRECTORY" >&2
  exit 2
fi
noise=$(realpath "$1")
simd=$(realpath "$2")
out=$(realpath -m "$3")
noise_rev=903c1f2d2f9d53ddce94cd223f32727d9ab3aeaa
simd_rev=16450dae9528727e500e7254f635a671f9c7ee2d
test "$(git -C "$noise" rev-parse HEAD)" = "$noise_rev"
test "$(git -C "$simd" rev-parse HEAD)" = "$simd_rev"
test ! -e "$out"
mkdir -p "$out/source" "$out/fastsimd"
git -C "$noise" archive "$noise_rev" | tar -x -C "$out/source"
git -C "$simd" archive "$simd_rev" | tar -x -C "$out/fastsimd"

# The selected upstream release disables Linux dispatch stack protection.
# Replace precisely that option in the disposable archived source only.
python3 - "$out/source/src/CMakeLists.txt" <<'PYFIX'
from pathlib import Path
import sys
p=Path(sys.argv[1])
s=p.read_text()
old='-fno-stack-protector -Wno-nan-infinity-disabled'
assert s.count(old)==1, "Unexpected upstream flags; review the pin"
p.write_text(s.replace(old,'-fstack-protector-strong -Wno-nan-infinity-disabled'))
PYFIX

cmake -S "$out/source" -B "$out/build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_CXX_FLAGS=-fstack-protector-strong \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
  -DBUILD_SHARED_LIBS=OFF -DFASTNOISE2_TOOLS=OFF -DFASTNOISE2_TESTS=OFF \
  -DFASTNOISE2_UTILITY=OFF -DFASTNOISE2_STRICT_FP=ON \
  -DCPM_FastSIMD_SOURCE="$out/fastsimd" -DFETCHCONTENT_FULLY_DISCONNECTED=ON \
  -DCMAKE_INSTALL_PREFIX="$out/install"
python3 - "$out/build/compile_commands.json" <<'PYCHECK'
import json, sys
from pathlib import Path
commands=json.loads(Path(sys.argv[1]).read_text())
dispatch=[e for e in commands if 'FastSIMD_FastNoise' in e['command']]
assert dispatch, 'Missing dispatch compilation entries'
for e in commands:
    assert '-fno-stack-protector' not in e['command'], e['file']
for e in dispatch:
    assert '-fstack-protector-strong' in e['command'], e['file']
print('Stack-protector flag verified on',len(dispatch),'dispatch compilation entries')
PYCHECK
cmake --build "$out/build" -j 4
cmake --install "$out/build"
# Symbol presence complements the compiler command audit; it is not a
# claim that every compiled function needs or receives a stack canary.
nm -u "$out/install/lib/libFastNoise.a" > "$out/undefined-symbols.txt"
grep -q '__stack_chk_fail' "$out/undefined-symbols.txt"
mkdir -p "$out/install/share/licenses/FastNoise2"
cp "$out/source/LICENSE" "$out/install/share/licenses/FastNoise2/FastNoise2.txt"
cp "$out/fastsimd/LICENSE" "$out/install/share/licenses/FastNoise2/FastSIMD.txt"
printf '%s\n' "$noise_rev" "$simd_rev" > "$out/install/share/licenses/FastNoise2/source-revisions.txt"
echo "Hardened pinned Linux SDK: $out/install"
