#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module path required}")"
data="$(realpath "${2:-$repo/data}")"
w="$(mktemp -d "${TMPDIR:-/tmp}/hs-curve-import.XXXXXX")"
trap 'rm -rf "$w"' EXIT
mkdir "$w/home"
cp -a "$data" "$w/data"
mkdir -p "$w/data/shaders/curve-import-test"
fixture="$w/data/shaders/curve-import-test"
PYTHONPATH="$repo/tools" python3 - "$fixture" <<'PY'
import copy,sys,json
from pathlib import Path
import numpy as np
from PIL import Image
import diffusion_curves as dc
root=Path(sys.argv[1])
rgb=np.zeros((96,160,3),np.uint8);rgb[:,:80]=(230,40,20);rgb[:,80:]=(20,80,230)
Image.fromarray(rgb).save(root/"split.png")
import subprocess
def cli(*args):subprocess.run([sys.executable,dc.__file__,*map(str,args)],check=True)
cli("vectorize",root/"split.png",root/"traced.json")
traced=dc.read_document(root/"traced.json")
edited=copy.deepcopy(traced)
edited["curves"][0]["left"]=[[0,1,0],[0,1,0]]
curved={"version":1,"aspect":160/96,"curves":[
 {"points":[[.45,0],[.2,.3],[.75,.7],[.55,1]],"left":[[.9,.3,.1],[.8,.6,.2]],"right":[[.1,.4,.8],[.1,.8,.6]]},
 {"points":[[.1,0],[.2,.3],[.15,.7],[.2,1]],"left":[[.1,.2,.3],[.6,.3,.7]],"right":[[.8,.2,.1],[.3,.5,.7]]}]}
fitted=copy.deepcopy(curved);fitted["aspect"]=1
maximum={"version":1,"aspect":160/96,"curves":[]}
for k in range(dc.MAX_CURVES):
 x=(k+.5)/dc.MAX_CURVES
 maximum["curves"].append({"points":[[x,0],[x,1/3],[x,2/3],[x,1]],"left":[[x,.3,.6],[x,.5,.6]],"right":[[.1,.4,x],[.3,.6,x]]})
for name,doc in [("traced",traced),("edited",edited),("curved",curved),("fitted",fitted),("maximum",maximum)]:
 if name!="traced":dc.write_new(root/(name+".json"),json.dumps(doc).encode())
 cli("export",root/(name+".json"),root/(name+".effect"))
 cli("render",root/(name+".json"),root/(name+".png"),"--width",160,"--height",96)
 (root/(name+".rgba")).write_bytes(Image.open(root/(name+".png")).convert("RGBA").tobytes())
PY
c++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-diffusion-curves.cpp" -o "$w/probe" $(pkg-config --libs libobs)
if [[ "${HS_PROBE_CURRENT_DISPLAY:-0}" == 1 ]]; then
 HOME="$w/home" XDG_CONFIG_HOME="$w/home" XAUTHORITY="${XAUTHORITY:-$HOME/.Xauthority}" timeout 90 "$w/probe" "$module" "$w/data" "$fixture"
else
 HOME="$w/home" XDG_CONFIG_HOME="$w/home" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 90 "$w/probe" "$module" "$w/data" "$fixture"
fi
