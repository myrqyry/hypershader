#!/usr/bin/env bash
# Local browser fixture server; no cloud service or existing Chrome profile.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d "${HS_TWIGL_TMPDIR:-/tmp}/hs-twigl-browser.XXXXXX")"
port="$(python3 -c 'import socket;s=socket.socket();s.bind(("127.0.0.1",0));print(s.getsockname()[1]);s.close()')"
browser="${CHROME_BIN:-$(command -v chromium || command -v google-chrome || true)}"
test -n "$browser" || { echo 'Chromium or Google Chrome required'; exit 1; }
python3 -m http.server "$port" --bind 127.0.0.1 --directory "$root/tools/shader-builder" >"$work/server.log" 2>&1 &
server=$!
trap 'kill "$server" 2>/dev/null || true; rm -rf "$work"' EXIT
for _ in {1..20}; do curl -sf "http://127.0.0.1:$port/twigl.html" >/dev/null && break; sleep .1; done
for route in twigl-smoke.html twigl-sound-smoke.html twigl-lab-smoke.html; do
  html="$(timeout 30 "$browser" --headless=new --no-sandbox --disable-dev-shm-usage --disable-background-networking --enable-unsafe-swiftshader --use-gl=angle --use-angle=swiftshader --user-data-dir="$work/profile" --virtual-time-budget=8000 --dump-dom "http://127.0.0.1:$port/tests/$route" 2>"$work/chrome.log")"
  result="$(printf '%s\n' "$html" | grep -o '<output id="result">[^<]*</output>' | head -1)"
  echo "$route $result"
  [[ "$result" == *'>PASS:'* ]] || exit 1
done

node "$root/scripts/verify-twigl-capture.cjs" "$browser" "$work/capture-profile" "http://127.0.0.1:$port/tests/twigl-capture-smoke.html"
