#!/usr/bin/env bash
# 4.1518 link check without a full build: syntax checks (g++ -fsyntax-only) cannot see a deleted
# definition whose declaration and callers stay (4.1487 removed five local_travel.cpp functions
# and nothing noticed until 4.1512). This script
#   1. builds the local realm core (the files tools/tests/run_local_lan_reconnect_tests.sh links)
#      one object at a time at -O0 -g0, cached in $OUT (default /tmp/wowee_linkcheck), and links
#      them with the LAN reconnect test's main WITHOUT --gc-sections, so every reference in every
#      function must resolve;
#   2. optionally (ALL=1) also builds every src/game, src/addons and src/core file it can compile
#      (missing SDL2/Vulkan come from the PS4 stand-in headers) and lists, with nm, the undefined
#      wowee:: symbols that no object defines - a deleted or renamed definition shows up there.
# One compiler job at a time: local_gameplay.cpp alone needs about 5 GB at -O0.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${OUT:-/tmp/wowee_linkcheck}"
mkdir -p "$OUT/obj" "$OUT/gen/core"
cd "$ROOT"
[ -f "$OUT/gen/core/version.hpp" ] || sed -e 's/@[A-Za-z_]*@/0/g' include/core/version.hpp.in > "$OUT/gen/core/version.hpp"
# The PS4 stand-in SDL headers have no SDL_vulkan.h; declare the four calls vk_context.cpp uses.
mkdir -p "$OUT/gen/SDL2"
[ -f "$OUT/gen/SDL2/SDL_vulkan.h" ] || cat > "$OUT/gen/SDL2/SDL_vulkan.h" <<'EOF'
#pragma once
#include <SDL2/SDL.h>
#include <vulkan/vulkan.h>
extern "C" {
SDL_bool SDL_Vulkan_GetInstanceExtensions(SDL_Window*, unsigned int*, const char**);
SDL_bool SDL_Vulkan_CreateSurface(SDL_Window*, VkInstance, VkSurfaceKHR*);
void SDL_Vulkan_GetDrawableSize(SDL_Window*, int*, int*);
int SDL_Vulkan_LoadLibrary(const char*);
}
EOF
INC=(-Iinclude -Isrc -I"$OUT/gen" -Iextern -Iextern/glm -Iextern/vk-bootstrap/src -Iextern/lua-5.1.5/src
     -Iextern/imgui -Iextern/imgui/backends -Iextern/StormLib/src -Iinclude/platform/ps4 -Ips4/third_party/ps4_vulkan/include)
# The wowee target's precompiled headers (CMakeLists.txt WOWEE_PCH_STD): some files rely on them.
PRE=()
for h in cstdint cstddef string vector memory unordered_map unordered_set map set deque array optional functional \
         algorithm chrono mutex future glm/glm.hpp core/logger.hpp; do PRE+=(-include "$h"); done
build() {
    local f=$1 b
    b=$(echo "$f" | tr '/' '_' | sed 's/\.cpp$//')
    if [ -f "$OUT/obj/$b.o" ] && [ "$OUT/obj/$b.o" -nt "$f" ] && [ -z "$(find include src -newer "$OUT/obj/$b.o" -name '*.h*' -o -newer "$OUT/obj/$b.o" -name '*.inc' 2>/dev/null | head -1)" ]; then
        echo "$OUT/obj/$b.o"; return 0
    fi
    if g++ -std=c++20 -O0 -g0 -w -DGLM_ENABLE_EXPERIMENTAL "${INC[@]}" "${PRE[@]}" -c "$f" -o "$OUT/obj/$b.o" 2>"$OUT/obj/$b.err"; then
        echo "$OUT/obj/$b.o"
    else
        echo "COMPILE FAILED: $f ($(grep -m1 'error:' "$OUT/obj/$b.err" | cut -c1-160))" >&2
        rm -f "$OUT/obj/$b.o"; return 1
    fi
}
CORE=(tools/tests/local_lan_reconnect_test.cpp src/game/local_gameplay.cpp src/game/local_melee.cpp
      src/game/local_services.cpp src/game/local_travel.cpp src/game/local_bots.cpp src/game/local_world_catalog.cpp
      src/pipeline/dbc_loader.cpp src/core/logger.cpp)
objs=(); fail=0
for f in "${CORE[@]}"; do o=$(build "$f") && objs+=("$o") || fail=1; done
[ $fail = 0 ] || { echo "FAIL: core objects did not compile"; exit 1; }
if g++ -o "$OUT/linkcheck_core" "${objs[@]}" -pthread 2>"$OUT/link.err"; then
    echo "PASS: local realm core links (no --gc-sections)"
else
    echo "FAIL: local realm core does not link:"
    grep -E 'undefined reference|multiple definition' "$OUT/link.err" | sed -E 's/.*(undefined reference to|multiple definition of) //' | sort | uniq -c | head -50
    exit 1
fi
[ "${ALL:-0}" = 1 ] || exit 0
all=(); skipped=()
while IFS= read -r f; do
    case "$f" in src/main.cpp|src/platform/ps4/*) continue;; esac  # PS4 SDK and the entry point
    if o=$(build "$f" 2>/dev/null); then all+=("$o"); else skipped+=("$f"); fi
done < <(find src -name '*.cpp' | sort)
# Files that need the desktop SDL2/Vulkan development headers (not the PS4 stand-ins) are reported, not failed;
# the symbols only they define then show up below and are filtered by their class.
[ ${#skipped[@]} = 0 ] || echo "not compiled here (missing platform headers): ${skipped[*]}"
nm -C --defined-only "${all[@]}" 2>/dev/null | awk 'NF>=3{ $1=""; $2=""; sub(/^  /,""); print }' | sort -u > "$OUT/defined.txt"
nm -C --undefined-only "${all[@]}" 2>/dev/null | awk '/ U /{ sub(/^ *U /,""); print }' | grep 'wowee::' | sort -u > "$OUT/undefined.txt"
comm -23 "$OUT/undefined.txt" "$OUT/defined.txt" > "$OUT/missing.txt"
# src/core/window.cpp is SDL window glue the PS4 stand-in SDL headers can't compile (SDL_WINDOW_VULKAN).
if printf '%s\n' "${skipped[@]}" | grep -qx src/core/window.cpp; then
    grep -v '^wowee::core::Window::' "$OUT/missing.txt" > "$OUT/missing.tmp"; mv "$OUT/missing.tmp" "$OUT/missing.txt"
fi
# Duplicate definitions: link everything, ignoring the external libraries' unresolved symbols.
if g++ -o "$OUT/linkcheck_all" "${all[@]}" -pthread -Wl,--unresolved-symbols=ignore-all 2>"$OUT/link_all.err"; then
    echo "PASS: no duplicate definitions across src/"
else
    echo "FAIL: duplicate definitions:"; grep 'multiple definition' "$OUT/link_all.err" | sed -E 's/.*multiple definition of //' | sort -u | head -40; exit 1
fi
if [ -s "$OUT/missing.txt" ]; then
    echo "FAIL: $(wc -l < "$OUT/missing.txt") wowee:: symbols are referenced but defined nowhere in src/:"
    head -60 "$OUT/missing.txt"; exit 1
fi
echo "PASS: every wowee:: symbol referenced in src/ is defined"
