#!/usr/bin/env bash
# 4.1895 The load-on-demand addon backings (game/*.hpp modules the Lua API calls), one test each.
# Usage: run_lod_addon_tests.sh [test-name ...]   (default: all)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEMP="$(mktemp -d)"
trap 'rm -rf "$TEMP"' EXIT
FLAGS=(-std=c++20 -O1 -g -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/src" -I"$ROOT/tools/tests" -pthread)
COMMON=("$ROOT/src/pipeline/dbc_loader.cpp" "$ROOT/src/core/logger.cpp")
declare -A SOURCES=(
  [token_list]="src/game/token_list.cpp"
  [gm_survey]="src/game/gm_survey.cpp"
  [glyph_sockets]="src/game/glyph_sockets.cpp"
  [combat_log_store]="src/game/combat_log_store.cpp"
  [raid_roster]="src/game/raid_roster.cpp"
  [arena_opponents]="src/game/arena_opponents.cpp"
  [battlefield_flags]="src/game/battlefield_flags.cpp"
  [gm_chat]="src/game/gm_chat.cpp"
  [battlefield_vehicles]="src/game/battlefield_vehicles.cpp"
  [debug_tools]="src/addons/lua_all_events.cpp LUA"
)
TESTS=("$@")
[ "${#TESTS[@]}" -gt 0 ] || TESTS=("${!SOURCES[@]}")
LUA_OBJS=()
lua_objects() {
  if [ "${#LUA_OBJS[@]}" -eq 0 ]; then
    mkdir -p "$TEMP/lua"
    (cd "$TEMP/lua" && "${CC:-cc}" -O1 -w -c $(find "$ROOT/extern/lua-5.1.5/src" -maxdepth 1 -name '*.c' ! -name lua.c ! -name luac.c ! -name print.c))
    LUA_OBJS=("$TEMP"/lua/*.o)
  fi
}
rc=0
for t in "${TESTS[@]}"; do
  srcs=()
  for s in ${SOURCES[$t]}; do
    if [ "$s" = LUA ]; then lua_objects; srcs+=("${LUA_OBJS[@]}" -I"$ROOT/extern/lua-5.1.5/src" -lm -ldl); else srcs+=("$ROOT/$s"); fi
  done
  echo "== $t"
  if ! "${CXX:-c++}" "${FLAGS[@]}" "$ROOT/tools/tests/${t}_test.cpp" "${srcs[@]}" "${COMMON[@]}" -o "$TEMP/$t"; then rc=1; continue; fi
  if "$TEMP/$t" > "$TEMP/$t.out"; then :; else rc=1; fi
  grep -v '^PASS' "$TEMP/$t.out" || true
done
exit $rc
