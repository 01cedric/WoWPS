#!/usr/bin/env bash
# 4.1802 shipped-data load check (tools/tests/local_catalog_load_check.cpp).
# Loads the shipped world.json, its reviewed content, creature talk, catalog and
# collision exactly as the realm does at startup; exits non-zero on any load error.
#
# Incremental: objects and dependency files live in BUILD_DIR (default
# ${TMPDIR:-/tmp}/wowee_catalog_check), so only translation units whose sources
# or headers changed are rebuilt. Serial build (one compiler at a time) to stay
# within tight memory limits.
#
#   CATALOG_ONLY=1  compile and check the catalog alone (local_world_catalog.cpp)
#   OPT=-O0         optimisation level (default -O0: a full build takes about
#                   4 minutes against 6 at -O1; local_gameplay.cpp peaks at
#                   about 7.4 GiB either way; the load itself stays under 1 s)
#   CXX             compiler (default c++)
#
# Usage: run_local_catalog_load_check.sh [path/to/world.json]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-${TMPDIR:-/tmp}/wowee_catalog_check}"
OPT="${OPT:--O0}"
CXX="${CXX:-c++}"
mkdir -p "$BUILD_DIR"

SOURCES=("$ROOT/tools/tests/local_catalog_load_check.cpp" "$ROOT/src/game/local_world_catalog.cpp")
DEFINES=()
NAME=local_catalog_load_check
if [ "${CATALOG_ONLY:-0}" = 1 ]; then
    DEFINES=(-DLOCAL_CATALOG_CHECK_CATALOG_ONLY)
    NAME=local_catalog_load_check_catalog_only
else
    SOURCES+=("$ROOT/src/game/local_gameplay.cpp" "$ROOT/src/game/local_melee.cpp"
              "$ROOT/src/game/local_services.cpp" "$ROOT/src/game/local_travel.cpp"
              "$ROOT/src/game/local_bots.cpp" "$ROOT/src/pipeline/dbc_loader.cpp"
              "$ROOT/src/core/logger.cpp")
fi
FLAGS=(-std=c++20 "$OPT" -g0 -w -ffunction-sections -fdata-sections -DGLM_ENABLE_EXPERIMENTAL
       -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" -I"$ROOT/src" "${DEFINES[@]}")
STAMP="$(printf '%s ' "$CXX" "${FLAGS[@]}" | cksum | cut -d' ' -f1)"

# Rebuild an object when it is missing, older than its source or any header in
# its dependency file, or was built with other flags.
needs_build() {
    local obj="$1" src="$2" dep="$1.d" stamp="$1.flags"
    [ -f "$obj" ] && [ -f "$dep" ] && [ -f "$stamp" ] || return 0
    [ "$(cat "$stamp")" = "$STAMP" ] || return 0
    [ "$src" -nt "$obj" ] && return 0
    local f
    while read -r f; do
        [ -n "$f" ] && [ "$f" -nt "$obj" ] && return 0
    done < <(sed -e 's/\\$//' -e 's/^[^:]*://' "$dep" | tr ' ' '\n' | grep -v '^$' | sort -u)
    return 1
}

OBJECTS=()
built=0
for src in "${SOURCES[@]}"; do
    rel="${src#"$ROOT"/}"
    obj="$BUILD_DIR/${NAME}__$(echo "$rel" | tr '/' '_').o"
    OBJECTS+=("$obj")
    if needs_build "$obj" "$src"; then
        echo "compile $rel"
        "$CXX" "${FLAGS[@]}" -MMD -MF "$obj.d" -c "$src" -o "$obj.tmp"
        mv "$obj.tmp" "$obj"
        echo "$STAMP" > "$obj.flags"
        built=1
    fi
done
BIN="$BUILD_DIR/$NAME"
if [ "$built" = 1 ] || [ ! -x "$BIN" ]; then
    echo "link $NAME"
    "$CXX" "${OBJECTS[@]}" -Wl,--gc-sections -pthread -o "$BIN"
fi
cd "$ROOT"
"$BIN" "${1:-$ROOT/assets/local_realm/world.json}"
