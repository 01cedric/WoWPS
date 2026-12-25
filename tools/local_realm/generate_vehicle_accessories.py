#!/usr/bin/env python3
"""Vehicle accessories (4.1082): the creatures a spawned vehicle carries.

Vehicle::InstallAllAccessories (Vehicle.cpp) summons every
vehicle_template_accessory row of the vehicle's entry when the vehicle enters
the world - SummonCreature(entry, *me, summontype, summontimer) - and seats it
(HandleSpellClick -> EnterVehicle(seat_id)). A `minion` accessory carries
UNIT_MASK_ACCESSORY: it dies with its vehicle and is unsummoned when it leaves
the seat any other way; the others leave the seat alive when the vehicle dies.

This tool keeps the rows whose vehicle entry has a spawn in the compiled
catalog and writes `include/game/local_vehicle_accessories_generated.inc`:
{vehicle entry, accessory entry, seat, minion, summon type, summon timer ms,
seat attachment offset x, y, z} - the offset is VehicleSeat.dbc's
m_attachmentOffset (columns 3-5, clamped to 20 yards) of the template's
Vehicle.dbc seat. The accessory entries are listed in
tools/tests/fixtures/VEHICLE_ACCESSORY_REPORT.json (`accessoryEntries`), which
patch_summon_catalog.py reads to give them definitions.
vehicle_accessory (by spawn guid) has one row in the reference and is left out.
"""
from __future__ import annotations
import argparse, collections, json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import patch_vehicle_catalog as V  # noqa: E402
from patch_reputation_catalog import read_pack  # noqa: E402
from patch_trigger_catalog import read_spawns  # noqa: E402
import patch_summon_catalog as S  # noqa: E402

REVISION = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
PORTED_SUMMONED_VEHICLES = {31583}  # 4.1378 npc_frostbrood_skytalon (creature_ports.json)
PORTED_SUMMONED_VEHICLES |= {27939}  # P15 the Helmsman's Ship (event 16889's summon, Orabus the Helmsman 11661): Orabus and his crew ride it


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dbc', type=Path, required=True)
    parser.add_argument('--archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--output', type=Path, default=HERE.parent.parent / 'include/game/local_vehicle_accessories_generated.inc')
    parser.add_argument('--report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/VEHICLE_ACCESSORY_REPORT.json')
    args = parser.parse_args()
    accessories = V.vehicle_sources()['vehicle_template_accessory']
    templates = {r['entry']: r for r in S.load_tables(args.archive)['creature_template']}
    vehicles, seats = V.dbc_rows(args.dbc / 'Vehicle.dbc'), V.dbc_rows(args.dbc / 'VehicleSeat.dbc')
    npcs = read_pack(args.catalog / 'npcs.pack')
    cells = read_spawns(args.catalog)
    spawned = collections.Counter(s[1] for values in cells.values() for s in values)
    # 4.1598 the vehicles of the scheduled events' spawns (patch_event_spawn_catalog.py streams them with their event:
    # Pilgrim's Bounty's Bountiful Table) carry their accessories too, whether or not this catalog was patched yet.
    import patch_event_spawn_catalog as E
    from patch_trigger_catalog import load_tables as event_tables
    events = E.scheduled_events(HERE.parent.parent / 'assets/local_realm/reviewed_original_content.json')
    event_vehicles = {r['id1'] for r, _ in E.event_spawns(event_tables(args.archive), events) if templates.get(r['id1'], {}).get('vehicleid')}
    # 4.1598 and the vehicles the runtime makes itself (patch_vehicle_catalog.script_spawned_vehicles: the battleground and
    # Wintergrasp siege engines, Ulduar's Salvaged vehicles), whose turrets and mechanic seats are their accessories.
    # 4.1655 and the vehicles a spell or a script summons that the catalog defines (patch_vehicle_catalog: a
    # SUMMON_CATEGORY_VEHICLE spell's summon, a SmartAI / spell plain summon a character boards, the clicked summons):
    # Vehicle::InstallAllAccessories runs for the summon as for a spawn - the Valgarde / Wintergarde Gryphon Riders, Pilot
    # Vic, Velog Icebellow, Hemet Nesingwary on Stampy, Overlord Drakuru on the Flying Fiend, Brann and his flying machine.
    # The character then takes the first free seat (Vehicle::AddPassenger seatId -1; local_gameplay.cpp EnterVehicle).
    summoned = set(V.summoned_vehicles(templates, args.dbc)) | V.creature_summoned_vehicles(templates, args.dbc) | V.CLICKED_SUMMONED_VEHICLES
    installed = {e for e in {r['entry'] for r in accessories}
                 if (spawned.get(e) and e in npcs) or e in PORTED_SUMMONED_VEHICLES or e in event_vehicles or e in V.script_spawned_vehicles()
                 or (e in summoned and e in npcs)}
    # 4.1598 Vehicle::InstallAllAccessories runs for every vehicle that enters the world, an accessory included
    # (Unit::CreateVehicleKit on the summon): an accessory that is a vehicle with accessories of its own carries them -
    # the Bountiful Table's Food Holder (32830) its five dishes, the Flame Leviathan's seats (33114) their turrets.
    while True:
        nested = {r['accessory_entry'] for r in accessories if r['entry'] in installed} & {r['entry'] for r in accessories}
        if nested <= installed:
            break
        installed |= nested
    rows, refused = [], collections.Counter()
    for r in sorted(accessories, key=lambda r: (r['entry'], r['seat_id'], r['accessory_entry'])):
        e = r['entry']
        # 4.1378 or a vehicle a ported script drives as a summon (the Frostbrood Skytalon's Explosion Bunny).
        if e not in installed:
            refused['vehicle not spawned'] += 1
            continue
        t = templates.get(r['accessory_entry'])
        if t is None:
            refused['accessory template missing'] += 1
            continue
        vehicle = vehicles.get(templates[e]['vehicleid']) if e in templates else None
        seat_id = r['seat_id']
        # 4.1671 seat_id -1 (Lucky Wilhelm's Apple 28053 on 28054): Vehicle::InstallAccessory -> HandleSpellClick(base, -1) ->
        # Vehicle::AddPassenger takes the first empty seat that CanEnterOrExit or IsUsableByOverride (seat_usable) - here the
        # first such seat no explicitly seated accessory of the same vehicle claims.
        if seat_id < 0 and vehicle is not None:
            taken = {a['seat_id'] for a in accessories if a['entry'] == e and a['seat_id'] >= 0}
            seat_id = next((i for i in range(8) if i not in taken and vehicle[6 + i] in seats and V.seat_usable(seats[vehicle[6 + i]])), -1)
        if vehicle is None or not 0 <= seat_id < 8 or not vehicle[6 + seat_id] or vehicle[6 + seat_id] not in seats:
            refused['seat missing from Vehicle.dbc'] += 1
            continue
        seat = seats[vehicle[6 + seat_id]]
        offset = tuple(max(-20.0, min(20.0, V.as_float(seat[3 + a]))) for a in range(3))
        summon_type = r['summontype'] if 1 <= r['summontype'] <= 8 else 6
        rows.append((e, r['accessory_entry'], seat_id, 1 if r['minion'] else 0, summon_type, max(0, min(r['summontimer'], 86400000)), offset))
    lines = ['// AzerothCore %s vehicle_template_accessory of the spawned vehicles: {vehicle, accessory, seat, minion,' % REVISION,
             '// summon type, summon timer ms, seat attachment x, y, z}; generated by tools/local_realm/generate_vehicle_accessories.py.']
    for e, a, seat, minion, kind, timer, (x, y, z) in rows:
        lines.append('{%du,%du,%du,%s,%du,%du,%.4ff,%.4ff,%.4ff},' % (e, a, seat, 'true' if minion else 'false', kind, timer, x, y, z))
    args.output.write_text('\n'.join(lines) + '\n')
    report = {'revision': REVISION, 'rows': len(rows), 'vehicles': len({r[0] for r in rows}),
              'vehicleSpawns': sum(spawned[e] for e in {r[0] for r in rows}), 'refused': dict(sorted(refused.items())),
              'accessoryEntries': sorted({r[1] for r in rows}), 'definedAccessories': sum(1 for a in {r[1] for r in rows} if a in npcs),
              'gameplayVerified': 0}
    args.report.write_text(json.dumps(report, indent=1, sort_keys=True) + '\n')
    print(json.dumps({k: (len(v) if isinstance(v, list) else v) for k, v in report.items()}))


if __name__ == '__main__':
    main()
