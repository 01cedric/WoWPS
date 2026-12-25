#!/usr/bin/env python3
"""Serial syntax-only check of actual changed PS4 application/UI producers.

Use generated compiler arguments without shell execution or stale PCH binaries.
This is not a full link/package/hardware acceptance result.
"""
import argparse
import json
from pathlib import Path
import shlex
import subprocess


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('compile_commands', type=Path)
    args = ap.parse_args()
    targets = {'application_local_realm.cpp', 'application_local_ui.cpp', 'game_handler.cpp',
               'game_handler_local.cpp', 'game_handler_callbacks.cpp', 'lua_system_api.cpp',
               'local_framexml.cpp', 'local_realm.cpp', 'local_gameplay.cpp', 'lua_unit_api.cpp', 'lua_spell_api.cpp', 'lua_social_api.cpp', 'entity.cpp', 'update_field_table.cpp'}
    rows = json.loads(args.compile_commands.read_text())
    selected = [r for r in rows if Path(r['file']).name in targets]
    if len(selected) != len(targets) or {Path(r['file']).name for r in selected} != targets:
        raise SystemExit('missing or duplicate expected PS4 compilation units')
    for row in selected:
        original = shlex.split(row['command'])
        if Path(original[0]).name != 'clang++-18' or '--target=x86_64-pc-freebsd12-elf' not in original:
            raise SystemExit('unsupported compiler/target')
        command = []
        i = 0
        while i < len(original):
            if original[i:i+2] == ['-Xclang', '-include-pch']:
                if original[i+2] != '-Xclang':
                    raise SystemExit('unexpected PCH options')
                i += 4
            elif original[i] == '-o':
                i += 2
            elif original[i] in ('-c', '-O3'):
                i += 1
            else:
                command.append(original[i]); i += 1
        command.append('-fsyntax-only')
        print('CHECK actual PS4 SDK syntax ' + row['file'], flush=True)
        subprocess.run(command, cwd=row['directory'], check=True, timeout=300)
        print('PASS actual PS4 SDK syntax ' + Path(row['file']).name, flush=True)


if __name__ == '__main__':
    main()
