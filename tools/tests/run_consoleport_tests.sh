#!/usr/bin/env bash
# ConsolePortLK and the client's built-in pad mapper for it.
#   consoleport_bridge_test - the mapper's key table, chords and scancodes off-console (pad stub),
#                             and the client's own pad mapping pinned unchanged.
#   consoleport_addon_test  - the real AddonManager/LuaEngine (src/addons) headless: the addon
#                             loader, override bindings, simulated pad presses, and - with the
#                             fetched addon and WOWPS_RETAIL_FRAME_XML_DIR - the addon itself.
# The addon layer is linked without the game (no GameHandler is constructed, so every API that needs
# one answers as with no game), the way tools/tests/check_undefined_symbols.sh links: references
# into the rest of the client stay unresolved and are never called. Objects are cached in $OUT.
# Heavy (about 30 translation units at -O0): run under the shared lock.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${OUT:-/tmp/wowee_consoleport_test}"
mkdir -p "$OUT/obj" "$OUT/gen/core" "$OUT/lua"
cd "$ROOT"

echo "== consoleport_bridge"
"${CXX:-c++}" -std=c++20 -O1 -Itools/tests/ps4_pad_stub -Iinclude -Iinclude/platform/ps4 \
    tools/tests/consoleport_bridge_test.cpp -o "$OUT/consoleport_bridge_test"
"$OUT/consoleport_bridge_test" "$ROOT"

echo "== consoleport_addon"
[ -f "$OUT/gen/core/version.hpp" ] || sed -e 's/@[A-Za-z_]*@/0/g' include/core/version.hpp.in > "$OUT/gen/core/version.hpp"
INC=(-Iinclude -Isrc -I"$OUT/gen" -Iextern -Iextern/glm -Iextern/vk-bootstrap/src -Iextern/lua-5.1.5/src
     -Iextern/imgui -Iextern/StormLib/src -Iextern/nlohmann/include -Iinclude/platform/ps4
     -Ips4/third_party/ps4_vulkan/include)
PRE=()
for h in cstdint cstddef string vector memory unordered_map unordered_set map set deque array optional functional \
         algorithm chrono mutex future glm/glm.hpp core/logger.hpp; do PRE+=(-include "$h"); done
newest_header=$(find include src -name '*.h*' -printf '%T@\n' | sort -n | tail -1)
build() {  # $1 source -> object path on stdout; rebuilt when the source or any header is newer
    local f=$1 o
    o="$OUT/obj/$(echo "$f" | tr '/' '_' | sed 's/\.cpp$//').o"
    if [ -f "$o" ] && [ "$o" -nt "$f" ] && \
       awk -v a="$(stat -c %Y "$o")" -v b="$newest_header" 'BEGIN{exit !(a>=b)}'; then echo "$o"; return; fi
    "${CXX:-c++}" -std=c++20 -O0 -g0 -w -DGLM_ENABLE_EXPERIMENTAL "${INC[@]}" "${PRE[@]}" -c "$f" -o "$o" >&2
    echo "$o"
}
objs=()
for f in src/addons/*.cpp src/ui/widget_tree.cpp src/ui/framexml_emitter.cpp src/ui/xml_parser.cpp \
         src/ui/framexml_takeover.cpp src/ui/interface_fonts.cpp src/ui/plural_escape.cpp \
         src/ui/settings_schema.cpp src/ui/keybinding_manager.cpp src/ui/macro_text.cpp \
         src/core/logger.cpp src/core/config_paths.cpp src/core/app_clock.cpp; do
    objs+=("$(build "$f")")
done
for f in imgui imgui_draw imgui_widgets imgui_tables; do
    o="$OUT/obj/extern_$f.o"
    [ -f "$o" ] || "${CXX:-c++}" -std=c++20 -O0 -w -Iextern/imgui -c "extern/imgui/$f.cpp" -o "$o"
    objs+=("$o")
done
if [ -z "$(ls "$OUT"/lua/*.o 2>/dev/null)" ]; then
    (cd "$OUT/lua" && "${CC:-cc}" -O1 -w -c $(find "$ROOT/extern/lua-5.1.5/src" -maxdepth 1 -name '*.c' \
        ! -name lua.c ! -name luac.c ! -name print.c))
fi
"${CXX:-c++}" -std=c++20 -O0 -g0 -w -DGLM_ENABLE_EXPERIMENTAL "${INC[@]}" "${PRE[@]}" \
    -c tools/tests/consoleport_addon_test.cpp -o "$OUT/consoleport_addon_test.o"
"${CXX:-c++}" -o "$OUT/consoleport_addon_test" "$OUT/consoleport_addon_test.o" "${objs[@]}" "$OUT"/lua/*.o \
    -pthread -ldl -Wl,--unresolved-symbols=ignore-all 2> "$OUT/link.err" || { cat "$OUT/link.err"; exit 1; }
"$OUT/consoleport_addon_test" "$ROOT" > "$OUT/consoleport_addon_test.log" 2>&1 || {
    grep -E '^(PASS|FAIL|SKIP|NOTE)|Lua error' "$OUT/consoleport_addon_test.log"; exit 1; }
grep -E '^(PASS|FAIL|SKIP|NOTE)|Lua error' "$OUT/consoleport_addon_test.log"
