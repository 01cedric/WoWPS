#!/usr/bin/env python3
"""4.1909 Package 19: the events the original 3.3.5a interface registers, against the events this client raises.

ui_audio_census.py leaves this out because it needs the original Interface files, which are the user's own client data
and are not in this repository. Give their directory (FrameXML and the Blizzard_* addons, extracted from the client's
interface MPQs, Interface: 30300) with --interface.

An event counts as raised when the client names it: a string literal in src/ or include/, or a CHAT_MSG_<type> the chat
handler builds from its chat-type names. Naming is not proof that every path raises it, so the list of events nobody
names is the useful output: each one is a frame the original interface waits on in vain.

Out of scope, and listed apart rather than counted: events with no 3.3.5a server behind them in AzerothCore (Battle.net
presence and conversations, voice chat, the knowledge base, billing and IGR nags, movie recording, minigames) and the
taint system's ADDON_/MACRO_ACTION_* reports.

4.1923 not applicable, with evidence and outside the denominator (listed, never dropped silently):
  noServerPacket  the event's only source is a server packet or event AzerothCore 4e80596 never sends - re-checked
                  against --azerothcore on every run (no live mention outside the cited definition lines, or the cited
                  writer line still carries the constant); without --azerothcore these stay counted as missing
  clientDrawn     the only frame registering the event is one this client hides because it draws that surface itself
                  (src/ui/framexml_takeover.cpp kSuppress) - re-checked against that table on every run
4.1944
  noHandler       the stock interface registers the event and never reads it: with Lua comments (-- and --[[ ]]) taken
                  out, its name appears in no file but inside RegisterEvent - re-checked against --interface on every run
An entry whose check fails is counted as usual and listed as rejected.

usage: framexml_event_census.py --interface DIR [--azerothcore AC] [--list]
"""
import argparse
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT_OF_SCOPE = re.compile(r'^(BN_|VOICE_|KNOWLEDGE_BASE_|MOVIE_|BILLING_|IGR_|ADDON_ACTION_|MACRO_ACTION_|MINIGAME_|'
                          r'START_MINIGAME$|PLAY_MOVIE$|ENABLE_TAXI_BENCHMARK$|DISABLE_TAXI_BENCHMARK$|WOW_MOUSE_NOT_FOUND$|'
                          r'CHANNEL_VOICE_UPDATE$|MUTELIST_UPDATE$)')
NOT_APPLICABLE = {
    'LFG_OPEN_FROM_GOSSIP': ('noServerPacket', 'SMSG_OPEN_LFG_DUNGEON_FINDER has no writer (only its Opcodes.h / '
                             'Opcodes.cpp rows)', ('noLive', 'SMSG_OPEN_LFG_DUNGEON_FINDER', [])),
    'GUILDBANK_TEXT_CHANGED': ('noServerPacket', 'guild event GE_BANK_TEXT_CHANGED is defined (Guilds/Guild.h:166) and '
                               'named (Guild.cpp:86) but never broadcast',
                               ('noLive', 'GE_BANK_TEXT_CHANGED', ['src/server/game/Guilds/Guild.h:166',
                                                                   'src/server/game/Guilds/Guild.cpp:86'])),
    'AUCTION_HOUSE_DISABLED': ('noServerPacket', 'WorldSession::SendAuctionHello always writes the enabled byte as 1 '
                               '(Handlers/AuctionHouseHandler.cpp:72)',
                               ('lineHas', 'src/server/game/Handlers/AuctionHouseHandler.cpp:72', 'uint8(1)')),
    'MINIMAP_UPDATE_ZOOM': ('clientDrawn', 'Minimap.lua registers it on Minimap, a child of MinimapCluster, which '
                            'kSuppress hides', ('suppressed', 'MinimapCluster')),
    'CLOSE_WORLD_MAP': ('clientDrawn', 'WorldMapFrame.lua registers it on WorldMapFrame, which kSuppress hides',
                        ('suppressed', 'WorldMapFrame')),
    'WORLD_MAP_NAME_UPDATE': ('clientDrawn', 'WorldMapFrame.lua registers it on WorldMapFrame, which kSuppress hides',
                              ('suppressed', 'WorldMapFrame')),
    # 4.1944 the event is the PvP rank bytes' (PLAYER_BYTES_3 byte 2, PLAYER_FIELD_BYTES byte 3), which AzerothCore names
    # and never writes - its one other mention reads a victim's rank. A chosen title is UNIT_NAME_UPDATE (4.1939).
    'PLAYER_PVP_RANK_CHANGED': ('noServerPacket', 'the PvP rank bytes are never written: PLAYER_BYTES_3_OFFSET_PVP_TITLE '
                                'only defined (Entities/Player/Player.h:515), PLAYER_FIELD_BYTES_OFFSET_LIFETIME_MAX_PVP_RANK '
                                'defined (Player.h:524) and read (Player.cpp:6319)',
                                ('noLive', ('PLAYER_BYTES_3_OFFSET_PVP_TITLE', 'PLAYER_FIELD_BYTES_OFFSET_LIFETIME_MAX_PVP_RANK'),
                                 ['src/server/game/Entities/Player/Player.h:515',
                                  'src/server/game/Entities/Player/Player.h:524',
                                  'src/server/game/Entities/Player/Player.cpp:6319'])),
    'LOCALPLAYER_PET_RENAMED': ('noHandler', 'UIParent.lua registers it and no handler reads it', ('noHandler',)),
}


def unhandled(interface, event):
    """True when, comments stripped, the event's name is only ever the argument of RegisterEvent."""
    if interface is None:
        return False
    for p in Path(interface).rglob('*'):
        if not (p.is_file() and p.suffix in ('.lua', '.xml')):
            continue
        text = p.read_text(errors='replace')
        if event not in text:
            continue
        text = re.sub(r'--\[(=*)\[.*?\]\1\]', '', text, flags=re.S)
        text = re.sub(r'--[^\n]*', '', text)
        text = REGISTER.sub('', text)
        if re.search(r'\b' + event + r'\b', text):
            return False
    return True


def verify_not_applicable(ac, interface=None):
    ok, rejected = {}, {}
    takeover = (ROOT / 'src/ui/framexml_takeover.cpp').read_text(errors='replace')
    start = takeover.find('const Suppress kSuppress[] = {')
    suppress = takeover[start:takeover.find('};', start)] if start >= 0 else ''
    sources = None
    for event, (kind, note, check) in NOT_APPLICABLE.items():
        how = check[0]
        if how == 'noHandler':
            if not unhandled(interface, event):
                rejected[event] = 'a handler reads it' if interface else 'not verified: no --interface'; continue
            ok[event] = {'kind': kind, 'evidence': note}; continue
        if how == 'suppressed':
            if not re.search(r'"[^"]*\b' + re.escape(check[1]) + r'\b[^"]*"', suppress):
                rejected[event] = check[1] + ' is no longer in kSuppress'; continue
            ok[event] = {'kind': kind, 'evidence': note}; continue
        if ac is None:
            rejected[event] = 'not verified: no --azerothcore'; continue
        if how == 'lineHas':
            path, line = check[1].rsplit(':', 1)
            lines = (ac / path).read_text(errors='replace').splitlines()
            if int(line) > len(lines) or check[2] not in lines[int(line) - 1]:
                rejected[event] = check[1] + ' no longer carries ' + check[2]; continue
            ok[event] = {'kind': kind, 'evidence': 'AzerothCore 4e80596: ' + note}; continue
        if sources is None:
            sources = []
            for p in (ac / 'src/server').rglob('*'):
                if p.suffix in ('.cpp', '.h') and p.name not in ('Opcodes.cpp', 'Opcodes.h'):
                    raw = p.read_text(errors='replace')
                    sources.append((p, raw, re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), raw, flags=re.S)))
        live = []
        tokens = check[1] if isinstance(check[1], tuple) else (check[1],)
        for p, raw, stripped in sources:
            if not any(t in raw for t in tokens):
                continue
            for i, code in enumerate(stripped.splitlines(), 1):
                where = f'{p.relative_to(ac)}:{i}'
                if any(re.search(r'\b' + t + r'\b', code.split('//', 1)[0]) for t in tokens) and where not in check[2]:
                    live.append(where)
        if live:
            rejected[event] = 'live use at ' + ', '.join(live[:3]); continue
        ok[event] = {'kind': kind, 'evidence': 'AzerothCore 4e80596: ' + note}
    return ok, rejected


REGISTER = re.compile(r'RegisterEvent\(\s*"([A-Z][A-Z_0-9]*[A-Z0-9])"\s*\)')


def registered(interface: Path):
    out = {}
    for p in interface.rglob('*'):
        if p.is_file() and p.suffix in ('.lua', '.xml'):
            for m in REGISTER.finditer(p.read_text(errors='replace')):
                out.setdefault(m.group(1), set()).add(p.relative_to(interface).parts[0])
    return out


def named():
    text = []
    for d in ('src', 'include'):
        for p in (ROOT / d).rglob('*'):
            if p.is_file() and p.suffix in ('.cpp', '.hpp', '.h', '.inc'):
                text.append(p.read_text(errors='replace'))
    src = '\n'.join(text)
    names = set(re.findall(r'"([A-Z][A-Z_0-9]+)"', src))
    # ChatHandler builds "CHAT_MSG_" + getChatTypeString(type); the type names are the quoted strings of that switch.
    chat = (ROOT / 'src/game/chat_handler.cpp').read_text(errors='replace')
    if '"CHAT_MSG_"' in chat:
        names |= {'CHAT_MSG_' + n for n in names}
    return names


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument('--interface', required=True, help='the original 3.3.5a Interface directory (FrameXML, Blizzard_*)')
    ap.add_argument('--azerothcore', type=Path, help='AzerothCore checkout, to verify the noServerPacket entries')
    ap.add_argument('--list', action='store_true', help='print every event nobody names, and the not-applicable ones')
    a = ap.parse_args()
    reg = registered(Path(a.interface))
    if not reg:
        raise SystemExit('no RegisterEvent calls found under ' + a.interface)
    have = named()
    scope = {e: f for e, f in reg.items() if not OUT_OF_SCOPE.match(e)}
    na, rejected = verify_not_applicable(a.azerothcore, a.interface)
    na = {e: v for e, v in na.items() if e in scope and e not in have}   # an event the client does raise counts as raised
    counted = {e: f for e, f in scope.items() if e not in na}
    missing = sorted(e for e in counted if e not in have)
    print(f'registered {len(reg)}; out of scope {len(reg) - len(scope)}; not applicable {len(na)}; counted {len(counted)}; '
          f'raised {len(counted) - len(missing)} ({100.0 * (len(counted) - len(missing)) / len(counted):.2f}%); '
          f'missing {len(missing)}; rejected {len(rejected)}')
    if a.list:
        for e in missing:
            print(f'  {e:40s} {" ".join(sorted(scope[e]))}')
        for e, v in sorted(na.items()):
            print(f'  n/a {e:36s} {v["kind"]}: {v["evidence"]}')
        for e, why in sorted(rejected.items()):
            print(f'  rejected {e:31s} {why}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
