#!/usr/bin/env python3
"""3.06: the creatures of CreatureType 0 and 10 that patch_untyped_catalog.py
adds to the world catalog, under the compiler's other spawn rules."""
import collections
import json
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
CATALOG = ROOT / "assets/local_realm/catalog"


class UntypedCatalog(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import patch_untyped_catalog as u
        from patch_reputation_catalog import read_pack
        from patch_trigger_catalog import read_spawns
        cls.u = u
        cls.tables = u.load_world(ROOT / "tools/local_realm/world_source_sql.tar.gz")
        manifest = json.loads((CATALOG / "manifest.json").read_text())
        cls.maps = {m["id"] for m in manifest["maps"]}
        cls.npcs = read_pack(CATALOG / "npcs.pack")
        cls.items = read_pack(CATALOG / "items.pack")
        cls.present = {s[0]: s for values in read_spawns(CATALOG).values() for s in values}
        cls.templates = {r["entry"]: r for r in cls.tables["creature_template"]}
        cls.rows = u.untyped_spawns(cls.tables, cls.maps)

    def test_every_untyped_spawn_is_in_the_catalog(self):
        self.assertGreaterEqual(len(self.rows), 5000)
        for r in self.rows:
            t = self.templates[r["id1"]]
            self.assertIn(t["type"], (0, 10))
            self.assertFalse(t["flags_extra"] & 0x80)
            self.assertFalse(t["vehicleid"])
            self.assertTrue(r["spawnmask"] & 1)
            self.assertIn(r["guid"], self.present)
            self.assertEqual(self.present[r["guid"]][1], r["id1"])
            self.assertIn(r["id1"], self.npcs)
            self.assertFalse(self.npcs[r["id1"]].get("summonOnly"))

    def test_the_rules_leave_out_what_the_compiler_leaves_out(self):
        events = {r["guid"] for r in self.tables["game_event_creature"] if r["evententry"] > 0}
        chosen = {r["guid"] for r in self.rows}
        pools = collections.defaultdict(list)
        for r in self.tables["pool_creature"]:
            pools[r["pool_entry"]].append(r["guid"])
        for r in self.tables["creature"]:
            t = self.templates.get(r["id1"])
            if not t or t["type"] not in (0, 10) or r["guid"] not in chosen:
                continue
            self.assertNotIn(r["guid"], events)
        # critters (8) stay out
        critters = [r for r in self.tables["creature"] if self.templates.get(r["id1"], {}).get("type") == 8]
        self.assertTrue(critters)
        self.assertFalse(chosen & {r["guid"] for r in critters})
        # one spawn per pool at most
        for members in pools.values():
            self.assertLessEqual(len(chosen & set(members)), 1)

    def test_bosses_and_mobs_of_the_types(self):
        # Aku'mai (Blackfathom Deeps) and Ironaya (Uldaman), the Vekniss Drones
        # of Ahn'Qiraji and the Green Sludge of the open world.
        for guid, entry in ((27433, 4829), (54080, 7228)):
            self.assertEqual(self.present[guid][1], entry)
        placed = collections.Counter(s[1] for s in self.present.values())
        self.assertGreaterEqual(placed[15300], 100)
        self.assertGreaterEqual(placed[2655], 40)

    def test_loot_is_carried_items(self):
        hostile = 0
        for e in sorted({r["id1"] for r in self.rows}):
            npc = self.npcs[e]
            for stack in npc.get("loot", []):
                self.assertIn(stack["itemId"], self.items)
            hostile += bool(npc.get("hostile"))
        self.assertGreater(hostile, 100)

    def test_phased_spawns_are_indexed(self):
        data = (CATALOG / "phasespawns.idx").read_bytes()
        count = struct.unpack_from("<I", data, 8)[0]
        masks = dict(struct.unpack_from("<II", data, 16 + 8 * i) for i in range(count))
        phased = [r for r in self.rows if r["phasemask"] != 1]
        self.assertTrue(phased)
        for r in phased:
            self.assertEqual(masks.get(r["guid"]), r["phasemask"] & 0xffffffff)

    def test_compiler_loot_selection(self):
        rows = collections.defaultdict(list)
        mk = lambda item, chance, quest=0: {"item": item, "chance": chance, "questrequired": quest, "mincount": 1}
        rows[7] = [mk(1, 5), mk(2, 50), mk(3, 20), mk(4, 90, quest=1), mk(5, 1, quest=1)]
        loot = self.u.compiler_loot({"lootid": 7}, rows, {5}, {1, 2, 3, 4, 5})
        # the catalog quests' collect items first, then two ordinary drops by chance;
        # a quest-required row for an item no catalog quest collects is skipped
        self.assertEqual([s["itemId"] for s in loot], [5, 2, 3])


if __name__ == "__main__":
    unittest.main()
