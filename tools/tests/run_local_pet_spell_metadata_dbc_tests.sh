#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
SAN_FLAGS=()
if [ "${SANITIZE:-0}" = 1 ]; then SAN_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
EXTRA_FLAGS=()
if [ -n "${CXXFLAGS:-}" ]; then read -r -a EXTRA_FLAGS <<< "$CXXFLAGS"; fi
"${CXX:-c++}" -std=c++20 -O0 -g "${SAN_FLAGS[@]}" "${EXTRA_FLAGS[@]}" \
    -I"$ROOT/include" -I"$ROOT/extern" \
    "$ROOT/tools/tests/local_pet_spell_metadata_dbc_test.cpp" \
    "$ROOT/src/pipeline/dbc_loader.cpp" "$ROOT/src/core/logger.cpp" \
    -pthread -o "$TEST_DIR/local_pet_spell_metadata_dbc_test"
ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0}" UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1}" "$TEST_DIR/local_pet_spell_metadata_dbc_test"
