#!/usr/bin/env bash
# StarField's star generation and day/night intensity, compiled from the game
# source itself: the constants, generateStars() and getStarIntensity() are cut
# out of src/rendering/starfield.cpp unchanged and run against a stand-in class
# with the same members, without Vulkan.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
python3 - "$ROOT/src/rendering/starfield.cpp" "$TEST_DIR/starfield_source.inc" <<'PY'
from pathlib import Path
import sys
s = Path(sys.argv[1]).read_text()
consts = s[s.index('static constexpr float kDuskStart'):s.index('static constexpr float kFadeDuration')]
consts += s[s.index('static constexpr float kFadeDuration'):s.index('\n', s.index('static constexpr float kFadeDuration')) + 1]
gen = s[s.index('void StarField::generateStars() {'):s.index('void StarField::createStarBuffers()')]
inten = s[s.index('float StarField::getStarIntensity(float timeOfDay) const {'):s.index('\n}\n', s.index('float StarField::getStarIntensity')) + 3]
Path(sys.argv[2]).write_text(consts + '\n' + gen + '\n' + inten + '\n')
PY
"${CXX:-c++}" -std=c++20 -O1 -I"$ROOT/extern/glm" -I"$TEST_DIR" "$ROOT/tools/tests/starfield_test.cpp" -o "$TEST_DIR/starfield_test"
"$TEST_DIR/starfield_test"
