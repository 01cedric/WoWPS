#!/usr/bin/env python3
"""2.96 instance content and 2.97 instance objects (tools/local_realm/patch_instance_catalog.py)."""
import json, math
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
from patch_reputation_catalog import read_pack, encode  # noqa: E402
from patch_trigger_catalog import read_spawns  # noqa: E402
import patch_instance_catalog as pic  # noqa: E402

CATALOG = ROOT / "assets/local_realm/catalog"
INCLUDE = ROOT / "include/game"


def rows(name):
    return [tuple(int(v.rstrip("u")) for v in line.strip().strip("{},").split(","))
            for line in (INCLUDE / name).read_text().splitlines() if line.startswith("{")]


class InstanceCatalogTests(unittest.TestCase):
    def test_dynamic_go_profiles_mark_instance_owner_scripted(self):
        object_script_owners = pic.object_script_owners  # tools/local_realm is on sys.path (no package import)
        entries, guids = object_script_owners(ROOT / "include/game")
        self.assertTrue({148418, 148419, 148420, 148421} <= entries)
        self.assertFalse(guids & {148418, 148419, 148420, 148421})

    def test_scripted_goober_keeps_state_without_guessing_lock_usability(self):
        import tarfile
        import tempfile
        from collections import Counter
        from import_azerothcore import sql_rows

        archive = ROOT / "tools/local_realm/world_script_source_sql.tar.gz"
        with tempfile.TemporaryDirectory() as tmp, tarfile.open(archive) as tar:
            for member in ("gameobject.sql", "gameobject_template.sql", "gameobject_template_addon.sql",
                           "event_scripts.sql", "gameobject_queststarter.sql", "gameobject_questender.sql",
                           "gameobject_loot_template.sql"):
                tar.extract(member, tmp, filter="data")
            tables = {name[:-4]: list(sql_rows(Path(tmp) / name, name[:-4])) for name in (
                "gameobject.sql", "gameobject_template.sql", "gameobject_template_addon.sql",
                "event_scripts.sql", "gameobject_queststarter.sql", "gameobject_questender.sql",
                "gameobject_loot_template.sql")}
        flames = {148418, 148419, 148420, 148421}
        spawns = [g for g in tables["gameobject"] if g["id"] in flames]
        self.assertEqual(len(spawns), 4)
        report = Counter()
        records = pic.instance_objects(tables, {109}, report, include=INCLUDE, locks=None)
        flame_records = [r for r in records if r["entry"] in flames]
        self.assertEqual(len(flame_records), 4)
        for record in flame_records:
            self.assertEqual(record["kind"], "goober")
            self.assertFalse(record["usable"])
            self.assertEqual(record["autoCloseMs"], 86400000)
            self.assertEqual(record["questId"], 0)
            self.assertEqual(record["eventId"], 0)
        # P16 (da1ac029) and the Portal to Inner Maraudon (178404, Maraudon): a cross-map GO teleporter is scripted too, and its lock is
        # unresolved without the Lock.dbc rows as well.
        self.assertEqual(report["scriptedObjectsLockUnresolved"], 5)

    def test_scripted_altar_carries_its_gameobject_gossip_menu(self):
        import tarfile
        import tempfile
        from collections import Counter
        from import_azerothcore import sql_rows

        archive = ROOT / "tools/local_realm/world_script_source_sql.tar.gz"
        with tempfile.TemporaryDirectory() as tmp, tarfile.open(archive) as tar:
            for member in ("gameobject.sql", "gameobject_template.sql", "gameobject_template_addon.sql",
                           "event_scripts.sql", "gameobject_queststarter.sql", "gameobject_questender.sql",
                           "gameobject_loot_template.sql"):
                tar.extract(member, tmp, filter="data")
            tables = {name[:-4]: list(sql_rows(Path(tmp) / name, name[:-4])) for name in (
                "gameobject.sql", "gameobject_template.sql", "gameobject_template_addon.sql",
                "event_scripts.sql", "gameobject_queststarter.sql", "gameobject_questender.sql",
                "gameobject_loot_template.sql")}
        report = Counter()
        records = pic.instance_objects(tables, {109}, report, include=INCLUDE, locks=None)
        altar = next(row for row in records if row["entry"] == 148836)
        self.assertEqual(altar["kind"], "questgiver")
        self.assertEqual(altar["gossipMenuId"], 1288)
        self.assertEqual(altar["questEnds"], [3446])

    def test_instance_gossip_merge_updates_only_the_owner_record(self):
        import shutil
        import tarfile
        import tempfile
        from import_azerothcore import sql_rows

        archive = ROOT / "tools/local_realm/world_script_source_sql.tar.gz"
        with tempfile.TemporaryDirectory() as tmp, tarfile.open(archive) as tar:
            for member in ("gameobject.sql", "gameobject_template.sql"):
                tar.extract(member, tmp, filter="data")
            script = {name[:-4]: list(sql_rows(Path(tmp) / name, name[:-4]))
                      for name in ("gameobject.sql", "gameobject_template.sql")}
            copy = Path(tmp) / "catalog"
            shutil.copytree(CATALOG, copy)
            original = read_pack(copy / "iobjects.pack")
            for record in original.values():
                record.pop("gossipMenuId", None)
            pic.write_instance_objects(copy, list(original.values()))
            before = read_pack(copy / "iobjects.pack")
            result = pic.merge_instance_gossip(copy, INCLUDE, script)
            after = read_pack(copy / "iobjects.pack")
            repeat = pic.merge_instance_gossip(copy, INCLUDE, script)
        altar_id = 0x20000000 | 11922
        self.assertGreaterEqual(result["changed"], 1)
        self.assertEqual(result["gossipObjects"], result["changed"])
        self.assertEqual(after[altar_id]["gossipMenuId"], 1288)
        templates = {row["entry"]: row for row in script["gameobject_template"]}
        spawns = {row["guid"]: row for row in script["gameobject"]}
        entries, guids = pic.object_script_owners(INCLUDE)
        for oid, record in before.items():
            expected = dict(record)
            guid = oid & ~pic.INSTANCE_OBJECT_ID_BIT
            spawn = spawns.get(guid)
            template = templates.get(record["entry"])
            if spawn and template and template["type"] == pic.GO_QUESTGIVER and template["data3"] and \
                    (record["entry"] in entries or guid in guids):
                expected["gossipMenuId"] = template["data3"]
            self.assertEqual(after[oid], expected)
        self.assertEqual(repeat["changed"], 0)

    @classmethod
    def setUpClass(cls):
        cls.report = json.loads((ROOT / "tools/tests/fixtures/INSTANCE_CATALOG_REPORT.json").read_text())
        cls.npcs = read_pack(CATALOG / "npcs.pack")
        cls.encounters = rows("local_instance_encounters_generated.inc")
        cls.respawns = rows("local_instance_respawns_generated.inc")
        cls.items = set(read_pack(CATALOG / "items.pack"))  # 3.09: the chests' loot

    def test_encounters(self):
        self.assertEqual(len(self.encounters), self.report["encounters"])
        # Sorted for localInstanceEncounter's binary search.
        keys = [(m, d, t, c, e) for e, m, d, b, t, c in self.encounters]
        self.assertEqual(keys, sorted(keys))
        # Edwin VanCleef: DungeonEncounter 167, the Deadmines, bit 6.
        self.assertIn((167, 36, 0, 6, 0, 639), self.encounters)
        self.assertTrue(all(b < 32 and d < 4 and t in (0, 1) for _, _, d, b, t, _ in self.encounters))
        self.assertEqual(self.report["encountersByDifficulty"]["0"], 428)

    def test_respawns(self):
        guids = [g for g, _ in self.respawns]
        self.assertEqual(guids, sorted(set(guids)))
        self.assertTrue(all(15 <= s <= 7 * 86400 for _, s in self.respawns))
        self.assertIn((79336, 86400), self.respawns)  # VanCleef's spawn
        manifest = json.loads((CATALOG / "manifest.json").read_text())
        instance_maps = {m["id"] for m in manifest["maps"] if m.get("instanceMap")}
        placed = {s[0]: m for (m, _, _), spawns in read_spawns(CATALOG).items() for s in spawns}
        # Every row names a catalog spawn, every catalog instance spawn has a row.
        self.assertTrue(set(guids) <= set(placed))
        # 4.1747 except BattlegroundAV's static creatures (4.911, patch_battleground_catalog.STATIC_GUID_BASE 0x3F000000 and
        # up on map 30): BattlegroundAV::SetupBattleground places them per match, no instance respawn row applies.
        self.assertTrue({g for g, m in placed.items() if m in instance_maps and g < 0x3F000000} <= set(guids))
        self.assertEqual(len(self.respawns), self.report["instanceSpawnRespawns"])

    def test_boss_loot(self):
        # P16 and the boss scripts no DungeonEncounter credits (patch_instance_catalog.SCRIPT_BOSSES_WITHOUT_ENCOUNTER).
        bosses = {c for _, _, _, _, t, c in self.encounters if t == 0} | set(self.report.get('scriptBossesWithoutEncounter', []))
        tables = 0
        for entry, npc in self.npcs.items():
            if "lootTable" not in npc:
                self.assertNotIn("lootRefs", npc)
                continue
            tables += 1
            self.assertIn(entry, bosses)
            self.assertLessEqual(len(encode(npc)), 65536)  # LocalWorldCatalog::MaxRecordBytes
            refs = {int(k): v for k, v in npc.get("lootRefs", {}).items()}
            for table in [npc["lootTable"]] + list(refs.values()):
                self.assertTrue(0 < len(table) <= 192)
                for row in table:
                    self.assertTrue(0 <= row["chance"] <= 100)
                    self.assertTrue(row["group"] or row["chance"] > 0)
                    self.assertTrue(1 <= row["minCount"] <= row["maxCount"] <= 255)
                    if "reference" in row:
                        self.assertIn(row["reference"], refs)
                        self.assertNotIn("itemId", row)
                    else:
                        self.assertGreater(row["itemId"], 0)
        self.assertEqual(tables, self.report["bossLootTables"])
        vancleef = self.npcs[639]["lootTable"]
        self.assertTrue(any("reference" in r for r in vancleef) or len(vancleef) > 1)

    def test_instance_objects(self):
        objects = read_pack(CATALOG / "iobjects.pack")
        shared_loot = read_pack(CATALOG / "oloot.pack")
        self.assertEqual(len(objects), self.report["instanceObjects"])
        ruled = {(m, e) for m, e, _, _ in rows("local_instance_doors_generated.inc")}
        operated_guids, operated_entries = pic.operated_objects(ROOT / "include/game")
        scripted_entries, scripted_guids = pic.object_script_owners(ROOT / "include/game")
        manifest = json.loads((CATALOG / "manifest.json").read_text())
        instance_maps = {m["id"] for m in manifest["maps"] if m.get("instanceMap")}
        plain_goobers = 0  # P15 the usable plain instance quest goobers of Don't Forget the Eggs! (193051)
        teleporters = set()  # 4.1747 the GO teleporters of local_instance_teleports_generated.inc
        tp = (ROOT / "include/game/local_instance_teleports_generated.inc").read_text()
        tp = tp.split("#ifdef LOCAL_INSTANCE_GO_TELEPORTS")[1].split("#endif")[0]
        for line in tp.splitlines():
            if line.startswith("{"):
                teleporters.add(int(line.strip("{").split(",")[0].rstrip("u")))
        kinds = {}
        for oid, o in objects.items():
            self.assertEqual(oid, o["id"])
            self.assertTrue(oid & 0x20000000 and not oid & 0x40000000)  # kLocalInstanceObjectIdBit
            # 4.1747 since 4.1103 iobjects.pack also carries the open-world spawns a SmartAI row reaches (world_script_targets,
            # marked "world"); only the others must stand on an instance map.
            if not o.get("world"):
                self.assertIn(o["mapId"], instance_maps)
            self.assertLessEqual(len(o["name"]), 96)
            kinds[o["kind"]] = kinds.get(o["kind"], 0) + 1
            if o["kind"] == "decorative":
                self.assertFalse({"open", "flags", "autoCloseMs", "usable", "blocking"} & set(o))
            elif o["kind"] == "questgiver":
                # 3.09: the quests the reference starts or ends at it
                # 4.1747 or only a gossip menu (GAMEOBJECT_TYPE_QUESTGIVER with no gameobject_queststarter/ender rows in
                # AC: the Ulduar Teleporter, the Scourge Transporters, the manaforge consoles, the Tablet of Theka).
                self.assertTrue(o["questStarts"] or o["questEnds"] or o.get("gossipMenuId"))
                self.assertFalse({"open", "flags", "autoCloseMs", "usable", "blocking", "lootTable"} & set(o))
            elif o["kind"] == "chest":
                # 3.09: looted once per instance; catalog items only
                # P16 (bd7c56a2) a table above the record's bound is kept once in oloot.pack and named by lootId.
                table = o.get("lootTable") or shared_loot.get(o.get("lootId"), {}).get("lootTable")
                # P16 or a chest without loot (Player::SendLoot fills nothing) whose use is its reproduced linked trap or
                # nothing at all: the Supply Crates, the Warpwood Pods, the Infernal.
                lootless = o.get("lootTable") == [] and "lootId" not in o
                self.assertTrue(o["usable"] and (table or lootless), oid)
                table = table or []
                # 4.1747 a chest's table may also hold reference rows (no itemId), as a boss's does.
                self.assertTrue(all(("itemId" in r and r["itemId"] in self.items) or "reference" in r for r in table))
                # 4.1459 a chest an event unlocks keeps its GameObject flags (NOT_SELECTABLE 16, IN_USE 2) until then.
                self.assertFalse({"open", "autoCloseMs", "blocking"} & set(o))
                self.assertFalse(o.get("flags", 0) & ~0x12)
                if "respawnMs" in o:
                    self.assertTrue(0 < o["respawnMs"] <= 86400000)
            else:
                self.assertIn(o["kind"], ("door", "button", "goober"))
                self.assertTrue(0 <= o["autoCloseMs"] <= 86400000)
                # 2.97: C++ instance scripts own many unlocked doors; no hand
                # opens one - 3.07: except an object whose own SmartGameObjectAI
                # is installed (a goober is only one such object).
                scripted = o["entry"] in scripted_entries or (o["id"] & 0x1FFFFFFF) in scripted_guids
                # 4.1747 two later kinds are usable without their own SmartGameObjectAI: the open-world spawns a SmartAI
                # row reaches (4.1103, "world": quest goobers, cages, ore the quest system and the reaching row drive),
                # and the data-driven instance teleporters (4.1705, local_instance_teleports_generated.inc).
                scripted = scripted or o.get("world", False) or o["entry"] in teleporters
                # P15 and a GAMEOBJECT_TYPE_CAMERA whose eventID a ported InstanceScript::ProcessEvent answers
                # (PORTED_CAMERA_EVENTS: the Scrying Orb 187578 of Magisters' Terrace, placed as a usable goober).
                scripted = scripted or pic.PORTED_CAMERA_EVENTS.get(o["entry"], (None,))[0] == o.get("mapId")
                # P15 and a plain instance quest goober (no script, AI, event, spell, trap, page or gossip; data1 its quest):
                # GameObject::Use GOOBER's quest gate and KillCreditGO - the Nerubian Scourge Eggs 193051 (13182).
                plain = o["kind"] == "goober" and not o.get("world") and o.get("questId", 0) > 0 and \
                    not o.get("eventId") and "useSpell" not in o and "useEvent" not in o
                plain_goobers += plain and o["entry"] == 193051 and o.get("usable", False)
                scripted = scripted or plain
                # P16 and an inert trap whose state a creature's SmartAI row sets (patch_instance_catalog inert_state_trap):
                # an unusable stateful object - the Corruption Spewer 178570 (Maraudon), Noxxion's SET_GO_STATE target.
                inert_trap = o["kind"] == "goober" and not o.get("usable", False) and o["entry"] == 178570 and \
                    not o.get("questId") and not o.get("eventId") and o["autoCloseMs"] == 0
                scripted = scripted or inert_trap
                if o.get("usable", False) or o["kind"] == "goober":
                    self.assertTrue(scripted)
                if o.get("keyItem"):
                    self.assertTrue(o["usable"])
                if o.get("blocking"):
                    self.assertEqual(o["kind"], "door")
                    # 2.98: a DoorData door blocks whatever its spawn state
                    # (a ROOM door spawns open); any other blocking door is
                    # one an installed creature row operates (3.01: it may
                    # spawn open, as Stratholme's portcullises that
                    # Barthilas' rows close).
                    if (o["mapId"], o["entry"]) not in ruled and not o.get("usable"):
                        self.assertTrue((o["id"] & 0x1FFFFFFF) in operated_guids or o["entry"] in operated_entries)
                elif o["kind"] == "door":
                    self.assertNotIn((o["mapId"], o["entry"]), ruled)
        self.assertEqual(kinds, self.report["instanceObjectKinds"])
        self.assertEqual(plain_goobers, 66)  # P15 every Nerubian Scourge Egg spawn of Azjol-Nerub (gameobject.sql 67339-67432)
        self.assertEqual(sum(1 for o in objects.values() if o.get("blocking")), self.report["blockingDoors"])
        self.assertEqual(self.report["usableInstanceObjects"], sum(1 for o in objects.values() if o.get("usable")))
        self.assertEqual(self.report["usableInstanceObjects"], self.report["scriptedObjectsUsable"] + self.report["instanceChests"])
        # P16 a tilted spawn carries its unit rotation quaternion (gameobject.rotation0-3); its tilt is 3 degrees or more.
        tilted = [o for o in objects.values() if "rotation" in o]
        self.assertEqual(len(tilted), self.report["instanceObjectsTilted"])
        for o in tilted:
            x, y, z, w = o["rotation"]
            self.assertAlmostEqual(x * x + y * y + z * z + w * w, 1.0, places=4)
            self.assertGreaterEqual(math.degrees(2 * math.asin(min(1.0, math.hypot(x, y)))), 2.99)
        # The Shadowfang Keep wall lever (guid 32442, Lever 18900: a quarter turn about a level axis) and an Uldaman seat.
        lever = objects[0x20000000 | 32442]
        self.assertEqual((lever["entry"], lever["kind"]), (18900, "button"))
        self.assertAlmostEqual(math.degrees(2 * math.asin(math.hypot(*lever["rotation"][:2]))), 90.0, delta=1.0)
        self.assertEqual(objects[0x20000000 | 14357]["entry"], 48484)
        # P16 the lootless chests: the Supply Crate's Plagued Insect (trap 175535, 16369), the Warpwood Pods' root (22800 at
        # the user) and Whip Lasher 8 yd away (22803, spell_gen_random_target32).
        lootless = {o["entry"]: o for o in objects.values() if o["kind"] == "chest" and o.get("lootTable") == []}
        self.assertEqual(lootless[176304]["trapSummon"], {"count": 1, "durationMs": 300000, "entry": 10461})
        self.assertEqual(lootless[179526]["trapSpell"], 22800)
        self.assertEqual(lootless[179533]["trapSummon"], {"count": 1, "durationMs": 0, "entry": 13022, "radius": 8.0})
        self.assertEqual(self.report["instanceChestsLootlessCarried"], sum(1 for o in objects.values() if o["kind"] == "chest" and
                                                                           o.get("lootTable") == [] and "lootId" not in o))
        # P16 the Stratholme Supply Crates' Plague Mist (trap 175537): 16432 at every character within 10 yd, the looter's caster aura.
        self.assertEqual(lootless[176309]["trapSpell"], 16432)
        self.assertEqual(sum(1 for o in objects.values() if o["entry"] == 176309), 12)
        self.assertEqual(self.report["instanceObjectsRefusedSpawns"], [[15066, 184304, "lootless"]])
        # P16 the Karazhan Sealed Tomes: their trap's MOD_STAT at every character within 10 yd (kLocalChestTrapCasts radius).
        self.assertEqual({e: lootless[e]["trapSpell"] for e in (181833, 181841, 181843)}, {181833: 30765, 181841: 30763, 181843: 30766})
        # 3.09: the Discs of Norgannon start the Platinum Discs; Baelog's Chest
        # holds the Gni'kiv Medallion once per instance (spawntimesecs one day).
        discs, baelog = objects[0x20000000 | 33221], objects[0x20000000 | 40673]
        self.assertEqual((discs["kind"], discs["questStarts"], discs["questEnds"]), ("questgiver", [2278, 2279, 2280], [2278]))
        self.assertEqual((baelog["kind"], baelog["usable"], baelog["lootTable"], baelog["respawnMs"]),
                         ("chest", True, [{"itemId": 7740, "chance": 100, "group": 0, "minCount": 1, "maxCount": 1}], 86400000))
        self.assertEqual(self.report["instanceQuestGivers"], sum(1 for o in objects.values() if o["kind"] == "questgiver"))
        self.assertEqual(self.report["instanceChests"], sum(1 for o in objects.values() if o["kind"] == "chest"))
        # 3.07: the Keystone of Uldaman opens with the Staff of Prehistoria; the
        # Gong of Zul'Farrak (a goober, lock type OPEN_ATTACKING) without a key.
        keystone, gong = objects[0x20000000 | 14393], objects[0x20000000 | 27140]
        self.assertEqual((keystone["kind"], keystone["usable"], keystone["keyItem"]), ("door", True, 7733))
        self.assertEqual((gong["kind"], gong["usable"], gong.get("keyItem", 0), gong["autoCloseMs"]), ("goober", True, 0, 3000))
        # The Factory Door (guid 30533): Rhahk'Zor's death row opens it.
        factory = objects[0x20000000 | 30533]
        self.assertEqual((factory["entry"], factory["mapId"], factory["kind"]), (13965, 36, "door"))
        self.assertTrue(factory["blocking"] and factory["flags"] & 0x2)
        # iobjects.idx: WPIOBJ1, count, row size, then (id, map, x, y, z) sorted by (map, id).
        data = (CATALOG / "iobjects.idx").read_bytes()
        magic, count, size = struct.unpack_from("<8sII", data)
        self.assertEqual((magic, count, size, len(data)), (b"WPIOBJ1\0", len(objects), 20, 16 + 20 * len(objects)))
        index = [struct.unpack_from("<IIfff", data, 16 + 20 * i) for i in range(count)]
        self.assertEqual([(m, i) for i, m, *_ in index], sorted((o["mapId"], o["id"]) for o in objects.values()))
        for oid, mapid, x, y, z in index:
            o = objects[oid]
            self.assertEqual(mapid, o["mapId"])
            self.assertAlmostEqual(x, o["x"], places=2)
        self.assertEqual(manifest["files"]["iobjects.idx"]["bytes"], len(data))


if __name__ == "__main__":
    unittest.main()
