import sys
import json
import subprocess
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'local_realm'))
from patch_item_arena_catalog import apply_metadata, item_metadata
from patch_item_arena_catalog import PIN
from patch_reputation_catalog import read_pack


class ArenaItemMetadataTests(unittest.TestCase):
    def test_original_class_and_flags_not_name_or_flag_alone(self):
        items = {1: {'name': 'ordinary'}, 2: {'name': 'Conjured'}, 3: {}}
        rows = [{'entry': 1, 'class': 0, 'flags': 2},
                {'entry': 2, 'class': 2, 'flags': 2},
                {'entry': 3, 'class': 0, 'flags': 0xffffffff}]
        self.assertEqual(apply_metadata(items, rows), 3)
        self.assertEqual(apply_metadata(items, rows), 0)
        self.assertEqual([key for key, i in items.items()
                          if i['sourceItemClass'] == 0 and i['sourceItemFlags'] & 2], [1, 3])

    def test_missing_or_duplicate_source_does_not_partially_mutate(self):
        for rows in ([{'entry': 1, 'class': 0, 'flags': 2}],
                     [{'entry': 1, 'class': 0, 'flags': 2}] * 2):
            items = {1: {}, 2: {}}
            with self.assertRaises(ValueError):
                apply_metadata(items, rows)
            self.assertEqual(items, {1: {}, 2: {}})

    def test_invalid_source_columns(self):
        for item_class, flags in ((-1, 2), (17, 2), (0, -1), (0, 0x100000000), (False, 2), (0, True)):
            with self.assertRaises(ValueError):
                item_metadata({'entry': 1, 'class': item_class, 'flags': flags})

    def test_shipped_catalog_contains_original_metadata_for_every_item(self):
        catalog = Path(__file__).resolve().parents[2] / 'assets/local_realm/catalog/items.pack'
        items = read_pack(catalog)
        self.assertGreater(len(items), 40000)
        for entry, item in items.items():
            self.assertEqual(item_metadata({'entry': entry,
                                           'class': item['sourceItemClass'],
                                           'flags': item['sourceItemFlags']}),
                             {key: item[key] for key in ('sourceItemClass', 'sourceItemFlags')})
        conjured = [i for i in items.values()
                    if i['sourceItemClass'] == 0 and i['sourceItemFlags'] & 2]
        self.assertGreater(len(conjured), 0)
        self.assertEqual(items[118]['sourceItemClass'], 0)
        self.assertFalse(items[118]['sourceItemFlags'] & 2)

    def test_cli_refuses_wrong_pin_and_archive_before_any_catalog_write(self):
        script = Path(__file__).resolve().parents[1] / 'local_realm/patch_item_arena_catalog.py'
        for pin, message in (('wrong-commit', 'pinned catalog source commit'),
                             (PIN, 'source archive hash mismatch')):
            with tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                manifest = root / 'manifest.json'
                manifest.write_text(json.dumps({'sourceCommit': pin}))
                archive = root / 'bad-source.tar.gz'
                archive.write_bytes(b'not the original SQL archive')
                before = {p.name: p.read_bytes() for p in root.iterdir()}
                result = subprocess.run([sys.executable, str(script), '--catalog', str(root),
                                         '--world-archive', str(archive)], capture_output=True, text=True)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(message, result.stderr)
                self.assertEqual({p.name: p.read_bytes() for p in root.iterdir()}, before)


if __name__ == '__main__':
    unittest.main()
