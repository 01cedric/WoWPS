#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
if command -v rg >/dev/null 2>&1; then
    mapfile -t LUA_SOURCES < <(rg --files "$ROOT/extern/lua-5.1.5/src" -g '*.c' -g '!lua.c' -g '!luac.c' -g '!print.c')
else
    mapfile -t LUA_SOURCES < <(find "$ROOT/extern/lua-5.1.5/src" -maxdepth 1 -type f -name '*.c' ! -name lua.c ! -name luac.c ! -name print.c)
fi
[ "${#LUA_SOURCES[@]}" -gt 0 ] || { echo 'No vendored Lua sources found' >&2; exit 1; }
(cd "$TEST_DIR"
 "${CC:-cc}" -O1 -w -c "${LUA_SOURCES[@]}"
 "${CXX:-c++}" -std=c++20 -O1 -I"$ROOT/include" -I"$ROOT/extern/lua-5.1.5/src" "$ROOT/tools/tests/local_services_framexml_test.cpp" ./*.o -lm -ldl -o services_test
 ./services_test "$ROOT/tools/tests/local_services_framexml_test.lua" "$ROOT/tools/tests/local_stable_framexml_test.lua"
)
