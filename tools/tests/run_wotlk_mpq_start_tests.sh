#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
if [[ -z ${STORM_TEST_LIB:-} ]];then
    cmake -S extern/StormLib -B "$tmp/storm" -G Ninja -DSTORM_USE_BUNDLED_LIBRARIES=ON -DSTORM_SKIP_INSTALL=ON -DSTORM_BUILD_TESTS=OFF -DBUILD_SHARED_LIBS=OFF
    cmake --build "$tmp/storm" --parallel 2
    STORM_TEST_LIB="$tmp/storm/libstorm.a"
fi
"${CXX:-c++}" -std=c++20 -O0 -ffunction-sections -fdata-sections -Iinclude -Iextern -Iextern/glm -Itools/asset_extract -Iextern/StormLib/src \
 -DWOWEE_MPQ_SOURCE_AVAILABLE=1 -D__STORMLIB_NO_STATIC_LINK__ -Wl,--gc-sections tools/tests/wotlk_mpq_start_test.cpp \
 src/pipeline/mpq_asset_source.cpp tools/asset_extract/{extractor,first_launch}.cpp src/core/logger.cpp "$STORM_TEST_LIB" -pthread -o "$tmp/start"
"$tmp/start" "$tmp/installation"
