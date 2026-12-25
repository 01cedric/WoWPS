#!/usr/bin/env bash
# 4.1894 The GM survey (Blizzard_GMSurveyUI): GMSurvey* tables and the CMSG_GMSURVEY_SUBMIT body.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEMP="$(mktemp -d)"
trap 'rm -rf "$TEMP"' EXIT
FLAGS=(-std=c++20 -O1 -g -ffunction-sections -fdata-sections -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/src" -pthread)
"${CXX:-c++}" "${FLAGS[@]}" "$ROOT/tools/tests/gm_survey_test.cpp" \
 "$ROOT/src/game/gm_survey.cpp" "$ROOT/src/pipeline/dbc_loader.cpp" "$ROOT/src/core/logger.cpp" \
 -Wl,--gc-sections -o "$TEMP/gm-survey"
"$TEMP/gm-survey" "$@"
