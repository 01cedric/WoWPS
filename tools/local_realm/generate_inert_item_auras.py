#!/usr/bin/env python3
"""The inert dummy auras of the consumables (4.143).

A drink's or a flask's spell (or the spell its TRIGGER_SPELL casts on the
user) whose every effect is SPELL_AURA_DUMMY on the caster - no proc, no
trigger, no periodic - or (4.144) SPELL_EFFECT_DUMMY on the caster does nothing in AzerothCore unless a script handles it
(AuraEffect::HandleAuraDummy's hard-coded ids, a spell_script_names or a
spell_scripts row): the aura only shows (Gassy, Nauseous, Sneezing Fit). This
tool lists those spells - reached from include/game/local_item_use_spells_generated.inc,
their effects read from the client Spell.dbc (build 12340) - that no
AzerothCore source file or script table names, into
include/game/local_inert_item_auras_generated.inc, sorted. A rerun writes the
same file.

P13 also the PROC_TRIGGER_SPELL children of the worn items' spells (include/game/local_item_equip_spells_generated.inc)
and of the item sets' bonus spells (local_item_sets_generated.inc)
whose every effect is such an unscripted dummy at the caster: the proc casts nothing that changes anything - the import
drops that trigger instead of refusing its item spell.

Usage: generate_inert_item_auras.py <azerothcore checkout> <client dbc dir>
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


def main() -> int:
    ac, client = Path(sys.argv[1]), Path(sys.argv[2])
    spells = dbc(client, 'Spell')
    use = (HERE.parent.parent / 'include/game/local_item_use_spells_generated.inc').read_text()
    roots = {int(m.group(1)) for m in re.finditer(r'^\{\d+u,(\d+)u,', use, re.M)}
    reached = set(roots)
    # 4.261 and a food's PERIODIC_TRIGGER_SPELL child (43777's Very Happy); 4.263 two
    # levels deep (Strong Alcohol's Breath Freeze, then its Chilled Breath).
    frontier = set(roots)
    for _ in range(2):
        found = set()
        for sid in frontier:
            r = spells.get(sid)
            if r:
                found |= {r[116 + k] for k in range(3) if r[71 + k] in (32, 64) and r[116 + k]}  # 4.1907 TRIGGER_MISSILE too
                found |= {r[116 + k] for k in range(3) if r[71 + k] == 6 and r[95 + k] == 23 and r[116 + k]}
        frontier = found - reached
        reached |= found
    # P13 the worn items' PROC_TRIGGER_SPELL children (only the children: an equip spell itself is not listed).
    equip = (HERE.parent.parent / 'include/game/local_item_equip_spells_generated.inc').read_text()
    equip_roots = {int(m.group(1)) for m in re.finditer(r'^\{\d+u,(\d+)u,', equip, re.M)}
    # and the item sets' bonus spells (include/game/local_item_sets_generated.inc: set, pieces, spell).
    sets = (HERE.parent.parent / 'include/game/local_item_sets_generated.inc').read_text()
    equip_roots |= {int(m.group(1)) for m in re.finditer(r'^\{\d+u,\d+u,(\d+)u,', sets, re.M)}
    proc_children = set()
    for sid in equip_roots:
        r = spells.get(sid)
        if r:
            proc_children |= {r[116 + k] for k in range(3) if r[71 + k] == 6 and r[95 + k] == 42 and r[116 + k] and r[116 + k] != sid}
    named = set()
    for table in ('spell_script_names.sql', 'spell_scripts.sql'):
        text = (ac / 'data/sql/base/db_world' / table).read_text(errors='replace')
        named |= {abs(int(x)) for x in re.findall(r'\(\s*(-?\d+)\s*,', text)}
    source = '\n'.join(p.read_text(errors='replace') for p in (ac / 'src/server').rglob('*.cpp'))
    source += '\n'.join(p.read_text(errors='replace') for p in (ac / 'src/server').rglob('*.h'))
    cited = {int(x) for x in re.findall(r'\b(\d{3,6})\b', source)}
    # 4.236 numbers the sources cite as something else: quests 11542 / 11543
    # (WorldState.cpp, npc_taxi.cpp), not the Red / Blue Streaks Fireworks.
    cited -= {11542, 11543}
    # 4.377 sources that cite a spell only as a random child (spell_item_deviate_fish's
    # SPELL_SLEEPY) or whose script is a cosmetic emote (spell_item_party_time's
    # PartyTimeEmoteEvent): reached through spell_item_deviate_fish's roll.
    reached |= {8064, 8067, 8219, 8220, 8221, 8222}
    cited -= {8064, 8067, 8219, 8220, 8221, 8222}
    named -= {8067}
    out = []
    for sid in sorted(reached):
        r = spells.get(sid)
        if not r or sid in named or sid in cited or r[34] or r[36]:
            continue
        effects = [k for k in range(3) if r[71 + k]]
        # 4.144 or SPELL_EFFECT_DUMMY on the caster (a firework): Spell::EffectDummy
        # with no script does nothing.
        # 4.266 or SPELL_AURA_NONE beside the dummy (Sad, Scared: AuraEffect::HandleNULL).
        dummy = lambda k: (r[71 + k] == 6 and r[95 + k] in (0, 4)) or r[71 + k] == 3
        inert = lambda k: not r[98 + k] and r[86 + k] == 1 and not r[89 + k] and not r[116 + k]
        # 4.1906 (TARGET_UNIT_MINIPET too: the user's companion - Happy Pet Snack)
        # 4.1904 or one SPELL_AURA_DUMMY at the explicit unit (TARGET_UNIT_TARGET_ENEMY / _ALLY / _ANY): the aura only
        # shows on that unit (Heartbroken, Jack-o'-Lanterned!, Old Spices, Paint Bomb) - or at the caster and the explicit
        # unit (TARGET_UNIT_CASTER + TARGET_UNIT_TARGET_ANY: the focusing lenses' channelled beams).
        unit = lambda k: r[71 + k] == 6 and r[95 + k] == 4 and not r[98 + k] and not r[116 + k] and \
            ((r[86 + k] in (6, 21, 25, 90) and not r[89 + k]) or (r[86 + k] == 1 and r[89 + k] == 25))
        if effects and any(r[71 + k] != 6 or r[95 + k] for k in effects) and \
                all(dummy(k) and inert(k) for k in effects):
            out.append(sid)
        elif len(effects) == 1 and unit(effects[0]):
            out.append(sid)
        # 4.1907 or one SPELL_EFFECT_DUMMY at the ground point (TARGET_DEST_DEST: a firework shot at a spot) - nothing runs.
        elif len(effects) == 1 and r[71 + effects[0]] == 3 and r[86 + effects[0]] == 87 and not r[89 + effects[0]] and \
                not r[116 + effects[0]]:
            out.append(sid)
        # 4.269 or a dummy beside the spell's other effects (Chilled's stun): the
        # unscripted dummy alone does nothing; the other effects decode as their own.
        elif any(dummy(k) and r[71 + k] != 6 or r[95 + k] == 4 for k in effects if dummy(k)) and \
                all(inert(k) for k in effects if dummy(k)):
            out.append(sid)
    # P13 the proc children: every effect an unscripted DUMMY (effect 3, or aura 0 / 4) at the caster, no trigger or period.
    for sid in sorted(proc_children - set(out) - reached):
        r = spells.get(sid)
        if not r or sid in named or sid in cited or r[34] or r[36]:
            continue
        effects = [k for k in range(3) if r[71 + k]]
        if effects and all(((r[71 + k] == 6 and r[95 + k] in (0, 4)) or r[71 + k] == 3) and not r[98 + k] and r[86 + k] == 1 and
                           not r[89 + k] and not r[116 + k] for k in effects):
            out.append(sid)
    # P4 the worn items' ITEM_SPELLTRIGGER_CHANCE_ON_HIT spells (include/game/local_item_chance_on_hit_generated.inc) whose
    # every effect is SPELL_EFFECT_DUMMY at the struck unit - no implicit target (EFFECT_IMPLICIT_TARGET_EXPLICIT: Player::
    # CastItemCombatSpell's target) or TARGET_UNIT_TARGET_ENEMY - with no trigger and no script: Spell::EffectDummy finds no
    # handler, so the proc casts nothing that changes anything (Call of the Ashbringer 28414, Corrupted Ashbringer). The
    # spell's own ProcFlags are not read for a spell with no aura, so they do not exclude it.
    on_hit = (HERE.parent.parent / 'include/game/local_item_chance_on_hit_generated.inc').read_text()
    for sid in sorted({int(m.group(1)) for m in re.finditer(r'^\{\d+u,(\d+)u,', on_hit, re.M)} - set(out)):
        r = spells.get(sid)
        if not r or sid in named or sid in cited:
            continue
        effects = [k for k in range(3) if r[71 + k]]
        if effects and all(r[71 + k] == 3 and r[86 + k] in (0, 6) and not r[89 + k] and not r[116 + k] for k in effects):
            out.append(sid)
    # 4.1907 and a spell whose one effect is TRIGGER_MISSILE at the ground point of such a dummy (Throw Love Rocket).
    for sid in sorted(reached):
        r = spells.get(sid)
        if not r or sid in named or sid in cited or r[34] or r[36] or sid in out:
            continue
        effects = [k for k in range(3) if r[71 + k]]
        if len(effects) == 1 and r[71 + effects[0]] == 32 and r[86 + effects[0]] == 87 and not r[89 + effects[0]] and \
                r[116 + effects[0]] in out:
            out.append(sid)
    out.sort()
    lines = ['// AzerothCore ' + PIN + ' / client Spell.dbc (build 12340): the consumables\' self SPELL_AURA_DUMMY spells '
             'no script handles; generated by tools/local_realm/generate_inert_item_auras.py.']
    lines += ['%du,' % sid for sid in out]
    (HERE.parent.parent / 'include/game/local_inert_item_auras_generated.inc').write_text('\n'.join(lines) + '\n')
    print(f'{len(out)} inert dummy auras')
    return 0


if __name__ == '__main__':
    sys.exit(main())
