import pathlib
import sys
import unittest
import hashlib
import json
import tempfile
from unittest import mock

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'local_realm'))
from patch_quest_catalog import object_quest_contacts
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest, encode
from patch_object_quest_contacts import patch


class ObjectQuestContacts(unittest.TestCase):
    def test_spawn_independent_and_separate_from_same_npc_entry(self):
        result = object_quest_contacts({42: [9], 0x80000001: [99]}, {42: {}},
                                       {42: [3, 2, 3]}, {42: [3, 4], 77: [5]})
        self.assertEqual(result, {42: [9], 0x8000002a: [2, 3, 4], 0x8000004d: [5]})
        self.assertEqual(object_quest_contacts(result, {42: {}}, {42: [2, 3]},
                                              {42: [3, 4], 77: [5]}), result)

    def test_invalid_namespace_and_bounds(self):
        for npcs, starts in [({0x80000000: {}}, {}), ({}, {0: [1]}),
                            ({}, {0x80000000: [1]}), ({}, {1: list(range(513))})]:
            with self.assertRaises(ValueError):
                object_quest_contacts({}, npcs, starts, {})

    def test_exact_bound(self):
        self.assertEqual(len(object_quest_contacts({}, {}, {1: list(range(512))}, {})[0x80000001]), 512)

    def test_migration_backup_and_idempotence(self):
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            catalog = root / 'catalog'
            catalog.mkdir()
            write_pack(catalog / 'quests.pack', {1: {'giverObject': 42, 'turnInObject': 43}})
            write_pack(catalog / 'contacts.pack', {42: [7]})
            write_pack(catalog / 'npcs.pack', {42: {}})
            (catalog / 'manifest.json').write_text('{}')
            refresh_manifest(catalog)
            original = {name: (catalog / name).read_bytes() for name in ('contacts.pack', 'manifest.json')}
            backup = root / 'backup'
            patch(catalog, backup)
            for name, data in original.items():
                self.assertEqual((backup / name).read_bytes(), data)
            self.assertEqual(read_pack(catalog / 'contacts.pack'), {42: [7], 0x8000002a: [1], 0x8000002b: [1]})
            installed = {name: (catalog / name).read_bytes() for name in original}
            patch(catalog, backup)  # Existing backup is harmless for a no-change run.
            self.assertEqual(installed, {name: (catalog / name).read_bytes() for name in original})

    def test_existing_backup_prevents_mutation(self):
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            write_pack(root / 'quests.pack', {1: {'giverObject': 42}})
            write_pack(root / 'contacts.pack', {})
            write_pack(root / 'npcs.pack', {})
            (root / 'manifest.json').write_text('{}')
            before = (root / 'contacts.pack').read_bytes()
            backup = root / 'backup'
            backup.mkdir()
            with self.assertRaises(FileExistsError):
                patch(root, backup)
            self.assertEqual((root / 'contacts.pack').read_bytes(), before)
            self.assertEqual((root / 'manifest.json').read_text(), '{}')

    def test_manifest_failure_restores_contacts_and_manifest(self):
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            write_pack(root / 'quests.pack', {1: {'giverObject': 42}})
            write_pack(root / 'contacts.pack', {})
            write_pack(root / 'npcs.pack', {})
            (root / 'manifest.json').write_text('{}')
            before = {name: (root / name).read_bytes() for name in ('contacts.pack', 'manifest.json')}
            def fail_manifest(catalog):
                (catalog / 'manifest.json').write_text('partial manifest')
                raise OSError('injected manifest write failure')
            with mock.patch('patch_object_quest_contacts.refresh_manifest', side_effect=fail_manifest):
                with self.assertRaises(OSError):
                    patch(root, root / 'backup')
            self.assertEqual(before, {name: (root / name).read_bytes() for name in before})

    def test_shipped_catalog_relations_and_fingerprint(self):
        catalog = pathlib.Path(__file__).resolve().parents[2] / 'assets/local_realm/catalog'
        quests = read_pack(catalog / 'quests.pack')
        contacts = read_pack(catalog / 'contacts.pack')
        expected = {}
        for qid, quest in quests.items():
            for field in ('giverObject', 'turnInObject'):
                if quest.get(field):
                    expected.setdefault(quest[field] | 0x80000000, set()).add(qid)
        self.assertTrue(expected)
        self.assertEqual({k: sorted(v) for k, v in expected.items()},
                         {k: v for k, v in contacts.items() if k >= 0x80000000})
        manifest = json.loads((catalog / 'manifest.json').read_text())
        data = (catalog / 'contacts.pack').read_bytes()
        self.assertEqual(manifest['files']['contacts.pack']['sha256'], hashlib.sha256(data).hexdigest())
        self.assertEqual(manifest['files']['contacts.pack']['bytes'], len(data))
        fingerprint = manifest.pop('fingerprint')
        self.assertEqual(fingerprint, int.from_bytes(hashlib.sha256(encode(manifest)).digest()[:4], 'little') or 1)


if __name__ == '__main__':
    unittest.main()
