#!/usr/bin/env python3
"""The creatures of CreatureType 0 and 10 in the world catalog (3.06).

import_world_catalog.py leaves out every creature of CreatureType 0 (none)
and 10 (not specified) together with the triggers and critters, on the
assumption that they are invisible bunnies and stalkers. The reference
gives these types no special treatment: Creature::InitEntry and the spawn
code handle them like any other creature, and only
CREATURE_FLAG_EXTRA_TRIGGER (flags_extra 0x80) makes a trigger. Among them
are dungeon and raid bosses (Aku'mai, Ironaya, the Ahn'Qiraji and Zul'Gurub
bosses, Loken, Maiden of Grief), the oozes, silithid and wasps of the open
world, and the Vekniss drones of Ahn'Qiraji; 2.84 (patch_giver_catalog.py)
already added the quest givers among them.

This tool adds every remaining spawn of those two types under the
compiler's other spawn rules: a template with a model, a catalog map, normal
difficulty, no positive game_event membership (patch_event_spawn_catalog.py
owns the holiday spawns), the first spawn of a pool, no trigger flag and no
vehicle (patch_vehicle_catalog.py). Unlike the base import it takes any
phase mask, as patch_phase_catalog.py does for the other types; rerun that
tool afterwards to index the masks that are not 1. Missing definitions are
compiled with import_world_catalog.npc_record and the compiler's own rules:
hostility from the faction lists, the shortest respawn of the placed spawns
capped at 300 s, and the compiler's loot selection (the catalog quests'
collect items first, at most two ordinary direct drops, eight in all); quest
drops of the expanded quests follow from patch_quest_catalog.py. A
summon-only definition (patch_summon_catalog.py) of such a template becomes
the placed creature's definition. The manifest fingerprint is refreshed; a
rerun writes the same files.
"""
from __future__ import annotations
import argparse, collections, json, math
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_world_catalog import npc_record, NEUTRAL_FACTIONS, AGGRESSIVE_FACTIONS, CELL  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402
from patch_trigger_catalog import read_spawns, write_spawns  # noqa: E402
from patch_vehicle_catalog import load_tables as load_world  # noqa: E402

UNTYPED = (0, 10)
CREATURE_FLAG_EXTRA_TRIGGER = 0x80


def untyped_spawns(tables, maps):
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
        t = templates.get(r['id1'])
        if not t or t['type'] not in UNTYPED or r['id1'] not in models or r['map'] not in maps:
            continue
        if t['flags_extra'] & CREATURE_FLAG_EXTRA_TRIGGER or t['vehicleid'] or not r['spawnmask'] & 1 or not r['phasemask'] or r['guid'] in events:
            continue
        if r['guid'] in pool and pool_first.get(pool[r['guid']]) != r['guid']:
            continue
        out.append(r)
    return out


def compiler_loot(template, direct, questdrops, items):
    """import_world_catalog.compile_catalog's selection for one creature."""
    selected, ordinary = [], 0
    for r in sorted(direct[template['lootid']], key=lambda r: (r['item'] not in questdrops, -r['chance'], r['item'])):
        if r['questrequired'] and r['item'] not in questdrops:
            continue
        if r['item'] not in questdrops:
            if ordinary >= 2:
                continue
            ordinary += 1
        if len(selected) < 8:
            selected.append({'itemId': r['item'], 'count': max(1, min(65535, r['mincount']))})
    return [s for s in selected if s['itemId'] in items]


def patch(catalog: Path, tables):
    manifest = json.loads((catalog / 'manifest.json').read_text())
    maps = {m['id'] for m in manifest['maps']}
    npcs = read_pack(catalog / 'npcs.pack')
    items = set(read_pack(catalog / 'items.pack'))
    questdrops = {o['entry'] for q in read_pack(catalog / 'quests.pack').values() for o in q.get('objectives', []) if o['type'] == 'collect'}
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
    direct = collections.defaultdict(list)
    for r in tables['creature_loot_template']:
        if r['item'] > 0 and not r['reference'] and r['lootmode'] & 1:
            direct[r['entry']].append(r)
    rows = untyped_spawns(tables, maps)
    respawn = {}
    for r in rows:
        respawn[r['id1']] = min(respawn.get(r['id1'], 300), max(15, r['spawntimesecs']))
    added, replaced = [], []
    for e in sorted(respawn):
        if e in npcs and not npcs[e].get('summonOnly'):
            continue
        t = templates[e]
        hostile = t['faction'] in NEUTRAL_FACTIONS | AGGRESSIVE_FACTIONS and not t['npcflag']
        record = npc_record(e, t, stats, models, model_info, immunities, resistances, min(300, respawn[e]), hostile=hostile,
                            aggressive_faction=t['faction'] in AGGRESSIVE_FACTIONS, quest_giver=False,
                            loot=compiler_loot(t, direct, questdrops, items) if hostile else [])
        (replaced if e in npcs else added).append(e)
        npcs[e] = record
    if added or replaced:
        write_pack(catalog / 'npcs.pack', npcs)
    cells = read_spawns(catalog)
    present = {s[0] for values in cells.values() for s in values}
    new = 0
    for r in rows:
        if r['guid'] in present:
            continue
        key = (r['map'], math.floor(r['position_x'] / CELL), math.floor(r['position_y'] / CELL))
        cells.setdefault(key, []).append((r['guid'], r['id1'], r['map'], r['position_x'], r['position_y'], r['position_z'], r['orientation']))
        present.add(r['guid'])
        new += 1
    if new:
        write_spawns(catalog, cells)
    manifest = json.loads((catalog / 'manifest.json').read_text())
    counts = collections.Counter(s[2] for values in cells.values() for s in values)
    for m in manifest['maps']:
        m['spawnCount'] = counts.get(m['id'], 0)
    (catalog / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n')
    fingerprint = refresh_manifest(catalog)
    instance_maps = {m['id'] for m in manifest['maps'] if m.get('instanceMap')}
    entries = {r['id1'] for r in rows}
    return {'untypedSpawns': len(rows), 'spawnsAdded': new, 'definitionsAdded': len(added), 'summonOnlyReplaced': len(replaced),
            'entries': len(entries), 'hostileEntries': sum(1 for e in entries if npcs[e].get('hostile')),
            'instanceSpawns': sum(1 for r in rows if r['map'] in instance_maps),
            'phasedSpawns': sum(1 for r in rows if not r['phasemask'] & 1),
            'spawnsInCatalog': sum(1 for r in rows if r['guid'] in present), 'fingerprint': fingerprint}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/UNTYPED_CATALOG_REPORT.json')
    args = parser.parse_args()
    report = patch(args.catalog, load_world(args.world_archive))
    args.output_report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
