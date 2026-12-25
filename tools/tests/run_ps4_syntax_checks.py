#!/usr/bin/env python3
"""Check source files with the configured PS4 compiler without writing build objects."""
import argparse
from pathlib import Path
import shlex
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument('--build-dir', required=True, type=Path)
parser.add_argument('sources', nargs='+')
args = parser.parse_args()
build = args.build_dir.resolve()
for source in args.sources:
    target = 'CMakeFiles/wowee.dir/' + source + '.obj'
    commands = subprocess.check_output(['ninja', '-t', 'commands', target], cwd=build, text=True)
    command = shlex.split(commands.strip().splitlines()[-1])
    if '--target=x86_64-pc-freebsd12-elf' not in command:
        raise SystemExit('Expected the configured PS4 cross compiler')
    filtered = []
    i = 0
    while i < len(command):
        arg = command[i]
        if arg in ('-o', '-MF', '-MT', '-MQ'):
            i += 2
        elif arg in ('-MD', '-MMD', '-c', '-Winvalid-pch'):
            i += 1
        elif command[i:i+2] in (['-Xclang', '-include-pch'], ['-Xclang', '-include']):
            if command[i+2:i+3] != ['-Xclang']:
                raise SystemExit('Unexpected configured precompiled-header arguments')
            i += 4
        else:
            filtered.append(arg)
            i += 1
    filtered.append('-fsyntax-only')
    subprocess.run(filtered, cwd=build, check=True)
    print('PASS PS4 compiler syntax: ' + source, flush=True)
