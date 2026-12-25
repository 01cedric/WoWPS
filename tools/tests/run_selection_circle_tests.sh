#!/usr/bin/env bash
# The selection circle under a target (OverlaySystem::setSelectionCircle /
# renderSelectionCircle in src/rendering/overlay_system.cpp), compiled from the
# game source: the three functions are cut out unchanged and run against a
# stand-in with the same members; the Vulkan calls are recorded instead of issued.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
python3 - "$ROOT/src/rendering/overlay_system.cpp" "$TEST_DIR/selection_circle_source.inc" <<'PY'
from pathlib import Path
import sys
s = Path(sys.argv[1]).read_text()
a = s[s.index('void OverlaySystem::setSelectionCircle('):s.index('void OverlaySystem::initSelectionCircle()')]
b = s[s.index('void OverlaySystem::renderSelectionCircle('):s.index('void OverlaySystem::initOverlayPipeline()')]
Path(sys.argv[2]).write_text(a + '\n' + b)
PY
"${CXX:-c++}" -std=c++20 -O1 -I"$ROOT/extern/glm" -I"$TEST_DIR" "$ROOT/tools/tests/selection_circle_test.cpp" -o "$TEST_DIR/selection_circle_test"
"$TEST_DIR/selection_circle_test"
