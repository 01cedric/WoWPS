#!/usr/bin/env python3
"""Small real participant-MMR policy test, not host integration evidence."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix='wowps-arena-mmr-policy-') as scratch:
    executable = Path(scratch) / 'arena_mmr_policy_test'
    subprocess.run([*shlex.split(os.environ.get('CXX', 'c++')), '-std=c++20',
                    '-Wall', '-Wextra', '-Werror', '-Wpedantic', '-g1',
                    '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                    '-I' + str(root / 'include'),
                    str(root / 'tools/tests/local_arena_mmr_policy_test.cpp'),
                    '-o', str(executable)], check=True, timeout=60)
    subprocess.run([str(executable)], check=True, timeout=20)
