#!/usr/bin/env bash
# M2 spherical billboard bones (bone flag 0x8): computeBoneMatrices() cut out of
# src/rendering/m2_renderer_internal.h unchanged and run with stand-in model
# and track types.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
python3 - "$ROOT/src/rendering/m2_renderer_internal.h" "$TEST_DIR/m2_billboard_source.inc" <<'PY'
from pathlib import Path
import sys
s = Path(sys.argv[1]).read_text()
a = s.index('constexpr uint32_t kM2BoneSphericalBillboard')
b = s.index('// Firelight guttering', a)
Path(sys.argv[2]).write_text(s[a:b])
PY
"${CXX:-c++}" -std=c++20 -O1 -DGLM_ENABLE_EXPERIMENTAL -I"$ROOT/include" -I"$ROOT/extern/glm" -I"$TEST_DIR" "$ROOT/tools/tests/m2_billboard_test.cpp" -o "$TEST_DIR/m2_billboard_test"
"$TEST_DIR/m2_billboard_test"
