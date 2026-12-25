#!/usr/bin/env python3
"""Run production owner sync, Lua 5.1 aura APIs and HUD sweep arithmetic."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
sync = (root / 'src/game/game_handler_local.cpp').read_text()
start = sync.index('            auto& list=spellHandler_->getPlayerAurasMut();')
end = sync.index('\n        }', start)
api = (root / 'src/addons/lua_spell_api.cpp').read_text()
api_start = api.index('static bool classCanDispel(')
api_end = api.index('// ---------- UnitCastingInfo', api_start)
hud = (root / 'src/ui/game_screen_hud.cpp').read_text()
sweep_start = hud.index('                    float pct = 1.0f - static_cast<float>(remainMs)')
sweep_end = hud.index('\n                    float cx =', sweep_start)
flags = ['-fsanitize=address,undefined', '-fno-omit-frame-pointer'] if os.getenv('SANITIZE') == '1' else []
with tempfile.TemporaryDirectory(prefix='wowps-aura-ui-') as temp:
    out = Path(temp)
    (out / 'owner_sync.inc').write_text(sync[start:end])
    (out / 'aura_api.inc').write_text(api[api_start:api_end])
    (out / 'hud_sweep.inc').write_text(hud[sweep_start:sweep_end])
    lua = root / 'extern/lua-5.1.5/src'
    sources = sorted(str(p) for p in lua.glob('*.c') if p.name not in ('lua.c', 'luac.c', 'print.c'))
    subprocess.run([os.getenv('CC', 'cc'), '-O0', '-g', '-w', *flags, '-c', *sources], cwd=out, check=True)
    exe = out / 'aura-ui'
    subprocess.run([os.getenv('CXX', 'c++'), '-std=c++20', '-O0', '-g', *flags,
        '-I'+str(root/'include'), '-I'+str(lua), '-I'+str(out),
        str(root/'tools/tests/aura_ui_duration_test.cpp'), *map(str, out.glob('*.o')),
        '-lm', '-ldl', '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
    # Keep the prior actual-sync identity/stack/targeting regressions in this
    # one release suite; each is freshly compiled with the same sanitizer flags.
    for script in ('aura_ui_cancel_test.py', 'aura_ui_stacks_test.py', 'aura_ui_statistics_test.py'):
        subprocess.run([sys.executable, str(root/'tools/tests'/script)], check=True)
