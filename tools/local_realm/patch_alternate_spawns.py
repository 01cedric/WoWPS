#!/usr/bin/env python3
"""The alternate entries of the creature spawns (4.1418).

A `creature` row names up to three templates (id1, id2, id3);
Creature::LoadCreatureFromDB and Creature::Respawn pick one at random
(GetRandomId: id1 alone without an id2, else one of the non-zero ids, each
with the same weight - a repeated id counts twice). The world catalog placed
id1 only. This tool

  * adds the missing definitions of the alternates of the catalog's spawns to
    npcs.pack, compiled as patch_untyped_catalog.py compiles its creatures
    (import_world_catalog.npc_record, the faction lists' hostility, the
    shortest respawn of the spawns capped at 300 s, the compiler's loot
    selection); a summon-only definition of such a template becomes the
    placed creature's definition;
  * writes include/game/local_spawn_alternates_generated.inc: {spawn guid,
    id1, id2, id3} of the catalog spawns with a usable alternate (a template with
    a model, no trigger flag, no vehicle), in guid order. The runtime rolls
    the entry at the spawn and at every respawn.

A rerun writes the same files.
"""
from __future__ import annotations
import argparse, collections, json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_world_catalog import npc_record, NEUTRAL_FACTIONS, AGGRESSIVE_FACTIONS  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402
from patch_trigger_catalog import read_spawns  # noqa: E402
from patch_untyped_catalog import compiler_loot  # noqa: E402
from patch_vehicle_catalog import load_tables as load_world  # noqa: E402

CREATURE_FLAG_EXTRA_TRIGGER = 0x80


def alternate_rows(tables, present):
    """[(guid, id1, id2, id3)] of the placed spawns with a usable alternate."""
    templates = {r['entry']: r for r in tables['creature_template']}
    models = {r['creatureid'] for r in tables['creature_template_model'] if r['creaturedisplayid']}

    def usable(entry):
        t = templates.get(entry)
        return bool(t) and entry in models and not t['flags_extra'] & CREATURE_FLAG_EXTRA_TRIGGER and not t['vehicleid']
    out = []
    for r in sorted(tables['creature'], key=lambda r: r['guid']):
        if r['guid'] not in present or present[r['guid']] != r['id1'] or not r['id2']:
            continue
        # GetRandomId reads id3 only beside an id2.
        if not usable(r['id2']) or (r['id3'] and not usable(r['id3'])):
            continue
        if r['id2'] == r['id1'] and r['id3'] in (0, r['id1']):
            continue
        out.append((r['guid'], r['id1'], r['id2'], r['id3']))
    return out


def pool_alternate_rows(tables, present, taken=frozenset()):
    """P15 [(guid, id1, id2, id3)] of the co-located creature pools: pool_template.max_limit 1, two or three equal-chanced
    members (pool_creature.chance 0) whose `creature` rows stand on one spot (map, position, orientation) with the same spawn
    time, movement, wander distance, spawn and phase masks, none of them with a guid's own SmartAI row. PoolGroup<Creature>::
    SpawnObject picks one member (EqualChanced, RandomResize) at the map's start and again as the active one respawns - the
    triggering member may be picked again (ReSpawn1Object) - so the spot holds each member's template with the same weight,
    rolled anew at every respawn: Creature::GetRandomId's rule over the members' entries, carried on the placed member (the
    first by guid, the catalog's). The Webbed Crusaders of Scourge Tactics (13008): pools 7001-7030, a Webbed Crusader 30268
    (its ambusher) or 30273 (a Freed Crusader and the credit). NOT kept: the other member's own guid (nothing reads it)."""
    from patch_quest_catalog import _object_pool_limits
    limits = _object_pool_limits()
    spawns = {r['guid']: r for r in tables['creature']}
    guid_rows = {-r['entryorguid'] for r in tables.get('smart_scripts', ()) if r['entryorguid'] < 0 and r['source_type'] == 0}
    addons = {r['guid']: tuple(sorted((k, v) for k, v in r.items() if k != 'guid')) for r in tables.get('creature_addon', ())}
    members = collections.defaultdict(list)
    for r in sorted(tables['pool_creature'], key=lambda r: r['guid']):
        members[r['pool_entry']].append(r)
    templates = {r['entry']: r for r in tables['creature_template']}
    models = {r['creatureid'] for r in tables['creature_template_model'] if r['creaturedisplayid']}

    def usable(entry):
        t = templates.get(entry)
        return bool(t) and entry in models and not t['flags_extra'] & CREATURE_FLAG_EXTRA_TRIGGER and not t['vehicleid']
    out = []
    for pool in sorted(members):
        ms = members[pool]
        rows = [spawns.get(m['guid']) for m in ms]
        if limits[pool] != 1 or not 2 <= len(ms) <= 3 or any(m['chance'] for m in ms) or any(r is None for r in rows):
            continue
        same = {(r['map'], r['position_x'], r['position_y'], r['position_z'], r['orientation'], r['spawntimesecs'], r['movementtype'],
                 r['wander_distance'], r['spawnmask'], r['phasemask']) for r in rows}
        first = rows[0]
        if len(same) != 1 or any(r['id2'] for r in rows) or any(r['guid'] in guid_rows for r in rows) or \
                len({addons.get(r['guid']) for r in rows}) != 1 or \
                present.get(first['guid']) != first['id1'] or first['guid'] in taken or \
                any(r['guid'] in present for r in rows[1:]) or not all(usable(r['id1']) for r in rows) or \
                len({r['id1'] for r in rows}) < 2:
            continue
        ids = [r['id1'] for r in rows] + [0] * (3 - len(rows))
        out.append((first['guid'], ids[0], ids[1], ids[2]))
    return out


def patch(catalog: Path, tables, output: Path):
    npcs = read_pack(catalog / 'npcs.pack')
    items = set(read_pack(catalog / 'items.pack'))
    questdrops = {o['entry'] for q in read_pack(catalog / 'quests.pack').values() for o in q.get('objectives', []) if o['type'] == 'collect'}
    cells = read_spawns(catalog)
    present = {s[0]: s[1] for values in cells.values() for s in values}
    rows = alternate_rows(tables, present)
    rows = sorted(rows + pool_alternate_rows(tables, present, {r[0] for r in rows}))  # P15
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
    spawn_time = {r['guid']: r['spawntimesecs'] for r in tables['creature']}
    respawn = {}
    for guid, _, id2, id3 in rows:
        for e in (id2, id3):
            if e:
                respawn[e] = min(respawn.get(e, 300), max(15, spawn_time[guid]))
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
    fingerprint = refresh_manifest(catalog)
    lines = ['// Generated by tools/local_realm/patch_alternate_spawns.py - do not edit.',
             '// {spawn guid, id1, id2, id3}: Creature::GetRandomId picks one of id1, id2 and (non-zero) id3 (P15 or the members of a',
             '// co-located equal-chance pool of one, PoolGroup<Creature>::SpawnObject).']
    lines += ['{%du,%du,%du,%du},' % row for row in rows]
    output.write_text('\n'.join(lines) + '\n')
    return {'spawns': len(rows), 'alternateEntries': len(respawn), 'definitionsAdded': added, 'summonOnlyReplaced': replaced,
            'fingerprint': fingerprint}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--output', type=Path, default=HERE.parent.parent / 'include/game/local_spawn_alternates_generated.inc')
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/ALTERNATE_SPAWN_REPORT.json')
    args = parser.parse_args()
    tables = load_world(args.world_archive)
    import tarfile, tempfile  # P15 the guid SmartAI rows and addons of the pool members (pool_alternate_rows)
    from import_azerothcore import sql_rows
    with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'world_script_source_sql.tar.gz') as tar:
        for table in ('smart_scripts', 'creature_addon'):
            tar.extract(table + '.sql', directory, filter='data')
            tables[table] = list(sql_rows(Path(directory) / (table + '.sql'), table))
    report = patch(args.catalog, tables, args.output)
    args.output_report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
