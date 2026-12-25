#!/usr/bin/env bash
# Item textures on a character (include/pipeline/item_textures.hpp and the
# functions of src/pipeline/item_textures.cpp, cut out unchanged): region
# folders, the gendered / unisex / bare lookup order, cape candidates, the guild
# tabard layers and ItemDisplayInfo's model and texture against the client's DBC.
# Needs WOWPS_DBC_DIR.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DBC="${WOWPS_DBC_DIR:-${1:-}}"
[ -n "$DBC" ] && [ -f "$DBC/ItemDisplayInfo.dbc" ] || { echo "SKIP item textures: set WOWPS_DBC_DIR to the client DBC folder" >&2; exit 2; }
TEST_DIR="$(mktemp -d)"
python3 - "$ROOT/src/pipeline/item_textures.cpp" "$TEST_DIR/item_textures_source.inc" <<'PY'
from pathlib import Path
import sys
s = Path(sys.argv[1]).read_text()
a = s.index('std::string resolveItemRegionTexture(')
b = s.index('}  // namespace pipeline', a)
Path(sys.argv[2]).write_text(s[a:b])
PY
g++ -std=c++20 -O1 -w -I"$ROOT/include" -I"$ROOT/extern" -I"$TEST_DIR" "$ROOT/tools/tests/item_textures_test.cpp" \
    "$ROOT/src/pipeline/dbc_loader.cpp" "$ROOT/src/pipeline/dbc_layout.cpp" "$ROOT/src/core/logger.cpp" -o "$TEST_DIR/item_textures_test" -lpthread
"$TEST_DIR/item_textures_test" "$DBC"
