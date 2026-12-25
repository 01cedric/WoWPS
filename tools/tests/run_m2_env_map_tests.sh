#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEMP="$(mktemp -d)"; trap 'rm -rf "$TEMP"' EXIT
"${CXX:-c++}" -std=c++20 -O1 -w -DGLM_ENABLE_EXPERIMENTAL -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" -pthread \
  "$ROOT/tools/tests/m2_env_map_test.cpp" "$ROOT/src/pipeline/m2_loader.cpp" "$ROOT/src/core/logger.cpp" -o "$TEMP/m2_env_map_test"
cd "$ROOT" && "$TEMP/m2_env_map_test"
