#!/usr/bin/env bash
# Mount dust (src/rendering/mount_dust.cpp): spawnDust() and update() cut out of
# the game source unchanged and run without Vulkan.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
python3 - "$ROOT/src/rendering/mount_dust.cpp" "$TEST_DIR/mount_dust_source.inc" <<'PY'
from pathlib import Path
import sys
s = Path(sys.argv[1]).read_text()
helpers = s[s.index('static std::mt19937& rng()'):s.index('MountDust::MountDust()')]
body = s[s.index('void MountDust::spawnDust('):s.index('void MountDust::render(')]
Path(sys.argv[2]).write_text(helpers + '\n' + body)
PY
"${CXX:-c++}" -std=c++20 -O1 -I"$ROOT/extern/glm" -I"$TEST_DIR" "$ROOT/tools/tests/mount_dust_test.cpp" -o "$TEST_DIR/mount_dust_test"
"$TEST_DIR/mount_dust_test"
