#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
DEST="$(mktemp -d)"
trap 'rm -rf "$DEST"' EXIT
flags=()
if [[ "${SANITIZE:-0}" = 1 ]]; then flags=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
"${CXX:-c++}" -std=c++20 -O0 -g1 -D_DEFAULT_SOURCE -ffunction-sections -fdata-sections "${flags[@]}" \
 -I"$PWD/include" -I"$PWD/extern" -I"$PWD/extern/glm" \
 "$PWD/src/game/local_gameplay.cpp" "$PWD/src/game/local_melee.cpp" "$PWD/src/game/local_services.cpp" \
 "$PWD/src/game/local_travel.cpp" "$PWD/src/game/local_bots.cpp" "$PWD/src/game/local_world_catalog.cpp" \
 "$PWD/src/pipeline/dbc_loader.cpp" "$PWD/src/core/logger.cpp" "$PWD/src/game/shapeshift_forms.cpp" \
 "$PWD/src/game/local_realm.cpp" "$PWD/tools/tests/wotlk_entry_test.cpp" -Wl,--gc-sections -pthread -o "$DEST/entry"
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$DEST/entry" "$DEST/saves"
