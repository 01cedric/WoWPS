#!/usr/bin/env bash
# Serialize project releases: opcode generation also writes shared source headers.
set -euo pipefail
ROOT="$(cd -P "$(dirname "$0")/../.." && pwd)"
if [ "$#" -gt 2 ]; then
    printf 'Usage: bash tools/ps4/build_release.sh [build-directory] [package-directory]\n' >&2
    exit 2
fi
if [ -z "${OO_PS4_TOOLCHAIN:-}" ] || [ ! -d "$OO_PS4_TOOLCHAIN" ]; then
    printf 'Set OO_PS4_TOOLCHAIN to the existing OpenOrbis toolchain directory.\n' >&2
    exit 2
fi
command -v flock >/dev/null || { printf 'flock is required to serialize PS4 releases.\n' >&2; exit 2; }
for command_name in cmake ninja; do
    command -v "$command_name" >/dev/null || { printf 'Missing build tool: %s\n' "$command_name" >&2; exit 2; }
done
BUILD_DIR="$(realpath -m "${1:-$ROOT/build-ps4}")"
# Release cache directories must be dedicated children, never the source root.
case "$BUILD_DIR" in "$ROOT"/*) ;; *) printf 'Build directory must be inside the project, below its root.\n' >&2; exit 2;; esac
exec 9>"$ROOT/.wowps-release.lock"
if ! flock -n 9; then
    printf 'PS4 release already running for %s; no second build started.\n' "$ROOT" >&2
    exit 75
fi
mkdir -p "$BUILD_DIR"
APP_RELEASE="$(tr -d '\r\n' < "$ROOT/BUILD_VERSION")"
if [[ ! "$APP_RELEASE" =~ ^[0-9]{2}\.[0-9]{2}$ ]]; then
    printf 'Invalid BUILD_VERSION; refusing release.\n' >&2; exit 2
fi
PKG_DIR="${2:-$BUILD_DIR/pkg-$APP_RELEASE}"
cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/ps4.toolchain.cmake" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" --parallel 1
bash "$ROOT/tools/ps4/package.sh" "$BUILD_DIR" "$PKG_DIR"
