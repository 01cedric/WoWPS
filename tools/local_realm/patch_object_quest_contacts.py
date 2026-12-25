#!/usr/bin/env python3
"""Index already admitted object quest relations; never invent or admit quests."""
import argparse
from collections import defaultdict
from pathlib import Path
import shutil

from patch_quest_catalog import object_quest_contacts
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest


def patch(catalog, backup):
    quests = read_pack(catalog / 'quests.pack')
    contacts = read_pack(catalog / 'contacts.pack')
    npcs = read_pack(catalog / 'npcs.pack')
    starts, ends = defaultdict(list), defaultdict(list)
    for qid, quest in quests.items():
        for field, relations in [('giverObject', starts), ('turnInObject', ends)]:
            if quest.get(field):
                relations[quest[field]].append(qid)
    updated = object_quest_contacts(contacts, npcs, starts, ends)
    if updated != contacts:
        backup.mkdir(parents=True, exist_ok=False)
        for name in ('contacts.pack', 'manifest.json'):
            shutil.copy2(catalog / name, backup / name)
        temporary = catalog / 'contacts.pack.object-quests.tmp'
        write_pack(temporary, updated)
        if read_pack(temporary) != updated:
            raise ValueError('Object contacts failed read-back validation')
        temporary.replace(catalog / 'contacts.pack')
        try:
            refresh_manifest(catalog)
        except Exception:
            # Keep the old fingerprint and contacts consistent after an I/O failure.
            for name in ('contacts.pack', 'manifest.json'):
                shutil.copy2(backup / name, catalog / name)
            raise
    print(f'objectEntries={len(set(starts) | set(ends))} changed={updated != contacts} backup={backup}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('catalog', type=Path)
    parser.add_argument('--backup', type=Path, required=True)
    args = parser.parse_args()
    patch(args.catalog, args.backup)
