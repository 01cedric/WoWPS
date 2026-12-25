#!/usr/bin/env bash
# 4.1917 the test-side core/version.hpp declares what include/core/version.hpp.in declares, and a source that reads
# core::kVersionString (lua_system_api.cpp's GetBuildInfo) compiles against it.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEMPLATE="$ROOT/include/core/version.hpp.in"
STUB="$ROOT/tools/tests/stubs/version/core/version.hpp"
names() { grep -oE 'inline constexpr const char\* k[A-Za-z]+' "$1" | awk '{print $NF}' | sort; }
if [ "$(names "$TEMPLATE")" != "$(names "$STUB")" ]; then
    echo "FAIL version stub: template declares [$(names "$TEMPLATE" | tr '\n' ' ')], stub [$(names "$STUB" | tr '\n' ' ')]"
    exit 1
fi
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
cat > "$TEST_DIR/use.cpp" <<'EOF'
#include "core/version.hpp"
#include <cstring>
int main() { return std::strlen(wowee::core::kVersionString) && std::strlen(wowee::core::kVersion) &&
                    std::strlen(wowee::core::kBuildDate) ? 0 : 1; }
EOF
"${CXX:-c++}" -std=c++20 -I"$ROOT/tools/tests/stubs/version" "$TEST_DIR/use.cpp" -o "$TEST_DIR/use"
"$TEST_DIR/use"
echo "PASS version stub: kVersion, kBuildDate and kVersionString as the template declares them"
