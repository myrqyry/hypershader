#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
data="$(realpath "${2:-$repo/data}")"
work="$(mktemp -d /tmp/hs-exact-graph.XXXXXX)"
trap 'rm -rf "$work"' EXIT
export MESA_SHADER_CACHE_DISABLE=true
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-exact-composition.cpp" -o "$work/probe" $(pkg-config --libs libobs)
for kind in static scalar dynamic alias dag dag_dynamic; do
 mkdir -p "$work/$kind"
 unset HYPER_EXACT_GRAPH_REJECT HYPER_EXACT_GRAPH_ALIAS HYPER_EXACT_GRAPH_SCALAR HYPER_EXACT_GRAPH_DAG HYPER_EXACT_GRAPH_DAG_DYNAMIC
 export HYPER_EXACT_GRAPH=1
 if [[ "$kind" == scalar ]];then export HYPER_EXACT_GRAPH_SCALAR=1;fi
 if [[ "$kind" == dag ]];then export HYPER_EXACT_GRAPH_DAG=1 HYPER_EXACT_GRAPH_SCALAR=1;fi
 if [[ "$kind" == dag_dynamic ]];then export HYPER_EXACT_GRAPH_DAG=1 HYPER_EXACT_GRAPH_DAG_DYNAMIC=1;fi
 if [[ "$kind" != static && "$kind" != scalar && "$kind" != dag && "$kind" != dag_dynamic ]];then export HYPER_EXACT_GRAPH_REJECT=1;fi
 if [[ "$kind" == alias ]];then export HYPER_EXACT_GRAPH_ALIAS=1;fi
 runner=(xvfb-run -a)
 if [[ "${HYPER_EXACT_DIRECT:-0}" == 1 ]];then runner=();fi
 (cd "$work/$kind"; HOME="$PWD" XDG_CONFIG_HOME="$PWD" "${runner[@]}" timeout 45 "$work/probe" "$module" "$data" "$data/shaders/tests/exact_graph_$kind.effect") >"$work/$kind.log" 2>&1 || { tail -45 "$work/$kind.log";exit 1; }
 grep -E 'Loading up OpenGL on adapter|^EXACT_GRAPH' "$work/$kind.log"
done
