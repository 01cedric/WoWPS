#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$(mktemp -d)/texture_cache_eviction_test"
"${CXX:-c++}" -std=c++20 -O1 -g -Wall -Wextra -I"$ROOT/include" \
    "$ROOT/tools/tests/texture_cache_eviction_test.cpp" -o "$OUT"
"$OUT"
