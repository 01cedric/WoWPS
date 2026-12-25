#!/usr/bin/env python3
"""The creatures' addon invisibility and the spell_area invisibility detections (4.1323).

Creature::LoadCreaturesAddon casts the addon's auras on the creature (creature_addon by
spawn guid, else creature_template_addon by entry - a spawn's row replaces its template's
whole). Their SPELL_AURA_MOD_INVISIBILITY (18) sets m_invisibility of the misc value's type
to the amount (AuraEffect::HandleModInvisibility). A character sees the creature only when
it detects every such type with at least the amount (WorldObject::CanDetectInvisibilityOf),
m_invisibilityDetect coming from its SPELL_AURA_MOD_INVISIBILITY_DETECT (19) auras - the
zone and quest bound ones are spell_area's (Player::UpdateAreaDependentAuras casts the
autocast rows; SpellInfo::CheckLocation removes what no longer fits).

Inputs: the pinned world_script_source_sql.tar.gz (creature_addon,
creature_template_addon), phase_source_sql.tar.gz (spell_area), Spell.dbc and (4.1557) the
serverside spells of spell_dbc_source_sql.tar.gz for the ids Spell.dbc lacks. Output:

    include/game/local_creature_invisibility_generated.inc
        kLocalAddonInvisibility rows {key, by guid (1) or entry (0), spell, type, amount}
        for every addon aura with MOD_INVISIBILITY alone (a spawn's row without one masks
        its template's: {guid, 1, 0, 0, 0});
        kLocalAreaInvisDetect rows {spell, area, questStart, questStartStatus, questEnd,
        questEndStatus, auraSpell, raceMask, gender, autocast, type, amount} for the
        spell_area rows of spells whose effects are MOD_INVISIBILITY_DETECT at the
        caster alone.

A rerun writes the same file.
"""
from __future__ import annotations
import argparse, struct, sys, tarfile, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
EFFECT_APPLY_AURA, AURA_INVISIBILITY, AURA_INVISIBILITY_DETECT, EFFECT_SPAWN = 6, 18, 19, 46


def spells(dbc: Path):
    data = (dbc / 'Spell.dbc').read_bytes()
    magic, count, fields, size, _ = struct.unpack_from('<4s4I', data)
    assert magic == b'WDBC'
    return {r[0]: r for r in (struct.unpack_from('<%dI' % fields, data, 20 + i * size) for i in range(count))}


def signed(v):
    return v - (1 << 32) if v & 0x80000000 else v


def only_aura(row, aura):
    """(type, amount) when every effect is APPLY_AURA `aura` at the caster of one type, with
    a fixed amount (BasePoints + a one-sided die), else None."""
    # P13 SPELL_EFFECT_SPAWN (46) is client-side (Spell::EffectUnused: the unit appears as if just spawned) - the Angry Jungle
    # Gnome's addon 50008 (MOD_INVISIBILITY 11 beside it) is invisible all the same.
    effects = [k for k in range(3) if row[71 + k] and row[71 + k] != EFFECT_SPAWN]
    if not effects:
        return None
    found = set()
    for k in effects:
        if row[71 + k] != EFFECT_APPLY_AURA or row[95 + k] != aura or (row[86 + k], row[89 + k]) != (1, 0) or row[74 + k] > 1:
            return None
        found.add((row[110 + k], signed(row[80 + k]) + row[74 + k]))
    if len(found) != 1:
        return None
    kind, amount = found.pop()
    return (kind, amount) if kind < 15 and 0 < amount <= 100000 else None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dbc', type=Path)
    parser.add_argument('--archive', type=Path, default=HERE / 'world_script_source_sql.tar.gz')
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--phase-archive', type=Path, default=HERE / 'phase_source_sql.tar.gz')
    parser.add_argument('--include', type=Path, default=HERE.parent.parent / 'include/game')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp, tarfile.open(args.archive) as archive:
        for name in ('creature_addon.sql', 'creature_template_addon.sql'):
            archive.extract(name, tmp, filter='data')
        by_guid = list(sql_rows(Path(tmp) / 'creature_addon.sql', 'creature_addon'))
        by_entry = list(sql_rows(Path(tmp) / 'creature_template_addon.sql', 'creature_template_addon'))
    with tempfile.TemporaryDirectory() as tmp, tarfile.open(args.world_archive) as archive:
        archive.extract('creature.sql', tmp, filter='data')
        spawn_entry = {r['guid']: r['id1'] for r in sql_rows(Path(tmp) / 'creature.sql', 'creature')}
    with tempfile.TemporaryDirectory() as tmp, tarfile.open(args.phase_archive) as archive:
        archive.extract('spell_area.sql', tmp, filter='data')
        areas = list(sql_rows(Path(tmp) / 'spell_area.sql', 'spell_area'))
    table = spells(args.dbc)
    # 4.1557 the serverside spells (spell_dbc) the client file lacks, as the reference's sSpellStore gains them
    # (DBCStorage::LoadFromDB): the Wild Wolpertinger's addon aura 39707 (INVISIBILITY_DRUNK 50, its creature_template_addon).
    from generate_npc_spell_profiles import serverside_spells
    for spell, row in serverside_spells().items():
        table.setdefault(spell, row)

    def invisibility(r):
        for token in str(r.get('auras') or '').split():
            if token.isdigit() and int(token) in table:
                found = only_aura(table[int(token)], AURA_INVISIBILITY)
                if found:
                    return int(token), found
        return None

    templated = {r['entry'] for r in by_entry if invisibility(r)}
    rows = []
    for guid, source in ((1, by_guid), (0, by_entry)):
        for r in source:
            found = invisibility(r)
            key = r['guid'] if guid else r['entry']
            if found:
                rows.append((key, guid, found[0], *found[1]))
            elif guid and spawn_entry.get(key) in templated:
                rows.append((key, 1, 0, 0, 0))  # a spawn's row replaces its template's whole
    out = ['// AzerothCore ' + PIN + ' creature_addon / creature_template_addon MOD_INVISIBILITY auras {key, by guid, spell, '
           'type, amount}; generated by tools/local_realm/generate_creature_invisibility.py.',
           '#ifdef LOCAL_ADDON_INVISIBILITY_ROWS']
    # A guid row without an aura matters only over a template with one (the runtime looks the guid up first).
    out += ['{%du,%du,%du,%du,%du},' % row for row in sorted(rows, key=lambda r: (r[1], r[0]))]
    out.append('#endif')
    detect = []
    for r in areas:
        row = table.get(r['spell'])
        found = only_aura(row, AURA_INVISIBILITY_DETECT) if row else None
        if not found:
            continue
        detect.append((r['spell'], r['area'], r['quest_start'], r['quest_start_status'] & 0xffffffff, r['quest_end'],
                       r['quest_end_status'] & 0xffffffff, r['aura_spell'], r['racemask'] & 0xffffffff, r['gender'],
                       1 if r['autocast'] else 0, *found))
    out.append('#ifdef LOCAL_AREA_INVIS_DETECT_ROWS')
    out += ['{%du,%du,%du,%du,%du,%du,%d,%du,%du,%s,%du,%du},' % (*d[:9], 'true' if d[9] else 'false', *d[10:])
            for d in sorted(detect)]
    out.append('#endif')
    (args.include / 'local_creature_invisibility_generated.inc').write_text('\n'.join(out) + '\n')
    print(f'{sum(1 for r in rows if r[2])} invisible addons, {len(detect)} detection rows')


if __name__ == '__main__':
    main()
