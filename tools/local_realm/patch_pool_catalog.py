#!/usr/bin/env python3
"""The creature pools' further members (4.1425).

PoolMgr keeps pool_template.max_limit members of a pool spawned at once
(PoolGroup::SpawnObject; 0: every member) and picks them at random as they
respawn. The world catalog and its patch tools place the first spawn of a
pool only. This tool places the pool's first max_limit members (by spawn
guid, a pool under a mother pool keeps one) under the other spawn rules of
patch_untyped_catalog.py (a template with a model, a catalog map, normal
difficulty, no positive game_event membership, no trigger flag, no vehicle,
any phase mask - rerun patch_phase_catalog.py), with missing definitions
compiled the same way: the Havenshire horses, the Outland and Northrend gas
clouds, the Whip Lashers. The random choice among the members is not
modelled: the placed members are fixed. The manifest fingerprint is
refreshed; a rerun writes the same files.
"""
from __future__ import annotations
import argparse, collections, json, math
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_world_catalog import npc_record, NEUTRAL_FACTIONS, AGGRESSIVE_FACTIONS, CELL  # noqa: E402
from patch_quest_catalog import _object_pool_limits  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402
from patch_trigger_catalog import read_spawns, write_spawns  # noqa: E402
from patch_untyped_catalog import compiler_loot  # noqa: E402
from patch_vehicle_catalog import load_tables as load_world  # noqa: E402

CREATURE_FLAG_EXTRA_TRIGGER = 0x80


def pool_rows(tables, maps):
    templates = {r['entry']: r for r in tables['creature_template']}
    models = {r['creatureid'] for r in tables['creature_template_model'] if r['creaturedisplayid']}
    events = {r['guid'] for r in tables['game_event_creature'] if r['evententry'] > 0}
    spawns = {r['guid']: r for r in tables['creature']}
    limits = _object_pool_limits()
    members = collections.defaultdict(list)
    for r in sorted(tables['pool_creature'], key=lambda r: r['guid']):
        if r['guid'] not in events:
            members[r['pool_entry']].append(r['guid'])
    out = []
    for pool in sorted(members):
        for guid in members[pool][1:limits[pool]]:
            r = spawns.get(guid)
            t = templates.get(r['id1']) if r else None
            if not t or r['id1'] not in models or r['map'] not in maps or t['flags_extra'] & CREATURE_FLAG_EXTRA_TRIGGER or t['vehicleid'] or \
                    not r['spawnmask'] & 1 or not r['phasemask']:
                continue
            out.append(r)
    return out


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
    rows = pool_rows(tables, maps)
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
    return {'poolSpawns': len(rows), 'spawnsAdded': new, 'definitionsAdded': added, 'summonOnlyReplaced': replaced,
            'entries': sorted({r['id1'] for r in rows}), 'fingerprint': refresh_manifest(catalog)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/POOL_CATALOG_REPORT.json')
    args = parser.parse_args()
    report = patch(args.catalog, load_world(args.world_archive))
    args.output_report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
