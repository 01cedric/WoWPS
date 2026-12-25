#!/usr/bin/env python3
"""The item count limits of the world catalog (3.68).

Player::CanTakeMoreSimilarItems reads two item_template columns before any
bag room: `maxcount` (EQUIP_ERR_CANT_CARRY_MORE_OF_THIS once the owned count
plus the new one passes it; 0 and 2147483647 mean no limit) and
`ItemLimitCategory` (an ItemLimitCategory.dbc row shared by several items).
This tool copies both from the pinned item_template.sql of
world_source_sql.tar.gz into every catalog item as `maxCount` and
`itemLimitCategory`, and leaves the keys out where the column is 0 (or the
no-limit value), so an item without a limit keeps its record byte for byte.
The manifest fingerprint is refreshed; a rerun writes the same files.
"""
from __future__ import annotations
import argparse, tarfile, tempfile
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402

NO_LIMIT = 2147483647


def item_limits(world: Path):
    with tempfile.TemporaryDirectory() as directory, tarfile.open(world) as tar:
        member = tar.getmember('item_template.sql')
        tar.extract(member, directory, filter='data')
        rows = list(sql_rows(Path(directory) / 'item_template.sql', 'item_template'))
    out = {}
    for row in rows:
        maxcount = row['maxcount']
        category = row['itemlimitcategory']
        if maxcount < 0 or maxcount == NO_LIMIT:
            maxcount = 0
        if not 0 <= category <= 65535:
            raise ValueError(f'item {row["entry"]}: ItemLimitCategory {category} out of range')
        if maxcount or category:
            out[row['entry']] = (maxcount, category)
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    args = parser.parse_args()
    limits = item_limits(args.world_archive)
    items = read_pack(args.catalog / 'items.pack')
    limited = categorized = changed = 0
    for entry, item in items.items():
        maxcount, category = limits.get(entry, (0, 0))
        before = (item.get('maxCount', 0), item.get('itemLimitCategory', 0))
        item.pop('maxCount', None)
        item.pop('itemLimitCategory', None)
        if maxcount:
            item['maxCount'] = maxcount
            limited += 1
        if category:
            item['itemLimitCategory'] = category
            categorized += 1
        if before != (maxcount, category):
            changed += 1
    write_pack(args.catalog / 'items.pack', items)
    fingerprint = refresh_manifest(args.catalog)
    print(f'{len(items)} catalog items: {limited} with maxcount, {categorized} with an ItemLimitCategory, '
          f'{changed} changed; fingerprint {fingerprint}')


if __name__ == '__main__':
    main()
