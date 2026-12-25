#!/usr/bin/env python3
"""Dungeon Finder data (4.914).

LFGMgr::LoadLFGDungeons keeps the LFGDungeons.dbc rows of type dungeon (1),
raid (2), heroic (5) and random (6), takes the teleport point from
lfg_dungeon_template and otherwise from the map's entrance area trigger
(ObjectMgr::GetMapEntranceTrigger: the first areatrigger_teleport row whose
target is the map). LoadRewards reads lfg_dungeon_rewards ordered by dungeon
and maxLevel, and instance_encounters names the encounter that finishes a
dungeon (lastEncounterDungeon). This tool copies the four tables into
include/game/local_lfg_dungeons_generated.inc without authored values.
4.917 adds the reward quests lfg_dungeon_rewards names (quest_template: level,
RewardXPDifficulty, RewardMoney, flags, RewardItem1-4) and QuestXP.dbc, which
Quest::XPValue reads; the dbc is taken beside LFGDungeons.dbc.

    python3 tools/local_realm/generate_lfg_dungeons.py <LFGDungeons.dbc> <azerothcore checkout>

A rerun writes the same file.
"""
from __future__ import annotations
import re
import struct
import sys
from pathlib import Path

PINNED_COMMIT = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'include/game/local_lfg_dungeons_generated.inc'
KEPT_TYPES = {1, 2, 5, 6}   # LFG_TYPE_DUNGEON, RAID, HEROIC, RANDOM
LFG_FLAG_SEASONAL = 0x4


def read_dbc(path: Path):
    data = path.read_bytes()
    magic, count, fields, size, strsize = struct.unpack('<4s4I', data[:20])
    if magic != b'WDBC' or fields != 49 or size != 196:
        raise SystemExit('unexpected LFGDungeons.dbc layout')
    strings = data[20 + count * size:]

    def text(offset: int) -> str:
        return strings[offset:strings.index(b'\0', offset)].decode('utf-8')

    rows = []
    for i in range(count):
        r = struct.unpack('<49I', data[20 + i * size:20 + (i + 1) * size])
        rows.append({'id': r[0], 'name': text(r[1]), 'min': r[18], 'max': r[19], 'map': r[23],
                     'difficulty': r[24], 'flags': r[25], 'type': r[26], 'expansion': r[29], 'group': r[31]})
    return rows


def sql_rows(path: Path, table: str):
    text = path.read_text(encoding='utf-8')
    bodies = [m.group(1) for m in re.finditer(r'INSERT INTO `' + table + r'` VALUES\s*(.*?);\s*\n', text, re.S)]
    if not bodies:
        raise SystemExit('no rows in ' + path.name)
    body = ',\n'.join(bodies)
    rows, i = [], 0
    while True:
        i = body.find('(', i)
        if i < 0:
            break
        j, quoted, values, cur = i + 1, False, [], ''
        while True:
            c = body[j]
            if quoted:
                if c == '\\':
                    cur += body[j + 1]; j += 2; continue
                if c == "'":
                    quoted = False
                else:
                    cur += c
            elif c == "'":
                quoted = True
            elif c == ',':
                values.append(cur); cur = ''
            elif c == ')':
                values.append(cur); break
            else:
                cur += c
            j += 1
        rows.append([v.strip() for v in values])
        i = j + 1
    return rows


def sql_columns(path: Path, table: str):
    text = path.read_text(encoding='utf-8')
    body = text.split('CREATE TABLE `' + table + '`', 1)[1].split(') ENGINE', 1)[0]
    return [c.lower() for c in re.findall(r'^\s+`(\w+)`', body, re.M)]


def read_questxp(path: Path):
    data = path.read_bytes()
    magic, count, fields, size, _ = struct.unpack('<4s4I', data[:20])
    if magic != b'WDBC' or fields != 11 or size != 44:
        raise SystemExit('unexpected QuestXP.dbc layout')
    return [struct.unpack('<11I', data[20 + i * size:20 + (i + 1) * size]) for i in range(count)]


def fmt(v: float) -> str:
    s = repr(float(v))
    return s + 'f'


def main() -> None:
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    dbc, ac = Path(sys.argv[1]), Path(sys.argv[2])
    db = ac / 'data/sql/base/db_world'
    dungeons = {r['id']: r for r in read_dbc(dbc) if r['type'] in KEPT_TYPES}
    for r in dungeons.values():
        r['pos'] = None
    for row in sql_rows(db / 'lfg_dungeon_template.sql', 'lfg_dungeon_template'):
        did = int(row[0])
        if did in dungeons:
            dungeons[did]['pos'] = (dungeons[did]['map'], float(row[2]), float(row[3]), float(row[4]), float(row[5]))
    # _areaTriggerTeleportStore is keyed by trigger id; the first trigger (lowest id) with the target map.
    triggers = sorted(sql_rows(db / 'areatrigger_teleport.sql', 'areatrigger_teleport'), key=lambda r: int(r[0]))
    for r in dungeons.values():
        if r['type'] == 6 or r['pos'] is not None:
            continue
        for t in triggers:
            if int(t[2]) == r['map']:
                r['pos'] = (int(t[2]), float(t[3]), float(t[4]), float(t[5]), float(t[6]))
                break
    rewards = sorted(((int(r[0]), int(r[1]), int(r[2]), int(r[3]))
                      for r in sql_rows(db / 'lfg_dungeon_rewards.sql', 'lfg_dungeon_rewards')))
    reward_quests = {q for r in rewards for q in r[2:] if q}
    quests = {}
    cols = sql_columns(db / 'quest_template.sql', 'quest_template')
    for r in sql_rows(db / 'quest_template.sql', 'quest_template'):
        qid = int(r[0])
        if qid in reward_quests:
            quests[qid] = dict(zip(cols, r))
    missing = reward_quests - set(quests)
    if missing:
        raise SystemExit('reward quests missing: %s' % sorted(missing))
    questxp = read_questxp(dbc.parent / 'QuestXP.dbc')
    finals = sorted((int(r[0]), int(r[3])) for r in sql_rows(db / 'instance_encounters.sql', 'instance_encounters')
                    if int(r[3]) and int(r[3]) in dungeons)

    out = ['// Generated by tools/local_realm/generate_lfg_dungeons.py from LFGDungeons.dbc and AzerothCore',
           '// ' + PINNED_COMMIT + ' lfg_dungeon_template, areatrigger_teleport, lfg_dungeon_rewards and',
           '// instance_encounters - do not edit.',
           '#ifdef LOCAL_LFG_DUNGEON_ROWS',
           '// {id, map, type, expansion, group, minLevel, maxLevel, difficulty, seasonal, hasPosition, x, y, z, o, name}']
    for did in sorted(dungeons):
        r = dungeons[did]
        p = r['pos']
        mp = p[0] if p else r['map']
        pos = ', '.join(fmt(v) for v in p[1:]) if p else '0.0f, 0.0f, 0.0f, 0.0f'
        name = r['name'].replace('\\', '\\\\').replace('"', '\\"')
        out.append('{%du, %du, %du, %du, %du, %du, %du, %du, %s, %s, %s, "%s"},' % (
            did, mp, r['type'], r['expansion'], r['group'], r['min'], r['max'], r['difficulty'],
            'true' if r['flags'] & LFG_FLAG_SEASONAL else 'false', 'true' if p else 'false', pos, name))
    out.append('#endif')
    out.append('#ifdef LOCAL_LFG_REWARD_ROWS')
    out.append('// {dungeonId, maxLevel, firstQuest, otherQuest}, ordered by dungeon and maxLevel')
    out += ['{%du, %du, %du, %du},' % r for r in rewards]
    out.append('#endif')
    out.append('#ifdef LOCAL_LFG_QUEST_ROWS')
    out.append('// {quest, QuestLevel, RewardXPDifficulty, RewardMoney, Flags, {RewardItem, RewardAmount} x4}')
    for qid in sorted(quests):
        q = quests[qid]
        items = ', '.join('{%du, %du}' % (int(q['rewarditem%d' % i]), int(q['rewardamount%d' % i])) for i in range(1, 5))
        out.append('{%du, %d, %du, %d, %du, {%s}},' % (qid, int(q['questlevel']), int(q['rewardxpdifficulty']),
                                                     int(q['rewardmoney']), int(q['flags']), items))
    out.append('#endif')
    out.append('#ifdef LOCAL_LFG_QUEST_XP_ROWS')
    out.append('// QuestXP.dbc: {level, Exp[10]}')
    for row in questxp:
        out.append('{%du, {%s}},' % (row[0], ', '.join('%du' % v for v in row[1:])))
    out.append('#endif')
    out.append('#ifdef LOCAL_LFG_FINAL_ENCOUNTER_ROWS')
    out.append('// {DungeonEncounter id, lastEncounterDungeon}')
    out += ['{%du, %du},' % r for r in finals]
    out.append('#endif')
    OUT.write_text('\n'.join(out) + '\n', encoding='utf-8')
    print(f'{len(dungeons)} dungeons, {sum(1 for r in dungeons.values() if r["pos"])} with a teleport point, '
          f'{len(rewards)} rewards, {len(quests)} reward quests, {len(finals)} final encounters')


if __name__ == '__main__':
    main()
