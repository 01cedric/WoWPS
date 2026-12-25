#!/usr/bin/env python3
"""4.1872 compact area grid from AzerothCore's extracted server maps (maps/MMMXXYY.map).

Reads the area section exactly as AzerothCore 4e80596 GridTerrainData::LoadAreaData does (map_fileheader, then at
areaMapOffset a map_areaHeader {fourcc 'AREA', uint16 flags, uint16 gridArea} and, unless MAP_AREA_NO_AREA, a 16x16 uint16
area map) and writes a derived table: per (map, grid x, grid y) either one flat area id or the 256 cell ids.

The output is derived from Blizzard data, so it belongs in the scratchpad (default <scratchpad>/area_grid.bin), never in the
repository. AreaGrid.load() reads it back and answers GridTerrainData::getArea plus Map::GetAreaId's fallbacks that do
not need vmaps (no area -> Map.dbc linked_zone); the WMO area override (vmaps) is not covered - see wmoCaveat().

Usage: build_area_grid.py <maps dir> [--output PATH]
"""
import argparse
import struct
import sys
from pathlib import Path

MAP_MAGIC = b'MAPS'
MAP_VERSION = 9
AREA_MAGIC = b'AREA'
MAP_AREA_NO_AREA = 0x0001
SIZE_OF_GRIDS = 533.3333
CENTER_GRID_ID = 32
FILE_MAGIC = b'AGRD'
FILE_VERSION = 1


def read_map_area(path):
    """GridTerrainData::LoadMapData + LoadAreaData: (gridArea, cells or None) or None when the file has no area data."""
    data = path.read_bytes()
    if len(data) < 44 or data[0:4] != MAP_MAGIC or struct.unpack_from('<I', data, 4)[0] != MAP_VERSION:
        raise ValueError(f'{path.name}: not a version {MAP_VERSION} map file')
    area_offset = struct.unpack_from('<I', data, 12)[0]
    if not area_offset:
        return None
    if data[area_offset:area_offset + 4] != AREA_MAGIC:
        raise ValueError(f'{path.name}: bad area section')
    flags, grid_area = struct.unpack_from('<HH', data, area_offset + 4)
    if flags & MAP_AREA_NO_AREA:
        return grid_area, None
    cells = struct.unpack_from('<256H', data, area_offset + 8)
    if len(set(cells)) == 1:
        return cells[0], None  # collapse a uniform grid to its single id: getArea answers the same everywhere
    return grid_area, cells


def build(maps_dir, output):
    entries = []
    for path in sorted(maps_dir.glob('*.map')):
        stem = path.stem
        if len(stem) != 7 or not stem.isdigit():
            continue
        mapid, gx, gy = int(stem[0:3]), int(stem[3:5]), int(stem[5:7])
        area = read_map_area(path)
        if area is None:
            continue
        entries.append((mapid, gx, gy, area[0], area[1]))
    with open(output, 'wb') as f:
        f.write(FILE_MAGIC + struct.pack('<II', FILE_VERSION, len(entries)))
        for mapid, gx, gy, flat, cells in entries:
            f.write(struct.pack('<HBBBH', mapid, gx, gy, 1 if cells else 0, flat))
            if cells:
                f.write(struct.pack('<256H', *cells))
    detailed = sum(1 for e in entries if e[4])
    return {'grids': len(entries), 'detailed': detailed, 'flat': len(entries) - detailed,
            'maps': len({e[0] for e in entries}), 'bytes': output.stat().st_size}


class AreaGrid:
    """GridTerrainData::getArea over the derived table, plus Map::GetAreaId's linked_zone fallback (no vmaps)."""

    def __init__(self, grids, area_parent=None, linked_zone=None):
        self.grids = grids
        self.area_parent = area_parent or {}
        self.linked_zone = linked_zone or {}

    @classmethod
    def load(cls, path, dbc_dir=None):
        data = Path(path).read_bytes()
        if data[0:4] != FILE_MAGIC or struct.unpack_from('<I', data, 4)[0] != FILE_VERSION:
            raise ValueError(f'{path}: not an area grid')
        count = struct.unpack_from('<I', data, 8)[0]
        pos, grids = 12, {}
        for _ in range(count):
            mapid, gx, gy, detailed, flat = struct.unpack_from('<HBBBH', data, pos)
            pos += 7
            cells = None
            if detailed:
                cells = struct.unpack_from('<256H', data, pos)
                pos += 512
            grids[(mapid, gx, gy)] = (flat, cells)
        parent, linked = {}, {}
        if dbc_dir:
            parent, linked = load_area_dbcs(Path(dbc_dir))
        return cls(grids, parent, linked)

    def grid_area(self, mapid, x, y):
        """GridTerrainData::getArea at (x, y), or None when no map file covers the grid (AC: no GridTerrainData -> 0)."""
        gx = max(0, int(CENTER_GRID_ID - x / SIZE_OF_GRIDS))
        gy = max(0, int(CENTER_GRID_ID - y / SIZE_OF_GRIDS))
        grid = self.grids.get((mapid, gx, gy))
        if grid is None:
            return None
        flat, cells = grid
        if cells is None:
            return flat
        lx = int(16 * (CENTER_GRID_ID - x / SIZE_OF_GRIDS)) & 15
        ly = int(16 * (CENTER_GRID_ID - y / SIZE_OF_GRIDS)) & 15
        return cells[lx * 16 + ly]

    def area(self, mapid, x, y):
        """Map::GetAreaId without the vmap (WMO) branch: the grid area, else Map.dbc linked_zone. None if unknown."""
        a = self.grid_area(mapid, x, y)
        if a:
            return a
        # no grid (a WMO-only map) or area 0: AC falls back to linked_zone - unless the vmap WMO area answered first, which
        # this table cannot see; a missing linked zone stays unknown
        return self.linked_zone.get(mapid) or None

    def zone(self, mapid, x, y):
        """Map::GetZoneId: the area's AreaTable zone (parent) if it has one, else the area itself."""
        a = self.area(mapid, x, y)
        if a is None:
            return None
        return self.area_parent.get(a) or a

    def has_map(self, mapid):
        return any(k[0] == mapid for k in self.grids)


def load_area_dbcs(dbc_dir):
    """AreaTable.dbc (ID, ContinentID, ParentAreaID at columns 0, 1, 2) and Map.dbc (linked_zone, column 22 in 3.3.5a)."""
    def dbc_rows(path):
        raw = path.read_bytes()
        magic, nrec, nfield, rsize, ssize = struct.unpack_from('<4sIIII', raw, 0)
        if magic != b'WDBC':
            raise ValueError(f'{path}: not a DBC')
        for i in range(nrec):
            off = 20 + i * rsize
            yield struct.unpack_from(f'<{nfield}I', raw, off)
    parent = {}
    for r in dbc_rows(dbc_dir / 'AreaTable.dbc'):
        if r[2]:
            parent[r[0]] = r[2]
    linked = {}
    for r in dbc_rows(dbc_dir / 'Map.dbc'):
        linked[r[0]] = r[22] if len(r) > 22 else 0
    return parent, linked


def wmo_caveat():
    return ('Map::GetAreaId prefers a WMO group area (vmaps GetAreaInfo + WMOAreaTable) when the point stands inside a WMO '
            'above the terrain; the .map grids only carry the ADT MCNK area, so indoor spots (cities\' interiors, caves, '
            'instances built from WMOs) can answer the outdoor area instead.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('maps', type=Path)
    parser.add_argument('--output', type=Path,
                        default=Path('area_grid.bin'))
    args = parser.parse_args()
    print(build(args.maps, args.output))


if __name__ == '__main__':
    sys.exit(main())
