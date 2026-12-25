#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
COMPILER="${CXX:-clang++-18}"
EXTRA_FLAGS=()
if [ -n "${CXXFLAGS:-}" ]; then read -r -a EXTRA_FLAGS <<< "$CXXFLAGS"; fi
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
"$COMPILER" -std=c++20 -O0 -g -D_DEFAULT_SOURCE "${EXTRA_FLAGS[@]}" \
    -I"$ROOT/include" "$ROOT/tools/tests/local_arena_rating_test.cpp" \
    -o "$TEST_DIR/test"
"$TEST_DIR/test"
