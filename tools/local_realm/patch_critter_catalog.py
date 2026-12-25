#!/usr/bin/env python3
"""The critters in the world catalog (4.1424).

import_world_catalog.py leaves out every creature of CreatureType 8
(CREATURE_TYPE_CRITTER) together with the triggers and totems. The reference
spawns them like any other creature: the rabbits, rats, snakes, toads, deer
and sheep of the open world, and the ones the quests need (the Scalawag
Frogs, the Fjord Turkeys, the plagued and captured animals).

This tool adds every critter spawn under patch_untyped_catalog.py's rules
(a template with a model, a catalog map, normal difficulty, no positive
game_event membership, the first spawn of a pool, no trigger flag, no
vehicle, any phase mask - rerun patch_phase_catalog.py for the masks that are
not 1) and compiles the missing definitions the same way; each definition
carries `critter`, by which the runtime streams critters only into the
roster slots the other creatures leave free (LocalGameplay::MaxNpcs). Rerun
patch_motion_catalog.py afterwards for their random movement. The manifest
fingerprint is refreshed; a rerun writes the same files.
"""
from __future__ import annotations
import argparse, json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import patch_untyped_catalog  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402
from patch_vehicle_catalog import load_tables as load_world  # noqa: E402

CREATURE_TYPE_CRITTER = 8


def patch(catalog: Path, tables):
    patch_untyped_catalog.UNTYPED = (CREATURE_TYPE_CRITTER,)
    try:
        report = patch_untyped_catalog.patch(catalog, tables)
    finally:
        patch_untyped_catalog.UNTYPED = (0, 10)
    critters = {r['entry'] for r in tables['creature_template'] if r['type'] == CREATURE_TYPE_CRITTER}
    npcs = read_pack(catalog / 'npcs.pack')
    marked = 0
    for entry in critters & set(npcs):
        if not npcs[entry].get('critter'):
            npcs[entry]['critter'] = True
            marked += 1
    if marked:
        write_pack(catalog / 'npcs.pack', npcs)
    report = {'critterSpawns': report['untypedSpawns'], 'spawnsAdded': report['spawnsAdded'], 'definitionsAdded': report['definitionsAdded'],
              'summonOnlyReplaced': report['summonOnlyReplaced'], 'entries': report['entries'], 'hostileEntries': report['hostileEntries'],
              'instanceSpawns': report['instanceSpawns'], 'phasedSpawns': report['phasedSpawns'],
              'definitionsMarked': sum(1 for e in critters if npcs.get(e, {}).get('critter')), 'fingerprint': refresh_manifest(catalog)}
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/CRITTER_CATALOG_REPORT.json')
    args = parser.parse_args()
    report = patch(args.catalog, load_world(args.world_archive))
    args.output_report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
