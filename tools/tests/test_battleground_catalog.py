#!/usr/bin/env python3
"""4.911: the creatures the battleground scripts spawn themselves are in the world catalog
(patch_battleground_catalog.py): both spirit guides with UNIT_NPC_FLAG_SPIRITGUIDE and every
Alterac Valley script creature, with a 3.3.5a model."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
CATALOG = ROOT / "assets/local_realm/catalog"


class BattlegroundCatalog(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import patch_battleground_catalog as b
        from patch_reputation_catalog import read_pack
        cls.b = b
        cls.npcs = read_pack(CATALOG / "npcs.pack")
        cls.manifest = json.loads((CATALOG / "manifest.json").read_text())

    def test_spirit_guides_are_resurrection_services(self):
        for entry, faction in ((13116, 84), (13117, 83)):
            npc = self.npcs[entry]
            self.assertEqual(npc["faction"], faction)
            self.assertTrue(npc["npcFlags"] & 0x8000, entry)
            self.assertGreater(npc["health"], 0)
            self.assertIn(npc["displayId"], (13336, 13337, 13338, 13339))
            self.assertNotIn("summonOnly", npc)

    def test_every_alterac_valley_script_creature(self):
        entries = self.b.alterac_entries()
        self.assertEqual(len(entries), 92)  # 48 + 51 rows, a few named twice
        for entry in (11946, 11947, 11948, 11949, 11657, 11677, 14848, 12050, 12053):
            self.assertIn(entry, entries)
        for entry in entries:
            self.assertIn(entry, self.npcs, entry)
            self.assertTrue(self.npcs[entry]["displayId"], entry)

    def test_manifest_keeps_its_file_list(self):
        self.assertIn("gossip_go_owners.pack", self.manifest["files"])
        self.assertEqual(self.manifest["files"]["npcs.pack"]["bytes"], (CATALOG / "npcs.pack").stat().st_size)


if __name__ == "__main__":
    unittest.main()
