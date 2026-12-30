#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "${TMP_DIR}"' EXIT

SAN_FLAGS="${SAN_FLAGS:--fsanitize=thread,undefined}"
CC="${CC:-gcc}"
CXX="${CXX:-g++}"

"${CC}" -std=c11 -Wall -Wextra -Werror -g -O1 ${SAN_FLAGS} \
  -I"${REPO_ROOT}/src" \
  -c "${REPO_ROOT}/src/shader/hs_pressure_bus.c" \
  -o "${TMP_DIR}/hs_pressure_bus.o"

"${CC}" -std=c11 -Wall -Wextra -Werror -g -O1 ${SAN_FLAGS} \
  -I"${REPO_ROOT}/src" \
  "${REPO_ROOT}/tests/test_hs_pressure_bus.c" \
  "${TMP_DIR}/hs_pressure_bus.o" \
  -pthread -o "${TMP_DIR}/test_hs_pressure_bus_c11"

"${CXX}" -std=c++17 -Wall -Wextra -Werror -g -O1 ${SAN_FLAGS} \
  -I"${REPO_ROOT}/src" \
  "${REPO_ROOT}/tests/test_hs_pressure_bus_cpp.cpp" \
  "${TMP_DIR}/hs_pressure_bus.o" \
  -pthread -o "${TMP_DIR}/test_hs_pressure_bus_cpp17"

RUNNER=()
if [[ "${SAN_FLAGS}" == *"thread"* ]] && command -v setarch >/dev/null 2>&1; then
  RUNNER=(setarch "$(uname -m)" -R)
fi

"${RUNNER[@]}" "${TMP_DIR}/test_hs_pressure_bus_c11"
"${RUNNER[@]}" "${TMP_DIR}/test_hs_pressure_bus_cpp17"
