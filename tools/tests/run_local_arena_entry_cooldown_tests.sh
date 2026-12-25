#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -f "$TEST_DIR/test"; rmdir "$TEST_DIR"' EXIT
EXTRA_FLAGS=()
if [ -n "${CXXFLAGS:-}" ]; then read -r -a EXTRA_FLAGS <<< "$CXXFLAGS"; fi
SANITIZER_FLAGS=()
if [ "${SANITIZE:-1}" != 0 ]; then SANITIZER_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
"${CXX:-clang++-18}" -std=c++20 -O1 -g1 "${SANITIZER_FLAGS[@]}" "${EXTRA_FLAGS[@]}" \
  -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" \
  "$ROOT/tools/tests/local_arena_entry_cooldown_test.cpp" -o "$TEST_DIR/test"
ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0}" UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1}" "$TEST_DIR/test"
