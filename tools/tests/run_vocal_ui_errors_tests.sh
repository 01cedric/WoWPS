#!/usr/bin/env bash
# 4.1645 the spoken error voices' text mapping (include/audio/vocal_ui_errors.hpp).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
"${CXX:-c++}" -std=c++20 -O1 -g -I"$ROOT/include" "$ROOT/tools/tests/vocal_ui_errors_test.cpp" -o "$TEST_DIR/vocal_test"
"$TEST_DIR/vocal_test"
