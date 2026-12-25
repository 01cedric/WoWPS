#!/usr/bin/env python3
"""Actual BG/Arena UI bodies and consumer calls in vendored Lua5.1.

Service/renderer facades are authored, not installed FrameXML/hardware proof.
"""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
methods = {
    'src/game/game_handler_local.cpp': ('closeLocalBattlemaster', 'getLocalBattlemasterGuid', 'openLocalBattlemaster', 'isLocalBattlemasterArena', 'refreshLocalBattlegroundQueues', 'updateLocalBattlegroundClientEvents', 'syncLocalRealmSpiritChannel', 'clearLocalRealmSpiritChannel', 'clearLocalRealmSpiritChannels', 'refreshLocalWsgWorldStates', 'updateLocalWsgWorldStateEvents', 'getWorldStates', 'getWorldState', 'getWorldStateMapId', 'getLocalWsgRemainingMs'),
    'src/game/game_handler.cpp': ('getBgQueues', 'getAvailableBgs', 'getBgScoreboard'),
    'src/game/game_handler_callbacks.cpp': ('declineBattlefield', 'acceptBattlefield', 'hasPendingBgInvite', 'joinBattlefield', 'requestBattlefieldList', 'leaveBattlefield', 'requestPvpLog', 'queryAreaSpiritHealer', 'queueAreaSpiritHeal', 'interactWithAreaSpiritHealer', 'interactWithNpc'),
}
bodies = []
for path, names in methods.items():
    source = (root / path).read_text()
    for name in names:
        matches = list(re.finditer(r'^.*GameHandler::' + name + r'\([^\n]*[\s\S]*?^\}', source, re.M))
        if len(matches) != 1:
            raise SystemExit('missing/ambiguous actual producer ' + name)
        bodies.append(matches[0].group(0))
lua_source = (root/'src/addons/lua_system_api.cpp').read_text()
consumers = []
for pattern in (r'^struct WorldStateLine \{[\s\S]*?^\};',
                r'^static std::vector<WorldStateLine> worldStateLines\([^\n]*\) \{[\s\S]*?^\}'):
    matches=list(re.finditer(pattern,lua_source,re.M))
    if len(matches)!=1:
        raise SystemExit('missing/ambiguous actual worldstate presentation helper')
    consumers.append(matches[0].group())
for name in ('lua_IsBattlefieldArena', 'lua_JoinBattlefield', 'lua_CloseBattlefield', 'lua_GetNumWorldStateUI', 'lua_GetWorldStateUIInfo'):
    matches = list(re.finditer(r'^static int '+name+r'\(lua_State\* L\) \{[\s\S]*?^\}', lua_source, re.M))
    if len(matches) != 1:
        raise SystemExit('missing/ambiguous actual Lua consumer '+name)
    consumers.append(matches[0].group())
unit_source=(root/'src/addons/lua_unit_api.cpp').read_text()
for name in ('battlefieldScoreFaction','battlefieldSortColumn','battlefieldSortDescending'):
    matches=list(re.finditer(r'^static [^\n]+ '+name+r'\(\) \{[\s\S]*?^\}',unit_source,re.M))
    if len(matches)!=1:
        raise SystemExit('missing/ambiguous actual scoreboard state helper '+name)
    consumers.append(matches[0].group())
helper_matches=list(re.finditer(r'^static std::vector<const game::BgPlayerScore\*>\nfilteredBgScores\([^\n]*\) \{[\s\S]*?^\}',unit_source,re.M))
if len(helper_matches)!=1:
    raise SystemExit('missing/ambiguous actual score filter/sort helper')
consumers.append(helper_matches[0].group())
score_consumers=('GetNumBattlefieldScores','GetBattlefieldScore','GetBattlefieldStatInfo','GetBattlefieldStatData',
                 'GetBattlefieldTeamInfo','GetBattlefieldWinner','RequestBattlefieldScoreData',
                 'SetBattlefieldScoreFaction','SortBattlefieldScoreData')
for name in score_consumers:
    matches=list(re.finditer(r'\{"'+name+r'", \[\]\(lua_State\* L\) -> int \{([\s\S]*?)^        \}\},',unit_source,re.M))
    if len(matches)!=1:
        raise SystemExit('missing/ambiguous actual score consumer '+name)
    consumers.append('static int lua_'+name+'(lua_State* L) {'+matches[0].group(1)+'\n}')
shared=(root/'include/addons/lua_api_helpers.hpp').read_text()
social_source=(root/'src/addons/lua_social_api.cpp').read_text()
for name in ('AcceptAreaSpiritHeal','CancelAreaSpiritHeal','GetAreaSpiritHealerTime'):
    matches=list(re.finditer(r'\{"'+name+r'", \[\]\(lua_State\* L\) -> int \{([\s\S]*?)\}\},',social_source))
    if len(matches)!=1:
        raise SystemExit('missing/ambiguous actual spirit consumer '+name)
    consumers.append('static int lua_'+name+'(lua_State* L) {'+matches[0].group(1)+'\n}')
for name in ('kLuaClasses','kLuaRaces','kLuaClassTokens'):
    matches=list(re.finditer(r'^inline constexpr const char\* '+name+r'\[\] = \{[\s\S]*?^\};',shared,re.M))
    if len(matches)!=1:
        raise SystemExit('missing/ambiguous actual class/race table '+name)
    consumers.insert(0,matches[0].group())
matches=list(re.finditer(r'^inline const char\* luaClassToken\([^\n]*\) \{[\s\S]*?^\}',shared,re.M))
if len(matches)!=1:
    raise SystemExit('missing/ambiguous actual class-token helper')
consumers.insert(3,matches[0].group())
with tempfile.TemporaryDirectory(prefix='wowps-bg-ui-') as directory:
    temp = Path(directory)
    (temp / 'bg_ui_producers.inc').write_text('\n\n'.join(bodies))
    (temp / 'bg_ui_lua_consumers.inc').write_text('\n\n'.join(consumers))
    flags = ['-fsanitize=address,undefined', '-fno-omit-frame-pointer'] if os.getenv('SANITIZE', '0') == '1' else []
    extra_flags = shlex.split(os.getenv('CXXFLAGS', ''))
    exe = temp / 'bg-ui'
    lua_dir=root/'extern/lua-5.1.5/src'
    # This repository vendors the29 library units only, not the interpreter,
    # compiler and print CLI units. Validate the names, not an assumed count.
    expected=set(('lapi lcode ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes '
                  'lparser lstate lstring ltable ltm lundump lvm lzio lauxlib '
                  'lbaselib ldblib liolib lmathlib loslib ltablib lstrlib loadlib linit').split())
    sources=sorted(lua_dir.glob('*.c'))
    if {p.stem for p in sources}!=expected:
        raise SystemExit('unexpected vendored Lua5.1 library source set')
    objects=[]
    for source in sources:
        obj=temp/(source.stem+'.o');objects.append(str(obj))
        subprocess.run([os.getenv('CC', 'cc'),'-std=gnu99','-O0','-g0',*flags,
                        '-DLUA_USE_POSIX','-DLUA_USE_DLOPEN','-I'+str(lua_dir),
                        '-c',str(source),'-o',str(obj)],check=True)
    subprocess.run([os.getenv('CXX', 'c++'), '-std=c++20', '-O0', '-g', '-ffunction-sections','-fdata-sections',*flags,*extra_flags,
                    '-I'+str(root/'include'), '-I'+str(temp),'-I'+str(lua_dir),
                    '-I'+str(root/'extern'),'-I'+str(root/'extern/glm'),
                    str(root/'tools/tests/local_battleground_ui_test.cpp'),
                    str(root/'src/game/local_services.cpp'),str(root/'src/game/local_gameplay.cpp'),
                    str(root/'src/game/local_melee.cpp'),str(root/'src/game/local_travel.cpp'),
                    str(root/'src/game/local_bots.cpp'),str(root/'src/game/local_world_catalog.cpp'),
                    str(root/'src/pipeline/dbc_loader.cpp'),str(root/'src/game/entity.cpp'),
                    str(root/'src/game/update_field_table.cpp'),str(root/'src/core/logger.cpp'),*objects,
                    '-Wl,--gc-sections','-pthread','-ldl','-lm','-o',str(exe)], check=True)
    env = dict(os.environ)
    env.setdefault('ASAN_OPTIONS', 'detect_leaks=0')
    env.setdefault('UBSAN_OPTIONS', 'halt_on_error=1')
    subprocess.run([str(exe),str(root/'Data/expansions/wotlk/update_fields.json')], check=True, env=env)
