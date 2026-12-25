#!/usr/bin/env python3
"""The item levels and qualities of the world catalog's wearable items (4.946).

Player::GetAverageItemLevel sums ItemTemplate::GetItemLevelIncludingQuality
over the worn items: `ItemLevel` lowered by the `Quality` (poor, common and
uncommon -26, rare -13, heirlooms 2.33 per character level). This tool copies
both item_template columns from the pinned item_template.sql of
world_source_sql.tar.gz into every catalog item that can be worn (an
inventoryType) as `itemLevel` and `quality`, leaving the keys out where the
column is 0, so every other record keeps its bytes. The manifest fingerprint
and the items.pack row are refreshed (the other rows stay as the pipeline left
them); a rerun writes the same files.
"""
from __future__ import annotations
import argparse, tarfile, tempfile
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, encode  # noqa: E402
import hashlib, json


def item_levels(world: Path):
    with tempfile.TemporaryDirectory() as directory, tarfile.open(world) as tar:
        member = tar.getmember('item_template.sql')
        tar.extract(member, directory, filter='data')
        rows = list(sql_rows(Path(directory) / 'item_template.sql', 'item_template'))
    out = {}
    for row in rows:
        level, quality = row['itemlevel'], row['quality']
        if not 0 <= level <= 65535 or not 0 <= quality <= 7:
            raise ValueError(f'item {row["entry"]}: ItemLevel {level} / Quality {quality} out of range')
        out[row['entry']] = (level, quality)
    return out


def refresh_items_row(catalog: Path) -> int:
    manifest = json.loads((catalog / 'manifest.json').read_text())
    pack = catalog / 'items.pack'
    manifest['files']['items.pack'] = {'bytes': pack.stat().st_size, 'sha256': hashlib.sha256(pack.read_bytes()).hexdigest()}
    base = dict(manifest); base.pop('fingerprint', None)
    manifest['fingerprint'] = int.from_bytes(hashlib.sha256(encode(base)).digest()[:4], 'little') or 1
    (catalog / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n')
    return manifest['fingerprint']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    args = parser.parse_args()
    levels = item_levels(args.world_archive)
    items = read_pack(args.catalog / 'items.pack')
    wearable = changed = 0
    for entry, item in items.items():
        before = (item.get('itemLevel', 0), item.get('quality', 0))
        item.pop('itemLevel', None)
        item.pop('quality', None)
        level, quality = levels.get(entry, (0, 0)) if item.get('inventoryType', 0) else (0, 0)
        if level:
            item['itemLevel'] = level
            wearable += 1
        if quality and level:
            item['quality'] = quality
        if before != (item.get('itemLevel', 0), item.get('quality', 0)):
            changed += 1
    write_pack(args.catalog / 'items.pack', items)
    fingerprint = refresh_items_row(args.catalog)
    print(f'{len(items)} catalog items: {wearable} wearable with an item level, {changed} changed; fingerprint {fingerprint}')


if __name__ == '__main__':
    main()
