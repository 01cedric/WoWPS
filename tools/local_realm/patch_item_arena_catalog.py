#!/usr/bin/env python3
"""Import Arena-relevant item template provenance, without mutating inventory.

AzerothCore 4e80596cdaa21fa31830522f6f2d7ed8750bfffd:
ItemTemplate::IsConjuredConsumable uses Class == 0 and Flags & 2.
Keep both original columns: the flag alone must not classify non-consumables.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import tarfile
import tempfile
from pathlib import Path
from import_azerothcore import sql_rows
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
WORLD_ARCHIVE_SHA256 = '63548efbf31b5e4c71d046d589dfec4ccc2d46c9d1a1fa032dbe0d4fa9f6f284'


def item_metadata(row):
    item_class, flags = row['class'], row['flags']
    if type(item_class) is not int or not 0 <= item_class <= 16:
        raise ValueError(f'item {row["entry"]}: invalid Class {item_class}')
    if type(flags) is not int or not 0 <= flags <= 0xffffffff:
        raise ValueError(f'item {row["entry"]}: invalid Flags {flags}')
    return {'sourceItemClass': item_class, 'sourceItemFlags': flags}


def apply_metadata(items, rows):
    metadata = {}
    for row in rows:
        entry = row['entry']
        if entry in metadata:
            raise ValueError(f'duplicate item template {entry}')
        metadata[entry] = item_metadata(row)
    missing = set(items) - set(metadata)
    if missing:
        raise ValueError(f'catalog items absent from source: {sorted(missing)[:10]}')
    changed = 0
    for entry, item in items.items():
        values = metadata[entry]
        changed += any(item.get(key) != value for key, value in values.items())
        item.update(values)
    return changed


def main():
    here = Path(__file__).resolve().parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=here / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=here.parent.parent / 'assets/local_realm/catalog')
    args = parser.parse_args()
    manifest = json.loads((args.catalog / 'manifest.json').read_text())
    if manifest.get('sourceCommit') != PIN:
        raise ValueError('Arena item patch requires the pinned catalog source commit')
    with args.world_archive.open('rb') as source:
        if hashlib.file_digest(source, 'sha256').hexdigest() != WORLD_ARCHIVE_SHA256:
            raise ValueError('Arena item patch source archive hash mismatch')
    with tempfile.TemporaryDirectory() as directory, tarfile.open(args.world_archive) as archive:
        archive.extract(archive.getmember('item_template.sql'), directory, filter='data')
        rows = list(sql_rows(Path(directory) / 'item_template.sql', 'item_template'))
    items = read_pack(args.catalog / 'items.pack')
    changed = apply_metadata(items, rows)
    write_pack(args.catalog / 'items.pack', items)
    fingerprint = refresh_manifest(args.catalog)
    conjured = sum(i['sourceItemClass'] == 0 and bool(i['sourceItemFlags'] & 2) for i in items.values())
    print(f'{len(items)} items, {changed} changed, {conjured} conjured consumables; fingerprint {fingerprint}')


if __name__ == '__main__':
    main()
