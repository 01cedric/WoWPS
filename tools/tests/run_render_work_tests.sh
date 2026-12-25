#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
flags=(-O3)
if [[ ${SANITIZE:-0} == 1 ]]; then flags=(-O1 -fsanitize=address,undefined -fno-omit-frame-pointer); fi
for test in terrain_layer_plan character_pose_cache;do
    "${CXX:-c++}" -std=c++20 "${flags[@]}" -Iinclude -Iextern -Iextern/glm "tools/tests/${test}_test.cpp" -o "$out/$test"
    "$out/$test" "$@"
done
