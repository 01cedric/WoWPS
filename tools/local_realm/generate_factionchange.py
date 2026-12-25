#!/usr/bin/env python3
"""4.1905 AzerothCore's player_factionchange_* tables as include/game/local_factionchange_generated.inc.

WorldSession::HandleCharFactionOrRaceChangeCallback swaps every Alliance id for its Horde id (or back) in these
tables when a character changes faction: achievements, items, quests, reputations, spells and titles.

The titles table names CharTitles.dbc ids; the realm keeps PLAYER__FIELD_KNOWN_TITLES bits, so those rows are written
as the two titles' bit_index (CharTitles.dbc field 36, as AC's title conversion does with sCharTitlesStore).

4.1907 the flight-path rebuild's client data (the same handler, CharacterHandler.cpp:2244-2341, with DBCStores.cpp's
sTaxiPathSetBySource / sHordeTaxiNodesMask / sAllianceTaxiNodesMask, :528-603, and GetZoneLFGDungeonEntry, :867-878):
  LOCAL_FACTIONCHANGE_TAXI_NODES   {node, teams (1 Horde, 2 Alliance), map, x, y, z}: every node with a path in a faction
                                   mask, and the first waypoint of its first path (the lowest destination), whose zone
                                   the realm looks up at runtime (Map::GetZoneId needs the map data).
  LOCAL_FACTIONCHANGE_ZONE_LEVELS  {area, MinLevel}: an AreaTable.dbc row whose name holds the name of an LFGDungeons.dbc
                                   row of LFG_TYPE_ZONE (4), the first such dungeon in id order.

usage: generate_factionchange.py --azerothcore PATH --dbc DIR [--output include/game/local_factionchange_generated.inc]
"""
import argparse
import re
import struct
from pathlib import Path

TABLES = ['achievement', 'items', 'quests', 'reputations', 'spells', 'titles']
# A row is (alliance_id, 'alliance_comment', horde_id, 'horde_comment'), or (alliance_id, horde_id) in the quests table.
ROW = re.compile(r"\((\d+),'((?:[^'\\]|\\.|'')*)',(\d+),'((?:[^'\\]|\\.|'')*)'\)")
PAIR = re.compile(r"\((\d+),(\d+)\)")


def rows(sql: str):
    body = sql[sql.find('INSERT INTO'):]
    named = [(int(m.group(1)), int(m.group(3))) for m in ROW.finditer(body)]
    return named or [(int(m.group(1)), int(m.group(2))) for m in PAIR.finditer(body)]


def title_bits(dbc_dir: Path):
    d = (dbc_dir / 'CharTitles.dbc').read_bytes()
    _, records, fields, size, _ = struct.unpack('<4s4I', d[:20])
    out = {}
    for i in range(records):
        row = struct.unpack('<%dI' % fields, d[20 + i * size:20 + (i + 1) * size])
        out[row[0]] = row[36]
    return out


def dbc(dbc_dir: Path, name: str):
    d = (dbc_dir / name).read_bytes()
    _, n, f, size, _ = struct.unpack('<4s4I', d[:20])
    strings = d[20 + n * size:]
    out = [d[20 + i * size:20 + (i + 1) * size] for i in range(n)]
    text = lambda o: strings[o:strings.index(b'\0', o)].decode('utf-8', 'replace')
    return out, f, text


def taxi_nodes(dbc_dir: Path):
    spells, f, _ = dbc(dbc_dir, 'Spell.dbc')
    spell_paths = set()
    for r in spells:
        row = struct.unpack('<%dI' % f, r)
        for e in range(3):
            if row[71 + e] == 123:  # SPELL_EFFECT_SEND_TAXI
                spell_paths.add(row[110 + e])
    paths, f, _ = dbc(dbc_dir, 'TaxiPath.dbc')
    by_source = {}
    for r in paths:
        pid, src, dst, price = struct.unpack('<4I', r[:16])
        by_source.setdefault(src, {})[dst] = (pid, price)
    points, f, _ = dbc(dbc_dir, 'TaxiPathNode.dbc')
    first = {}
    for r in points:
        _, path, index, mapid = struct.unpack('<4I', r[:16])
        if index == 0:
            first[path] = (mapid,) + struct.unpack('<3f', r[16:28])
    nodes, f, _ = dbc(dbc_dir, 'TaxiNodes.dbc')
    out = []
    for r in nodes:
        row = struct.unpack('<%dI' % f, r)
        node = row[0]
        dests = by_source.get(node)
        if not dests:
            continue  # the rebuild walks sTaxiPathSetBySource: a node without a path is never added
        if not any(price or pid not in spell_paths for pid, price in dests.values()):
            continue
        teams = (1 if row[22] and row[22] != 32981 else 0) | (2 if row[23] and row[23] != 32981 else 0)
        if not teams:
            continue
        pid = dests[min(dests)][0]
        if pid not in first:
            continue
        out.append((node, teams) + first[pid])
    return out


def flt(v: float) -> str:
    t = f'{v:.9g}'
    return (t if any(c in t for c in '.en') else t + '.0') + 'f'


def zone_levels(dbc_dir: Path):
    lfg, f, text = dbc(dbc_dir, 'LFGDungeons.dbc')
    zones = []
    for r in lfg:
        row = struct.unpack('<%dI' % f, r)
        if row[26] == 4 and row[1]:  # LFG_TYPE_ZONE, enUS name
            zones.append((row[0], text(row[1]), row[18]))
    zones.sort()
    areas, f, text = dbc(dbc_dir, 'AreaTable.dbc')
    out = []
    for r in areas:
        row = struct.unpack('<%dI' % f, r)
        name = text(row[11]) if row[11] else ''
        for _, dungeon, level in zones:
            if dungeon and dungeon in name:
                out.append((row[0], level))
                break
    return sorted(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument('--azerothcore', required=True)
    ap.add_argument('--dbc', required=True, help='the 3.3.5a (12340) DBC directory: CharTitles, Spell, TaxiNodes, TaxiPath, TaxiPathNode, LFGDungeons, AreaTable')
    ap.add_argument('--output', default=str(Path(__file__).resolve().parents[2] / 'include/game/local_factionchange_generated.inc'))
    a = ap.parse_args()
    base = Path(a.azerothcore) / 'data/sql/base/db_world'
    out = ['// AzerothCore 4e80596 data/sql/base/db_world/player_factionchange_*.sql (alliance_id, horde_id); generated by',
           '// tools/local_realm/generate_factionchange.py.']
    for t in TABLES:
        data = rows((base / f'player_factionchange_{t}.sql').read_text(errors='replace'))
        if not data:
            raise SystemExit(f'no rows in player_factionchange_{t}')
        if t == 'titles':
            bits = title_bits(Path(a.dbc))
            data = [(bits[al], bits[ho]) for al, ho in data]
        macro = 'LOCAL_FACTIONCHANGE_' + t.upper()
        out.append(f'#ifdef {macro}')
        for al, ho in sorted(data):
            out.append(f'{{{al}u,{ho}u}},')
        out.append('#endif')
    out.append('#ifdef LOCAL_FACTIONCHANGE_TAXI_NODES')
    for node, teams, mapid, x, y, z in taxi_nodes(Path(a.dbc)):
        out.append(f'{{{node}u,{teams}u,{mapid}u,{flt(x)},{flt(y)},{flt(z)}}},')
    out.append('#endif')
    out.append('#ifdef LOCAL_FACTIONCHANGE_ZONE_LEVELS')
    for area, level in zone_levels(Path(a.dbc)):
        out.append(f'{{{area}u,{level}u}},')
    out.append('#endif')
    Path(a.output).write_text('\n'.join(out) + '\n')
    print(a.output, sum(1 for line in out if line.startswith('{')), 'rows')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
