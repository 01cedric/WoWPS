#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
flags=()
if [[ ${SANITIZE:-0} == 1 ]]; then flags=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
"${CXX:-c++}" -std=c++20 -O1 "${flags[@]}" -Iinclude tools/tests/casc_reader_test.cpp src/pipeline/casc_reader.cpp -lz -o "$tmp/reader"
"$tmp/reader" "$tmp"
