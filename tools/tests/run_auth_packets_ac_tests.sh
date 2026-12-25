#!/usr/bin/env bash
# The logon (authserver) packets against AzerothCore 4e80596 AuthSession.cpp (auth_packets_ac_test.cpp).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
"${CXX:-c++}" -std=c++20 -O0 -g1 -I"$ROOT/include" -I"$ROOT/extern" \
    "$ROOT/tools/tests/auth_packets_ac_test.cpp" "$ROOT/src/auth/auth_packets.cpp" "$ROOT/src/auth/auth_opcodes.cpp" "$ROOT/src/auth/crypto.cpp" \
    "$ROOT/src/network/packet.cpp" "$ROOT/src/core/logger.cpp" -pthread -lcrypto -o "$TEST_DIR/test"
"$TEST_DIR/test" | grep -v '^\['
