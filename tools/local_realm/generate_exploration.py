#!/usr/bin/env python3
"""Area exploration (4.877).

Player::CheckAreaExploreAndOutdoor sets the PLAYER_EXPLORED_ZONES bit of the
character's AreaTable.dbc area (its exploreFlag) the first time it stands
there, gives the exploration experience of the area's area_level
(ObjectMgr::GetBaseXP: exploration_basexp) and updates the EXPLORE_AREA
achievement criteria, whose asset is a WorldMapOverlay.dbc row naming up to
four areas. This tool copies:

    #ifdef LOCAL_EXPLORE_AREAS     {area, exploreFlag, areaLevel}   (AreaTable.dbc, 12340)
    #ifdef LOCAL_EXPLORE_OVERLAYS  {overlay, {area x4}}             (WorldMapOverlay.dbc)
    #ifdef LOCAL_EXPLORE_BASE_XP   basexp by level 0-80             (AzerothCore exploration_basexp)

into include/game/local_exploration_generated.inc, sorted by the first column.
A rerun writes the same file.

Usage: generate_exploration.py <client dbc directory> <azerothcore checkout>
"""
from __future__ import annotations
import argparse
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'


def dbc(directory: Path, name: str):
    blob = (directory / f'{name}.dbc').read_bytes()
    magic, count, fields, size, _ = struct.unpack_from('<4s4I', blob)
    if magic != b'WDBC' or size != fields * 4:
        raise ValueError(name)
    return [struct.unpack_from(f'<{fields}I', blob, 20 + i * size) for i in range(count)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dbc', type=Path)
    parser.add_argument('ac', type=Path)
    parser.add_argument('--output', type=Path, default=HERE.parent.parent / 'include/game/local_exploration_generated.inc')
    args = parser.parse_args()
    areas = sorted((r[0], r[3], max(0, r[10] - (1 << 32) if r[10] >= 1 << 31 else r[10])) for r in dbc(args.dbc, 'AreaTable')
                   if r[3] < 128 * 32)
    overlays = sorted((r[0], r[2], r[3], r[4], r[5]) for r in dbc(args.dbc, 'WorldMapOverlay') if any(r[2:6]))
    base = {r['level']: r['basexp'] for r in sql_rows(args.ac / 'data/sql/base/db_world/exploration_basexp.sql', 'exploration_basexp')}
    lines = ['// Client AreaTable.dbc / WorldMapOverlay.dbc (12340) and AzerothCore ' + PIN + ' exploration_basexp; generated '
             'by tools/local_realm/generate_exploration.py.', '#ifdef LOCAL_EXPLORE_AREAS']
    lines += ['{%du,%du,%du},' % a for a in areas]
    lines += ['#endif', '#ifdef LOCAL_EXPLORE_OVERLAYS']
    lines += ['{%du,{%du,%du,%du,%du}},' % o for o in overlays]
    lines += ['#endif', '#ifdef LOCAL_EXPLORE_BASE_XP']
    lines += ['%du,' % base.get(level, 0) for level in range(81)]
    lines += ['#endif']
    args.output.write_text('\n'.join(lines) + '\n')
    print(f'{len(areas)} areas, {len(overlays)} overlays, {len(base)} base xp rows')


if __name__ == '__main__':
    main()
