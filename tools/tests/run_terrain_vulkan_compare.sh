#!/usr/bin/env bash
set -euo pipefail
old="$(realpath "${1:?Pass the terrain.frag.spv from 04.73}")"
cd "$(dirname "$0")/../.."
dest=$(mktemp -d)
trap 'rm -rf "$dest"' EXIT
glslangValidator -V -S vert tools/tests/terrain_vulkan_compare.vert -o "$dest/vert.spv"
"${CXX:-c++}" -std=c++20 -O2 tools/tests/terrain_vulkan_compare.cpp -lvulkan -o "$dest/test"
"$dest/test" "$dest/vert.spv" "$old" assets/shaders/terrain.frag.spv
