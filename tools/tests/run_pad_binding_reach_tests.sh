#!/usr/bin/env bash
# 4.1896 Every 3.3.5a key binding command against the PS4 pad mapping (off-console, with the pad stub).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEMP="$(mktemp -d)"
trap 'rm -rf "$TEMP"' EXIT
"${CXX:-c++}" -std=c++20 -O1 -I"$ROOT/tools/tests/ps4_pad_stub" -I"$ROOT/include" -I"$ROOT/include/platform/ps4" \
  "$ROOT/tools/tests/pad_binding_reach_test.cpp" -o "$TEMP/pad-reach"
"$TEMP/pad-reach" "$ROOT"
