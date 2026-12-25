#!/usr/bin/env python3
"""Negative controls: successful admission requires real sanitizer diagnoses."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix='wowps-sanitizer-admission-') as temporary:
    executable = Path(temporary) / 'probe'
    subprocess.run(shlex.split(os.environ.get('CXX', 'c++')) +
                   ['-std=c++20', '-O0', '-g1', '-fsanitize=address,undefined',
                    '-fno-omit-frame-pointer'] + shlex.split(os.environ.get('CXXFLAGS', '')) +
                   [str(root / 'tools/tests/asan_runtime_probe.cpp'),
                    '-o', str(executable)], check=True, timeout=60)
    environment = {**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0:halt_on_error=1',
                   'UBSAN_OPTIONS': 'halt_on_error=1'}
    for arguments, diagnosis in (([], 'ERROR: AddressSanitizer: heap-use-after-free'),
                                 (['overflow'], 'runtime error: signed integer overflow')):
        result = subprocess.run([str(executable), *arguments], env=environment,
                                capture_output=True, text=True, timeout=20)
        if result.returncode == 0 or diagnosis not in result.stderr:
            raise RuntimeError('Sanitizer negative control failed: ' + diagnosis +
                               '\n' + result.stdout + result.stderr)
    print('PASS sanitizer admission: actual ASan use-after-free and UBSan signed-overflow diagnoses; expected failing probes, not gameplay failures')
