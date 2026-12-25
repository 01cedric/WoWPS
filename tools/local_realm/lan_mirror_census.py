#!/usr/bin/env python3
"""P20 LAN mirror census: for every server-to-client row of the protocol census (tools/tests/fixtures/PROTOCOL_CENSUS_REPORT.json - the
AzerothCore 4e80596 SMSG_/MSG_ opcodes this client receives on the external-realm path), which LAN message carries the
same state from the LAN host to a guest, and whether the guest's client turns it into the same event.

What "carried" means here: the LAN parity of a guest with the host's own console. Host and guest run the same client
presentation over a LocalRealm view (game_handler_local.cpp, application_local_*.cpp, the local paths of the handlers);
the host reads its authority, a guest reads what the LAN messages put into its LocalRealm. So a row is carried when
  * the message is in local_realm.cpp's kLanMessageMirror table with that opcode (the Message -> opcode mapping kept
    beside the writers and readers),
  * local_realm.cpp sends the message (a `send(Message::X` writer) and the guest dispatches it (`type == Message::X`),
  * every consumer token the row names (the LocalRealm accessor / presenter the client reads it through) appears in the
    client sources outside local_realm.cpp.
How faithfully that shared presentation reproduces the reference client's event is the protocol and package censuses'
business, not this one's. An opcode the table marks "~" is carried in part (PARTIAL below says what is missing) and counts
half. A row no message carries is a gap - unless it is listed in NOT_APPLICABLE: state that never crosses from host to
guest because the LAN topology has no such thing (the logon server, Warden, account data, ...) or because the guest
answers it from its own content copy, which the host requires to match (Hello's content fingerprint, Reject reason 5).
Each such entry names its evidence in this repository; the census re-checks that the cited token is still there.

Per class: score = (carried + 0.5 x partial) / applicable rows; share = plain mean over the classes with applicable rows.
Round-trip evidence: the tools/tests sources naming Message::X (listed per message, not scored).
Field checks (FIELDS): the trade, duel, ready check and quest sharing rows list each reference packet field with the LAN
writer that carries it; a field missing on the LAN only (not on the host's console as well) makes the row partial.
"""
import argparse
import json
import re
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DOCS = ROOT / 'tools/tests/fixtures'
REALM = ROOT / 'src/game/local_realm.cpp'
# local_realm.cpp and the authority parts it includes (mail, stable, LFG, calendar).
REALM_PARTS = [REALM] + sorted((ROOT / 'src/game').glob('local_*_authority.inc'))
CLIENT_DIRS = [ROOT / 'src/game', ROOT / 'src/core', ROOT / 'src/ui', ROOT / 'src/addons', ROOT / 'include/game']

# Rows that never cross from host to guest: (kind, file, token that must still be there, note).
LAN = ('lanTransport', 'src/game/local_realm.cpp')
CONTENT = ('localContent', 'src/game/local_realm.cpp', 'networkContentFingerprint',
           'the guest answers it from its own content copy; Hello carries the content fingerprint and the host rejects a '
           'different one (Reject reason 5, "LAN world content differs")')
NOT_APPLICABLE = {
    'LOGON:AUTH_LOGON_CHALLENGE': ('lanTransport', 'include/game/lan_discovery.hpp', 'readQuery',
                                   'no logon server: a guest finds the host by LAN discovery and joins with Hello'),
    'LOGON:AUTH_LOGON_PROOF': ('lanTransport', 'include/game/lan_discovery.hpp', 'readQuery', 'no logon server (LAN discovery)'),
    'LOGON:AUTH_RECONNECT_CHALLENGE': ('lanTransport', 'src/game/local_realm.cpp', 'beginReconnect',
                                       'no logon server: a lost session reconnects with Hello inside ReconnectWindow'),
    'LOGON:AUTH_RECONNECT_PROOF': ('lanTransport', 'src/game/local_realm.cpp', 'beginReconnect', 'no logon server (LAN reconnect)'),
    'LOGON:REALM_LIST': ('lanTransport', 'include/game/lan_discovery.hpp', 'readReply',
                         'the realm list is the LAN discovery reply (lan::Advertisement)'),
    'SMSG_AUTH_CHALLENGE': ('lanTransport', 'src/game/local_realm.cpp', 'joinNonce',
                            'the world session\'s seed: a LAN join is keyed by the Hello nonce and the session token instead'),
    'SMSG_WARDEN_DATA': ('lanTransport', 'src/game/local_realm.cpp', 'WireMagic',
                         'Warden scans the client for a remote server; the LAN wire is the host\'s own typed protocol'),
    'SMSG_ADDON_INFO': ('lanTransport', 'src/game/local_realm.cpp', 'WireMagic',
                        'the addon list is the console\'s own; nothing of it is realm state'),
    'SMSG_CLIENTCACHE_VERSION': ('lanTransport', 'src/game/local_realm.cpp', 'networkContentFingerprint',
                                 'the cache version is replaced by the content fingerprint check at the join'),
    'SMSG_REALM_SPLIT': ('lanTransport', 'include/game/lan_discovery.hpp', 'readReply', 'one LAN realm, never split'),
    'SMSG_PONG': ('lanTransport', 'src/game/local_realm.cpp', 'PeerTimeout',
                  'latency probe of the world socket; the LAN session keeps itself alive with its own timeouts'),
    'SMSG_TIME_SYNC_REQ': ('lanTransport', 'src/game/local_realm.cpp', 'Message::Clock',
                           'the client clock sync; the LAN Clock message synchronizes the day and transport clocks'),
    'SMSG_ACCOUNT_DATA_TIMES': ('lanTransport', 'src/game/local_realm.cpp', 'identity',
                                'account data (macros, key bindings, layout) stay on each console\'s own profile'),
    'SMSG_UPDATE_ACCOUNT_DATA': ('lanTransport', 'src/game/local_realm.cpp', 'identity', 'account data stay on the console'),
    'SMSG_UPDATE_ACCOUNT_DATA_COMPLETE': ('lanTransport', 'src/game/local_realm.cpp', 'identity', 'account data stay on the console'),
    'SMSG_TUTORIAL_FLAGS': ('lanTransport', 'src/game/local_realm.cpp', 'identity', 'the tutorials seen are the console\'s profile'),
    'SMSG_ACTION_BUTTONS': ('consoleProfile', 'src/game/game_handler.cpp', 'loadCharacterConfig',
                            'the action bars are kept in each console\'s character config (GameHandler::loadCharacterConfig / '
                            'saveCharacterConfig); in local and LAN play no realm state holds them, so nothing crosses'),
    'SMSG_WHOIS': ('gmOnly', 'tools/tests/fixtures/PROTOCOL_CENSUS_REPORT.json', 'CMSG_WHOIS',
                   'the answer to the GM-only CMSG_WHOIS (protocol census: not applicable, RBAC_PERM_OPCODE_WHOIS)'),
    'SMSG_PLAY_TIME_WARNING': ('realmConfigOff', 'src/game/local_realm.cpp', 'CAIS.Enable',
                               'WorldSession::CheckPlayedTimeLimit runs only on a CAIS realm (IsAffectedByCAIS: CAIS.Enable, 0 in '
                               'worldserver.conf.dist); the anti-addiction timer is no LAN realm\'s'),
    'SMSG_PROPOSE_LEVEL_GRANT': ('noAccount', 'src/game/local_realm.cpp', 'account.recruiter',
                                 'CMSG_GRANT_LEVEL needs grantable levels, which only a recruited account earns (Player::GiveLevel '
                                 'under GetRecruiterId(), the auth database\'s account.recruiter); LAN characters have no account'),
    'SMSG_REFER_A_FRIEND_FAILURE': ('noAccount', 'src/game/local_realm.cpp', 'account.recruiter',
                                    'the refusals of CMSG_GRANT_LEVEL, which the client offers only with the recruit flag a LAN '
                                    'character never has (no account, no recruiter)'),
    'SMSG_GMRESPONSE_RECEIVED': ('noGm', 'src/game/local_ticket_authority.inc', 'SMSG_GMRESPONSE_RECEIVED never arises',
                                 'a GM\'s answer to a ticket (GmTicket::SendResponse after .ticket response / complete); no LAN '
                                 'character holds a GM account, so the queue (TicketPacket) never has a completed ticket'),
    'SMSG_SPLINE_SET_TURN_RATE': ('acNeverSends', 'src/game/local_realm.cpp', 'SMSG_SPLINE_SET_TURN_RATE never arises',
                                  'Unit::SetSpeed(MOVE_TURN_RATE) of a unit no client controls has no caller in AzerothCore 4e80596 '
                                  '(Unit::UpdateSpeed refuses the type, Vehicle.cpp\'s calls are commented out, the SET_MOVEMENT_SPEED '
                                  'rows name walk and run only)'),
    'SMSG_SPLINE_SET_PITCH_RATE': ('acNeverSends', 'src/game/local_realm.cpp', 'SMSG_SPLINE_SET_TURN_RATE never arises',
                                   'as SMSG_SPLINE_SET_TURN_RATE: no Unit::SetSpeed(MOVE_PITCH_RATE) caller in AzerothCore 4e80596'),
    'MSG_MOVE_TIME_SKIPPED': ('lanTransport', 'src/game/game_handler.cpp', 'no socket in local mode',
                              'HandleMoveTimeSkippedOpcode relays a client\'s stalled movement clock (CMSG_MOVE_TIME_SKIPPED) so '
                              'observers shift the mover\'s last MovementInfo time; LAN positions carry no client movement clock - '
                              'the host\'s snapshots are timed by the host, and a stalled guest only stops reporting positions'),
    'SMSG_LFG_DISABLED': ('acNeverSends', 'src/game/local_lfg_authority.inc', 'SendLfgDisabled is never called',
                          'WorldSession::SendLfgDisabled is defined in LFGHandler.cpp but no AzerothCore 4e80596 code calls it, so '
                          'no realm following it ever sends SMSG_LFG_DISABLED'),
    'SMSG_ITEM_QUERY_SINGLE_RESPONSE': CONTENT, 'SMSG_ITEM_NAME_QUERY_RESPONSE': CONTENT,
    'SMSG_CREATURE_QUERY_RESPONSE': CONTENT, 'SMSG_GAMEOBJECT_QUERY_RESPONSE': CONTENT, 'SMSG_QUEST_QUERY_RESPONSE': CONTENT,
    'SMSG_PAGE_TEXT_QUERY_RESPONSE': CONTENT, 'SMSG_QUEST_POI_QUERY_RESPONSE': CONTENT,
}
# What a "~" (partial) carrier leaves out.
PARTIAL = {
    'SMSG_HIGHEST_THREAT_UPDATE': 'the viewer\'s own threat on each creature (LocalNpcThreatView), not the full threat list',
    'SMSG_THREAT_UPDATE': 'the viewer\'s own threat on each creature, not the full threat list',
    # P20 LAN270 the spell visual notices (UnitNotices).
    'SMSG_PLAY_SPELL_VISUAL': "Trainer::TeachSpell's kit 179, Player::RegenerateAll's food / drink kits 406 / 438, "
                              "SMART_ACTION_PLAY_SPELL_VISUAL and halls_of_reflection's Uther despawn kit; not the spell scripts "
                              "the realm does not run (instance_scarlet_monastery's Forgiveness / Transform Ghost, "
                              "spell_gen_food_heart_emote)",
    'SMSG_SPELLINSTAKILLLOG': "every Spell::EffectInstaKill the realm runs as one (class spells, item uses, creature casts, a "
                              "vehicle drain); not the boss ports' refused instakills dealt as damage (Burning Adrenaline, Feed, "
                              "Flash Freeze, Meltdown, ...) nor the Gift of the Harvester trap's (its caster a trigger the realm "
                              "does not spawn)",
    'MSG_QUEST_PUSH_RESULT': 'the sharer\'s immediate results (sharing, already on it, can\'t take it, log full, busy) as the '
                             'QuestPush command\'s result; not the later accepted / declined notices of each member',
}

# Field checks for the social rows (trade, duel, ready check, quest sharing): every field of the AzerothCore 4e80596 packet
# with the LAN writer statement (a regex over local_realm.cpp without comments) that carries it to the guest. A field no
# writer carries is either the host's own limit too - the host's console reads the same view, so the guest is at parity
# ('host': why) - or a LAN gap, which turns a carried row into a partial one.
W = lambda *rx: ('lan', rx)
HOST = lambda why: ('host', why)
FIELDS = {
    'SMSG_TRADE_STATUS': [  # WorldSession::SendTradeStatus
        ('status', W(r'w\.u8\(trade\?trade->state:0\)')),
        ('initiator guid (TRADE_STATUS_BEGIN_TRADE)', W(r'w\.u64\(trade->players\[side\]\)')),
        ('close result, target flag, item limit category', HOST('a refused trade step is the command\'s ActionResult line on host and guest alike')),
    ],
    'SMSG_TRADE_STATUS_EXTENDED': [  # WorldSession::SendUpdateTrade
        ('trader side', W(r'w\.u64\(trade->players\[side\]\)')), ('trade id (update counter)', W(r'w\.u32\(trade->revision\)')),
        ('money', W(r'w\.u32\(trade->money\[side\]\)')), ('enchant spell on the non-traded slot', W(r'w\.u32\(trade->enchant\[side\]\)')),
        ('slot entry', W(r'w\.u32\(item\.item\)')), ('slot count', W(r'w\.u16\(item\.count\)')),
        ('slot display id', HOST('the client resolves it from the entry in its own content copy (fingerprint-checked at the join)')),
        ('slot wrap, gift creator, enchantments, sockets, creator, charges, suffix, random property, lock, durability',
         HOST('LocalTradeItem holds entry, count and source slot; the host\'s console reads the same record')),
        ('accept state', W(r'w\.u8\(trade->accepted\[side\]\?1:0\)')),
    ],
    'SMSG_DUEL_REQUESTED': [  # Spell::EffectDuel
        ('arbiter flag guid', HOST('the realm keeps the flag as a point (LocalDuel::flagX/Y/Z), no game object on either console')),
        ('challenger guid', W(r'w\.u64\(duel->players\[side\]\)')),
    ],
    'SMSG_DUEL_COUNTDOWN': [('milliseconds', W(r'w\.u16\(uint16_t\(std::clamp\(\(duel->deadline-now\)'))],
    'SMSG_DUEL_COMPLETE': [('started', W(r'w\.u8\(duel\?duel->state:0\)'))],
    'SMSG_DUEL_WINNER': [('won / fled', W(r'w\.u8\(duel\?duel->state:0\)')), ('winner', W(r'w\.u64\(duel->winner\)')),
                         ('names', W(r'w\.name\(duel->names\[side\]\)'))],
    'SMSG_DUEL_OUTOFBOUNDS': [('the owner beyond the flag radius', W(r'duel->outSince\[size_t\(side\)\]>0\?1:0'))],
    'SMSG_DUEL_INBOUNDS': [('the owner back inside', W(r'duel->outSince\[size_t\(side\)\]>0\?1:0'))],
    'MSG_RAID_READY_CHECK': [('initiator guid', W(r'w\.u64\(check->initiator\)')),
                             ('time left', W(r'w\.u16\(uint16_t\(std::clamp\(\(check->deadline-now\)'))],
    'MSG_RAID_READY_CHECK_CONFIRM': [('member guid', W(r'w\.u64\(m\.guid\)')), ('ready', W(r'w\.u8\(m\.answer\)'))],
    'MSG_RAID_READY_CHECK_FINISHED': [('finished', W(r'w\.u8\(check\?check->state:0\)'))],
    'MSG_QUEST_PUSH_RESULT': [  # HandlePushQuestToParty / HandleQuestPushResult
        ('member guid', W(r'w\.u64\(q\.member\)')), ('accept / decline', W(r'w\.u8\(q\.message\)')),
        ('sharing outcomes (sharing, busy, log full, have quest, can\'t take)',
         HOST('the sharer\'s QuestPush command answers them in its ActionResult line, one clause per member, on host and guest alike')),
    ],
}


# Rows whose state concerns several kinds of subject; the table names each carrier's subject as "OP:subject".
BOTH = {'creatures', 'players'}
SUBJECTS = {op: BOTH for op in ('SMSG_SPELL_START', 'SMSG_SPELL_GO', 'SMSG_SPELL_FAILED_OTHER', 'MSG_CHANNEL_START',
                                'MSG_CHANNEL_UPDATE', 'SMSG_EMOTE')}
SUBJECTS.update({op: {'owner', 'players'} for op in ('SMSG_SPELL_DELAYED', 'SMSG_SPELL_FAILURE')})
SUBJECTS.update({op: {'owner', 'players', 'creatures'} for op in ('SMSG_AURA_UPDATE', 'SMSG_AURA_UPDATE_ALL')})


def strip_comments(txt):
    return re.sub(r'//[^\n]*|/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), txt, flags=re.S)


def parse_mirror(realm_text):
    start = realm_text.index('constexpr LanMessageMirror kLanMessageMirror[] = {')
    end = realm_text.index('};', start)
    body = realm_text[start:end]
    rows = []
    for m in re.finditer(r'\{Message::(\w+),((?:\s*"[^"]*")+),((?:\s*"[^"]*")+)\s*\}', body):
        ops = ''.join(re.findall(r'"([^"]*)"', m.group(2))).split()
        cons = ''.join(re.findall(r'"([^"]*)"', m.group(3))).split()
        rows.append((m.group(1), ops, cons))
    return rows


def message_enum(realm_text):
    m = re.search(r'enum class Message : uint8_t \{([^}]*)\}', realm_text)
    return [n.split('=')[0].strip() for n in strip_comments(m.group(1)).split(',') if n.strip()]


def client_text():
    parts = []
    for d in CLIENT_DIRS:
        for f in sorted(d.rglob('*')):
            if f.suffix in ('.cpp', '.hpp', '.inc', '.h') and f.resolve() not in {r.resolve() for r in REALM_PARTS}:
                parts.append(f.read_text(errors='replace'))
    return '\n'.join(parts)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--protocol', type=Path, default=DOCS / 'PROTOCOL_CENSUS_REPORT.json')
    ap.add_argument('--report', type=Path, default=DOCS / 'LAN_MIRROR_CENSUS_REPORT.json')
    ap.add_argument('--without', default='', help='comma-separated messages to count as absent (a before/after measurement)')
    a = ap.parse_args()
    protocol = json.loads(a.protocol.read_text())
    realm = REALM.read_text()
    code = strip_comments('\n'.join(f.read_text(errors='replace') for f in REALM_PARTS))
    client = client_text()
    tests = {f.name: f.read_text(errors='replace') for f in sorted((ROOT / 'tools/tests').glob('*.cpp'))}
    enum = message_enum(realm)
    mirror = parse_mirror(realm)
    without = set(filter(None, a.without.split(',')))
    problems = []
    if [m for m, _, _ in mirror] != enum:
        problems.append('kLanMessageMirror rows do not follow the Message enum')
    s2c = {n: r for n, r in protocol['rows'].items() if 's2c' in r['directions'] and 'notApplicable' not in r}
    messages = {}
    carriers = defaultdict(list)
    for name, ops, cons in mirror:
        writer = bool(re.search(r'send\(\s*Message::' + name + r'\b', code))
        reader = bool(re.search(r'type\s*[!=]=\s*Message::' + name + r'\b', code))
        missing = [c for c in cons if not re.search(r'(?<![A-Za-z0-9_])' + re.escape(c) + r'(?![A-Za-z0-9_])', client)]
        rt = [t for t, txt in tests.items() if re.search(r'Message::' + name + r'\b', txt)]
        to_guest = bool(ops) or bool(cons)
        ok = (writer and reader and not missing if to_guest else writer) and name not in without
        messages[name] = {'opcodes': ops, 'consumers': cons, 'writer': writer, 'guestReader': reader,
                          'missingConsumers': missing, 'roundTripTests': rt, 'evidence': ok,
                          'direction': 'host->guest' if to_guest else 'guest->host'}
        for op in ops:
            partial = op.startswith('~')
            op, _, subject = op.lstrip('~').partition(':')
            if bool(subject) != (op in SUBJECTS) or (subject and subject not in SUBJECTS[op]):
                problems.append(f'{name}: {op} needs one of the subjects {sorted(SUBJECTS.get(op, []))}, not "{subject}"')
            if op not in protocol['rows']:
                problems.append(f'{name}: {op} is not a protocol census row')
            elif op not in s2c:
                problems.append(f'{name}: {op} is not a counted server-to-client row')
            carriers[op].append((name, partial, subject))
    na_ok, na_rejected = {}, {}
    for op, (kind, path, token, note) in NOT_APPLICABLE.items():
        f = ROOT / path
        if op in carriers:
            na_rejected[op] = 'also listed as carried by ' + ', '.join(m for m, _, _ in carriers[op])
        elif not f.exists() or token not in f.read_text(errors='replace'):
            na_rejected[op] = f'{path} no longer names {token}'
        else:
            na_ok[op] = {'kind': kind, 'evidence': f'{path} ({token})', 'note': note}
    field_checks, field_gaps = {}, {}
    for op, fields in FIELDS.items():
        out = []
        for name, (kind, what) in fields:
            if kind == 'host':
                out.append({'field': name, 'verdict': 'hostToo', 'note': what})
            else:
                ok = all(re.search(rx, code) for rx in what)
                out.append({'field': name, 'verdict': 'carried' if ok else 'gap', 'writer': list(what)})
                if not ok:
                    field_gaps.setdefault(op, []).append(name)
        field_checks[op] = out
    rows = {}
    classes = defaultdict(lambda: {'rows': 0, 'notApplicable': 0, 'carried': 0, 'partial': 0, 'gaps': 0})
    for op, r in sorted(s2c.items()):
        c = classes[r['class']]
        c['rows'] += 1
        if op in na_ok:
            rows[op] = {'class': r['class'], 'verdict': 'notApplicable', **na_ok[op]}
            c['notApplicable'] += 1
            continue
        full = [(m, sub) for m, p, sub in carriers.get(op, []) if not p and messages[m]['evidence']]
        part = [(m, sub) for m, p, sub in carriers.get(op, []) if p and messages[m]['evidence']]
        failed = [m for m, _, _ in carriers.get(op, []) if not messages[m]['evidence']]
        uncovered = []
        if op in SUBJECTS:
            uncovered = sorted(SUBJECTS[op] - {sub for _, sub in full})
            verdict = 'carried' if not uncovered else ('partial' if full or part else 'gap')
        else:
            verdict = 'carried' if full else ('partial' if part else 'gap')
        if verdict == 'carried' and op in field_gaps:
            verdict = 'partial'
        full = [m + (':' + sub if sub else '') for m, sub in full]
        part = ['~' + m + (':' + sub if sub else '') for m, sub in part]
        c[{'carried': 'carried', 'partial': 'partial', 'gap': 'gaps'}[verdict]] += 1
        row = {'class': r['class'], 'verdict': verdict, 'messages': full + part}
        if verdict == 'partial':
            row['missing'] = ('no full carrier for: ' + ', '.join(uncovered)) if uncovered else \
                ('fields no LAN writer carries: ' + ', '.join(field_gaps[op])) if op in field_gaps else PARTIAL.get(op, 'carried in part')
        if op in field_checks:
            row['fields'] = field_checks[op]
        if failed:
            row['carrierWithoutEvidence'] = failed
        rows[op] = row
    out_classes = {}
    for cls in sorted(classes):
        c = classes[cls]
        applicable = c['rows'] - c['notApplicable']
        score = round(100.0 * (c['carried'] + 0.5 * c['partial']) / applicable, 2) if applicable else None
        out_classes[cls] = {**c, 'applicable': applicable, 'score': score}
    scored = [v['score'] for v in out_classes.values() if v['score'] is not None]
    share = round(sum(scored) / len(scored), 2) if scored else 0.0
    total_app = sum(v['applicable'] for v in out_classes.values())
    total_carried = sum(v['carried'] for v in out_classes.values())
    total_partial = sum(v['partial'] for v in out_classes.values())
    report = {
        'tool': 'tools/local_realm/lan_mirror_census.py', 'reference': 'AzerothCore 4e80596 via tools/tests/fixtures/PROTOCOL_CENSUS_REPORT.json',
        'rule': 'per class (carried + 0.5 x partial) / applicable server-to-client rows; a row is carried when a LAN message '
                'listing it in local_realm.cpp kLanMessageMirror has a writer, a guest reader and every consumer token in the '
                'client sources; share = plain mean of the classes',
        'serverToClientRows': len(s2c), 'applicable': total_app, 'carried': total_carried, 'partial': total_partial,
        'gaps': total_app - total_carried - total_partial,
        'rowShare': round(100.0 * (total_carried + 0.5 * total_partial) / total_app, 2) if total_app else 0.0,
        'share': share, 'classes': out_classes, 'problems': problems, 'fieldGaps': field_gaps,
        'notApplicableRejected': na_rejected, 'messages': messages, 'rows': rows,
    }
    a.report.write_text(json.dumps(report, indent=1) + '\n')
    print(json.dumps({k: v['score'] for k, v in out_classes.items()}))
    print('rows', len(s2c), 'applicable', total_app, 'carried', total_carried, 'partial', total_partial,
          'gaps', report['gaps'], 'rowShare', report['rowShare'], 'share', share,
          'problems', len(problems), 'naRejected', len(na_rejected))
    nf = sum(len(v) for v in field_checks.values())
    print('field checks', len(field_checks), 'rows', nf, 'fields:',
          sum(f['verdict'] == 'carried' for v in field_checks.values() for f in v), 'carried',
          sum(f['verdict'] == 'hostToo' for v in field_checks.values() for f in v), 'host-limited',
          sum(len(v) for v in field_gaps.values()), 'gaps')
    for op, names in field_gaps.items():
        print('FIELD-GAP', op, names)
    for p in problems:
        print('PROBLEM', p)
    for m, v in messages.items():
        if not v['evidence']:
            print('NO-EVIDENCE', m, 'writer' if not v['writer'] else '', 'reader' if not v['guestReader'] else '', v['missingConsumers'])


if __name__ == '__main__':
    main()
