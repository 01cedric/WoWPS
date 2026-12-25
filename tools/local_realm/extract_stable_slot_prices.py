#!/usr/bin/env python3
"""Extract supplied build-12340 StableSlotPrices.dbc, without invented prices or level gates.

The hash records supplied bytes, not proof that they are an unmodified original client.
Authority/catalog ingestion remains separate; this tool does not purchase slots.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
SOURCE = 'https://github.com/azerothcore/azerothcore-wotlk/blob/' + PIN


def read_stable_slot_prices(data):
    if len(data) < 20:
        raise ValueError('truncated StableSlotPrices.dbc header')
    magic, count, fields, size, strings = struct.unpack_from('<4s4I', data)
    if magic != b'WDBC' or fields != 2 or size != 8:
        raise ValueError('StableSlotPrices.dbc requires WotLK Slot/Price layout (2 fields, 8 bytes)')
    if len(data) != 20 + count * size + strings:
        raise ValueError('StableSlotPrices.dbc length mismatch')
    rows = {}
    for index in range(count):
        slot, price = struct.unpack_from('<2I', data, 20 + index * size)
        if slot in rows:
            raise ValueError('duplicate stable slot ID')
        rows[slot] = price
    if any(slot not in rows for slot in range(1, 5)):
        raise ValueError('missing purchasable stable slot ID (1..4)')
    return {
        'schemaVersion': 1, 'kind': 'wotlk-stable-slot-prices', 'build': 12340,
        'sourceCommit': PIN,
        'layoutSource': SOURCE + '/src/server/shared/DataStores/DBCStructure.h',
        'purchaseSource': SOURCE + '/src/server/game/Handlers/NPCHandler.cpp',
        'stableSlotPricesDbcSha256': hashlib.sha256(data).hexdigest(),
        'sourceBytes': len(data), 'sourceRecordCount': count,
        'rows': [{'slot': slot, 'price': rows[slot]} for slot in range(1, 5)],
        'ignoredSlotIds': sorted(slot for slot in rows if slot not in range(1, 5)),
        'originalClientVerified': False,
    }


def extract(source, output):
    # All input validation precedes the only output write.
    catalog = read_stable_slot_prices(source.read_bytes())
    output.write_text(json.dumps(catalog, sort_keys=True, indent=2) + '\n', encoding='utf-8')
    return catalog


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stable_slot_prices_dbc', type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    if args.stable_slot_prices_dbc.resolve() == args.output.resolve():
        parser.error('output must not overwrite source DBC')
    catalog = extract(args.stable_slot_prices_dbc, args.output)
    print('Extracted four supplied stable-slot prices; SHA256=' +
          catalog['stableSlotPricesDbcSha256'] + '; original-client verification remains required')


if __name__ == '__main__':
    main()
