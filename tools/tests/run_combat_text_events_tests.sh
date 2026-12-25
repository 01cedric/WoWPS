#!/usr/bin/env bash
# 4.1915 combat_text_events_test.cpp: Blizzard_CombatText's COMBAT_TEXT_UPDATE.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
EXTRA=()
if [ -n "${CXXFLAGS:-}" ]; then read -r -a EXTRA <<< "$CXXFLAGS"; fi
"${CXX:-c++}" -std=c++20 -O0 -g1 "${EXTRA[@]}" -I"$ROOT/include" -I"$ROOT/extern" \
    "$ROOT/tools/tests/combat_text_events_test.cpp" -o "$TEST_DIR/combat_text_events_test"
"$TEST_DIR/combat_text_events_test"
