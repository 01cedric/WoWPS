#!/usr/bin/env bash
# 4.1928 calendar_alarm_test.cpp: CALENDAR_EVENT_ALARM fifteen minutes before a calendar event.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
"${CXX:-c++}" -std=c++20 -O0 -g1 -I"$ROOT/include" -I"$ROOT/extern" "$ROOT/tools/tests/calendar_alarm_test.cpp" -o "$TEST_DIR/t"
"$TEST_DIR/t"
