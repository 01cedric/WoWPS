#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
COMPILER="${CXX:-clang++-18}"
EXTRA_FLAGS=(-Wall -Wextra -Werror -Wpedantic)
if [ -n "${CXXFLAGS:-}" ]; then read -r -a USER_FLAGS <<< "$CXXFLAGS"; EXTRA_FLAGS+=("${USER_FLAGS[@]}"); fi
if [ "${SANITIZE:-0}" = "1" ]; then EXTRA_FLAGS+=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
"$COMPILER" -std=c++20 -O0 -g -D_DEFAULT_SOURCE "${EXTRA_FLAGS[@]}" \
    -I"$ROOT/include" "$ROOT/tools/tests/local_arena_team_ui_test.cpp" \
    -o "$TEST_DIR/test"
"$TEST_DIR/test"
