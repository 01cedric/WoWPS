#!/usr/bin/env python3
"""4.1874 P20 protocol census: the WotLK 3.3.5a (build 12340) opcodes AzerothCore 4e80596 handles or sends,
measured against what this client carries on the external-realm wire path.

AzerothCore side (all mechanical, from the checkout given with --azerothcore):
  * Opcodes.h          - every opcode name and its wire value.
  * Opcodes.cpp        - client opcodes AC really handles: a DEFINE_HANDLER row whose status is not NEVER/UNHANDLED
                         and whose handler is not Handle_NULL / Handle_ServerSide / Handle_EarlyProccess.
  * src/server/**      - server opcodes AC really sends: every SMSG_/MSG_ name used outside the Protocol directory.
Client side (this repository):
  * Data/expansions/wotlk/opcodes.json - the wire values the client uses; each must equal AC's value.
  * receive: an SMSG_/MSG_ name registered in a dispatch table (`table[Opcode::X] =`, `dispatchTable_[Opcode::X] =`,
    `registerHandler(Opcode::X`, `for (auto op : {...}) table[op] =`). A registration whose body only skips or
    ignores the packet (`packet.skipAll()`, empty lambda, registerSkipHandler) counts as "ignored", not handled.
  * send: a CMSG_/MSG_ name the client builds (`Opcode::X` referenced in src/ outside the opcode tables).
  * layout evidence: the opcode name appears in a tools/tests source that states it checks against AzerothCore.
    This is the only field-layout evidence counted; handling without such a test is not a layout verdict.

Each opcode is put in one of ten classes (AC handler/caller file first, name keywords second).
Per class: handled = carried in the direction(s) AC uses it, with the correct wire value.
Class score = 0.5 x handled share + 0.5 x layout-evidence share (both over the class's opcodes).
Package share = plain mean of the ten class scores.
4.1921 not applicable: an opcode that cannot count against this client is listed under "notApplicable" with its
evidence and left out of its class's denominator - never dropped silently. Two kinds, each re-checked on every run
against the AzerothCore checkout (an entry whose check fails is counted as usual and listed under
"notApplicableRejected"):
  * acNeverSends   - a server opcode with no live writer: every mention outside Opcodes.h/.cpp is a comment or inside
                     a block comment (the cited file:line is one of them).
  * gmOnly         - a client opcode AzerothCore serves only to a GM or as a cheat: the cited handler line carries the
                     permission check (or the handler's own "not expected" refusal).
  * localeOnly     - 4.1925 the Russian client's declined names: AzerothCore turns the feature on only for a Russian
                     realm zone (the cited config line) and the enUS / deDE interface has no declension frame at all.
  * acHandlerNoop  - 4.1967 a client opcode whose AzerothCore handler does nothing: Opcodes.cpp still routes it to the
                     cited WorldSession handler and its body, with comments, LOG_* calls and read_skip<> removed, is
                     empty - sending it or not changes nothing on the realm.
The LAN host/guest path is not a WoW-opcode path (it uses the realm's own typed UDP messages, local_realm.cpp
Message::*); it is out of scope of this census and measured by its companion, tools/local_realm/lan_mirror_census.py
(tools/tests/fixtures/LAN_MIRROR_CENSUS_REPORT.json: which LAN message carries each server-to-client row below to a guest).
"""
import argparse
import json
import re
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DOCS = ROOT / 'tools/tests/fixtures'

# 4.1921 opcodes that cannot count against this client (see the module docstring); the citation is AzerothCore
# 4e80596, re-verified on every run by verify_not_applicable().
NOT_APPLICABLE = {
    'SMSG_PET_GUIDS': ('acNeverSends', 'src/server/game/Entities/Player/Player.cpp:11802',
                       'named only in a comment listing the packets Player::SendInitialPacketsBeforeAddToMap does not send'),
    'SMSG_CALENDAR_EVENT_INVITE_NOTES': ('acNeverSends', 'src/server/game/Handlers/CalendarHandler.cpp:21',
                                         'only in the file header\'s packet list; CalendarMgr never writes it'),
    'SMSG_CALENDAR_EVENT_INVITE_NOTES_ALERT': ('acNeverSends', 'src/server/game/Handlers/CalendarHandler.cpp:23',
                                               'only in the file header\'s packet list'),
    'SMSG_CALENDAR_EVENT_INVITE_STATUS_ALERT': ('acNeverSends', 'src/server/game/Handlers/CalendarHandler.cpp:24',
                                                'only in the file header\'s packet list'),
    'SMSG_FEIGN_DEATH_RESISTED': ('acNeverSends', 'src/server/game/Spells/Auras/SpellAuraEffects.cpp:2949',
                                  'both writers (2949, 3034) are inside block comments'),
    'SMSG_CLEAR_FAR_SIGHT_IMMEDIATE': ('acNeverSends', 'src/server/game/Entities/Player/Player.cpp:13508',
                                       'the only writer is commented out'),
    'CMSG_WHOIS': ('gmOnly', 'src/server/game/Handlers/MiscHandler.cpp:1087', 'RBAC_PERM_OPCODE_WHOIS'),
    'CMSG_WORLD_TELEPORT': ('gmOnly', 'src/server/game/Handlers/MiscHandler.cpp:1075', 'RBAC_PERM_OPCODE_WORLD_TELEPORT'),
    'CMSG_SET_FACTION_CHEAT': ('gmOnly', 'src/server/game/Handlers/CharacterHandler.cpp:1306',
                               'a cheat opcode: the handler logs "not expected call" and only resends the reputations'),
    'CMSG_SET_PLAYER_DECLINED_NAMES': ('localeOnly', 'src/server/game/World/WorldConfig.cpp:425',
                                       'DeclinedNames defaults on only for REALM_ZONE_RUSSIAN; the 3.3.5a client sends '
                                       'it from the Russian character screen\'s declension frame, absent from enUS/deDE'),
    'SMSG_SET_PLAYER_DECLINED_NAMES_RESULT': ('localeOnly', 'src/server/game/World/WorldConfig.cpp:425',
                                              'only the answer to CMSG_SET_PLAYER_DECLINED_NAMES'),
    # 4.1967 acHandlerNoop: AzerothCore's handler for the client opcode does nothing - its body, with comments, LOG_*
    # calls and read_skip<> taken out, is empty - so whether the client sends it changes nothing on the realm. The
    # citation is the handler's definition line; verify_not_applicable re-reads the body on every run.
    'CMSG_PLAYER_LOGOUT': ('acHandlerNoop', 'src/server/game/Handlers/MiscHandler.cpp:476',
                           'HandlePlayerLogoutOpcode has an empty body (logout goes through CMSG_LOGOUT_REQUEST)'),
    'CMSG_QUESTGIVER_QUEST_AUTOLAUNCH': ('acHandlerNoop', 'src/server/game/Handlers/QuestHandler.cpp:525',
                                         'HandleQuestgiverQuestAutoLaunch has an empty body'),
    'CMSG_CHANNEL_VOICE_ON': ('acHandlerNoop', 'src/server/game/Handlers/VoiceChatHandler.cpp:31',
                              'HandleChannelVoiceOnOpcode only logs (voice chat is not served)'),
    'CMSG_SET_ACTIVE_VOICE_CHANNEL': ('acHandlerNoop', 'src/server/game/Handlers/VoiceChatHandler.cpp:37',
                                      'HandleSetActiveVoiceChannel logs and skips its uint32 and string'),
    'CMSG_CANCEL_GROWTH_AURA': ('acHandlerNoop', 'src/server/game/Handlers/SpellHandler.cpp:640',
                                'HandleCancelGrowthAuraOpcode has an empty body'),
    'CMSG_STABLE_REVIVE_PET': ('acHandlerNoop', 'src/server/game/Handlers/NPCHandler.cpp:641',
                               'HandleStableRevivePet only logs "Not implemented"'),
}
NA_CHECK_TOKEN = {'CMSG_WHOIS': 'RBAC_PERM_OPCODE_WHOIS', 'CMSG_WORLD_TELEPORT': 'RBAC_PERM_OPCODE_WORLD_TELEPORT',
                  'CMSG_SET_FACTION_CHEAT': 'not expected call',
                  'CMSG_SET_PLAYER_DECLINED_NAMES': 'REALM_ZONE_RUSSIAN',
                  'SMSG_SET_PLAYER_DECLINED_NAMES_RESULT': 'REALM_ZONE_RUSSIAN'}


def strip_code(txt):
    """C++ source with comments, string and character literals blanked (newlines kept, so line numbers hold)."""
    return re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'',
                  lambda m: re.sub(r'[^\n]', ' ', m.group(0)), txt, flags=re.S)


def verify_not_applicable(ac: Path):
    """The entries whose evidence still holds in this checkout, and those whose evidence failed (with why)."""
    ok, rejected = {}, {}
    sources = [p for p in (ac / 'src/server').rglob('*') if p.suffix in ('.cpp', '.h') and p.name not in ('Opcodes.cpp', 'Opcodes.h')]
    texts = {}
    for name, (kind, cite, note) in NOT_APPLICABLE.items():
        path, line = cite.rsplit(':', 1)
        f = ac / path
        try:
            lines = f.read_text(errors='replace').splitlines()
        except OSError:
            rejected[name] = 'cited file missing'; continue
        cited = lines[int(line) - 1] if int(line) <= len(lines) else ''
        if kind in ('gmOnly', 'localeOnly'):
            if NA_CHECK_TOKEN[name] not in cited:
                rejected[name] = 'cited line no longer carries ' + NA_CHECK_TOKEN[name]; continue
        elif kind == 'acHandlerNoop':
            m = re.match(r'void WorldSession::(\w+)\(', cited.strip())
            if not m:
                rejected[name] = 'cited line is not a WorldSession handler definition'; continue
            opcodes_cpp = (ac / 'src/server/game/Server/Protocol/Opcodes.cpp').read_text(errors='replace')
            if not re.search(r'\b' + name + r'\b[^\n]*&WorldSession::' + m.group(1) + r'\b', opcodes_cpp):
                rejected[name] = 'Opcodes.cpp no longer routes it to ' + m.group(1); continue
            k = int(line)
            while k < len(lines) and '{' not in lines[k - 1]:
                k += 1
            depth, body = 0, []
            for code in lines[k - 1:]:
                depth += code.count('{') - code.count('}')
                body.append(code)
                if depth <= 0:
                    break
            text = '\n'.join(body)
            text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
            text = re.sub(r'//[^\n]*', '', text)
            text = re.sub(r'LOG_\w+\s*\((?:[^()]|\([^()]*\))*\)\s*;', '', text)
            text = re.sub(r'\w+\.read_skip<[^>]*>\(\)\s*;', '', text)
            inner = text[text.find('{') + 1:text.rfind('}')]
            if inner.strip():
                rejected[name] = 'the handler body does something: ' + ' '.join(inner.split())[:80]; continue
            ok[name] = {'kind': kind, 'citation': 'AzerothCore 4e80596 ' + cite, 'note': note}
            continue
        else:
            if name not in cited:
                rejected[name] = 'cited line does not name the opcode'; continue
            live = []
            for p in sources:
                t = texts.get(p)
                if t is None:
                    raw = p.read_text(errors='replace')
                    t = texts[p] = (raw, re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), raw, flags=re.S))
                raw, stripped = t
                if name not in raw:
                    continue
                for i, code in enumerate(stripped.splitlines(), 1):
                    if re.search(r'\b' + name + r'\b', code.split('//', 1)[0]):
                        live.append(f'{p.relative_to(ac)}:{i}')
            if live:
                rejected[name] = 'live writer at ' + ', '.join(live[:3]); continue
        ok[name] = {'kind': kind, 'citation': 'AzerothCore 4e80596 ' + cite, 'note': note}
    return ok, rejected


CLASSES = ['auth_character', 'world_session', 'movement', 'combat_spells', 'chat_social_guild',
           'items_loot_trade_mail_auction', 'quests_gossip', 'groups_lfg_instances', 'pvp_arena', 'misc',
           'logon_server']

FILE_CLASS = {
    'AuthHandler': 'auth_character', 'CharacterHandler': 'auth_character', 'AddonHandler': 'auth_character',
    'MiscHandler': 'world_session', 'QueryHandler': 'world_session', 'WorldSession': 'world_session',
    'MovementHandler': 'movement', 'TaxiHandler': 'movement', 'VehicleHandler': 'movement',
    'CombatHandler': 'combat_spells', 'SpellHandler': 'combat_spells', 'PetHandler': 'combat_spells',
    'SkillHandler': 'combat_spells', 'DuelHandler': 'pvp_arena',
    'ChatHandler': 'chat_social_guild', 'ChannelHandler': 'chat_social_guild', 'GuildHandler': 'chat_social_guild',
    'Socialhandler': 'chat_social_guild', 'PetitionsHandler': 'chat_social_guild', 'VoiceChatHandler': 'chat_social_guild',
    'ItemHandler': 'items_loot_trade_mail_auction', 'LootHandler': 'items_loot_trade_mail_auction',
    'TradeHandler': 'items_loot_trade_mail_auction', 'MailHandler': 'items_loot_trade_mail_auction',
    'AuctionHouseHandler': 'items_loot_trade_mail_auction', 'BankHandler': 'items_loot_trade_mail_auction',
    'QuestHandler': 'quests_gossip', 'NPCHandler': 'quests_gossip',
    'GroupHandler': 'groups_lfg_instances', 'LFGHandler': 'groups_lfg_instances',
    'BattleGroundHandler': 'pvp_arena', 'ArenaTeamHandler': 'pvp_arena',
    'CalendarHandler': 'misc', 'TicketHandler': 'misc', 'ReferAFriendHandler': 'misc',
}
DIR_CLASS = [
    ('Battlegrounds', 'pvp_arena'), ('Battlefield', 'pvp_arena'), ('OutdoorPvP', 'pvp_arena'), ('ArenaTeam', 'pvp_arena'),
    ('DungeonFinding', 'groups_lfg_instances'), ('Groups', 'groups_lfg_instances'), ('Instances', 'groups_lfg_instances'),
    ('Spells', 'combat_spells'), ('Combat', 'combat_spells'),
    ('Movement', 'movement'), ('Chat', 'chat_social_guild'), ('Guilds', 'chat_social_guild'), ('Social', 'chat_social_guild'),
    ('Loot', 'items_loot_trade_mail_auction'), ('Mails', 'items_loot_trade_mail_auction'),
    ('AuctionHouse', 'items_loot_trade_mail_auction'), ('Achievements', 'misc'), ('Calendar', 'misc'),
    ('Quests', 'quests_gossip'), ('Gossip', 'quests_gossip'),
]
NAME_CLASS = [
    (r'AUTH|CHAR_|CHARACTER|REALM|ADDON|ACCOUNT_DATA|PLAYER_LOGIN|LOGOUT|ENUM|CLIENTCACHE|TUTORIAL|CUSTOMIZE|RACE_CHANGE|FACTION_CHANGE|DECLINED_NAME', 'auth_character'),
    (r'MOVE|SPLINE|TAXI|TELEPORT|TRANSFER|VEHICLE|MONSTER_MOVE|FLIGHT|STANDSTATE|CONTROL_VEHICLE', 'movement'),
    (r'ARENA|BATTLEGROUND|BATTLEFIELD|BFMGR|PVP|HONOR|DUEL|WORLD_STATE|AREA_SPIRIT', 'pvp_arena'),
    (r'LFG|LFD|GROUP|PARTY|RAID|INSTANCE|DUNGEON|LOOT_ROLL|LOOT_MASTER|READY_CHECK', 'groups_lfg_instances'),
    (r'QUEST|GOSSIP|NPC_TEXT|TRAINER|PAGE_TEXT|BINDER|SPIRIT_HEALER|TABARD', 'quests_gossip'),
    (r'ITEM|LOOT|TRADE|MAIL|AUCTION|BANK|BUY|SELL|VENDOR|INVENTORY|EQUIP|BAG|ENCHANT|SOCKET|REPAIR|MONEY|STABLE|GUILD_BANK', 'items_loot_trade_mail_auction'),
    (r'CHAT|CHANNEL|GUILD|FRIEND|IGNORE|CONTACT|PETITION|WHO|EMOTE|TEXT_EMOTE|VOICE|MESSAGE|MOTD|NOTIFICATION|SOCIAL', 'chat_social_guild'),
    (r'SPELL|AURA|ATTACK|CAST|PET_|COOLDOWN|TOTEM|DAMAGE|HEAL|ENVIRONMENTAL|COMBAT|THREAT|TALENT|GLYPH|RUNE|POWER|PERIODIC|DISPEL|KILL|SKILL|PROC', 'combat_spells'),
    (r'ACHIEVEMENT|CRITERIA|CALENDAR|GMTICKET|GM_|TICKET|REFER|BUG|SURVEY|EQUIPMENT_SET', 'misc'),
]


def classify(name, file_hint):
    if file_hint:
        stem = Path(file_hint).stem
        if stem in FILE_CLASS:
            return FILE_CLASS[stem]
        for part, cls in DIR_CLASS:
            if '/' + part + '/' in file_hint:
                return cls
    for rx, cls in NAME_CLASS:
        if re.search(rx, name):
            return cls
    return 'world_session'


def ac_side(ac):
    proto = ac / 'src/server/game/Server/Protocol'
    values = {}
    for m in re.finditer(r'^\s*((?:CMSG|SMSG|MSG|UMSG)_\w+)\s*=\s*(0x[0-9A-Fa-f]+)', (proto / 'Opcodes.h').read_text(), re.M):
        values[m.group(1)] = int(m.group(2), 16)
    handled = {}
    for m in re.finditer(r'DEFINE_HANDLER\((\w+),\s*(STATUS_\w+),\s*\w+,\s*&WorldSession::(\w+)\s*\)', (proto / 'Opcodes.cpp').read_text()):
        name, status, fn = m.groups()
        if status in ('STATUS_NEVER', 'STATUS_UNHANDLED') or fn in ('Handle_NULL', 'Handle_ServerSide', 'Handle_EarlyProccess', 'Handle_Deprecated'):
            continue
        handled[name] = fn
    # where each handler function is defined
    fn_file = {}
    for f in (ac / 'src/server').rglob('*.cpp'):
        txt = f.read_text(errors='replace')
        for m in re.finditer(r'void\s+WorldSession::(\w+)\s*\(', txt):
            fn_file.setdefault(m.group(1), str(f.relative_to(ac)))
    # server opcodes AC sends: names used outside Protocol
    sent = Counter()
    sent_file = {}
    tok = re.compile(r'\b((?:SMSG|MSG)_[A-Z0-9_]+)\b')
    for f in (ac / 'src/server').rglob('*'):
        if f.suffix not in ('.cpp', '.h') or 'Server/Protocol' in str(f):
            continue
        # 4.1968 code only: comments and string literals taken out first, so a LOG_* text naming an opcode
        # ("WORLD: got MSG_MOVE_WORLDPORT_ACK.") or a comment is not counted as AzerothCore sending it.
        txt = strip_code(f.read_text(errors='replace'))
        for m in tok.finditer(txt):
            n = m.group(1)
            if n in values:
                sent[n] += 1
                sent_file.setdefault(n, Counter())[str(f.relative_to(ac))] += 1
    client_sends = {n: fn_file.get(fn, '') for n, fn in handled.items() if n.startswith(('CMSG_', 'MSG_'))}
    server_sends = {n: sent_file[n].most_common(1)[0][0] for n in sent if n.startswith(('SMSG_', 'MSG_'))}
    # 4.1968 the movement relay sends by variable, not by name: WorldSession::HandleMovementOpcodes re-sends the
    # received opcode to the mover's observers (`WorldPacket data(opcode, ...)` + SendMessageToSet), so every MSG_
    # routed to it is also a server opcode - checked against the handler's code, not assumed.
    mh = ac / 'src/server/game/Handlers/MovementHandler.cpp'
    if re.search(r'WorldPacket data\(opcode, recvData\.size\(\)\);\s*WriteMovementInfo\(&data, &movementInfo\);\s*'
                 r'mover->SendMessageToSet\(&data', strip_code(mh.read_text(errors='replace'))):
        for n, fn in handled.items():
            if fn == 'HandleMovementOpcodes' and n.startswith('MSG_'):
                server_sends.setdefault(n, str(mh.relative_to(ac)))
    return values, client_sends, server_sends


def lambda_body(txt, start):
    """Return the text of the lambda/statement starting at start (after '='), up to its terminating ';' at depth 0."""
    depth = 0
    i = start
    while i < len(txt):
        c = txt[i]
        if c in '{([':
            depth += 1
        elif c in '})]':
            depth -= 1
        elif c == ';' and depth == 0:
            return txt[start:i]
        i += 1
    return txt[start:]


def is_ignore(body):
    b = re.sub(r'//[^\n]*|/\*.*?\*/', '', body, flags=re.S)
    inner = b[b.find('{') + 1:b.rfind('}')] if '{' in b else b
    inner = re.sub(r'\s+', '', inner)
    return inner in ('', 'packet.skipAll();', '(void)packet;', 'packet.skipAll();return;')


def client_side():
    js = {k: int(v, 16) for k, v in json.loads((ROOT / 'Data/expansions/wotlk/opcodes.json').read_text()).items()}
    recv = {}
    reg = re.compile(r'(?:\btable|\bdispatchTable_)\[(Opcode::\w+|op)\]\s*=')
    loop = re.compile(r'for\s*\(\s*auto\s+op\s*:\s*\{([^}]*)\}\s*\)')
    files = list((ROOT / 'src').rglob('*.cpp'))
    for f in files:
        txt = f.read_text(errors='replace')
        loops = [(m.start(), re.findall(r'Opcode::(\w+)', m.group(1))) for m in loop.finditer(txt)]
        for m in reg.finditer(txt):
            body = lambda_body(txt, m.end())
            kind = 'ignored' if is_ignore(body) else 'handled'
            key = m.group(1)
            names = []
            if key == 'op':
                prev = [l for l in loops if l[0] < m.start()]
                if prev:
                    names = prev[-1][1]
            else:
                names = [key.split('::', 1)[1]]
            for n in names:
                if recv.get(n) != 'handled':
                    recv[n] = kind
        for m in re.finditer(r'registerSkipHandler\(Opcode::(\w+)', txt):
            recv.setdefault(m.group(1), 'ignored')
        for m in re.finditer(r'for\s*\(\s*auto\s+op\s*:\s*\{([^}]*)\}\s*\)\s*\{\s*registerSkipHandler\(op\);\s*\}', txt):
            for n in re.findall(r'Opcode::(\w+)', m.group(1)):
                recv.setdefault(n, 'ignored')
        for m in re.finditer(r'registerHandler\(Opcode::(\w+)', txt):
            recv[m.group(1)] = 'handled'
    skip_files = {'opcodes.cpp', 'opcode_table.cpp'}
    sends = set()
    for f in files:
        if f.name in skip_files:
            continue
        txt = f.read_text(errors='replace')
        for m in re.finditer(r'\b(?:Logical)?Opcode::((?:CMSG|MSG)_\w+)', txt):
            # a dispatch registration of a MSG_ is a receive, not a send
            ctx = txt[max(0, m.start() - 20):m.start()]
            if re.search(r'(table|dispatchTable_)\[\s*$', ctx):
                continue
            sends.add(m.group(1))
        # a raw wire constant (`constexpr uint16_t kCmsgDestroyItem = 0x111;`) counts as the opcode with that value
        for m in re.finditer(r'\bkCmsg\w*\s*=\s*0x([0-9A-Fa-f]+)', txt):
            v = int(m.group(1), 16)
            for n, nv in js.items():
                if nv == v and n.startswith(('CMSG_', 'MSG_')):
                    sends.add(n)
    layout = defaultdict(list)
    for f in sorted((ROOT / 'tools/tests').glob('*')):
        if f.suffix not in ('.cpp', '.py', '.sh'):
            continue
        txt = f.read_text(errors='replace')
        if 'AzerothCore' not in txt:
            continue
        for n in set(re.findall(r'\b((?:CMSG|SMSG|MSG)_[A-Z0-9_]+)\b', txt)):
            layout[n].append(f.name)
    # 4.1888 reviewed against AC in the source, strictly per opcode. A citation of AzerothCore's writer/handler
    # (a comment naming AzerothCore, its commit, AC, a WorldSession handler or a WorldPacket build) counts for an
    # opcode only when it is attached to that opcode's own code:
    #   (a) on the same line as the opcode name, or in the comment block directly above it (no code line between);
    #   (b) inside the handler registered for that opcode alone (`table[Opcode::X] = ...` body, up to its ';');
    #   (c) inside a top-level function of at most 200 lines that names the opcode (a packet builder/parser);
    #   (d) an explicit per-opcode marker `AC-layout: X`.
    # Before 4.1888 any citation within 25 lines counted, which credited neighbouring opcodes nobody checked.
    cite = re.compile(r'AzerothCore|4e80596|\bAC\b|WorldSession::Handle|BuildPacket|WorldPacket data\(')
    opre = re.compile(r'\b((?:CMSG|SMSG|MSG)_[A-Z0-9_]+)\b')
    marker = re.compile(r'AC-layout:\s*((?:CMSG|SMSG|MSG)_[A-Z0-9_]+)')
    cited = defaultdict(list)

    def comment_of(line):
        k = line.find('//')
        return line[k:] if k >= 0 else ''

    def add(n, f):
        rel = str(f.relative_to(ROOT))
        if rel not in cited[n]:
            cited[n].append(rel)

    for f in files:
        txt = f.read_text(errors='replace')
        lines = txt.split('\n')
        has_cite = [bool(cite.search(comment_of(l))) for l in lines]
        for m in marker.finditer(txt):
            add(m.group(1), f)
        if not any(has_cite):
            continue
        # (c) top-level functions: a line at column 0 ending in '{' up to the next line that is exactly '}'
        func_of = [None] * len(lines)
        i = 0
        while i < len(lines):
            l = lines[i]
            if l and not l[0].isspace() and l.rstrip().endswith('{') and not re.match(r'(namespace|struct|class|enum|union|extern)\b', l):
                j = i + 1
                while j < len(lines) and lines[j].rstrip() != '}':
                    j += 1
                if j < len(lines) and j - i <= 200:
                    for k in range(i, j + 1):
                        func_of[k] = (i, j)
                i = j + 1
                continue
            i += 1
        func_cites = {}
        for i, l in enumerate(lines):
            names = opre.findall(l)
            if not names:
                continue
            ok_line = has_cite[i]
            k = i - 1
            while not ok_line and k >= 0 and lines[k].lstrip().startswith('//'):
                ok_line = has_cite[k]
                k -= 1
            fr = func_of[i]
            ok_func = False
            if fr is not None:
                if fr not in func_cites:
                    func_cites[fr] = any(has_cite[fr[0]:fr[1] + 1])
                ok_func = func_cites[fr]
            for n in names:
                if ok_line or ok_func:
                    add(n, f)
        # (b) single-opcode handler bodies
        for m in re.finditer(r'(?:\btable|\bdispatchTable_)\[Opcode::(\w+)\]\s*=', txt):
            body = lambda_body(txt, m.end())
            if any(cite.search(comment_of(bl)) for bl in body.split('\n')):
                add(m.group(1), f)
    return js, recv, sends, layout, cited


def logon_rows(ac):
    """4.1968 the logon server, a whole protocol outside Opcodes.h: the commands AzerothCore's authserver serves
    (AuthSession::InitHandlers, apps/authserver/Server/AuthSession.cpp), each a client request answered with the same
    command. Handled = the client builds the request (src/auth: AuthOpcode::X named outside a case label) and reads the
    answer (a `case AuthOpcode::X:` in AuthHandler::handlePacket); layout evidence = a tools/tests source checking
    it against AzerothCore under AC's name."""
    src = (ac / 'src/server/apps/authserver/Server/AuthSession.cpp').read_text(errors='replace')
    served = re.findall(r'handlers\[(\w+)\]\s*=\s*\{[^}]*&AuthSession::(\w+)', src)
    auth_src = '\n'.join(f.read_text(errors='replace') for f in sorted((ROOT / 'src/auth').glob('*.cpp')))
    tests = {}
    for f in sorted((ROOT / 'tools/tests').glob('*.cpp')):
        t = f.read_text(errors='replace')
        if 'AzerothCore' in t:
            for name, _ in served:
                if re.search(r'\b' + name + r'\b', t):
                    tests.setdefault(name, []).append(f.name)
    rows = {}
    for name, fn in served:
        client = name.replace('AUTH_', '', 1)
        # built: AuthOpcode::X named outside a `case` label (a Packet constructed with it, or a builder handed it)
        builds = bool(re.search(r'(?<!case )AuthOpcode::' + client + r'\b(?!\s*:)', strip_code(auth_src)))
        reads = bool(re.search(r'case AuthOpcode::' + client + r'\s*:', auth_src))
        missing = ([] if builds else ['send']) + ([] if reads else ['receive'])
        rows['LOGON:' + name] = {'class': 'logon_server', 'directions': ['c2s', 's2c'],
                                 'acSource': 'src/server/apps/authserver/Server/AuthSession.cpp AuthSession::' + fn,
                                 'wireValue': None, 'wireValueMatches': True, 'handled': not missing, 'missing': missing,
                                 'layoutTest': tests.get(name, []), 'layoutCitedInSource': []}
    return rows


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--azerothcore', type=Path, required=True)
    p.add_argument('--report', type=Path, default=DOCS / 'PROTOCOL_CENSUS_REPORT.json')
    a = p.parse_args()
    values, client_sends, server_sends = ac_side(a.azerothcore)
    not_applicable, na_rejected = verify_not_applicable(a.azerothcore)
    js, recv, sends, layout, cited = client_side()
    rows = {}
    # 4.1968 a verified not-applicable entry stays listed even when the code-only scan no longer finds a live mention
    # (an acNeverSends opcode named only in comments is, by its own evidence, not sent).
    for n in sorted(set(client_sends) | set(server_sends) | set(not_applicable)):
        dirs = []
        if n in client_sends:
            dirs.append('c2s')
        if n in server_sends:
            dirs.append('s2c')
        if not dirs:
            dirs.append('c2s' if n.startswith('CMSG_') else 's2c')
        hint = client_sends.get(n) or server_sends.get(n)
        cls = classify(n, hint)
        wire_ok = n in js and js[n] == values.get(n)
        ok_dirs = []
        missing = []
        for d in dirs:
            if d == 'c2s':
                (ok_dirs if n in sends else missing).append('send')
            else:
                st = recv.get(n)
                (ok_dirs if st == 'handled' else missing).append('receive' + ('(ignored)' if st == 'ignored' else ''))
        handled = wire_ok and not missing
        if n in not_applicable:
            rows[n] = {'class': cls, 'directions': dirs, 'acSource': hint, 'notApplicable': not_applicable[n]}
            continue
        rows[n] = {'class': cls, 'directions': dirs, 'acSource': hint, 'wireValue': values.get(n),
                   'wireValueMatches': wire_ok, 'handled': handled, 'missing': missing,
                   'layoutTest': layout.get(n, []), 'layoutCitedInSource': cited.get(n, [])}
    rows.update(logon_rows(a.azerothcore))
    classes = {}
    for c in CLASSES:
        members = [r for r in rows.values() if r['class'] == c and 'notApplicable' not in r]
        total = len(members)
        h = sum(1 for r in members if r['handled'])
        t = sum(1 for r in members if r['handled'] and r['layoutTest'])
        l = sum(1 for r in members if r['handled'] and (r['layoutTest'] or r['layoutCitedInSource']))
        score = 100.0 * (0.5 * h / total + 0.5 * l / total) if total else 100.0
        classes[c] = {'opcodes': total, 'handled': h, 'layoutTested': t, 'layoutEvidence': l, 'score': round(score, 2)}
    share = round(sum(v['score'] for v in classes.values()) / len(classes), 2)
    counted = [r for r in rows.values() if 'notApplicable' not in r]
    handled_share = round(100.0 * sum(1 for r in counted if r['handled']) / len(counted), 2)
    report = {
        'tool': 'tools/local_realm/protocol_census.py', 'reference': 'AzerothCore 4e80596, build 12340',
        'rule': 'class score = 0.5 x handled + 0.5 x handled-with-layout-evidence (a tools/tests check against '
                'AzerothCore, or the client source citing AzerothCore\'s writer/handler attached to that opcode: same line or '
                'comment block above, its own handler body, a <=200-line function naming it, or an AC-layout marker); '
                'share = plain mean of eleven classes (4.1968: the logon server joined)',
        'opcodes': len(rows), 'counted': len(counted), 'acOpcodeValues': len(values), 'clientWireValues': len(js),
        'notApplicable': {n: r['notApplicable'] | {'class': r['class']} for n, r in sorted(rows.items()) if 'notApplicable' in r},
        'notApplicableRejected': na_rejected,
        'wireValueMismatches': sorted(n for n in js if n in values and js[n] != values[n]),
        'handledShare': handled_share, 'share': share, 'classes': classes,
        'lanNote': 'LAN host/guest uses the realm\'s own typed UDP messages (local_realm.cpp Message::*), not WoW opcodes; '
                   'measured by tools/local_realm/lan_mirror_census.py (tools/tests/fixtures/LAN_MIRROR_CENSUS_REPORT.json).',
        'rows': rows,
    }
    a.report.write_text(json.dumps(report, indent=1, sort_keys=False) + '\n')
    print(json.dumps({k: v['score'] for k, v in classes.items()}), 'handled', handled_share, 'share', share,
          'notApplicable', len(report['notApplicable']), 'rejected', len(na_rejected))


if __name__ == '__main__':
    main()
