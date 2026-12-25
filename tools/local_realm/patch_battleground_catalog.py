#!/usr/bin/env python3
"""Add the creatures the battleground scripts spawn themselves to a compiled catalog (4.911).

import_world_catalog.py carries a definition for every entry the `creature`
table spawns. The battleground scripts spawn their own creatures instead
(Battleground::AddSpiritGuide, BattlegroundAV::AddAVCreature) and the pinned
world database has no Alterac Valley spawns at all, so these entries never
reached the catalog:

    13116 / 13117                Alliance / Horde Spirit Guide (every battleground)
    BG_AV_CreatureInfo           the node defenders, marshals, mine creatures, herald
    BG_AV_StaticCreatureInfo     the generals, captains, quartermasters, ...

The entries are read from include/game/local_alterac_valley_generated.inc
(generated from BattlegroundAV.h). Each definition uses the compiler's own
formulas (import_world_catalog.npc_record, as patch_summon_catalog.py) and,
unlike a SmartAI summon, keeps creature_template.npcflag as `npcFlags`: the
spirit guide's UNIT_NPC_FLAG_SPIRITGUIDE (0x8000) is what admits it as a
resurrection service. Entries already in the catalog keep their definition.
The 123 static Alterac Valley creatures become map 30 catalog spawns. Only the
manifest rows of the written files, the maps' spawn counts and the fingerprint
are refreshed. A rerun changes nothing.
"""
from __future__ import annotations
import argparse, collections, hashlib, json, math, re
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
from patch_reputation_catalog import read_pack, write_pack, encode  # noqa: E402
from import_world_catalog import npc_record, NEUTRAL_FACTIONS, AGGRESSIVE_FACTIONS  # noqa: E402
from patch_trigger_catalog import mark_trigger, read_spawns, write_spawns  # noqa: E402
from import_world_catalog import CELL  # noqa: E402
import patch_summon_catalog  # noqa: E402

SPIRIT_GUIDES = [13116, 13117]
# 4.943 BattlegroundSA's own creatures (BG_SA_NpcEntries): the anti-personnel cannon and the demolisher
# (vehicles, boarded by spell click: vehicles.idx and their action bars in vehiclekits.idx) and the two
# used-demolisher salesmen.
STRAND_VEHICLES = [27894, 28781]
STRAND_CREATURES = STRAND_VEHICLES + [29260, 29262]
# 4.949 BattlegroundIC's keeps (BG_IC_NpcSpawnlocs): Overlord Agmar, High Commander Halford Wyrmbane and
# their four Kor'kron guards / 7th Legion infantry each.
CONQUEST_CREATURES = [34922, 34924, 34918, 34919]
# 4.950 BattlegroundIC's vehicles: demolisher, siege engines (Alliance, Horde), catapult, glaive throwers
# (Alliance, Horde) and the keep cannon, boarded by spell click like the SA vehicles.
CONQUEST_VEHICLES = [34775, 34776, 35069, 34793, 34802, 35273, 34944]
# 4.953 zone_wintergrasp.cpp's workshop vehicles: catapult, demolisher and the two siege engines (Alliance,
# Horde), built by the Demolisher Engineers and boarded by spell click (60968).
WINTERGRASP_VEHICLES = [27881, 28094, 28312, 32627, 28366]
# 4.954 BattlefieldWG's script-spawned creatures (include/game/local_wintergrasp_creatures_generated.inc): the keep's
# guards, officers, quartermasters and battleground portals of both teams, the camps' officers and the southern
# towers' guards; 28366 the keep's turrets and the towers' cannons (vehicles).
def wintergrasp_creatures() -> list[int]:
    text = (ROOT / 'include/game/local_wintergrasp_creatures_generated.inc').read_text()
    return sorted({int(v) for v in re.findall(r'(\d+)u', text) if int(v) and int(v) < 100000})
BATTLEGROUND_VEHICLES = STRAND_VEHICLES + CONQUEST_VEHICLES + WINTERGRASP_VEHICLES
ALTERAC_VALLEY = 30
# BattlegroundAV::SetupBattleground's static creatures (AddAVCreature(0, i + AV_CPLACE_MAX)) as catalog
# spawns of map 30, so every Alterac Valley instance streams them like a database spawn. Their guids sit
# below the script-spawn range (0x40000000|serial) and far above any pinned `creature` guid.
STATIC_GUID_BASE = 0x3F000000


def alterac_static_spawns() -> list[tuple]:
    text = (ROOT / 'include/game/local_alterac_valley_generated.inc').read_text()
    static = re.search(r'#ifdef LOCAL_AV_STATIC_CREATURES\n(.*?)#endif', text, re.S).group(1)
    rows = []
    for i, m in enumerate(re.finditer(r'^\{(\d+)u, ([^,]+)f, ([^,]+)f, ([^,]+)f, ([^}]+)f\},$', static, re.M)):
        entry, x, y, z, o = int(m.group(1)), *(float(m.group(k)) for k in range(2, 6))
        rows.append((STATIC_GUID_BASE + i, entry, ALTERAC_VALLEY, x, y, z, o))
    assert len(rows) == 123, len(rows)
    return rows


def alterac_entries() -> list[int]:
    text = (ROOT / 'include/game/local_alterac_valley_generated.inc').read_text()
    info = re.search(r'#ifdef LOCAL_AV_CREATURE_INFO\n(.*?)#endif', text, re.S).group(1)
    static = re.search(r'#ifdef LOCAL_AV_STATIC_CREATURES\n(.*?)#endif', text, re.S).group(1)
    entries = {int(v) for v in re.findall(r'(\d+)u', info)}
    entries |= {int(m) for m in re.findall(r'^\{(\d+)u,', static, re.M)}
    return sorted(entries)


def refresh_manifest_rows(catalog: Path, names, spawn_counts) -> int:
    """Refresh the manifest rows of the files this tool writes, the maps' spawn counts and the
    fingerprint only (patch_reputation_catalog's fingerprint rule); the other rows and the file
    list stay as the pipeline left them."""
    manifest = json.loads((catalog / 'manifest.json').read_text())
    for name in names:
        pack = catalog / name
        manifest['files'][name] = {'bytes': pack.stat().st_size, 'sha256': hashlib.sha256(pack.read_bytes()).hexdigest()}
    for m in manifest['maps']:
        m['spawnCount'] = spawn_counts.get(m['id'], 0)
    base = dict(manifest); base.pop('fingerprint', None)
    manifest['fingerprint'] = int.from_bytes(hashlib.sha256(encode(base)).digest()[:4], 'little') or 1
    (catalog / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n')
    return manifest['fingerprint']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=ROOT / 'assets/local_realm/catalog')
    parser.add_argument('--output-report', type=Path, default=ROOT / 'tools/tests/fixtures/BATTLEGROUND_CATALOG_REPORT.json')
    parser.add_argument('--dbc', type=Path, help='the client DBC folder: (re)writes vehicles.idx and vehiclekits.idx with the SA vehicles')
    parser.add_argument('--vendor-archive', type=Path, default=HERE / 'vendor_source_sql.tar.gz')
    args = parser.parse_args()
    entries = sorted(set(SPIRIT_GUIDES) | set(alterac_entries()) | set(STRAND_CREATURES) | set(CONQUEST_CREATURES) | set(CONQUEST_VEHICLES) | set(WINTERGRASP_VEHICLES) | set(wintergrasp_creatures()))
    tables = patch_summon_catalog.load_tables(args.archive)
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
    npcs = read_pack(args.catalog / 'npcs.pack')
    added, present, skipped = [], [], []
    for e in entries:
        if e in npcs:
            present.append(e)
            continue
        t = templates.get(e)
        if t is None or e not in models or (t['vehicleid'] and e not in BATTLEGROUND_VEHICLES):
            skipped.append(e)
            continue
        hostile = t['faction'] in NEUTRAL_FACTIONS | AGGRESSIVE_FACTIONS and not t['npcflag']
        record = npc_record(e, t, stats, models, model_info, immunities, resistances, 300, hostile=hostile,
                            aggressive_faction=t['faction'] in AGGRESSIVE_FACTIONS, quest_giver=False, loot=[])
        if t['npcflag']:
            record['npcFlags'] = t['npcflag']
        if t['flags_extra'] & 128:
            mark_trigger(record)
        npcs[e] = record
        added.append(e)
    written = []
    if added:
        write_pack(args.catalog / 'npcs.pack', npcs)
        written.append('npcs.pack')
    cells = read_spawns(args.catalog)
    present_guids = {s[0] for rows in cells.values() for s in rows}
    spawns_added = []
    for row in alterac_static_spawns():
        if row[0] in present_guids or row[1] not in npcs:
            continue
        key = (row[2], math.floor(row[3] / CELL), math.floor(row[4] / CELL))
        cells.setdefault(key, []).append(row)
        spawns_added.append(row[0])
    if spawns_added:
        write_spawns(args.catalog, cells)
        written += ['cells.idx', 'spawns.pack']
    counts = collections.Counter(s[2] for rows in cells.values() for s in rows)
    boarding_report = {}
    if args.dbc is not None:
        # The world's spawned vehicles exactly as patch_vehicle_catalog.py boards them, plus the SA vehicles.
        import patch_vehicle_catalog as pv
        vtables = pv.load_tables(args.archive)
        manifest = json.loads((args.catalog / 'manifest.json').read_text())
        rows = pv.vehicle_spawns(vtables, {m['id'] for m in manifest['maps']})
        vtemplates = {r['entry']: r for r in vtables['creature_template']}
        sources = pv.vehicle_sources()
        vconditions = pv.conditions_rows(args.vendor_archive)
        board, refused = pv.all_boarding({r['id1'] for r in rows} | pv.script_spawned_vehicles(), vtemplates, args.dbc, sources, vconditions)  # 4.1548 the same set
        kits, kit_refused = pv.vehicle_kits(board, args.dbc, sources, vconditions)
        before = {name: (args.catalog / name).read_bytes() for name in ('vehicles.idx', 'vehiclekits.idx')}
        pv.write_vehicles(args.catalog, board)
        pv.write_kits(args.catalog, kits)
        for name in before:
            if (args.catalog / name).read_bytes() != before[name]:
                written.append(name)
        boarding_report = {'boardable': len(board), 'strandBoardable': [e for e in STRAND_VEHICLES if e in board],
                           'kits': len(kits), 'strandKits': [board[e]['vehicleId'] for e in STRAND_VEHICLES if e in board and board[e]['vehicleId'] in kits],
                           'conquestBoardable': [e for e in CONQUEST_VEHICLES if e in board],
                           'conquestKits': [board[e]['vehicleId'] for e in CONQUEST_VEHICLES if e in board and board[e]['vehicleId'] in kits],
                           'wintergraspBoardable': [e for e in WINTERGRASP_VEHICLES if e in board],
                           'wintergraspKits': [board[e]['vehicleId'] for e in WINTERGRASP_VEHICLES if e in board and board[e]['vehicleId'] in kits],
                           'boardingRefused': dict(sorted(refused.items())), 'abilitiesRefused': dict(sorted(kit_refused.items()))}
    fingerprint = refresh_manifest_rows(args.catalog, written, counts) if written else \
        json.loads((args.catalog / 'manifest.json').read_text())['fingerprint']
    result = {'entries': entries, 'added': added, 'alreadyPresent': present, 'skipped': skipped,
              'staticSpawnsAdded': spawns_added, 'alteracSpawns': counts.get(ALTERAC_VALLEY, 0),
              'fingerprint': fingerprint, 'npcs': len(npcs), 'vehicles': boarding_report}
    args.output_report.write_text(json.dumps(result, indent=1) + '\n')
    print(json.dumps({k: (len(v) if isinstance(v, list) else v) for k, v in result.items()}))


if __name__ == '__main__':
    main()
