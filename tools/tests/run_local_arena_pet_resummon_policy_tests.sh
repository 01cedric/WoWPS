#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -f "$TEST_DIR/test"; rmdir "$TEST_DIR"' EXIT
"${CXX:-clang++-18}" -std=c++20 -Wall -Wextra -Werror -I"$ROOT/include" \
  "$ROOT/tools/tests/local_arena_pet_resummon_policy_test.cpp" -o "$TEST_DIR/test"
"$TEST_DIR/test"
