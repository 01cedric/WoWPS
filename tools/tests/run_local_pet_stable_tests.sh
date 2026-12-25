#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
"${CXX:-c++}" -std=c++20 -Wall -Wextra -Werror -Wpedantic -I"$ROOT/include" \
    "$ROOT/tools/tests/local_pet_stable_test.cpp" -o "$TEST_DIR/test"
"$TEST_DIR/test"
