#!/usr/bin/env python3
"""Add the trigger creatures the installed SmartAI rows need to a compiled catalog.

import_world_catalog.py leaves out every spawn of a trigger creature
(creature_template.flags_extra & CREATURE_FLAG_EXTRA_TRIGGER, 0x80). The
reference spawns them like any creature: Creature::InitEntry sets
UNIT_FLAG_NOT_SELECTABLE on a trigger ("trigger creature is always not
selectable and can not be attacked"), ThreatManager never gives it a threat
list, and the update fields show players its invisible model. A trigger with
SmartAI keeps SmartAI (Creature::AIM_Initialize) and runs its rows.

This tool reads the generator report's `triggerEntries`
(tools/local_realm/generate_npc_spell_profiles.py): the installed owners that
are triggers and the trigger creatures the installed rows target. For each
entry it
  - adds or marks the definition (`trigger: true`, NOT_SELECTABLE in
    `unitFlags`, no loot, never a quest giver), with the compiler's formulas
    (import_world_catalog.npc_record);
  - adds the entry's world spawns with the compiler's own spawn rules: normal
    difficulty (spawnMask & 1), any phase (4.1425; patch_phase_catalog.py
    lists the masks), no spawn of a positive game event, and only the first
    member of a creature pool.
Spawns already in the catalog are left untouched. spawns.pack and cells.idx
are rewritten in the compiler's order (cells by map, x, y; spawns by guid);
the manifest's per-map spawn counts and fingerprint are refreshed. A second
run changes nothing.
"""
from __future__ import annotations
import argparse, collections, json, math, struct, tarfile, tempfile
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from import_world_catalog import npc_record, NEUTRAL_FACTIONS, AGGRESSIVE_FACTIONS, MAGIC, CELL  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402

TABLES = ['creature_template', 'creature_template_model', 'creature_model_info', 'creature_classlevelstats',
          'creature_immunities', 'creature_template_resistance', 'creature', 'game_event_creature', 'pool_creature']
CREATURE_FLAG_EXTRA_TRIGGER = 0x80
# P16 trigger creatures whose C++ script the realm ports (include/game/*ports*.inc) and that carry a vehicle id no rider ever
# uses: patch_vehicle_catalog.vehicle_spawns leaves triggers out and this tool refused vehicles, so no rule placed them and
# their ports never ran. npc_ulduar_snow_mound (34146 / 34150 / 34151, Vehicles 392 / 395 / 396 - PortUlduarSnowMound summons
# its Winter Jormungars itself) and npc_orb_carrier (40081, phase 0x20, Vehicle 718 - PortOrbCarrier computes the Shadow Orbs'
# places from its facing, the orbs are not boarded). Placed as plain triggers under the same spawn rules.
PORTED_TRIGGER_VEHICLES = {34146, 34150, 34151, 40081}
UNIT_FLAG_NOT_SELECTABLE = 0x02000000


def load_tables(archive: Path):
    tables = {}
    with tempfile.TemporaryDirectory() as directory, tarfile.open(archive) as tar:
        for table in TABLES:
            tar.extract(table + '.sql', directory, filter='data')
            tables[table] = list(sql_rows(Path(directory) / (table + '.sql'), table))
    return tables


def mark_trigger(record):
    """The template-level trigger state Creature::InitEntry derives."""
    record['trigger'] = True
    record['unitFlags'] = int(record.get('unitFlags', 0)) | UNIT_FLAG_NOT_SELECTABLE
    record['questGiver'] = False
    record['loot'] = []
    record['aggroRadius'] = 0
    return record


def definitions(tables):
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
        if not 1 <= r['school'] <= 6:
            raise ValueError(f"creature_template_resistance school out of range: {r}")
        resistances[r['creatureid']][r['school'] - 1] = max(0, min(65535, r['resistance'] or 0))

    def record(e):
        t = templates.get(e)
        if t is None or e not in models or (t['vehicleid'] and e not in PORTED_TRIGGER_VEHICLES) or \
                not t['flags_extra'] & CREATURE_FLAG_EXTRA_TRIGGER:
            return None
        hostile = t['faction'] in NEUTRAL_FACTIONS | AGGRESSIVE_FACTIONS and not t['npcflag']
        return mark_trigger(npc_record(e, t, stats, models, model_info, immunities, resistances, 300, hostile=hostile,
                                       aggressive_faction=False, quest_giver=False, loot=[]))
    return templates, record


def world_spawns(tables, entries):
    """The compiler's spawn rules (import_world_catalog.compile_catalog)."""
    events = {r['guid'] for r in tables['game_event_creature'] if r['evententry'] > 0}
    pool_first, pool = {}, {}
    for r in sorted(tables['pool_creature'], key=lambda r: r['guid']):
        if r['guid'] not in events:
            pool_first.setdefault(r['pool_entry'], r['guid'])
        pool[r['guid']] = r['pool_entry']
    out = []
    for r in tables['creature']:
        # 4.1425 any phase mask (patch_phase_catalog.py lists the masks that are not 1): the phased zones' triggers too.
        if r['id1'] not in entries or not r['spawnmask'] & 1 or not r['phasemask'] or r['guid'] in events:
            continue
        if r['guid'] in pool and pool_first.get(pool[r['guid']]) != r['guid']:
            continue
        out.append(r)
    return out


def read_spawns(catalog: Path):
    idx = (catalog / 'cells.idx').read_bytes()
    data = (catalog / 'spawns.pack').read_bytes()
    magic, cells, size = struct.unpack_from('<8sII', idx, 0)
    if magic != MAGIC or size != 24:
        raise ValueError('unsupported cells.idx')
    out = {}
    for i in range(cells):
        mapid, x, y, offset, count = struct.unpack_from('<IiiQI', idx, 16 + i * 24)
        rows = []
        for k in range(count):
            rows.append(struct.unpack_from('<IIIffff', data, offset + k * 28))
        out[(mapid, x, y)] = rows
    return out


def write_spawns(catalog: Path, cells):
    with (catalog / 'cells.idx').open('wb') as idx, (catalog / 'spawns.pack').open('wb') as data:
        idx.write(struct.pack('<8sII', MAGIC, len(cells), 24))
        for (mapid, x, y), values in sorted(cells.items()):
            idx.write(struct.pack('<IiiQI', mapid, x, y, data.tell(), len(values)))
            for s in sorted(values, key=lambda r: r[0]):
                data.write(struct.pack('<IIIffff', *s))


def patch(catalog: Path, entries, tables):
    npcs = read_pack(catalog / 'npcs.pack')
    templates, record = definitions(tables)
    added, marked, skipped = [], [], []
    usable = set()
    for e in sorted(set(entries)):
        rec = record(e)
        if rec is None:
            skipped.append(e)
            continue
        usable.add(e)
        if e not in npcs:
            npcs[e] = rec
            added.append(e)
        elif not npcs[e].get('trigger'):
            mark_trigger(npcs[e])
            marked.append(e)
    write_pack(catalog / 'npcs.pack', npcs)
    cells = read_spawns(catalog)
    present = {s[0] for rows in cells.values() for s in rows}
    new = 0
    for r in world_spawns(tables, usable):
        if r['guid'] in present:
            continue
        key = (r['map'], math.floor(r['position_x'] / CELL), math.floor(r['position_y'] / CELL))
        cells.setdefault(key, []).append((r['guid'], r['id1'], r['map'], r['position_x'], r['position_y'], r['position_z'], r['orientation']))
        present.add(r['guid'])
        new += 1
    if new:
        write_spawns(catalog, cells)
    manifest = json.loads((catalog / 'manifest.json').read_text())
    counts = collections.Counter(s[2] for rows in cells.values() for s in rows)
    for m in manifest['maps']:
        m['spawnCount'] = counts.get(m['id'], 0)
    (catalog / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n')
    fingerprint = refresh_manifest(catalog)
    return {'entries': sorted(usable), 'added': added, 'marked': marked, 'skipped': skipped, 'spawnsAdded': new,
            'triggerSpawns': sum(1 for rows in cells.values() for s in rows if s[1] in usable),
            'fingerprint': fingerprint}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/TRIGGER_CATALOG_REPORT.json')
    args = parser.parse_args()
    entries = sorted(set(json.loads(args.report.read_text()).get('triggerEntries', [])) | PORTED_TRIGGER_VEHICLES)
    result = patch(args.catalog, entries, load_tables(args.archive))
    args.output_report.write_text(json.dumps(result, indent=1) + '\n')
    print(json.dumps({k: (len(v) if isinstance(v, list) else v) for k, v in result.items()}))


if __name__ == '__main__':
    main()
