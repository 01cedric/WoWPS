#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -f "$TEST_DIR/test"; rmdir "$TEST_DIR"' EXIT
SAN_FLAGS=()
if [ "${SANITIZE:-0}" = 1 ]; then SAN_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
EXTRA_FLAGS=()
if [ -n "${CXXFLAGS:-}" ]; then read -r -a EXTRA_FLAGS <<< "$CXXFLAGS"; fi
"${CXX:-clang++-18}" -std=c++20 -O0 -g1 "${SAN_FLAGS[@]}" "${EXTRA_FLAGS[@]}" -I"$ROOT/include" -I"$ROOT/extern" \
  "$ROOT/tools/tests/local_arena_enchant_import_test.cpp" \
  "$ROOT/src/pipeline/dbc_loader.cpp" "$ROOT/src/core/logger.cpp" -pthread -o "$TEST_DIR/test"
ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0}" UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1}" "$TEST_DIR/test"
