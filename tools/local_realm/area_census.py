#!/usr/bin/env python3
"""4.1804 census of what in AzerothCore 4e80596 asks for an area or zone id (Unit/WorldObject::GetAreaId / GetZoneId,
CONDITION_AREAID 23 / CONDITION_ZONEID 4), and how the local realm answers each class.

The realm keeps no server-side area map: AzerothCore reads one from its extracted maps / vmaps (TerrainInfo::GetAreaId - a
WMO group's WMOAreaTable entry, else the ADT grid's MCNK area, else Map.dbc's linked zone), which this repository does not
ship. What it has is the area and zone each character's client reports from the terrain it loads (setPlayerArea,
CMSG_ZONEUPDATE). So a condition on a player is answered exactly (as far as the client's ADT lookup goes), one on a creature
through the character nearest to it (4.1310 / 4.1311), and one on a game object not at all.

Usage: area_census.py --azerothcore <AC checkout> [--report tools/tests/fixtures/AREA_CENSUS_REPORT.json]
"""
import argparse
import collections
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import generate_npc_spell_profiles as gen  # noqa: E402

SOURCES = {13: 'spell implicit target', 14: 'gossip menu', 15: 'gossip option', 16: 'vehicle template', 17: 'spell',
           19: 'quest available', 22: 'SmartAI event', 28: 'player loot template'}
# how the realm answers each (source, condition target)
ANSWER = {
    (14, 0): 'player reported area (4.1804)', (15, 0): 'player reported area (4.1804)',
    (16, 0): 'player reported area, passenger check each second (4.1804)',
    (22, 1): 'creature: area of the nearest character (4.1310); object: refused',
    (22, 0): 'invoker character reported area',
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--azerothcore', type=Path, required=True)
    parser.add_argument('--report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/AREA_CENSUS_REPORT.json')
    parser.add_argument('--area-grid', type=Path, help='4.1872 area grid from build_area_grid.py (AzerothCore maps/*.map)')
    parser.add_argument('--dbc', type=Path, default=Path('Data/dbc'))
    args = parser.parse_args()
    tables = gen.load_go_tables()
    grid = None
    if args.area_grid:
        from build_area_grid import AreaGrid, wmo_caveat
        grid = AreaGrid.load(args.area_grid, args.dbc)
    rows = collections.Counter()
    owners = collections.defaultdict(set)
    for c in tables['conditions']:
        if c['conditiontypeorreference'] not in (4, 23):
            continue
        key = (c['sourcetypeorreferenceid'], c['conditiontarget'])
        rows[key] += 1
        owners[key].add((c['sourceid'], c['sourceentry']) if key[0] == 22 else c['sourceentry'])
    classes = [{'source': SOURCES.get(s, str(s)), 'sourceType': s, 'conditionTarget': t, 'rows': n, 'owners': len(owners[(s, t)]),
                'answer': ANSWER.get((s, t), 'not audited' if t == 0 else 'not carried')}
               for (s, t), n in sorted(rows.items())]
    scripts = collections.Counter()
    calls = 0
    for path in sorted((args.azerothcore / 'src/server/scripts').rglob('*.cpp')):
        n = len(re.findall(r'Get(?:Area|Zone)Id\(\)', path.read_text(errors='replace')))
        if n:
            scripts[path.relative_to(args.azerothcore / 'src/server/scripts').parts[0]] += 1
            calls += n
    grid_answers = None
    if grid is not None:
        # 4.1872 SmartAI conditions on the creature or object itself (source 22, target 1): Map::GetAreaId / GetZoneId at
        # each AzerothCore spawn of the owner from the extracted maps (no vmap WMO override). 'holds' at every spawn, 'never'
        # at none, 'mixed' between, 'uncovered' when a spawn lies outside the maps.
        cspawns, ospawns = collections.defaultdict(list), collections.defaultdict(list)
        for r in tables['creature']:
            cspawns[r['id1']].append(r)
            cspawns[-r['guid']].append(r)
        for r in tables['gameobject']:
            ospawns[r['id']].append(r)
            ospawns[-r['guid']].append(r)
        grid_answers = collections.Counter()
        for c in tables['conditions']:
            if c['conditiontypeorreference'] not in (4, 23) or c['sourcetypeorreferenceid'] != 22 or c['conditiontarget'] != 1:
                continue
            spawns = (cspawns if c['sourceid'] == 0 else ospawns).get(c['sourceentry'], [])
            vals = []
            for r in spawns:
                a = r.get('areaid') if c['conditiontypeorreference'] == 23 and r.get('areaid') else \
                    (grid.area if c['conditiontypeorreference'] == 23 else grid.zone)(r['map'], r['position_x'], r['position_y'])
                vals.append(None if a is None else (a == c['conditionvalue1']) != bool(c['negativecondition']))
            kind = 'creature' if c['sourceid'] == 0 else 'object'
            if not vals:
                grid_answers[kind + ' without spawns (summoned)'] += 1
            elif None in vals:
                grid_answers[kind + ' uncovered'] += 1
            elif all(vals):
                grid_answers[kind + ' holds'] += 1
            elif not any(vals):
                grid_answers[kind + ' never'] += 1
            else:
                grid_answers[kind + ' mixed'] += 1
    report = {'conditionClasses': classes, 'conditionRows': sum(rows.values()),
              'scriptFilesCallingGetAreaOrZone': dict(sorted(scripts.items())), 'scriptCalls': calls,
              'serverAreaMap': 'none: no extracted maps/vmaps in the repository; areas come from the clients (ADT MCNK lookup)'}
    if grid_answers is not None:
        report['serverAreaMap'] = ('extracted AzerothCore maps/*.map via build_area_grid.py (grid MCNK area, linked_zone '
                                   'fallback); ' + wmo_caveat())
        report['ownerConditionsByMaps'] = dict(sorted(grid_answers.items()))
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({'conditionRows': report['conditionRows'], 'scriptCalls': calls}))


if __name__ == '__main__':
    main()
