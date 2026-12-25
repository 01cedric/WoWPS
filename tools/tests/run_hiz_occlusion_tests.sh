#!/usr/bin/env bash
# Hierarchical-Z occlusion culling, executed on the CPU from the shipped
# compute shaders: hiz_build.comp.glsl (the max-depth pyramid) and
# m2_cull_hiz.comp.glsl (frustum, distance and reprojected HiZ test). Their
# bodies are compiled as C++ against glm with the GLSL built-ins provided by the
# test; the only edits are renaming main() and writing glm's call form of
# the read swizzles (.xyz -> .xyz()).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
python3 - "$ROOT/assets/shaders" "$TEST_DIR" <<'PY'
from pathlib import Path
import re, sys
src, out = Path(sys.argv[1]), Path(sys.argv[2])
def body(text, start_marker, name):
    t = text[text.index(start_marker):]
    t = t.replace('void main()', 'void ' + name + '()', 1)
    # glm spells a read swizzle as a call: .xyz -> .xyz(), .xy -> .xy() (reads only in these shaders)
    return re.sub(r'\.(xyz|xy)\b(?!\s*\()', r'.\1()', t)
build = (src / 'hiz_build.comp.glsl').read_text()
cull = (src / 'm2_cull_hiz.comp.glsl').read_text()
(out / 'hiz_build_body.inc').write_text(body(build, 'void main()', 'hiz_build_main'))
(out / 'm2_cull_body.inc').write_text(body(cull, 'const float SCREEN_EDGE_MARGIN', 'm2_cull_main'))
PY
"${CXX:-c++}" -std=c++20 -O1 -w -DGLM_FORCE_SWIZZLE -I"$ROOT/extern/glm" -I"$TEST_DIR" "$ROOT/tools/tests/hiz_occlusion_test.cpp" -o "$TEST_DIR/hiz_occlusion_test"
"$TEST_DIR/hiz_occlusion_test"
