#!/usr/bin/env python3
from pathlib import Path
import os
import subprocess
import tempfile
root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix='wowps-arena-mmr-snapshot-') as temporary:
    executable = Path(temporary) / 'test'
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-g1', '-fsanitize=address,undefined',
                    '-I' + str(root/'include'), '-I' + str(root/'extern/glm'),
                    str(root/'tools/tests/arena_matchmaking_snapshot_test.cpp'), '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
