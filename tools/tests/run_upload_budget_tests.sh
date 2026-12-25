#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
"${CXX:-c++}" -std=c++20 -O0 -I"$ROOT/tools/tests/stubs_memory_monitor" -I"$ROOT/include" \
  "$ROOT/tools/tests/upload_budget_test.cpp" "$ROOT/src/pipeline/blp_loader.cpp" -o "$TEST_DIR/upload_budget"
"$TEST_DIR/upload_budget"
