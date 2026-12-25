#!/usr/bin/env python3
"""Phasing from spell_area (2.78).

The reference (AzerothCore 3.3.5) gives a player the phase auras
(SPELL_AURA_PHASE, 261) of the spell_area rows that fit it: the row's zone
or area, race, gender, the status of a start and an end quest, and an aura
the player must (or must not) carry (SpellArea::IsFitToRequirements;
Player::UpdateAreaDependentAuras / UpdateZoneDependentAuras cast the
autocast rows and SpellInfo::CheckLocation removes what no longer fits).
The player's phase mask is the OR of the MiscValues of its phase auras, or
PHASEMASK_NORMAL (1) without any, and a creature is seen only when its
spawn's phasemask shares a bit with it (WorldObject::InSamePhase).

import_world_catalog.py leaves out every spawn without the baseline phase
bit. This tool:

- adds those creature spawns under the compiler's other spawn rules
  (template and model, normal difficulty, no positive event, the first
  spawn of a pool, no trigger, totem, critter or vehicle), with the
  definitions import_world_catalog.npc_record compiles;
- writes `phasespawns.idx`, the phasemask of every catalog spawn whose mask
  is not 1 (a spawn not listed has mask 1):
    WPPHSP1\\0, u32 count, u32 width 8, then (u32 guid, u32 phasemask), by guid;
- writes `phaseareas.idx`, the spell_area rows of the spells with a phase
  aura, with that spell's phase mask:
    WPPHAR1\\0, u32 count, u32 width 40, then (u32 spell, u32 area,
    u32 questStart, u32 questStartStatus, u32 questEnd, u32 questEndStatus,
    i32 auraSpell, u32 raceMask, u32 phaseMask, u8 gender, u8 autocast,
    u16 0), sorted by (area, spell, questStart, auraSpell, raceMask, gender).

Other effects of the phase spells (an invisibility detection, a dummy) and
the spell_area rows of spells without a phase aura are not carried.
"""
from __future__ import annotations
import argparse, collections, hashlib, json, math, struct, tarfile, tempfile
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from import_world_catalog import npc_record, NEUTRAL_FACTIONS, AGGRESSIVE_FACTIONS, CELL  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402
from patch_trigger_catalog import load_tables, read_spawns, write_spawns, mark_trigger  # noqa: E402

ARCHIVE = HERE / 'phase_source_sql.tar.gz'
ARCHIVE_SHA256 = 'ad1824d8401c63f216f36070ee89676431df0a2911f3a042e6c4c5f07cb5b11f'
SPAWN_MAGIC, AREA_MAGIC = b'WPPHSP1\0', b'WPPHAR1\0'
EFFECT_APPLY_AURA, AURA_PHASE = 6, 261


def spell_area_rows():
    data = ARCHIVE.read_bytes()
    assert hashlib.sha256(data).hexdigest() == ARCHIVE_SHA256, 'Unexpected phase source archive'
    with tempfile.TemporaryDirectory() as directory, tarfile.open(ARCHIVE) as tar:
        tar.extract('spell_area.sql', directory, filter='data')
        return list(sql_rows(Path(directory) / 'spell_area.sql', 'spell_area'))


def phase_masks(dbc: Path):
    """spell -> OR of its SPELL_AURA_PHASE MiscValues (Spell.dbc)."""
    data = (dbc / 'Spell.dbc').read_bytes()
    magic, count, fields, size, strings = struct.unpack_from('<4s4I', data)
    assert magic == b'WDBC'
    out = {}
    for i in range(count):
        row = struct.unpack_from('<%dI' % fields, data, 20 + i * size)
        mask = 0
        for k in range(3):
            if row[71 + k] == EFFECT_APPLY_AURA and row[95 + k] == AURA_PHASE:
                mask |= row[110 + k]
        if mask:
            out[row[0]] = mask
    return out


# 4.1451 a character's phase aura (AuraEffect::HandlePhase): a spell whose every effect is APPLY_AURA at the caster
# (TARGET_UNIT_CASTER 1) or the cast's target (TARGET_UNIT_TARGET_ALLY 21 / _ANY 25), no second target, of SPELL_AURA_PHASE
# (261, a non-zero mask) beside the client's SCREEN_EFFECT (260) and a ROOT (26, the realm does not hold the character
# for it) - timed or UntilRemoved (SpellDuration -1). include/game/local_spell_import.hpp decodes the same shape
# (buffPhaseMask, buffPhaseAtCaster); the item uses, quest source and reward spells, goobers and SmartAI casts apply it.
PHASE_AURA_COMPANIONS = (260, 26)


def player_phase_aura(row, durations=None):
    """(phase mask, at caster) of a character phase aura spell row (Spell.dbc), or None."""
    if row is None:
        return None
    effects = [k for k in range(3) if row[71 + k]]
    mask, targets = 0, set()
    for k in effects:
        if row[71 + k] != EFFECT_APPLY_AURA or row[89 + k] or row[86 + k] not in (1, 21, 25):
            return None
        if row[95 + k] == AURA_PHASE and row[110 + k]:
            mask |= row[110 + k]
            targets.add(row[86 + k])
        elif row[95 + k] not in PHASE_AURA_COMPANIONS:
            return None
    if not mask or len(targets) != 1:
        return None
    if durations is not None:
        d = durations.get(row[40])
        ms = struct.unpack('<i', struct.pack('<I', d[1]))[0] if d else 0
        if not (0 < ms <= 3600000 or ms == -1):
            return None
    return mask, targets == {1}


def phased_spawns(tables, triggers=False):
    templates = {r['entry']: r for r in tables['creature_template']}
    models = {r['creatureid'] for r in tables['creature_template_model'] if r['creaturedisplayid']}
    events = {r['guid'] for r in tables['game_event_creature'] if r['evententry'] > 0}
    pool_first, pool = {}, {}
    for r in sorted(tables['pool_creature'], key=lambda r: r['guid']):
        if r['guid'] not in events:
            pool_first.setdefault(r['pool_entry'], r['guid'])
        pool[r['guid']] = r['pool_entry']
    out = []
    for r in sorted(tables['creature'], key=lambda r: r['guid']):
        if r['phasemask'] & 1 or not r['phasemask']:
            continue
        t = templates.get(r['id1'])
        if not t or r['id1'] not in models or not r['spawnmask'] & 1 or r['guid'] in events:
            continue
        if r['guid'] in pool and pool_first.get(pool[r['guid']]) != r['guid']:
            continue
        # 4.1683 triggers=True: the phased trigger spawns alone (the scene and target bunnies of the phase chains: the
        # Torch Toss Dummies, the Acherus Dummy, the Soul Font Bunnies, New Avalon Forge / Scarlet Hold, the Wrathgate
        # stalkers). The reference spawns them like any creature (Creature::InitEntry: a trigger is NOT_SELECTABLE
        # with an invisible model); patch_trigger_catalog.py places only the triggers installed SmartAI rows name.
        if triggers:
            if t['flags_extra'] & 128 and not t['vehicleid']:
                out.append(r)
            continue
        if t['type'] in (0, 8, 10) or t['flags_extra'] & 128 or t['vehicleid']:
            continue
        out.append(r)
    return out


def patch(catalog: Path, tables, rules, masks):
    manifest = json.loads((catalog / 'manifest.json').read_text())
    maps = {m['id'] for m in manifest['maps']}
    npcs = read_pack(catalog / 'npcs.pack')
    templates = {r['entry']: r for r in tables['creature_template']}
    stats = {(r['level'], r['class']): r for r in tables['creature_classlevelstats']}
    models = {}
    for r in sorted(tables['creature_template_model'], key=lambda r: r['idx']):
        if r['creaturedisplayid']:
            models.setdefault(r['creatureid'], r)
    model_info = {r['displayid']: r for r in tables['creature_model_info']}
    immunities = {r['id']: r for r in tables['creature_immunities']}
    resistances = collections.defaultdict(lambda: [0] * 6)
    for r in tables['creature_template_resistance']:
        if 1 <= r['school'] <= 6:
            resistances[r['creatureid']][r['school'] - 1] = max(0, min(65535, r['resistance'] or 0))
    rows = [r for r in phased_spawns(tables) if r['map'] in maps]
    added = []
    for r in rows:
        e = r['id1']
        if e in npcs:
            continue
        t = templates[e]
        hostile = t['faction'] in NEUTRAL_FACTIONS | AGGRESSIVE_FACTIONS and not t['npcflag']
        npcs[e] = npc_record(e, t, stats, models, model_info, immunities, resistances, min(300, max(15, r['spawntimesecs'])),
                             hostile=hostile, aggressive_faction=t['faction'] in AGGRESSIVE_FACTIONS, quest_giver=False, loot=[])
        added.append(e)
    trigger_rows = [r for r in phased_spawns(tables, triggers=True) if r['map'] in maps]  # 4.1683
    for r in trigger_rows:
        e = r['id1']
        if e in npcs:
            continue
        t = templates[e]
        npcs[e] = mark_trigger(npc_record(e, t, stats, models, model_info, immunities, resistances,
                                          min(300, max(15, r['spawntimesecs'])), hostile=False, aggressive_faction=False,
                                          quest_giver=False, loot=[]))
        added.append(e)
    if added:
        write_pack(catalog / 'npcs.pack', npcs)
    cells = read_spawns(catalog)
    present = {s[0] for values in cells.values() for s in values}
    new = 0
    rows = rows + trigger_rows
    for r in rows:
        if r['guid'] in present:
            continue
        key = (r['map'], math.floor(r['position_x'] / CELL), math.floor(r['position_y'] / CELL))
        cells.setdefault(key, []).append((r['guid'], r['id1'], r['map'], r['position_x'], r['position_y'], r['position_z'], r['orientation']))
        present.add(r['guid'])
        new += 1
    if new:
        write_spawns(catalog, cells)
    phase_of = {r['guid']: r['phasemask'] & 0xffffffff for r in tables['creature']}
    listed = sorted((guid, phase_of[guid]) for guid in present if guid in phase_of and phase_of[guid] != 1)
    with (catalog / 'phasespawns.idx').open('wb') as f:
        f.write(struct.pack('<8sII', SPAWN_MAGIC, len(listed), 8))
        for guid, mask in listed:
            f.write(struct.pack('<II', guid, mask))
    area_rows = []
    for r in rules:
        mask = masks.get(r['spell'])
        if not mask:
            continue
        area_rows.append((r['area'], r['spell'], r['quest_start'], r['aura_spell'], r['racemask'], r['gender'],
                          r['quest_start_status'] & 0xffffffff, r['quest_end'], r['quest_end_status'] & 0xffffffff, r['autocast'], mask))
    area_rows.sort()
    with (catalog / 'phaseareas.idx').open('wb') as f:
        f.write(struct.pack('<8sII', AREA_MAGIC, len(area_rows), 40))
        for area, spell, qs, aura, race, gender, qss, qe, qes, auto, mask in area_rows:
            f.write(struct.pack('<IIIIIIiIIBBH', spell, area, qs, qss, qe, qes, aura, race & 0xffffffff, mask, gender & 0xff, 1 if auto else 0, 0))
    manifest = json.loads((catalog / 'manifest.json').read_text())
    counts = collections.Counter(s[2] for values in cells.values() for s in values)
    for m in manifest['maps']:
        m['spawnCount'] = counts.get(m['id'], 0)
    (catalog / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n')
    fingerprint = refresh_manifest(catalog)
    by_mask = collections.Counter(r['phasemask'] for r in rows)
    # 4.1683 the P14 phasing measure: of the reference's phased creature spawns that PoolMgr / the spawn rules place
    # (a catalog map, normal difficulty, no positive game event, the first max_limit members of a pool), how many the
    # catalog places; and of the spell_area rows of the phase spells, how many phaseareas.idx carries.
    events = {r['guid'] for r in tables['game_event_creature'] if r['evententry'] > 0}
    from patch_quest_catalog import _object_pool_limits  # 4.1683 lazily: patch_quest_catalog imports this module
    limits = _object_pool_limits()
    members = collections.defaultdict(list)
    for r in sorted(tables['pool_creature'], key=lambda r: r['guid']):
        if r['guid'] not in events:
            members[r['pool_entry']].append(r['guid'])
    beyond = {guid for pool, guids in members.items() for guid in guids[limits[pool]:]}
    eligible = [r for r in tables['creature'] if r['phasemask'] and not r['phasemask'] & 1 and r['map'] in maps and
                r['spawnmask'] & 1 and r['guid'] not in events and r['guid'] not in beyond and r['id1'] in templates]
    placed = sum(1 for r in eligible if r['guid'] in present)
    area_total = sum(1 for r in rules if r['spell'] in masks)
    return {'phasedSpawns': len(rows), 'spawnsAdded': new, 'definitionsAdded': len(added), 'listedSpawns': len(listed),
            'phaseAreaRows': len(area_rows), 'phaseSpells': len({row[1] for row in area_rows}),
            'phasedTriggerSpawns': len(trigger_rows),
            'measure': {'acPhasedSpawns': len(eligible), 'acPhasedSpawnsPlaced': placed,
                        'acPhaseAreaRows': area_total, 'acPhaseAreaRowsCarried': len(area_rows)},
            'spawnsByMask': {str(k): v for k, v in sorted(by_mask.items())}, 'fingerprint': fingerprint}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--dbc', type=Path, required=True)
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/PHASE_CATALOG_REPORT.json')
    args = parser.parse_args()
    report = patch(args.catalog, load_tables(args.world_archive), spell_area_rows(), phase_masks(args.dbc))
    args.output_report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'spawnsByMask'}))


if __name__ == '__main__':
    main()
