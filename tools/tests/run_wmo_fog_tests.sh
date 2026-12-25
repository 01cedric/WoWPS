#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEMP="$(mktemp -d)"; trap 'rm -rf "$TEMP"' EXIT
"${CXX:-c++}" -std=c++20 -O1 -w -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" -pthread \
  "$ROOT/tools/tests/wmo_fog_test.cpp" "$ROOT/src/pipeline/wmo_loader.cpp" "$ROOT/src/core/logger.cpp" -o "$TEMP/wmo_fog_test"
"$TEMP/wmo_fog_test"
grep -q 'wmoRenderer->fogAt(camera->getPosition())' "$ROOT/src/rendering/renderer.cpp"
grep -q 'resources.fogIds\[k\]' "$ROOT/src/rendering/wmo_renderer.cpp"
