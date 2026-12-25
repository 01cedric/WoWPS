#!/usr/bin/env bash
# 4.1894 SoundProcessingTables (SoundEntriesAdvanced, SoundFilter, SoundProviderPreferences, SoundSamplePreferences) and the DSP.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEMP="$(mktemp -d)"
trap 'rm -rf "$TEMP"' EXIT
FLAGS=(-std=c++20 -O1 -g -ffunction-sections -fdata-sections -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/src" -pthread)
"${CXX:-c++}" "${FLAGS[@]}" "$ROOT/tools/tests/sound_processing_test.cpp" \
 "$ROOT/src/audio/sound_processing.cpp" "$ROOT/src/pipeline/dbc_loader.cpp" "$ROOT/src/core/logger.cpp" \
 -Wl,--gc-sections -o "$TEMP/sound-processing"
"$TEMP/sound-processing" "$@"
