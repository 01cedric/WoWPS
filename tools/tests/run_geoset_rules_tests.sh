#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEMP="$(mktemp -d)"; trap 'rm -rf "$TEMP"' EXIT
"${CXX:-c++}" -std=c++20 -O1 -I"$ROOT/include" "$ROOT/tools/tests/geoset_rules_test.cpp" -o "$TEMP/geoset_rules_test"
"$TEMP/geoset_rules_test"
