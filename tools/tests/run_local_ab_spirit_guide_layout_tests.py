#!/usr/bin/env python3
"""Desired AB guide-layout rules, not NPC/queue integration acceptance."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile
root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix='wowps-ab-guide-layout-') as scratch:
    executable = Path(scratch) / 'test'
    subprocess.run([*shlex.split(os.environ.get('CXX', 'c++')), '-std=c++20',
                    '-Wall', '-Wextra', '-Werror', '-Wpedantic', '-g1',
                    '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                    '-ffunction-sections', '-fdata-sections',
                    *shlex.split(os.environ.get('CXXFLAGS', '')),
                    '-I' + str(root / 'include'),
                    str(root / 'tools/tests/local_ab_spirit_guide_layout_test.cpp'),
                    str(root / 'src/game/local_services.cpp'),
                    '-Wl,--gc-sections',
                    '-o', str(executable)], check=True, timeout=60)
    subprocess.run([str(executable)], check=True, timeout=20)
