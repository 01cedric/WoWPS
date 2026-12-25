#!/usr/bin/env python3
"""Run the actual tick body against controlled reentrant callbacks.

This isolates scheduler lifetime/order safety, not actual proc dispatch, Lua,
original DBC data, an SDK link or PS4 hardware acceptance.
"""
import os
import re
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[2]
source = (root / 'include/game/local_human_periodic.inc').read_text()
matches = list(re.finditer(r'^bool tickHumanPeriodic\([^\n]+\)\{[\s\S]*?^\}', source, re.M))
assert len(matches) == 1, 'missing/ambiguous actual tick body'
container = (root / 'include/game/local_npc_spell_impact.inc').read_text()
begin = container.index('    struct NpcPeriodic {')
end = container.index('    /// Unit::ApplyDiminishingToDuration', begin)
with tempfile.TemporaryDirectory(prefix='wowps-periodic-callback-') as directory:
    temp = Path(directory)
    (temp / 'actual_periodic_tick.inc').write_text(matches[0].group())
    (temp / 'actual_periodic_container.inc').write_text(container[begin:end])
    flags = ['-fsanitize=address,undefined', '-fno-omit-frame-pointer'] if os.getenv('SANITIZE') == '1' else []
    exe = temp / 'periodic-callback'
    subprocess.run([os.getenv('CXX', 'c++'), '-std=c++20', '-O0', '-g', *flags,
                    '-I' + str(root / 'include'), '-I' + str(temp),
                    str(root / 'tools/tests/local_human_periodic_callback_test.cpp'),
                    '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
