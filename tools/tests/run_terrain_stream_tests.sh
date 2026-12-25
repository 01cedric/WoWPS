#!/usr/bin/env bash
# Terrain tile streaming (src/rendering/terrain_manager.cpp): the load ring,
# the unload ring with hysteresis, the time-budgeted unload and finalize steps
# and the world-change reset, cut out of the game source unchanged.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
python3 - "$ROOT/src/rendering/terrain_manager.cpp" "$TEST_DIR/terrain_stream_source.inc" <<'PY'
from pathlib import Path
import sys
s = Path(sys.argv[1]).read_text()
def cut(start, end):
    return s[s.index(start):s.index(end)]
parts = [
    cut('void TerrainManager::processReadyTiles() {', 'void TerrainManager::processPendingUnloads() {'),
    cut('void TerrainManager::processPendingUnloads() {', 'void TerrainManager::processOneReadyTile() {'),
    cut('void TerrainManager::softReset() {', 'TileCoord TerrainManager::worldToTile('),
    cut('bool TerrainManager::retainStreamTile(', 'void TerrainManager::getTileBounds('),
    cut('void TerrainManager::streamTiles() {', 'void TerrainManager::precacheTiles('),
]
Path(sys.argv[2]).write_text('\n'.join(parts).replace('std::chrono::steady_clock::now()', 'simulatedNow'))
PY
for mode in desktop ps4; do
  defs=""; [ "$mode" = ps4 ] && defs="-DWOWEE_PS4"
  "${CXX:-c++}" -std=c++20 -O1 $defs -I"$ROOT/include" -I"$ROOT/extern/glm" -I"$TEST_DIR" \
    "$ROOT/tools/tests/terrain_stream_test.cpp" -o "$TEST_DIR/ts_$mode"
  "$TEST_DIR/ts_$mode"
done
