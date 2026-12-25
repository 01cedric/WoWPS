#!/usr/bin/env python3
"""The objects the consumables' TRANS_DOOR places (4.153).

An item's on-use spell (include/game/local_item_use_spells_generated.inc)
whose only effect is SPELL_EFFECT_TRANS_DOOR (Spell::EffectTransmitted) at
TARGET_DEST_DEST (the ground the user clicks) or TARGET_DEST_CASTER_FRONT
places a gameobject_template row: a GAMEOBJECT_TYPE_SPELLCASTER (22) whose
use casts data0 at the user - here only a plain SPELL_EFFECT_CREATE_ITEM at
the caster (the cheese wheels, wine casks, cakes, the Gumbo Kettle, the
protection cauldrons) - with data1 charges (a negative value reads as
uint32, i.e. no limit) and data2 partyOnly, or a GAMEOBJECT_TYPE_GENERIC (5)
decoration (the city banners, the ragdolls). Rows {entry, spell, display,
charges, partyOnly, allowMounted, type, size} go to
include/game/local_item_spellcaster_objects_generated.inc, sorted; a rerun
writes the same file. 4.154 also a SPELLCASTER whose data0 is a lone
SCRIPT_EFFECT at the user that no spell script names: its spell_scripts rows
(SCRIPT_COMMAND_CAST_SPELL, triggered, at the user) or Spell::EffectScriptEffect's
hard-coded arm (61263 Intravenous Healing Potion) - {spell, cast, cast, cast}
into include/game/local_object_script_casts_generated.inc.

P15 also a SPELLCASTER a creature's SmartAI summons (SUMMON_GO rows, and the object effects of the spells its rows cast)
whose data0 is the same plain CREATE_ITEM at the user (the Pile of Candy 195147 the Hallow's End Candy Bucket's
creature leaves) - the runtime's creature summon gives the placed object that spell (placeObject).

Usage: generate_item_spellcaster_objects.py <azerothcore checkout> <client dbc dir>
"""
from __future__ import annotations
import re, struct, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
FEASTS = {57301, 57426, 58465, 58474}  # spell_item.cpp spell_item_feast
# P15 the Bountiful Feast (46887 -> 66476): a SCRIPT_EFFECT at the user that nothing handles (no script, no spell_scripts row)
# before its TRANS_DOOR, as the feasts' text emote.
INERT_SCRIPT_ROOTS = {66476}
# P15 spell_pilgrims_bounty_food's SCRIPT_EFFECT (66477, the Bountiful Feast object's spell at its user): AddAura 65422 (Food),
# CastSpell 66041 (Drink) and 66622 (Refreshment) on the target (Events/pilgrims_bounty.cpp).
SCRIPTED_OBJECT_CASTS = {66477: [65422, 66041, 66622]}
# P13 an item's SUMMON_OBJECT_WILD (76) at the clicked point whose SPELLCASTER's spell a script runs at the user, the runtime
# porting it by the spell (useTransientObject): spell_gen_upper_deck_create_foam_sword (64142, the Foam Sword Rack 194342 of
# the Foam Sword Rack 62985) - one of the five Foam Swords unless the user holds one.
SCRIPTED_WILD_CASTERS = {64142}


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
                     r"\s*'(?:[^'\\]|\\.)*',\s*([-\d.]+),((?:\s*-?\d+,){24})\s*'((?:[^'\\]|\\.)*)'", re.M)
    for m in row.finditer(text):
        data = [int(x) for x in m.group(5).replace(' ', '').strip(',').split(',')]
        out[int(m.group(1))] = {'type': int(m.group(2)), 'display': int(m.group(3)), 'size': float(m.group(4)),
                                'data': data, 'ai': m.group(6)}
    return out


def main() -> int:
    ac, client = Path(sys.argv[1]), Path(sys.argv[2])
    spells = dbc(client, 'Spell')
    use = (HERE.parent.parent / 'include/game/local_item_use_spells_generated.inc').read_text()
    roots = sorted({int(m.group(1)) for m in re.finditer(r'^\{\d+u,(\d+)u,', use, re.M)})
    gos = templates(ac)
    # 4.154 spell_scripts: (id, effIndex, delay, command, datalong, datalong2, dataint, ...).
    scripts = {}
    for m in re.finditer(r'^\((\d+),(\d+),(\d+),(\d+),(\d+),(\d+),(\d+),', (ac / 'data/sql/base/db_world/spell_scripts.sql').read_text(errors='replace'), re.M):
        scripts.setdefault(int(m.group(1)), []).append(tuple(int(x) for x in m.groups()[1:]))
    named = {abs(int(x)) for x in re.findall(r'^\((-?\d+),', (ac / 'data/sql/base/db_world/spell_script_names.sql').read_text(errors='replace'), re.M)}
    hard = {61263: [61267, 61268]}  # SpellEffects.cpp EffectScriptEffect SPELLFAMILY_GENERIC
    casts = {}
    out = {}
    for sid in roots:
        r = spells.get(sid)
        # 4.154 or spell_item_feast's SCRIPT_EFFECT (a text emote) before it.
        k = 1 if sid in FEASTS or sid in INERT_SCRIPT_ROOTS else 0
        if r and [r[71 + j] for j in range(3)] == [76, 0, 0] and r[86] == 87 and not r[89] and not r[116]:
            go = gos.get(r[110])
            if go is not None and not go['ai'] and go['type'] == 22 and go['data'][0] in SCRIPTED_WILD_CASTERS:
                data = go['data']
                out[r[110]] = (data[0], go['display'], data[1] if data[1] > 0 else 0, 1 if data[2] else 0, 1 if data[3] else 0, 22, go['size'])
            continue
        if not r or [r[71 + j] for j in range(3)] != ([77, 50, 0] if k else [50, 0, 0]) or r[86 + k] not in (47, 87) or r[89 + k] or r[116 + k]:
            continue
        go = gos.get(r[110 + k])
        if go is None or go['ai']:
            continue
        data = go['data']
        if go['type'] == 5:
            out[r[110 + k]] = (0, go['display'], 0, 0, 0, 5, go['size'])
            continue
        child = spells.get(data[0]) if go['type'] == 22 else None
        if child is not None and [child[71 + k] for k in range(3)] == [77, 0, 0] and child[86] in (1, 21, 25) and not child[89] and \
                (data[0] not in named or data[0] in SCRIPTED_OBJECT_CASTS):
            rows = scripts.get(data[0], [])
            # command 15 CAST_SPELL, datalong2 2 (target at target: the user), dataint 1 triggered, no delay.
            cast = SCRIPTED_OBJECT_CASTS.get(data[0]) or hard.get(data[0]) or ([r[3] for r in rows] if rows and all(r[0] == 0 and r[1] == 0 and r[2] == 15 and r[4] == 2 and r[5] & 1 for r in rows) else None)
            if cast and len(cast) <= 3 and all(c in spells for c in cast):
                casts[data[0]] = cast
                out[r[110 + k]] = (data[0], go['display'], data[1] if data[1] > 0 else 0, 1 if data[2] else 0, 1 if data[3] else 0, 22, go['size'])
            continue
        # P16 or a TELEPORT_UNITS at its user to spell_target_position beside an unscripted SCRIPT_EFFECT at the same target
        # (the mage portals' shape: Atiesh's Portal to Karazhan's 28147) - the runtime's casterTeleport of the object's spell.
        if child is not None and [child[71 + k] for k in range(3)] == [5, 77, 0] and \
                child[86] == 25 and child[87] == 25 and child[89] == 17 and data[0] not in named and data[0] not in scripts:
            out[r[110 + k]] = (data[0], go['display'], data[1] if data[1] > 0 else 0, 1 if data[2] else 0, 1 if data[3] else 0, 22, go['size'])
            continue
        if child is None or [child[71 + k] for k in range(3)] != [24, 0, 0] or child[86] not in (1, 21, 25) or child[89] or not child[107]:
            continue
        charges = data[1] if data[1] > 0 else 0
        out[r[110 + k]] = (data[0], go['display'], charges, 1 if data[2] else 0, 1 if data[3] else 0, 22, go['size'])
    # P15 the creature-summoned SPELLCASTERs (SmartAI SUMMON_GO rows of creature and timed-list sources, and the object
    # effects - TRANS_DOOR 50, SUMMON_OBJECT_WILD 76, SUMMON_OBJECT_SLOT1-4 104-107 - of the spells such rows cast).
    smart = re.compile(r"^\((-?\d+),\s*(\d+),\s*\d+,\s*\d+,(?:\s*-?\d+,){10}\s*(\d+),\s*(-?\d+),", re.M)
    summoned = set()
    for m in smart.finditer((ac / 'data/sql/base/db_world/smart_scripts.sql').read_text(errors='replace')):
        source, action, param = int(m.group(2)), int(m.group(3)), int(m.group(4))
        if source not in (0, 9) or param <= 0:
            continue
        if action == 50:
            summoned.add(param)
        elif action in (11, 85, 86, 134) and param in spells:
            row = spells[param]
            summoned.update(row[110 + k] for k in range(3) if row[71 + k] in (50, 76, 104, 105, 106, 107) and 0 < row[110 + k] < 1 << 31)
    for entry in sorted(summoned - set(out)):
        go = gos.get(entry)
        if go is None or go['ai'] or go['type'] != 22:
            continue
        data = go['data']
        child = spells.get(data[0])
        if child is None or [child[71 + k] for k in range(3)] != [24, 0, 0] or child[86] not in (1, 21, 25) or child[89] or not child[107] or \
                child[116]:
            continue
        out[entry] = (data[0], go['display'], data[1] if data[1] > 0 else 0, 1 if data[2] else 0, 1 if data[3] else 0, 22, go['size'])
    lines = ['// AzerothCore ' + PIN + ' gameobject_template SPELLCASTER (CREATE_ITEM spell) and GENERIC objects of the '
             'consumables\' TRANS_DOOR (object, spell, display, charges, partyOnly, allowMounted, type, size); '
             'generated by tools/local_realm/generate_item_spellcaster_objects.py.']
    for entry, (spell, display, charges, party, mounted, kind, size) in sorted(out.items()):
        lines.append('{%du,%du,%du,%du,%du,%du,%du,%sf},' % (entry, spell, display, charges, party, mounted, kind, repr(size)))
    (HERE.parent.parent / 'include/game/local_item_spellcaster_objects_generated.inc').write_text('\n'.join(lines) + '\n')
    lines = ['// AzerothCore ' + PIN + ' spell_scripts CAST_SPELL rows (and EffectScriptEffect\'s 61263 arm) of the consumable objects\' '
             'SCRIPT_EFFECT spells (spell, cast, cast, cast); generated by tools/local_realm/generate_item_spellcaster_objects.py.']
    for spell, cast in sorted(casts.items()):
        cast = cast + [0] * (3 - len(cast))
        lines.append('{%du,{%du,%du,%du}},' % (spell, *cast))
    (HERE.parent.parent / 'include/game/local_object_script_casts_generated.inc').write_text('\n'.join(lines) + '\n')
    print(f'{len(out)} item objects, {len(casts)} scripted object spells')
    return 0


if __name__ == '__main__':
    sys.exit(main())
