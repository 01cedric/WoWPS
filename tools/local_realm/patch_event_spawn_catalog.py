#!/usr/bin/env python3
"""Add the holiday creatures of the scheduled world events to a catalog (2.73).

import_world_catalog.py leaves out every spawn of a positive game event
(game_event_creature), so the vendors, quest givers and celebrants of the
holidays never appear. The runtime already runs the world events of the
reviewed content (assets/local_realm/reviewed_original_content.json: the
supported holidays with their wall-clock stages, and the interval events).

This tool adds, for every one of those events, the spawns of
game_event_creature under the compiler's spawn rules (template and model,
normal difficulty, baseline phase, the first spawn of a pool, no trigger
(4.1334 but one the installed SmartAI rows need) or critter (4.1598 vehicles count like any); since 3.06 the creature types 0 and 10 count like any
other, see patch_untyped_catalog.py). Missing definitions are compiled with
import_world_catalog.npc_record, carry no loot and take the compiler's
hostility lists. It writes `eventspawns.idx`, the event of every such spawn:

  WPEVSP1\\0, u32 count, u32 width 8, then (u32 spawn guid, u32 game_event
  id), sorted by guid.

The runtime streams such a spawn only while its event is active and
removes it when the event ends (GameEventMgr::GameEventSpawn / Unspawn).
4.1795 a negative membership adds (spawn guid, event | 0x80000000): the
spawn leaves while that event runs (event_absences). The
manifest fingerprint is refreshed; a rerun writes the same files.
"""
from __future__ import annotations
import argparse, collections, json, math, struct
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_world_catalog import npc_record, NEUTRAL_FACTIONS, AGGRESSIVE_FACTIONS, CELL  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402
from patch_trigger_catalog import load_tables, read_spawns, write_spawns  # noqa: E402

EVENT_ID_BASE = 0x70000000
EVENT_MAGIC = b'WPEVSP1\0'
# 4.1795 an eventspawns.idx row of a negative membership: the spawn leaves while that event runs.
ABSENCE_BIT = 0x80000000


def scheduled_events(content: Path):
    """The game_event ids the reviewed content schedules."""
    data = json.loads(content.read_text())
    # 4.1703 and the events a ported script starts itself (forcedEvents: the Sun's Reach phases, local_suns_reach.inc).
    return {e['id'] - EVENT_ID_BASE for e in data.get('worldEvents', []) if e['id'] > EVENT_ID_BASE} | set(data.get('forcedEvents', []))


def installed_triggers(report=HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'):
    """4.1334 the trigger creatures the installed SmartAI rows need (the generator report's triggerEntries):
    patch_trigger_catalog.py marks their definitions; their event spawns stream with the event like any."""
    return frozenset(json.loads(report.read_text()).get('triggerEntries', ())) if report.exists() else frozenset()


def event_spawns(tables, events, triggers=frozenset()):
    templates = {r['entry']: r for r in tables['creature_template']}
    models = {r['creatureid'] for r in tables['creature_template_model'] if r['creaturedisplayid']}
    membership = collections.defaultdict(set)
    for r in tables['game_event_creature']:
        membership[r['guid']].add(r['evententry'])
    pool_first, pool = {}, {}
    for r in sorted(tables['pool_creature'], key=lambda r: r['guid']):
        pool_first.setdefault(r['pool_entry'], r['guid'])
        pool[r['guid']] = r['pool_entry']
    out = []
    for r in sorted(tables['creature'], key=lambda r: r['guid']):
        ids = membership.get(r['guid'])
        # Positive memberships only (a negative one: the base import owns that spawn's absence). 4.1366 a spawn of
        # several events (the holiday Commoners) streams while any scheduled one of them runs - GameEventMgr's
        # GameEventUnspawn keeps it for another active event (hasCreatureActiveEventExcept): one row per such event.
        if not ids or any(e <= 0 for e in ids) or not ids & set(events):
            continue
        t = templates.get(r['id1'])
        if not t or r['id1'] not in models or not r['spawnmask'] & 1 or not r['phasemask'] & 1:
            continue
        if r['guid'] in pool and pool_first.get(pool[r['guid']]) != r['guid']:
            continue
        # 3.06: CreatureType 0 and 10 are ordinary creatures (patch_untyped_catalog.py).
        # 4.1598 a vehicle spawn of a scheduled event streams like any (GameEventSpawn makes no difference): today only
        # Pilgrim's Bounty's Bountiful Table (32823), whose accessories (local_vehicle_accessories.inc) seat its chairs.
        # patch_vehicle_catalog.py's vehicle_spawns() still leaves event spawns to this tool.
        # 4.1814 a critter of a scheduled event streams like any (GameEventSpawn makes no difference; patch_critter_catalog.py
        # leaves the event spawns out): Hallow's End's Belfry Bats (10716, event 73). Its definition carries `critter`.
        if t['flags_extra'] & 128 and r['id1'] not in triggers:
            continue
        out.extend((r, e) for e in sorted(ids & set(events)))
    return out


def event_absences(tables, events, present):
    """4.1795 GameEventMgr::ApplyNewEvent's GameEventUnspawn(-event) / UnApplyEvent's GameEventSpawn(-event): a spawn
    with a negative game_event_creature membership (the base import places it) leaves while that event runs and comes
    back when it ends - the Darkmoon Faire's, Brewfest's and Hallow's End's displaced townsfolk, Pyrewood Village's
    daytime villagers, the Evening's daytime crowd, the Sun's Reach phases' earlier defenders. (guid, event | ABSENCE_BIT)
    for every such membership of a scheduled event whose spawn the catalog places."""
    return sorted((r['guid'], -r['evententry'] | ABSENCE_BIT) for r in tables['game_event_creature']
                  if r['evententry'] < 0 and -r['evententry'] in events and r['guid'] in present)


def patch(catalog: Path, tables, events):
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
    rows = event_spawns(tables, events, installed_triggers())
    added = []
    for r, _ in {r['guid']: (r, e) for r, e in rows}.values():
        e = r['id1']
        if e in npcs:
            continue
        t = templates[e]
        hostile = t['faction'] in NEUTRAL_FACTIONS | AGGRESSIVE_FACTIONS and not t['npcflag']
        npcs[e] = npc_record(e, t, stats, models, model_info, immunities, resistances, min(300, max(15, r['spawntimesecs'])),
                             hostile=hostile, aggressive_faction=t['faction'] in AGGRESSIVE_FACTIONS, quest_giver=False, loot=[])
        if t['type'] == 8:
            npcs[e]['critter'] = True  # 4.1814 as patch_critter_catalog.py marks its critters (the roster's free slots)
        added.append(e)
    if added:
        write_pack(catalog / 'npcs.pack', npcs)
    cells = read_spawns(catalog)
    present = {s[0] for values in cells.values() for s in values}
    new = 0
    for r, _ in {r['guid']: (r, e) for r, e in rows}.values():
        if r['guid'] in present:
            continue
        key = (r['map'], math.floor(r['position_x'] / CELL), math.floor(r['position_y'] / CELL))
        cells.setdefault(key, []).append((r['guid'], r['id1'], r['map'], r['position_x'], r['position_y'], r['position_z'], r['orientation']))
        present.add(r['guid'])
        new += 1
    if new:
        write_spawns(catalog, cells)
    absences = event_absences(tables, set(events), present)
    gates = sorted({(r['guid'], event) for r, event in rows} | set(absences))
    with (catalog / 'eventspawns.idx').open('wb') as f:
        f.write(struct.pack('<8sII', EVENT_MAGIC, len(gates), 8))
        for guid, event in gates:
            f.write(struct.pack('<II', guid, event))
    manifest = json.loads((catalog / 'manifest.json').read_text())
    counts = collections.Counter(s[2] for values in cells.values() for s in values)
    for m in manifest['maps']:
        m['spawnCount'] = counts.get(m['id'], 0)
    (catalog / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n')
    fingerprint = refresh_manifest(catalog)
    by_event = collections.Counter(event for _, event in rows)
    return {'events': sorted(events), 'eventSpawns': len(rows), 'eventAbsences': len(absences), 'spawnsAdded': new, 'definitionsAdded': len(added),
            'spawnsByEvent': {str(k): v for k, v in sorted(by_event.items())}, 'fingerprint': fingerprint}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--content', type=Path, default=HERE.parent.parent / 'assets/local_realm/reviewed_original_content.json')
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/EVENT_SPAWN_CATALOG_REPORT.json')
    args = parser.parse_args()
    report = patch(args.catalog, load_tables(args.world_archive), scheduled_events(args.content))
    args.output_report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'spawnsByEvent'}))


if __name__ == '__main__':
    main()
