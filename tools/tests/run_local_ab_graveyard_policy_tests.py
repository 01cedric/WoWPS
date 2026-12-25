#!/usr/bin/env python3
"""AB graveyard rule assertions; not spirit-guide/queue integration acceptance."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile
root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix='wowps-ab-graveyard-policy-') as scratch:
    executable = Path(scratch) / 'test'
    subprocess.run([*shlex.split(os.environ.get('CXX', 'c++')), '-std=c++20',
                    '-Wall', '-Wextra', '-Werror', '-Wpedantic', '-g1',
                    '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                    *shlex.split(os.environ.get('CXXFLAGS', '')),
                    '-I' + str(root / 'include'),
                    str(root / 'tools/tests/local_ab_graveyard_policy_test.cpp'),
                    '-o', str(executable)], check=True, timeout=60)
    subprocess.run([str(executable)], check=True, timeout=20)
