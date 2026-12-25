#!/usr/bin/env python3
"""The catalog's creature spawns follow AzerothCore 4e80596's database updates (P16).

import_world_catalog.py compiled the catalog's spawns from the base dump (data/sql/base/db_world/creature.sql). The pinned
database is that dump plus the data/sql/updates/db_world files after its squash, which world_source_sql.tar.gz carries since
build_updated_source_archives.py: they delete spawns (e.g. 2026_09_03_04 removes Ulduar's fourth trash pack before the
Mimiron tram, 2026_08_30_02 Scholomance's 138004), move them and add new ones. A server at the pin never spawns a deleted
row (ObjectMgr::LoadCreatures reads the live `creature` table), so the catalog must not either.

This tool diffs the base dump against the archive's updated `creature` table and applies the difference to spawns.pack /
cells.idx:
- a deleted guid leaves the catalog when the catalog row is that spawn (same entry, same map);
- a changed guid takes its new map, position and orientation, and its new id1 when the catalog defines that entry (a spawn
  whose new entry the catalog does not define leaves, as the compiler would not have placed it);
- an added guid is placed under the compiler's spawn rules (patch_untyped_catalog.untyped_spawns' filters without the type
  restriction): an entry the catalog already defines, a model, a catalog map, normal difficulty (spawnMask bit 0), phase
  mask 1 (patch_phase_catalog.py owns the others), no positive game_event membership, the first spawn of a pool, no trigger
  flag, no vehicle.
The manifest's spawn counts and fingerprint follow; a rerun writes the same files (--check verifies that).
"""
from __future__ import annotations
import argparse, collections, json, math, struct, sys, tarfile, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from import_world_catalog import CELL  # noqa: E402
from patch_reputation_catalog import read_pack, refresh_manifest  # noqa: E402
from patch_trigger_catalog import read_spawns, write_spawns  # noqa: E402

CREATURE_FLAG_EXTRA_TRIGGER = 0x80
MOVED = ('map', 'position_x', 'position_y', 'position_z', 'orientation', 'id1')


def spawn(guid, entry, r):
    """A spawns.pack row: its floats as the pack stores them (float32), so a rerun compares equal."""
    x, y, z, o = struct.unpack('<ffff', struct.pack('<ffff', r['position_x'], r['position_y'], r['position_z'], r['orientation']))
    return (guid, entry, r['map'], x, y, z, o)


def load(archive: Path, tables):
    out = {}
    with tempfile.TemporaryDirectory() as directory, tarfile.open(archive) as tar:
        for table in tables:
            tar.extract(table + '.sql', directory, filter='data')
            out[table] = list(sql_rows(Path(directory) / (table + '.sql'), table))
    return out


def plan(catalog: Path, base_rows, tables):
    manifest = json.loads((catalog / 'manifest.json').read_text())
    maps = {m['id'] for m in manifest['maps']}
    npcs = read_pack(catalog / 'npcs.pack')
    base = {r['guid']: r for r in base_rows}
    live = {r['guid']: r for r in tables['creature']}
    templates = {r['entry']: r for r in tables['creature_template']}
    models = {r['creatureid'] for r in tables['creature_template_model'] if r['creaturedisplayid']}
    events = {r['guid'] for r in tables['game_event_creature'] if r['evententry'] > 0}
    pool_first, pool = {}, {}
    for r in sorted(tables['pool_creature'], key=lambda r: r['guid']):
        if r['guid'] not in events:
            pool_first.setdefault(r['pool_entry'], r['guid'])
        pool[r['guid']] = r['pool_entry']

    def placeable(r):
        t = templates.get(r['id1'])
        if not t or r['id1'] not in npcs or r['id1'] not in models or r['map'] not in maps:
            return False
        if t['flags_extra'] & CREATURE_FLAG_EXTRA_TRIGGER or t['vehicleid'] or not r['spawnmask'] & 1 or r['phasemask'] != 1:
            return False
        if r['guid'] in events or (r['guid'] in pool and pool_first.get(pool[r['guid']]) != r['guid']):
            return False
        return True

    cells = read_spawns(catalog)
    rows = {s[0]: s for values in cells.values() for s in values}
    removed, moved, added, kept_out = [], [], [], []
    for guid in sorted(set(base) - set(live)):
        s = rows.get(guid)
        if s and s[1] == base[guid]['id1'] and s[2] == base[guid]['map']:
            removed.append(guid)
            del rows[guid]
    for guid in sorted(set(base) & set(live)):
        s, old, new = rows.get(guid), base[guid], live[guid]
        if not s or all(old[k] == new[k] for k in MOVED):
            continue
        if s[1] != old['id1'] or s[2] != old['map']:
            continue  # not the base spawn (an earlier patcher placed its own row under this guid)
        entry = new['id1'] if new['id1'] in npcs else None
        if entry is None or new['map'] not in maps:
            removed.append(guid)
            del rows[guid]
            continue
        rows[guid] = spawn(guid, entry, new)
        if rows[guid] != s:
            moved.append(guid)
    for guid in sorted(set(live) - set(base)):
        r = live[guid]
        if guid in rows:
            continue
        if not placeable(r):
            kept_out.append(guid)
            continue
        rows[guid] = spawn(guid, r['id1'], r)
        added.append(guid)
    out = collections.defaultdict(list)
    for s in rows.values():
        out[(s[2], math.floor(s[3] / CELL), math.floor(s[4] / CELL))].append(s)
    return dict(out), cells, {'removed': removed, 'moved': moved, 'added': added, 'addedNotPlaceable': len(kept_out)}


def canonical(cells):
    return {k: sorted(v) for k, v in cells.items() if v}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--azerothcore', type=Path, required=True, help='AzerothCore 4e80596 checkout (its base creature dump)')
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/SOURCE_UPDATE_SPAWNS_REPORT.json')
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    base_rows = list(sql_rows(args.azerothcore / 'data/sql/base/db_world/creature.sql', 'creature'))
    tables = load(args.world_archive, ('creature', 'creature_template', 'creature_template_model', 'game_event_creature', 'pool_creature'))
    cells, before, report = plan(args.catalog, base_rows, tables)
    changed = canonical(cells) != canonical(before)
    if args.check:
        print(json.dumps({'changed': changed}))
        sys.exit(1 if changed else 0)
    if changed:
        write_spawns(args.catalog, cells)
        manifest = json.loads((args.catalog / 'manifest.json').read_text())
        counts = collections.Counter(s[2] for values in cells.values() for s in values)
        for m in manifest['maps']:
            m['spawnCount'] = counts.get(m['id'], 0)
        (args.catalog / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n')
        refresh_manifest(args.catalog)
    # The report keeps the lists of a run that changed something; a no-op rerun keeps the file.
    if changed or not args.output_report.exists():
        args.output_report.write_text(json.dumps({k: (len(v) if isinstance(v, list) else v) for k, v in report.items()} |
                                                 {'removedGuids': report['removed'], 'movedGuids': report['moved'],
                                                  'addedGuids': report['added']}, indent=1, sort_keys=True) + '\n')
    print(json.dumps({k: (len(v) if isinstance(v, list) else v) for k, v in report.items()} | {'changed': changed}))


if __name__ == '__main__':
    main()
