#!/usr/bin/env bash
# Channel beams (src/rendering/channel_beams.cpp): the Spell -> SpellVisual ->
# SpellVisualKit -> SpellChainEffects lookup and the flicker phases, compiled
# from the game source (chainForSpell, chainVisible and the file's helpers cut
# out unchanged) against the client's own DBCs. Needs WOWPS_DBC_DIR.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DBC="${WOWPS_DBC_DIR:-${1:-}}"
[ -n "$DBC" ] && [ -f "$DBC/SpellChainEffects.dbc" ] || { echo "SKIP channel beams: set WOWPS_DBC_DIR to the client DBC folder" >&2; exit 2; }
TEST_DIR="$(mktemp -d)"
python3 - "$ROOT/src/rendering/channel_beams.cpp" "$TEST_DIR/channel_beams_source.inc" <<'PY'
from pathlib import Path
import sys
s = Path(sys.argv[1]).read_text()
helpers = s[s.index('namespace {\nconstexpr uint32_t kSpellVisualField'):s.index('} // namespace\n', s.index('constexpr uint32_t kSpellVisualField')) + 16]
chain = s[s.index('const ChannelBeams::Chain* ChannelBeams::chainForSpell('):s.index('void ChannelBeams::render(')]
Path(sys.argv[2]).write_text(helpers + '\n' + chain)
PY
g++ -std=c++20 -O1 -w -DGLM_ENABLE_EXPERIMENTAL -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" -I"$TEST_DIR" \
    "$ROOT/tools/tests/channel_beam_test.cpp" "$ROOT/src/pipeline/dbc_loader.cpp" "$ROOT/src/pipeline/dbc_layout.cpp" "$ROOT/src/core/logger.cpp" \
    -o "$TEST_DIR/channel_beam_test" -lpthread
"$TEST_DIR/channel_beam_test" "$DBC"
