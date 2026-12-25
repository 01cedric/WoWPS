#!/usr/bin/env python3
"""Quest givers of the 'not specified' creature types in the world catalog (2.84).

import_world_catalog.py leaves out every creature of CreatureType 0 (none)
and 10 (not specified), along with triggers, totems and critters: most of
them are invisible bunnies and stalkers. Some are the quest givers and
turn-in points of whole quest chains (Exarch Orelis, A'dal, the Ancients of
Winterspring, spirits and corpses players speak to), so their quests could
not be offered.

This tool adds the spawns of those two types whose template starts or ends
a quest (creature_queststarter / creature_questender) and is not a trigger
(flags_extra & CREATURE_FLAG_EXTRA_TRIGGER), under the compiler's other spawn
rules (template and model, normal difficulty, no positive event, the first
spawn of a pool, any phase mask - patch_phase_catalog.py indexes the masks
that are not 1), with the definitions import_world_catalog.npc_record
compiles (no loot: they are not attackable quest targets). A summon-only
definition (patch_summon_catalog.py) of such a template becomes the placed
creature's definition.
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
import tarfile, tempfile  # noqa: E402
from import_azerothcore import sql_rows  # noqa: E402

GIVER_TYPES = (0, 10)


def giver_entries(archive: Path):
    out = set()
    with tempfile.TemporaryDirectory() as directory, tarfile.open(archive) as tar:
        for table in ('creature_queststarter', 'creature_questender'):
            tar.extract(table + '.sql', directory, filter='data')
            out |= {r['id'] for r in sql_rows(Path(directory) / (table + '.sql'), table)}
    return out


def giver_spawns(tables, maps, givers):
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
        if not t or t['type'] not in GIVER_TYPES or r['id1'] not in givers or r['id1'] not in models or r['map'] not in maps:
            continue
        if t['flags_extra'] & 128 or t['vehicleid'] or not r['spawnmask'] & 1 or not r['phasemask'] or r['guid'] in events:
            continue
        if r['guid'] in pool and pool_first.get(pool[r['guid']]) != r['guid']:
            continue
        out.append(r)
    return out


def patch(catalog: Path, tables, givers):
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
    rows = giver_spawns(tables, maps, givers)
    added, replaced = [], []
    for r in rows:
        e = r['id1']
        if e in npcs and not npcs[e].get('summonOnly'):
            continue
        if e in npcs:
            # patch_summon_catalog.py's summon-only definition of a creature
            # that also stands in the world: the placed spawn's definition.
            replaced.append(e)
        t = templates[e]
        hostile = t['faction'] in NEUTRAL_FACTIONS | AGGRESSIVE_FACTIONS and not t['npcflag']
        npcs[e] = npc_record(e, t, stats, models, model_info, immunities, resistances, min(300, max(15, r['spawntimesecs'])),
                             hostile=hostile, aggressive_faction=t['faction'] in AGGRESSIVE_FACTIONS, quest_giver=False, loot=[])
        if e not in replaced:
            added.append(e)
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
    return {'giverSpawns': len(rows), 'spawnsAdded': new, 'definitionsAdded': len(added), 'summonOnlyReplaced': len(replaced),
            'entries': len({r['id1'] for r in rows}), 'spawnsInCatalog': sum(1 for r in rows if r['guid'] in present),
            'hostileEntries': sum(1 for e in {r['id1'] for r in rows} if npcs[e].get('hostile')), 'fingerprint': fingerprint}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/GIVER_CATALOG_REPORT.json')
    args = parser.parse_args()
    report = patch(args.catalog, load_world(args.world_archive), giver_entries(args.world_archive))
    args.output_report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
