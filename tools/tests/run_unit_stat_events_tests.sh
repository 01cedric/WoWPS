#!/usr/bin/env bash
# 4.1910 unit_stat_events_test.cpp: the paperdoll's stat events from update fields.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
EXTRA=()
if [ -n "${CXXFLAGS:-}" ]; then read -r -a EXTRA <<< "$CXXFLAGS"; fi
"${CXX:-c++}" -std=c++20 -O0 -g1 "${EXTRA[@]}" -I"$ROOT/include" -I"$ROOT/extern" \
    "$ROOT/tools/tests/unit_stat_events_test.cpp" "$ROOT/src/game/update_field_table.cpp" "$ROOT/src/core/logger.cpp" \
    -pthread -o "$TEST_DIR/unit_stat_events_test"
"$TEST_DIR/unit_stat_events_test" "$ROOT/Data/expansions/wotlk/update_fields.json"
