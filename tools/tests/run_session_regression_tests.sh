#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
dir="$(mktemp -d)"
trap 'rm -rf "$dir"' EXIT
"${CXX:-c++}" -std=c++20 -O2 -I"$root/include" -I"$root/extern/glm" \
 "$root/tools/tests/session_regression_test.cpp" "$root/src/ui/widget_tree.cpp" -o "$dir/session"
"$dir/session"
