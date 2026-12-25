#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
"${CXX:-c++}" -std=c++20 -O0 -g -Wall -Wextra -Werror -I"$ROOT/include" \
  "$ROOT/tools/tests/local_arena_season_rewards_test.cpp" -o "$TEST_DIR/local_arena_season_rewards_test"
"$TEST_DIR/local_arena_season_rewards_test"
