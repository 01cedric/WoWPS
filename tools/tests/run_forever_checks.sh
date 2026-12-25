#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
"${CXX:-c++}" -std=c++20 -O2 -Iinclude tools/tests/forever_storage_test.cpp src/core/game_versions.cpp -o "$tmp/verify"
"$tmp/verify" "$tmp"
"${CXX:-c++}" -std=c++20 -O2 -Iinclude tools/tests/edition_character_test.cpp src/game/character.cpp src/core/game_versions.cpp -o "$tmp/roster"
"$tmp/roster"
for i in 1 2;do
    echo "int test(void){return $i;}" >"$tmp/$i.c"
    clang -target x86_64-pc-windows-msvc -g -gcodeview -c "$tmp/$i.c" -o "$tmp/$i.obj"
    lld-link /debug /entry:test /subsystem:console /nodefaultlib /out:"$tmp/$i.exe" /pdb:"$tmp/$i.pdb" "$tmp/$i.obj"
done
python3 tools/forever/check_build.py --exe "$tmp/1.exe" --pdb "$tmp/1.pdb" >"$tmp/report"
grep -q '"match": true' "$tmp/report"
python3 tools/forever/check_build.py --pdb "$tmp/1.pdb" >"$tmp/report"
grep -q '"match": null' "$tmp/report"
rc=0
python3 tools/forever/check_build.py --exe "$tmp/2.exe" --pdb "$tmp/1.pdb" >"$tmp/report" || rc=$?
[[ $rc == 1 ]] && grep -q '"match": false' "$tmp/report" || exit 1
rc=0
python3 tools/forever/check_build.py --exe "$tmp/1.c" >"$tmp/report" 2>&1 || rc=$?
[[ $rc == 2 ]]
echo 'PASS LLVM-generated pair, symbol-only, mismatched builds and malformed executable'
