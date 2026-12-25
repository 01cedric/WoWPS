#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
CXX="${CXX:-c++}"
TMP="$(mktemp -t wowps-local-reputation.XXXXXX)"
RULES="$(mktemp -t wowps-local-reputation-rules.XXXXXX)"
trap 'rm -f "$TMP" "$RULES"' EXIT
SAN_FLAGS=()
if [ "${SANITIZE:-0}" = 1 ]; then SAN_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
"$CXX" -std=c++20 -O0 "${SAN_FLAGS[@]}" -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" \
  "$ROOT/tools/tests/local_reputation_test.cpp" -o "$TMP"
"$TMP"
# 3.35 ReputationMgr / CalculateReputationGain rules.
"$CXX" -std=c++20 -O0 "${SAN_FLAGS[@]}" -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" \
  -ffunction-sections -fdata-sections "$ROOT/tools/tests/local_reputation_rules_test.cpp" \
  "${LOCAL_GAMEPLAY_OBJECT:-$ROOT/src/game/local_gameplay.cpp}" -Wl,--gc-sections -pthread -o "$RULES"
"$RULES"
python3 "$ROOT/tools/tests/local_reputation_contract_test.py"
