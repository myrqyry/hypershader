#!/usr/bin/env bash
# Exercise actual libobs output against a known moving-depth fixture.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hs-relight-temporal-XXXXXX)"
trap 'rm -rf "$work"' EXIT
"$repo/scripts/verify-sight-relight.sh" "$work"
python3 "$repo/tools/temporal_metrics.py" "$work" --offsets "$work/offsets.json" > "$work/metrics.json"
cat "$work/metrics.json"
python3 - "$work/metrics.json" <<'PY'
import json
import sys
with open(sys.argv[1]) as stream:
    m = json.load(stream)
# Nonzero effect, complete overlap evidence, stable translated output,
# and an independently estimated effect motion in each moving pair.
if not (m["frames"] == 6 and m["qualified_pairs"] == 5
        and m["follow_pairs"] == 4 and m["effect_mae"] > .005
        and m["aligned_change_mae"] <= 1/255
        and .95 <= m["median_follow"] <= 1.05):
    raise SystemExit("FAIL: relight motion attachment or stability")
print("SIGHT_RELIGHT_TEMPORAL PASS=1")
PY

python3 "$repo/tools/temporal_metrics.py" "$work/bounce" --offsets "$work/offsets.json" > "$work/bounce-metrics.json"
cat "$work/bounce-metrics.json"
python3 - "$work/bounce-metrics.json" <<'PYTHON'
import json, sys
with open(sys.argv[1]) as stream:
    m = json.load(stream)
if not (m["frames"] == 6 and m["qualified_pairs"] == 5
        and m["follow_pairs"] == 4 and m["effect_mae"] > .0003
        and m["aligned_change_mae"] <= 1/255
        and .95 <= m["median_follow"] <= 1.05):
    raise SystemExit("FAIL: colour bounce motion attachment or stability")
print("SIGHT_RELIGHT_BOUNCE_TEMPORAL PASS=1")
PYTHON

python3 "$repo/tools/temporal_metrics.py" "$work/reflection" --offsets "$work/offsets.json" > "$work/reflection-metrics.json"
cat "$work/reflection-metrics.json"
python3 - "$work/reflection-metrics.json" <<'PYTHON'
import json, sys
with open(sys.argv[1]) as stream:
    m = json.load(stream)
if not (m["frames"] == 6 and m["qualified_pairs"] == 5
        and m["follow_pairs"] == 4 and m["effect_mae"] > .001
        and m["aligned_change_mae"] <= 1/255
        and .95 <= m["median_follow"] <= 1.05):
    raise SystemExit("FAIL: reflection motion attachment or stability")
print("SIGHT_RELIGHT_REFLECTION_TEMPORAL PASS=1")
PYTHON
