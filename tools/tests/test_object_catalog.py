#!/usr/bin/env python3
"""2.41: the summoned object templates patch_object_catalog.py adds to the shipped catalog."""
import json
import hashlib
import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
import patch_object_catalog as tool  # noqa: E402

CATALOG = ROOT / "assets/local_realm/catalog"
REPORT = ROOT / "tools/tests/fixtures/OBJECT_CATALOG_REPORT.json"


class ObjectCatalogTests(unittest.TestCase):
    def test_arathi_static_templates_merge_without_dbc(self):
        # The pinned AB map creates these templates directly; no spell table or
        # guessed client DBC values belong in this source-only merge.
        tables = tool.load_tables(ROOT / "tools/local_realm/world_script_source_sql.tar.gz")
        with tempfile.TemporaryDirectory() as directory:
            copy = Path(directory) / "catalog"
            shutil.copytree(CATALOG, copy)
            before = tool.catalog_objects(copy)
            # Recreate the pre-AB baseline even after the shipped catalog has
            # been upgraded, so this continues to test an actual 14-row merge.
            raw, index = tool.keyed_pack_index(copy / "objects.pack")
            tool.write_keyed(copy / "objects.pack", {
                entry: raw[offset:offset + length]
                for entry, (offset, length) in index.items()
                if entry not in tool.ARATHI_STATIC_ENTRIES
            })
            baseline = tool.catalog_objects(copy)
            result = tool.merge_arathi_static(copy, tables)
            after = tool.catalog_objects(copy)
            self.assertEqual(result["added"], len(tool.ARATHI_STATIC_ENTRIES))
            self.assertEqual(set(after), set(baseline) | tool.ARATHI_STATIC_ENTRIES)
            for entry, obj in baseline.items():
                self.assertEqual(after[entry], obj)
            expected = {
                180058: (1, 6251), 180059: (1, 6252),
                180060: (1, 6253), 180061: (1, 6254),
                180087: (10, 6271), 180088: (10, 6271),
                180089: (10, 6271), 180090: (10, 6271), 180091: (10, 6271),
                180100: (6, 9167), 180101: (6, 9166), 180102: (6, 9165),
                180255: (0, 6353), 180256: (0, 6354),
            }
            for entry, (kind, display) in expected.items():
                self.assertEqual(after[entry][0:2], (kind, display))
            raw_after, index_after = tool.keyed_pack_index(copy / "objects.pack")
            template_rows = {row["entry"]: row for row in tables["gameobject_template"]}
            addon_rows = {row["entry"]: row for row in tables["gameobject_template_addon"]}
            for entry in tool.ARATHI_STATIC_ENTRIES:
                offset, length = index_after[entry]
                self.assertEqual(raw_after[offset:offset + length],
                                 tool.record(template_rows[entry], addon_rows.get(entry)))
            self.assertEqual(before.keys() - baseline.keys(), tool.ARATHI_STATIC_ENTRIES)
            pack_before_repeat = (copy / "objects.pack").read_bytes()
            manifest_before_repeat = json.loads((copy / "manifest.json").read_text())
            self.assertEqual(tool.merge_arathi_static(copy, tables)["added"], 0)
            self.assertEqual((copy / "objects.pack").read_bytes(), pack_before_repeat)
            manifest_after_repeat = json.loads((copy / "manifest.json").read_text())
            self.assertEqual(manifest_after_repeat["fingerprint"], manifest_before_repeat["fingerprint"])
            self.assertEqual(manifest_after_repeat["files"]["objects.pack"],
                             manifest_before_repeat["files"]["objects.pack"])
            self.assertEqual(manifest_after_repeat["files"]["objects.pack"]["sha256"],
                             hashlib.sha256(pack_before_repeat).hexdigest())

    def test_battleground_static_templates_reproduce_without_dbc(self):
        # Static map objects are SQL templates, not spell summons. Their
        # generator path must therefore be independently testable without DBCs.
        tables = tool.load_tables(ROOT / "tools/local_realm/world_script_source_sql.tar.gz")
        with tempfile.TemporaryDirectory() as directory:
            copy = Path(directory) / "catalog"
            shutil.copytree(CATALOG, copy)
            result = tool.patch(copy, tables, spells={})
            objects = tool.catalog_objects(copy)
            self.assertEqual(result["staticEntries"], len(tool.STATIC_GAMEPLAY_ENTRIES))
            for entry in tool.WSG_STATIC_ENTRIES:
                self.assertIn(entry, objects)
            for entry in tool.ARATHI_STATIC_ENTRIES:
                self.assertIn(entry, objects)
            self.assertEqual(objects[179871][5][3], 23451)
            self.assertEqual(objects[179904][5][3], 23493)
            self.assertEqual(objects[179905][5][3], 23505)

    def test_gossip_gameobject_templates_merge_without_dbc(self):
        # Altar of Hakkar is a placed instance GO with gossip data3=1288. Its
        # template must travel with the owner/menu catalog, without Spell.dbc.
        tables = tool.load_tables(ROOT / "tools/local_realm/world_script_source_sql.tar.gz")
        with tempfile.TemporaryDirectory() as directory:
            copy = Path(directory) / "catalog"
            shutil.copytree(CATALOG, copy)
            raw, index = tool.keyed_pack_index(copy / "objects.pack")
            if 148836 in index:
                tool.write_keyed(copy / "objects.pack", {
                    entry: raw[offset:offset + length]
                    for entry, (offset, length) in index.items() if entry != 148836
                })
            result = tool.merge_gossip_gameobjects(copy, tables)
            objects = tool.catalog_objects(copy)
            template = next(row for row in tables["gameobject_template"] if row["entry"] == 148836)
            addon = next((row for row in tables["gameobject_template_addon"] if row["entry"] == 148836), None)
            self.assertEqual(result["gossipGameObjectEntries"], len({row["entry"] for row in tables["gameobject_template"] if row["type"] == 2 and row.get("data3", 0)}))
            self.assertEqual(objects[148836][0:2], (2, template["displayid"]))
            self.assertEqual(objects[148836][5][3], 1288)
            blob, offsets = tool.keyed_pack_index(copy / "objects.pack")
            offset, length = offsets[148836]
            self.assertEqual(blob[offset:offset + length], tool.record(template, addon))
            self.assertEqual(tool.merge_gossip_gameobjects(copy, tables)["added"], 0)

    def test_sunken_temple_idol_template_merge_without_dbc(self):
        # The instance script summons the Idol directly, outside SmartAI and
        # spell discovery. Its true type-2 SQL template must be shipped.
        tables = tool.load_tables(ROOT / "tools/local_realm/world_script_source_sql.tar.gz")
        with tempfile.TemporaryDirectory() as directory:
            copy = Path(directory) / "catalog"
            shutil.copytree(CATALOG, copy)
            raw, index = tool.keyed_pack_index(copy / "objects.pack")
            if {148838, 148937} & index.keys():
                tool.write_keyed(copy / "objects.pack", {
                    entry: raw[offset:offset + length]
                    for entry, (offset, length) in index.items() if entry not in {148838, 148937}
                })
            result = tool.merge_sunken_temple_static(copy, tables)
            objects = tool.catalog_objects(copy)
            template = next(row for row in tables["gameobject_template"] if row["entry"] == 148838)
            addon = next((row for row in tables["gameobject_template_addon"] if row["entry"] == 148838), None)
            light = next(row for row in tables["gameobject_template"] if row["entry"] == 148937)
            light_addon = next((row for row in tables["gameobject_template_addon"] if row["entry"] == 148937), None)
            self.assertEqual(objects[148838][0:2], (2, 212))  # GO_QUESTGIVER, display 212
            self.assertEqual(objects[148838][4], "Idol of Hakkar")
            self.assertEqual(objects[148937][0:2], (5, 2473))  # generic Atal'ai light
            self.assertEqual(objects[148937][4], "Atal'ai Light BIG (DND)")
            blob, offsets = tool.keyed_pack_index(copy / "objects.pack")
            offset, length = offsets[148838]
            self.assertEqual(blob[offset:offset + length], tool.record(template, addon))
            offset, length = offsets[148937]
            self.assertEqual(blob[offset:offset + length], tool.record(light, light_addon))
            self.assertEqual(result["added"], 2)
            self.assertEqual(tool.merge_sunken_temple_static(copy, tables)["added"], 0)

    def test_pack(self):
        report = json.loads(REPORT.read_text())
        objects = tool.catalog_objects(CATALOG)
        self.assertEqual(len(objects), report["objects"])
        self.assertGreaterEqual(len(objects), 150)
        types = {}
        for entry, (kind, display, size, flags, name, data) in objects.items():
            self.assertGreater(entry, 0)
            self.assertLessEqual(kind, 35)
            self.assertTrue(0 < size <= 100)
            self.assertLessEqual(len(name.encode("utf-8")), 255)
            self.assertEqual(len(data), 24)
            types[kind] = types.get(kind, 0) + 1
            # A linked trap the template names is carried beside it.
            linked = tool.LINKED_TRAP_FIELD.get(kind)
            if linked is not None and data[linked] > 0:
                self.assertIn(data[linked], objects)
                self.assertEqual(objects[data[linked]][0], tool.GO_TRAP)
        for kind, count in types.items():
            self.assertEqual(count, report["type%d" % kind])
        # The Blaze trap (Invis BE Ballista's 34539): 4 yd diameter, spell 30979, cooldown 2 s.
        self.assertIn(181915, objects)
        self.assertEqual(objects[181915][0], tool.GO_TRAP)
        self.assertEqual(objects[181915][5][2:6], [4, 30979, 0, 2])
        # The Alien Egg (Hagar Lightninghoof's SUMMON_GO): a BUTTON with a display.
        self.assertEqual(objects[175567][0], tool.GO_BUTTON)
        self.assertGreater(objects[175567][1], 0)
        # 4.73: static WSG objects do not originate from SmartAI/spell summon
        # rows, but their pinned gameobject_template rows drive the native BG.
        for entry in tool.WSG_STATIC_ENTRIES:
            self.assertIn(entry, objects)
            self.assertGreater(objects[entry][1], 0)
        self.assertEqual(objects[179871][5][3], 23451)
        self.assertEqual(objects[179904][5][3], 23493)
        self.assertEqual(objects[179905][5][3], 23505)
        self.assertIn(148838, objects)
        self.assertEqual(objects[148838][0:2], (2, 212))  # Sunken Temple Idol of Hakkar
        self.assertIn(148937, objects)
        self.assertEqual(objects[148937][0:2], (5, 2473))  # Sunken Temple activated-statue light
        self.assertEqual(objects[179830][0], 24)  # FLAGSTAND
        self.assertEqual(objects[179785][0], 26)  # FLAGDROP
        manifest = json.loads((CATALOG / "manifest.json").read_text())
        self.assertEqual(manifest["files"]["objects.pack"]["bytes"], (CATALOG / "objects.pack").stat().st_size)
        self.assertTrue(manifest["fingerprint"])

    @unittest.skipUnless(os.environ.get("WOWPS_DBC_DIR"), "needs the user's WotLK DBC directory")
    def test_reproduction(self):
        # The tool reproduces the checked-in pack byte for byte from the pinned archive and Spell.dbc
        # (3.12: with the serverside spells, and the ports' spells beside the SmartAI rows).
        tables = tool.load_tables(ROOT / "tools/local_realm/world_script_source_sql.tar.gz")
        spells = tool.spell_table(Path(os.environ["WOWPS_DBC_DIR"]))
        with tempfile.TemporaryDirectory() as directory:
            copy = Path(directory) / "catalog"
            copy.mkdir()
            shutil.copy(CATALOG / "manifest.json", copy / "manifest.json")
            result = tool.patch(copy, tables, spells)
            # The pipeline's later --event-objects-only pass (4.1165 / 4.1171) merges the event-respawned and item-summoned
            # templates, read from the catalog's items.pack / qobjects.pack, into the pack and the report's count.
            for name in ("items.pack", "qobjects.pack"):
                shutil.copy(CATALOG / name, copy / name)
            merged = tool.merge_event_objects(copy, tables)
            self.assertEqual((copy / "objects.pack").read_bytes(), (CATALOG / "objects.pack").read_bytes())
            report = json.loads(REPORT.read_text())
            self.assertEqual(merged["objects"], report["objects"])
            for key in ("rowEntries", "spellEntries", "staticEntries", "linkedTraps"):
                self.assertEqual(result[key], report[key])
        # 3.12: the Lava Bomb trap (177704) of Magmadar's ported script, named by the
        # serverside summon spells 20494 / 20495 of the spell_magmadar_lava_bomb dummies.
        objects = tool.catalog_objects(CATALOG)
        self.assertIn(177704, objects)
        self.assertEqual(objects[177704][0], tool.GO_TRAP)
        self.assertEqual(objects[177704][5][3], 19428)
        self.assertIn(20494, spells)


if __name__ == "__main__":
    unittest.main(verbosity=2)
