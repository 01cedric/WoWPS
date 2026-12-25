#!/usr/bin/env python3
"""Execute actual remote aura producer and Lua consumer bodies with bounded shims.

This is not a live Lua VM, rendered FrameXML, SDK link or hardware acceptance.
"""
import os, re, subprocess, tempfile
from pathlib import Path
root = Path(__file__).resolve().parents[2]
producer = (root/'src/game/game_handler_local.cpp').read_text()
start = producer.index('    // LAN134 remote character aura cache.')
end = producer.index('    // END LAN134 remote character aura cache.', start)
producer = producer[start:end]
source = (root/'src/addons/lua_spell_api.cpp').read_text()
bodies = []
for name, kind, params in [('classCanDispel', 'bool', r'uint8_t classId, uint8_t dispelType'),
                           ('lua_UnitAura', 'int', r'lua_State\* L, bool wantBuff')]:
    matches = list(re.finditer(r'^static '+kind+' '+name+r'\('+params+r'\) \{[\s\S]*?^\}', source, re.M))
    assert len(matches) == 1, (name, 'missing/ambiguous actual consumer')
    bodies.append(matches[0].group())
with tempfile.TemporaryDirectory(prefix='wowps-remote-aura-ui-') as directory:
    temp = Path(directory)
    (temp/'actual_remote_aura_producer.inc').write_text(producer)
    (temp/'actual_remote_aura_consumer.inc').write_text('\n\n'.join(bodies))
    flags = ['-fsanitize=address,undefined', '-fno-omit-frame-pointer'] if os.getenv('SANITIZE') == '1' else []
    exe = temp/'remote-aura-ui'
    subprocess.run([os.getenv('CXX','c++'),'-std=c++20','-O0','-g',*flags,
                    '-I'+str(root/'include'),'-I'+str(temp),
                    str(root/'tools/tests/local_remote_aura_ui_test.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
