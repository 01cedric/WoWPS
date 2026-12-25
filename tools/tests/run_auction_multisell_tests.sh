#!/usr/bin/env bash
# 4.1930 auction_multisell_test.cpp: StartAuction's several stacks, one post per server answer.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
"${CXX:-c++}" -std=c++20 -O0 -g1 -I"$ROOT/include" "$ROOT/tools/tests/auction_multisell_test.cpp" -o "$TEST_DIR/t"
"$TEST_DIR/t"
