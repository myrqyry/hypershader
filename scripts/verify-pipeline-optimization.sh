#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "${1:?module}")"
work="$(mktemp -d /tmp/hs-opt-pipeline.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/data/shaders" "$work/home" "$work/config"
mkdir -m 700 "$work/cache"
cp -a "$repo/data/locale" "$work/data/"
node "$repo/scripts/test-pipeline-optimization.cjs"
node "$repo/scripts/test-pipeline-cache.cjs"
node - "$repo" "$work" <<'JS'
const fs=require('fs'),path=require('path'),assert=require('node:assert/strict');
const [repo,work]=process.argv.slice(2),root=path.join(repo,'tools/shader-builder/examples');
const {prepare}=require(path.join(repo,'tools/shader-builder/engine/pass_modules.cjs'));
const {prepareCached}=require(path.join(repo,'tools/shader-builder/engine/pass_cache.cjs'));
const source=JSON.parse(fs.readFileSync(path.join(root,'optimized-glow.pipeline.json')));
const plain=structuredClone(source);delete plain.optimization;
const baseline=prepare(plain,root).generated,optimized=prepare(source,root).generated;
assert.equal(optimized.optimization.folds,2);
assert.notEqual(baseline.effect,optimized.effect);
const cold=prepareCached(source,root,path.join(work,'cache')),warm=prepareCached(source,root,path.join(work,'cache'));
assert.equal(cold.cache.status,'miss');assert.equal(warm.cache.status,'hit');
assert.equal(warm.effect,optimized.effect);assert.deepEqual(warm.sourceMap,optimized.sourceMap);
fs.writeFileSync(path.join(work,'data/shaders/baseline.effect'),baseline.effect);
fs.writeFileSync(path.join(work,'data/shaders/optimized.effect'),warm.effect);
console.log('OPTIMIZATION_FOLDS '+optimized.optimization.folds+' cache=hit exact_artifact=1');
JS
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-pipeline-migration.cpp" -o "$work/probe" $(pkg-config --libs libobs)
cd "$work"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" MESA_SHADER_CACHE_DISABLE=true
if [[ "${HS_PIPELINE_HARDWARE:-0}" == 1 ]]; then runner=(timeout 45); else
 export LIBGL_ALWAYS_SOFTWARE=1
 runner=(xvfb-run -a timeout 45)
fi
"${runner[@]}" "$work/probe" "$module" "$work/data" "$work/data/shaders/baseline.effect" "$work/data/shaders/optimized.effect" glow >"$work/log" 2>&1 || { tail -100 "$work/log"; exit 1; }
grep '^info: Loading up OpenGL on adapter' "$work/log"
grep '^MIGRATION_PASS' "$work/log" | sed 's/^MIGRATION_PASS/OPTIMIZATION_PASS/'
