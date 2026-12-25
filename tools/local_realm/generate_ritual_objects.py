#!/usr/bin/env python3
"""The summoning rituals of the trainer spells (4.170).

A trainer spell whose only effect is SPELL_EFFECT_TRANS_DOOR of a
GAMEOBJECT_TYPE_SUMMONING_RITUAL (18) template (Ritual of Refreshment)
places the portal; GameObject::Use counts its participants (data0, the
caster included; data6 castersGrouped) and, five seconds after the last one,
the owner casts data1 - here a lone TRANS_DOOR at TARGET_DEST_CASTER of a
GAMEOBJECT_TYPE_SPELLCASTER (22) whose data0 is a plain CREATE_ITEM at the
user (the Refreshment Table: data1 charges, data2 partyOnly). 4.171 a data1
the client data lacks is spell_dbc's row: Ritual of Souls' 34145 / 58888, a
lone TRIGGER_SPELL of the Create Soulwell spell (a TRANS_DOOR at
TARGET_DEST_CASTER_FRONT at its radius) whose object go_soulwell scripts - the
Master / Fel Healthstone of the owner's Improved Healthstone rank (the three
CREATE_ITEM spells' items). Rows {portal, display, size, participants,
grouped, ritual spell, table, table display, table size, table spell,
charges, partyOnly, soulwell, stone, stone (Improved Healthstone 1), stone
(rank 2), table distance, table lifetime (the placing spell's duration)} go to include/game/local_ritual_objects_generated.inc, sorted;
a rerun writes the same file.

Usage: generate_ritual_objects.py <azerothcore checkout> <client dbc dir>
"""
from __future__ import annotations
import re, struct, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'


def dbc(directory: Path, name: str):
    blob = (directory / f'{name}.dbc').read_bytes()
    magic, count, fields, size, _ = struct.unpack_from('<4s4I', blob)
    if magic != b'WDBC' or size != fields * 4:
        raise ValueError(name)
    return {r[0]: r for r in (struct.unpack_from(f'<{fields}I', blob, 20 + i * size) for i in range(count))}


def templates(ac: Path):
    text = (ac / 'data/sql/base/db_world/gameobject_template.sql').read_text(errors='replace')
    out = {}
    row = re.compile(r"^\((\d+),\s*(\d+),\s*(\d+),\s*'(?:[^'\\]|\\.)*',\s*'(?:[^'\\]|\\.)*',\s*'(?:[^'\\]|\\.)*',"
                     r"\s*'(?:[^'\\]|\\.)*',\s*([-\d.]+),((?:\s*-?\d+,){24})\s*'((?:[^'\\]|\\.)*)',\s*'((?:[^'\\]|\\.)*)'", re.M)
    for m in row.finditer(text):
        data = [int(x) for x in m.group(5).replace(' ', '').strip(',').split(',')]
        out[int(m.group(1))] = {'type': int(m.group(2)), 'display': int(m.group(3)), 'size': float(m.group(4)), 'data': data, 'ai': m.group(6), 'script': m.group(7)}
    return out


def spell_dbc(ac: Path):
    """spell_dbc rows by ID: (effects, targetA, trigger spells)."""
    text = (ac / 'data/sql/base/db_world/spell_dbc.sql').read_text(errors='replace')
    body = text.split('CREATE TABLE', 1)[1].split('\n', 1)[1].split(') ENGINE', 1)[0]
    cols = re.findall(r'^\s+`(\w+)`', body, re.M)
    out = {}
    for stmt in re.findall(r'INSERT INTO `spell_dbc` VALUES\s*(.*?);\n', text, re.S):
        for m in re.finditer(r"\(((?:[^()']|'(?:[^'\\]|\\.)*')*)\)", stmt):
            vals = re.findall(r"'(?:[^'\\]|\\.)*'|NULL|[-\d.eE]+", m.group(1))
            if len(vals) != len(cols):
                continue
            r = dict(zip(cols, vals))
            out[int(r['ID'])] = ([int(r[f'Effect_{k}']) for k in (1, 2, 3)], [int(r[f'ImplicitTargetA_{k}']) for k in (1, 2, 3)],
                                 [int(r[f'EffectTriggerSpell_{k}']) for k in (1, 2, 3)])
    return out


# go_scripts.cpp go_soulwell: the well's stone spells by Improved Healthstone rank.
SOULWELL_STONES = {181621: (34130, 34149, 34150), 193169: (58890, 58896, 58898)}


def trainer_spells(ac: Path):
    text = (ac / 'data/sql/base/db_world/trainer_spell.sql').read_text(errors='replace')
    return {int(m.group(1)) for m in re.finditer(r'^\(\d+,\s*(\d+),', text, re.M)}


def main() -> int:
    ac, client = Path(sys.argv[1]), Path(sys.argv[2])
    spells = dbc(client, 'Spell')
    gos = templates(ac)
    server = spell_dbc(ac)
    radii = dbc(client, 'SpellRadius')
    durations = dbc(client, 'SpellDuration')
    rows = {}
    for sid in sorted(trainer_spells(ac)):
        r = spells.get(sid)
        if not r or [r[71 + k] for k in range(3)] != [50, 0, 0]:
            continue
        portal = gos.get(r[110])
        if not portal or portal['type'] != 18 or portal['ai'] or portal['script']:
            continue
        data = portal['data']
        if data[2] or data[3] or data[4] not in (0, 1):
            continue
        ritual = spells.get(data[1])
        distance = 0.0
        # 4.368 GameObject::Update's SUMMONING_RITUAL: data1 62330 (a spell no client or
        # server row has) is replaced by 61993, Ritual of Summoning's TRANS_DOOR of the
        # MEETINGSTONE (23) Summoning Portal before the caster.
        if data[1] == 62330:
            ritual = spells.get(61993)
            stone = gos.get(ritual[110]) if ritual else None
            if not ritual or [ritual[71 + k] for k in range(3)] != [50, 0, 0] or ritual[86] != 47 or ritual[89] or \
                    ritual[92] not in radii or not stone or stone['type'] != 23 or stone['ai'] or stone['script']:
                continue
            distance = struct.unpack('<f', struct.pack('<I', radii[ritual[92]][1]))[0]
            lifetime = durations[ritual[40]][1] if ritual[40] in durations else 0
            if not 0 < lifetime <= 3600000:
                continue
            rows[r[110]] = (portal['display'], portal['size'], data[0], 1 if data[6] else 0, 61993, ritual[110], stone['display'],
                            stone['size'], 0, 0, 1, 0, 0, 0, 0, distance, lifetime)
            continue
        if ritual is None and data[1] in server:
            effects, targets, triggers = server[data[1]]
            ritual = spells.get(triggers[0]) if effects == [64, 0, 0] and targets[0] in (0, 1) else None
            if not ritual or [ritual[71 + k] for k in range(3)] != [50, 0, 0] or ritual[86] != 47 or ritual[89] or ritual[92] not in radii:
                continue
            distance = struct.unpack('<f', struct.pack('<I', radii[ritual[92]][1]))[0]
        elif not ritual or [ritual[71 + k] for k in range(3)] != [50, 0, 0] or ritual[86] != 18:
            continue
        table = gos.get(ritual[110])
        if not table or table['type'] != 22 or table['ai'] or (table['script'] and table['script'] != 'go_soulwell'):
            continue
        soulwell = table['script'] == 'go_soulwell'
        stones = SOULWELL_STONES.get(ritual[110], (table['data'][0],) * 3) if soulwell else (0, 0, 0)
        if soulwell and (ritual[110] not in SOULWELL_STONES or table['data'][0] != stones[0]):
            continue
        create = spells.get(table['data'][0])
        if not create or [create[71 + k] for k in range(3)] != [24, 0, 0] or create[86] not in (1, 21, 25) or not create[107]:
            continue
        items = [spells[s_][107] if s_ in spells else 0 for s_ in stones]
        if soulwell and not all(items):
            continue
        lifetime = durations[ritual[40]][1] if ritual[40] in durations else 0
        if not 0 < lifetime <= 3600000:
            continue
        rows[r[110]] = (portal['display'], portal['size'], data[0], 1 if data[6] else 0, data[1], ritual[110], table['display'], table['size'],
                        table['data'][0], max(0, table['data'][1]), 1 if table['data'][2] else 0, 1 if soulwell else 0, *items, distance, lifetime)
    lines = ['// AzerothCore ' + PIN + ' gameobject_template SUMMONING_RITUAL objects of the trainer spells and the SPELLCASTER object their '
             'ritual spell places (portal, display, size, participants, grouped, ritual spell, table, display, size, spell, charges, partyOnly, '
             'soulwell, stones by Improved Healthstone rank, table distance, table lifetime ms); '
             'generated by tools/local_realm/generate_ritual_objects.py.']
    for entry, (disp, size, req, grouped, spell, table, tdisp, tsize, tspell, charges, party, well, s0, s1, s2, dist, life) in sorted(rows.items()):
        lines.append('{%du,%du,%sf,%du,%du,%du,%du,%du,%sf,%du,%du,%du,%du,{{%du,%du,%du}},%sf,%du},' % (
            entry, disp, repr(size), req, grouped, spell, table, tdisp, repr(tsize), tspell, charges, party, well, s0, s1, s2, repr(dist), life))
    (HERE.parent.parent / 'include/game/local_ritual_objects_generated.inc').write_text('\n'.join(lines) + '\n')
    print(f'{len(rows)} rituals')
    return 0


if __name__ == '__main__':
    sys.exit(main())
