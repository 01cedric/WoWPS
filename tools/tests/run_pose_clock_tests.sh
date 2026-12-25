#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${CXX:-c++}" -std=c++20 -O2 -Iinclude -Iextern -Iextern/glm tools/tests/pose_clock_test.cpp src/core/game_versions.cpp -o "$out/check"
"$out/check"
