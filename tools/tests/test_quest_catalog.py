#!/usr/bin/env python3
"""2.69 quest catalog expansion (tools/local_realm/patch_quest_catalog.py)."""
import json
import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
import patch_quest_catalog as pq  # noqa: E402
from patch_reputation_catalog import read_pack  # noqa: E402

DBC = Path(os.environ.get("WOWPS_DBC_DIR", ROOT / "Data/dbc"))
CATALOG = ROOT / "assets/local_realm/catalog"


class QuestCatalogTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.factions = pq.Factions(DBC)
        cls.quests = read_pack(CATALOG / "quests.pack")
        cls.npcs = read_pack(CATALOG / "npcs.pack")
        cls.contacts = read_pack(CATALOG / "contacts.pack")
        cls.report = json.loads((ROOT / "tools/tests/fixtures/QUEST_EXPANSION_REPORT.json").read_text())
        # 2.71: items the catalog quest chests hold.
        # 4.1516 loot tables also carry reference rows (a reference_loot_template id, no itemId): direct items only.
        cls.chest_items = {r["itemId"] for o in read_pack(CATALOG / "qobjects.pack").values() for r in o.get("lootTable", [])
                           if "itemId" in r}
        # 4.1799 and the 4.1119 shared loot (oloot.pack) a placed quest chest names by lootId: Trelane's Footlocker 2717
        # (gameobject_loot_template 2178) holds Trelane's Phylactery (4530) of Attack on the Tower (696).
        shared_loot = read_pack(CATALOG / "oloot.pack")
        cls.chest_items |= {r["itemId"] for o in read_pack(CATALOG / "qobjects.pack").values() if "lootId" in o
                            for r in shared_loot.get(o["lootId"], {}).get("lootTable", []) if "itemId" in r}
        # 3.33: and the instance catalog's chests.
        cls.instance_objects = read_pack(CATALOG / "iobjects.pack")
        cls.chest_items |= {r["itemId"] for o in cls.instance_objects.values() if o.get("kind") == "chest" and o.get("usable")
                            for r in o.get("lootTable", []) if "itemId" in r}
        # 3.34: and the reviewed content's chests and resources (a spawn placed
        # there is not placed a second time as a quest chest).
        cls.reviewed_objects = json.loads((ROOT / "assets/local_realm/reviewed_original_content.json").read_text())["gameObjects"]
        cls.chest_items |= {r["itemId"] for o in cls.reviewed_objects for r in o.get("lootTable", []) if "itemId" in r}

    def test_faction_relations(self):
        # ChrRaces.dbc faction templates: Human 1, Orc 2, Blood Elf 1610, Draenei 1629.
        self.assertEqual(self.factions.race_templates[1], 1)
        self.assertEqual(self.factions.race_templates[2], 2)
        self.assertEqual(self.factions.race_templates[10], 1610)
        self.assertEqual(self.factions.race_templates[11], 1629)
        # Defias Brotherhood (17) is hostile to the Alliance, a Stormwind guard (11) is not.
        self.assertTrue(self.factions.attackable({"faction": 17}, 1))
        self.assertFalse(self.factions.attackable({"faction": 11}, 1))
        # A neutral creature is attackable unless it is a quest contact.
        self.assertTrue(self.factions.attackable({"faction": 7}, 0))
        self.assertFalse(self.factions.attackable({"faction": 7, "questGiver": True}, 0))

    def test_added_quests(self):
        added = set(self.report["added"])
        # 4.1799 the generator's 4.1340 source: an item inside an openable catalog item (item_loot_template) - the Bolt of
        # Woolen Cloth (2997) of Bartolo's Yeti Fur Cloak (565) from the Small Chest (6353); no creature drops it.
        contained = {r["itemId"] for i in read_pack(CATALOG / "items.pack").values() for r in i.get("contents", ())
                     if "itemId" in r}
        self.assertEqual(self.report["addedCount"], len(added))
        self.assertGreaterEqual(len(added), 850)
        self.assertEqual(self.report["quests"], len(self.quests))
        for qid in added:
            q = self.quests[qid]
            self.assertLessEqual(len(q["objectives"]), 11)  # 4.1565 kLocalMaxQuestObjectives (4 + 6 items + explore)
            for entry in {q["giverEntry"], q["turnInEntry"]} - {0}:  # creature contacts
                self.assertIn(qid, self.contacts[entry])
                self.assertTrue(self.npcs[entry]["questGiver"])
            if q["prerequisite"]:
                self.assertIn(q["prerequisite"], self.quests)
            for o in q["objectives"]:
                source = q.get("startItem", {}).get("itemId") == o["entry"] or \
                    (q.get("starterItem", {}).get("itemId") == o["entry"] and q["starterItem"]["keep"])
                if o["type"] == "collect" and not source:  # 4.1799 every gate-admitted item names its route
                    self.assertIn(str(o["entry"]), self.report["collectRoutes"], f"quest {qid} item {o['entry']}")
                # 2.85: or a merchant, a trainer recipe or an item's use.
                if o["type"] == "collect" and not source and o["entry"] not in self.chest_items and \
                        str(o["entry"]) not in self.report["otherSourceItems"] and o["entry"] not in contained and \
                        self.report["collectRoutes"].get(str(o["entry"]), "loot") == "loot":
                    # 4.1799 the generator names the gate route of each collected item (collectRoutes): the routes the
                    # later rounds added (4.1231 heroic templates, 4.1611 clicks, 4.1680 pick pocket, 4.1760/4.1762
                    # possess and vehicle items, 4.1486 recipes, 4.1680 accept sources, ...) need no creature loot; an
                    # item admitted as creature loot (route 'loot') joins that creature's loot here.
                    # 4.1116 a creature's reference loot (lootRefs) counts as its loot.
                    self.assertTrue(any(any(s.get("itemId") == o["entry"] for s in n.get("loot", []) + n.get("lootTable", []) +
                                            [x for v in n.get("lootRefs", {}).values() for x in v]) for n in self.npcs.values()),
                                    f"quest {qid} item {o['entry']}")
                self.assertLessEqual(len([s for s in self.npcs.get(o["entry"], {}).get("loot", [])]), pq.MAX_LOOT)  # 4.1569 18 ordinary + 32 quest stacks
        # The People's Militia (12): Defias kill targets the old lists refused.
        self.assertIn(12, added)
        self.assertEqual({o["entry"] for o in self.quests[12]["objectives"]}, {504, 95})
        # 2.70: An Old History Book (337) begins with its item, which it also
        # requires (kept); Give Gerard a Drink (16) is repeatable; Emphasis on
        # Sacrifice (7637) takes 150 gold.
        self.assertEqual(self.quests[337]["giverEntry"], 0)
        self.assertEqual(self.quests[337]["starterItem"], {"itemId": 2794, "keep": True})
        self.assertEqual(read_pack(CATALOG / "items.pack")[2794]["startQuest"], 337)
        self.assertTrue(self.quests[16]["repeatable"])
        self.assertEqual(self.quests[7637]["moneyCost"], 1500000)
        self.assertGreaterEqual(self.report["startedByItem"], 90)
        self.assertGreaterEqual(self.report["repeatable"], 80)
        # 2.70: A Rogue's Deal (8): its only objective is its own source item (a delivery).
        self.assertEqual(self.quests[8]["startItem"]["itemId"], 7628)
        self.assertEqual(self.quests[8]["objectives"], [{"count": 1, "entry": 7628, "type": "collect"}])
        # Vital Intelligence (383): its source item is the item it collects.
        self.assertEqual(self.quests[383]["startItem"], {"count": 1, "itemId": 2885, "keep": False})

    def test_quest_chests_271(self):
        # 2.71: the chests that hold a collected item of a catalog quest.
        import struct
        objects = read_pack(CATALOG / "qobjects.pack")
        data = (CATALOG / "qobjects.idx").read_bytes()
        magic, count, width = struct.unpack_from("<8sII", data)
        self.assertEqual((magic, width, count), (b"WPQOBJ1\0", 20, len(objects)))
        # 4.1523 the pack also carries other tools' objects: event decorations and chairs (patch_event_spawn_catalog.py,
        # 4.1342) and event goobers (patch_object_catalog.py --event-objects-only); this tool's own kinds are counted.
        kinds = [o.get("kind", "chest") for o in objects.values()]
        self.assertEqual(self.report["questChests"], sum(k in ("chest", "resource") for k in kinds))
        self.assertEqual(self.report["questGiverObjects"], kinds.count("questgiver"))
        self.assertLessEqual(self.report["gooberObjects"], kinds.count("goober"))
        rows = [struct.unpack_from("<IIfff", data, 16 + i * 20) for i in range(count)]
        self.assertEqual(sorted((m, i) for i, m, _, _, _ in rows), [(m, i) for i, m, _, _, _ in rows])
        collected = {o["entry"] for q in self.quests.values() for o in q["objectives"] if o["type"] == "collect"}
        collected |= {q["starterItem"]["itemId"] for q in self.quests.values() if q.get("starterItem")}  # 2.87
        shared = read_pack(CATALOG / "oloot.pack")
        # 4.1340 / 4.1405 the writer's other placement reasons (patch(): `collected`): the containers a catalog quest's
        # items come out of, a ported object's ingredients, the items whose aura credits a catalog kill objective.
        collected |= {box for qid in self.quests for box in pq.CONTAINER_USED.get(int(qid), ())}
        collected |= {item for qid, held in pq.PORTED_GO_QUEST_ITEMS.items() if qid in self.quests or str(qid) in self.quests
                      for item in held}
        collected |= {held for held, entry in pq.HAVE_ITEM_CREDITS.items()
                      if any(o["type"] == "kill" and o["entry"] == entry for q in self.quests.values() for o in q["objectives"])}
        # 4.1830 and the reagents whose use creates a collected item (the Battle-worn Sword 38607 -> Runebladed Sword 38631).
        items_pack = read_pack(CATALOG / "items.pack")
        collected |= {i for i, v in items_pack.items() if (v.get("useCreate") or {}).get("itemId") in collected}
        for oid, o in objects.items():
            self.assertTrue(oid & 0x40000000)
            # 4.1523 only quest chests hold a collected item; gathering nodes (resource, 3.34) and the other tools'
            # decorations and chairs carry none.
            if o.get("kind", "chest") != "chest" or "event" in o:  # and the world events' own chests (Apple Bob)
                continue
            # 4.1119 a chest whose loot many chests share keeps it once in oloot.pack (lootId); the world's shared treasure
            # chests (Solid Chest) need not hold a quest item.
            if "lootId" in o:
                self.assertIn(o["lootId"], shared)
                continue
            self.assertTrue({r["itemId"] for r in o["lootTable"] if "itemId" in r} & collected, oid)
            if o.get("questLootOnly"):
                self.assertTrue(any(r.get("questRequired") for r in o["lootTable"]))
        # Quest-giver objects carry the quests of their entry; every object
        # quest names a placed giver.
        givers = {o["entry"]: o for o in objects.values() if o.get("kind") == "questgiver"}
        self.assertEqual(self.report["questGiverObjects"], sum(1 for o in objects.values() if o.get("kind") == "questgiver"))
        # 3.09: the instance catalog's quest givers (iobjects.pack) beside them.
        for o in read_pack(CATALOG / "iobjects.pack").values():
            if o.get("kind") == "questgiver":
                givers.setdefault(o["entry"], o)
        # 4.1173 or an object an installed SmartAI row summons (the generator report's objects: Cuergo's treasure chest
        # 142194, which 2882 ends at).
        summoned = set(json.loads((ROOT / "tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json").read_text()).get("objects", ()))
        # 4.1799 or an object a catalog item's use places (4.1763: the Phial of Scrying's Scrying Bowl 10076, which
        # The Master's Glaive 944 ends at and The Twilight Camp 949 starts at - SUMMON_OBJECT_WILD, never spawned).
        summoned |= pq.item_placed_objects(CATALOG)
        for qid, q in self.quests.items():
            if q.get("giverObject"):
                self.assertEqual(q["giverEntry"], 0)
                if q["giverObject"] not in summoned:
                    self.assertIn(qid, givers[q["giverObject"]]["questStarts"])
            if q.get("turnInObject"):
                self.assertEqual(q["turnInEntry"], 0)
                if q["turnInObject"] not in summoned:
                    self.assertIn(qid, givers[q["turnInObject"]]["questEnds"])
            else:
                self.assertTrue(q["objectives"] or q.get("turnInObject"), qid)
        # The Searing Gorge poster (179827) starts JOB OPPORTUNITY (7729).
        self.assertEqual(self.quests[7729]["giverObject"], 179827)
        # Loose Soil (spawn 344): the Neru fragment of Uncovering the Past (299).
        soil = objects[0x40000000 | 344]
        self.assertEqual((soil["entry"], soil["respawnMs"], soil["questLootOnly"]), (331, 300000, True))
        self.assertEqual([r["itemId"] for r in soil["lootTable"]], [2661])
        self.assertIn(299, self.quests)

    def test_givers_and_chests_284(self):
        # 2.84: the quest givers of creature types 0 and 10 stand in the world.
        from patch_trigger_catalog import read_spawns
        report = json.loads((ROOT / "tools/tests/fixtures/GIVER_CATALOG_REPORT.json").read_text())
        self.assertEqual(report["giverSpawns"], report["spawnsInCatalog"])
        self.assertGreaterEqual(report["giverSpawns"], 45)
        spawned = {r[0]: r[1] for cells in read_spawns(CATALOG).values() for r in cells}
        npcs = read_pack(CATALOG / "npcs.pack")
        # Exarch Orelis (spawn 69725) was a summon-only definition before.
        self.assertEqual(spawned[69725], 19466)
        self.assertFalse(npcs[19466].get("summonOnly"))
        # A'dal (18481, spawn 66604) takes A'dal (10210).
        self.assertEqual(spawned[66604], 18481)
        self.assertEqual(self.quests[10210]["turnInEntry"], 18481)
        self.assertTrue(npcs[18481]["questGiver"])
        # Chests: an inert linked trap no longer refuses its chest, a trap
        # that casts still does, and a chest that stays refills after its
        # restock time.
        objects = read_pack(CATALOG / "qobjects.pack")
        crystal = objects[0x40000000 | 24592]  # Etherlithium Matrix Crystal, trap 183768 without spell
        self.assertEqual((crystal["entry"], crystal["respawnMs"]), (183767, 181000))
        # Deepmoss Eggs: trap 6629 only summons Deepmoss Hatchlings (4263), which 4.1193 reproduces (trapSummon).
        eggs = [o for o in objects.values() if o["entry"] == 19541]
        self.assertTrue(eggs)
        self.assertEqual(eggs[0]["trapSummon"], {"count": 2, "durationMs": 300000, "entry": 4263})
        tree = objects[0x40000000 | 22189]  # Hollowed Out Tree: restock 1 s, not consumable
        self.assertEqual((tree["entry"], tree["respawnMs"], tree.get("persistent", False)), (181696, 1000, False))
        templates = {181696: {"type": 6, "data3": 0, "ainame": "", "scriptname": ""}, 2: {"type": 6, "data3": 6629, "ainame": "", "scriptname": ""}}
        self.assertTrue(pq.inert_trap(0, templates) and pq.inert_trap(181696, templates))
        self.assertFalse(pq.inert_trap(2, templates) or pq.inert_trap(3, templates))
        # KillCredit: a Bonechewer Mutant (16876) credits 21161, the kill
        # objective of Fel Orc Scavengers (10482).
        self.assertEqual(npcs[16876]["killCredit"], [21161])
        self.assertEqual(self.quests[10482]["objectives"], [{"count": 20, "entry": 21161, "type": "kill"}])
        # Autocomplete quests without text and dummy reward spells on the
        # caster: Hammershout the Elder (8646), a Lunar Festival elder whose
        # reward casts Force Self - Bow (25716).
        self.assertIn(8646, self.quests)
        self.assertEqual(self.quests[8646]["title"], "Hammershout the Elder")

    def test_object_scripts_308(self):
        # 3.08: an open-world quest-giver object whose SmartGameObjectAI the
        # generator installed stands in the catalog with its respawn delay;
        # one whose script is refused stays out (its quests with it).
        objects = read_pack(CATALOG / "qobjects.pack")
        installed = pq.installed_world_object_scripts()
        self.assertIn(164886, installed)
        plant = objects[0x40000000 | 48943]  # Corrupted Songflower, spawntimesecs 180
        self.assertEqual((plant["entry"], plant["kind"], plant["respawnMs"]), (164886, "questgiver", 180000))
        self.assertEqual((self.quests[2523]["giverObject"], self.quests[2523]["turnInObject"]), (164886, 164886))
        refused = json.loads((ROOT / "tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json").read_text())["objectScripts"]["refused"]
        # Zukk'ash Pod: its STORE_TARGET_LIST rows run since 4.1294 (stored targets in object scripts), so it is installed
        # and placed as a quest giver.
        self.assertNotIn("164954", refused)
        self.assertIn(164954, installed)
        self.assertTrue(any(o["entry"] == 164954 and o["kind"] == "questgiver" for o in objects.values()))
        # Every scripted quest-giver object is an installed owner (its spawn's
        # guid script, else its entry's) or carries only presentable rows.
        for o in objects.values():
            if o.get("kind") == "questgiver" and "respawnMs" in o:
                guid = o["id"] & ~0x40000000
                self.assertTrue(-guid in installed or o["entry"] in installed)

    def test_instance_objects_309(self):
        # 3.09: an instance quest giver's quests are in the catalog with the
        # object as giver (its record is the instance catalog's, not a quest
        # object); a key item an instance object asks for is made from its
        # parts (item_use_creates: the Gni'kiv Medallion with the Shaft of
        # Tsol becomes the Staff of Prehistoria).
        objects = read_pack(CATALOG / "qobjects.pack")
        self.assertFalse(any(o["entry"] == 131474 for o in objects.values()))
        self.assertEqual((self.quests[2278]["giverObject"], self.quests[2278]["turnInObject"]), (131474, 131474))
        self.assertIn(2279, self.quests)
        self.assertIn(7733, pq.instance_key_items(CATALOG))
        items = read_pack(CATALOG / "items.pack")
        self.assertEqual(items[7740]["useCreate"], {"spellId": 9594, "itemId": 7733, "count": 1, "reagents": [{"itemId": 7741, "count": 1}], "consume": True, "cooldownMs": 0})
        # Objects without a script: the Human Remains of Blackrock Spire start
        # Hot Fiery Death, the Treasure of the Shen'dralar ends its quest.
        self.assertEqual(self.quests[5103]["giverObject"], 176090)
        self.assertEqual(self.quests[7462]["turnInObject"], 179517)

    def test_sources_uses_and_dailies_285(self):
        items = read_pack(CATALOG / "items.pack")
        # A merchant's item: Stormwind Seasoning Herbs (2665) for Seasoned
        # Wolf Kabobs (90); a trainer recipe's item: Patterned Bronze
        # Bracers (2868) for Stone Is Better than Cloth (716).
        self.assertIn({"count": 1, "entry": 2665, "type": "collect"}, self.quests[90]["objectives"])
        self.assertEqual(self.quests[716]["objectives"], [{"count": 1, "entry": 2868, "type": "collect"}])
        # An item made by using another: the Crystal Phial (5185), the source
        # item of Crown of the Earth (921), fills at the moonwell (focus 11).
        use = items[5185]["useCreate"]
        self.assertEqual((use["spellId"], use["itemId"], use["count"], use["consume"], len(use["focus"])), (4976, 5184, 1, True, 1))
        self.assertEqual(self.quests[921]["startItem"]["itemId"], 5185)
        self.assertTrue(all(i.get("useCreate", {}).get("itemId") != 0 for i in items.values()))
        # Daily and weekly quests carry their reset period; pooled ones stay out.
        self.assertEqual(self.quests[11945]["reset"], "daily")
        self.assertTrue(all(q.get("repeatable") for q in self.quests.values() if q.get("reset")))
        # 4.1799 the 2.87 pools (PoolMgr::ChangeDailyQuests): a pooled daily enters with its pool, max_limit of whose
        # members the runtime offers per reset - Wanted: Nazan's Riding Crop (11354), pool 356, one of sixteen a day.
        self.assertEqual((self.quests[11354]["pool"]["id"], self.quests[11354]["pool"]["max"],
                          len(self.quests[11354]["pool"]["members"])), (356, 1, 16))
        for q in self.quests.values():
            if "pool" in q:
                self.assertIn(q["id"], q["pool"]["members"])
                self.assertLess(q["pool"]["max"], len(q["pool"]["members"]))
        kinds = self.report["otherSourceItems"]
        self.assertEqual((kinds["2665"], kinds["2868"], kinds["5184"]), ("vendor", "craft", "use"))

    def test_item_targets_and_credits_286(self):
        items = read_pack(CATALOG / "items.pack")
        npcs = read_pack(CATALOG / "npcs.pack")
        # Gordawg's Boulder (24501) is used on a Shattered Rumbler (17157).
        use = items[24501]["useTarget"]
        self.assertEqual((use["spellId"], use["rules"]), (32001, [{"aura": 0, "auraPresent": True, "entry": 17157}]))
        # The Talbuk Tagger (29817): a doe or a sire without Sleeping (42386).
        self.assertEqual(items[29817]["useTarget"]["rules"],
                         [{"aura": 42386, "auraPresent": False, "entry": 20610}, {"aura": 42386, "auraPresent": False, "entry": 20777}])
        # Every kill objective names a defined creature (script credits of
        # entries that never spawn get their definition).
        for q in self.quests.values():
            for o in q["objectives"]:
                if o["type"] == "kill":
                    self.assertIn(o["entry"], npcs, q["id"])
        # A script credit counts only when a creature in the world runs it:
        # Corrosion Prevention (11174) - Moxie Steelgrille's credit (23797)
        # comes from the Acidic Swamp Ooze's script; the ooze (CreatureType
        # 10) stands in the world since 3.06 (patch_untyped_catalog.py).
        credited = pq.credited_kills(ROOT / "include/game", self.factions.spells)
        self.assertEqual(credited[20982], {20610, 20777})
        self.assertIn(4393, credited[23797])
        self.assertIn(4393, npcs)
        self.assertIn(11174, self.quests)

    def test_pools_letters_starters_287(self):
        # Daily pools: Maintaining Discipline (13422) and its pool 354.
        pooled = [q for q in self.quests.values() if q.get("pool")]
        self.assertGreaterEqual(len(pooled), 30)
        for q in pooled:
            self.assertIn(q["id"], q["pool"]["members"])
            self.assertLess(q["pool"]["max"], len(q["pool"]["members"]))
        self.assertEqual(self.quests[13422]["pool"]["id"], 354)
        # Reward letters: Morndeep the Elder (8619) sends a Lucky Red Envelope
        # with the text as MailTemplate.dbc has it ($N stays).
        mail = self.quests[8619]["rewardMail"]
        self.assertEqual((mail["template"], mail["items"]), (84, [{"count": 1, "itemId": 21746}]))
        self.assertTrue(mail["body"].startswith("Thank you for visiting me, $N."))

    def test_rewards_and_events_294(self):
        # 2.94: Dry Times (116) collects the Keg of Thunderbrew Lager (1262),
        # which Thunderbrew Lager (117) rewards - no creature drops it.
        self.assertIn(116, self.quests)
        self.assertIn(1262, {o["entry"] for o in self.quests[116]["objectives"]})
        self.assertIn(117, self.quests)
        self.assertEqual(self.report["otherSourceItems"]["1262"], "reward")
        self.assertGreaterEqual(self.report["rewardSourced"], 130)
        # Every reward-sourced item names a catalog quest that rewards it.
        rewarded = set()
        for q in self.quests.values():
            rewarded |= {r["itemId"] for r in [{"itemId": q.get("rewardItem", 0)}] + q.get("additionalRewards", []) + q.get("rewardChoices", [])}
            # 4.1182 a quest's source item counts too (Player::GiveQuestSourceItem: Mea Culpa's Brazier, 578's 3898).
            rewarded.add(q.get("startItem", {}).get("itemId", 0))
        for item, kind in self.report["otherSourceItems"].items():
            if kind == "reward":
                self.assertIn(int(item), rewarded, item)
        # 2.94: Rescue OOX-17/TN! (648) - its escort's SmartAI row credits the
        # event (CALL_AREAEXPLOREDOREVENTHAPPENS); no area trigger.
        events = set(json.loads((ROOT / "tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json").read_text())["eventQuests"])
        self.assertIn(648, events)
        self.assertEqual([o["type"] for o in self.quests[648]["objectives"]], ["event"])
        self.assertNotIn("exploreTriggers", self.quests[648])
        self.assertGreaterEqual(self.report["eventCredited"], 15)

    def test_pe_p15b_quests(self):
        # P15 RequiredPlayerKills (Player::KilledPlayerCredit): a 'pvp' objective of the quest's zone (QuestSortID 210, Icecrown).
        for qid in (13233, 13234):
            self.assertEqual(self.quests[qid]["objectives"], [{"count": 15, "entry": 210, "text": "Players slain", "type": "pvp"}])
        # Collecting Fallout (2962): the phial's use makes the Fallout beside an Irradiated Slime / Horror (nested TRIGGER_SPELL create).
        self.assertEqual(self.quests[2962]["objectives"][0]["entry"], 9365)
        # The Restless Dead (13110): the Holy Water's use credits 30546 (SCRIPTED_TARGET_CREDITS 57806).
        self.assertIn({"count": 10, "entry": 30546, "type": "kill"}, self.quests[13110]["objectives"])
        # Anthion's Parting Words (8955 / 9019): Solakar Flamewreath (10264) is a ported instance summon whose loot holds the Mantle.
        for qid in (8955, 9019):
            self.assertIn(16695, [o["entry"] for o in self.quests[qid]["objectives"]])
        # Xorothian Stardust (7625): Ur'dan's faction template is hostile to every player - AzerothCore cannot sell it.
        self.assertNotIn(7625, self.quests)
        self.assertIn("7625", json.loads((ROOT / "tools/tests/fixtures/QUEST_AC_BLOCKED_REPORT.json").read_text())["acBlocked"])

    def test_refusal_detail_295(self):
        # 2.95: every original quest outside the catalog carries its reason.
        refused = self.report["refusedQuests"]
        self.assertEqual(sum(self.report["refusedReasons"].values()), len(refused))
        self.assertFalse(set(map(int, refused)) & set(self.quests))
        self.assertEqual(sum(self.report["refusedContacts"].values()), self.report["refusedReasons"]["no spawned catalog creature starter/ender"])
        # AQ War Effort turn-ins (8492): the event the reference calendar never starts.
        self.assertEqual(refused["8492"], "starter only in a world event the reference calendar never starts")
        # The Archivum Console's quests (13629) need its gossip script, an
        # Ulduar object with SmartGameObjectAI (3.08: A Daughter's Love (231),
        # ended at A Weathered Grave in the open world, is in the catalog;
        # 3.09: The Platinum Discs (2278), started at the Discs of Norgannon
        # in Uldaman, too).
        # 4.1799 since 4.1565 (all six item objectives) the item check runs first: 13629 is refused for its 30
        # Fragments of Val'anyr (45897), which only Ulduar's 25-man bosses drop (Yogg-Saron (1) 33955). The object
        # script refusal shows on 4118 (starter 174597, an object with SmartGameObjectAI rows).
        self.assertEqual((refused["13629"], self.report["refusedItems"]["13629"]),
                         ("item without an attackable catalog source", 45897))
        self.assertIn("SmartGameObjectAI", refused["4118"])
        self.assertIn(231, self.quests)
        self.assertIn(2278, self.quests)
        self.assertEqual(self.report["refusedContacts"]["no starter or ender in the reference data"], 1122)

    def test_reward_spell_effects_331(self):
        # 3.31: Player::RewardQuest's reward spell. Forward Base: Reaver's Fall
        # (10124) casts 35998, whose QUEST_COMPLETE marks 10454 (no other gate);
        # Valiant Of Stormwind (13593, 63463) marks the Alliance tournament marker
        # 13686 (the races of the Alliance, level 77).
        self.assertEqual(self.quests[10124]["rewardSpellEffects"], [[2, 10454, 0, 0, 0, 0]])
        self.assertEqual(self.quests[13593]["rewardSpellEffects"], [[2, 13686, 1101, 0, 77, 0]])
        for q in self.quests.values():
            for kind, value, *_ in q.get("rewardSpellEffects", []):
                # 4.1095 kind 5 (Stamp Out Bonfire), kind 6 (an aura removal), 4.1417 kind 7 (a reputation set).
                # 4.1799 and 4.1722 kind 8 (DISCOVER_TAXI: 64090 of 12523, taxi node 308).
                # P15 kind 9: QUEST_COMPLETE of a catalog quest (its own CanTakeQuest gate at runtime).
                self.assertIn(kind, (2, 3, 4, 5, 6, 7, 8, 9))
                if kind == 2:  # a marked quest is outside the catalog
                    self.assertNotIn(value, self.quests)
                if kind == 9:
                    self.assertIn(value, self.quests)
        # P15 Nether Gas In a Fel Fire Engine (10850): the serverside 38758 completes Fel Reavers, No Thanks! (10855).
        self.assertEqual(self.quests[10850]["rewardSpellEffects"], [[9, 10855, 0, 0, 0, 0]])
        # 3.32: the Midsummer bonfire quests (Stamp Out Bonfire, a C++ script)
        # now have their event starter and stop at the reward spell instead.
        # 4.1523 as of 4.1520: the reward spells later rounds carry (kinds 5-7, 4.1095-4.1417) left 23 of the 230.
        # 4.1799 as of 4.1798 (later reward-spell kinds, 4.1722 DISCOVER_TAXI and the quests rounds 4.1523-4.1798 admitted).
        # 4.1826 as of 4.1824: 4.1821 counts Summon Ahune's (11691) reward spell 45926 as decoration (AC's auto-reward casts
        # nothing for it), so one fewer is refused.
        # P15 Blood Is Thicker (13833: RewardSpell -1 casts nothing) and Nether Gas In a Fel Fire Engine (10850: kind 9) pass; CLUCK! stays.
        self.assertEqual(self.report["refusedReasons"]["reward spell/title/talents/honor"], 1)

    def test_event_starters_332(self):
        # 3.32 GameEventMgr::UpdateEventQuests: Honor the Flame (11583) is
        # offered by the Westfall Flame Warden (25910) while the Midsummer
        # Fire Festival (game event 1) runs; every event-gated quest's giver
        # is a catalog contact.
        self.assertEqual((self.quests[11583]["giverEntry"], self.quests[11583]["giverEvent"]), (25910, 1))
        for qid, q in self.quests.items():
            if q.get("giverEvent"):
                giver = q["giverEntry"] or q.get("giverObject")
                self.assertTrue(giver and not q.get("starterItem"), qid)
                if q["giverEntry"]:
                    self.assertIn(qid, self.contacts[q["giverEntry"]])
        # 4.1523 counts as of 4.1520 (the event quests the later rounds admitted: Midsummer, Brewfest, Hallow's End, ...).
        # 4.1799 as of 4.1798 (the event quests rounds 4.1523-4.1798 admitted).
        # 4.1826 as of 4.1824: plus Summon Ahune (11691, Midsummer), which 4.1821 admitted.
        # 4.1938 as of the regeneration after 4.1930 (six more event starters admitted since 4.1824).
        # P15 plus Cairne's Hoofprint (925, the Orcish Orphan 14444 in Children's Week, event 10): npc_cairne_bloodhoof ported.
        self.assertEqual(sum(1 for q in self.quests.values() if q.get("giverEvent")), 276)
        # An event the reference calendar never starts keeps its starter out.
        self.assertEqual(self.report["refusedContacts"]["starter only in a world event the reference calendar never starts"], 123)  # 4.1799 as of 4.1798
        # A serverside placeholder reward spell (spell_dbc, no effect) is inert:
        # At The Enemy's Gates (13847, 64689).
        self.assertIn(13847, self.quests)
        self.assertNotIn("rewardSpellEffects", self.quests[13847])

    def test_lock_alternatives_and_instance_chests_333(self):
        # 3.33 Spell::CanOpenLock: Magenta Cap Clusters (128293, lock 259:
        # quick open or herbalism) open for anyone - Uldaman Reagent Run (17)
        # collects their Magenta Fungus Caps (8047).
        self.assertIn(17, self.quests)
        self.assertTrue(any(o["entry"] == 128293 and any(r.get("itemId") == 8047 for r in o["lootTable"])
                            for o in read_pack(CATALOG / "qobjects.pack").values() if o.get("lootTable")))
        # An instance chest is a quest item source: Knowledge in the Deeps (971)
        # finds the Lorgalis Manuscript (5359) in Blackfathom Deeps' Pitted Iron
        # Chest (13949).
        self.assertEqual([o["entry"] for o in self.quests[971]["objectives"]], [5359])
        self.assertTrue(any(o["entry"] == 13949 and o["mapId"] == 48 and any(r.get("itemId") == 5359 for r in o["lootTable"])
                            for o in self.instance_objects.values() if o.get("kind") == "chest"))

    def test_gathering_nodes_334(self):
        # 3.34: a herbalism / mining lock makes a catalog resource node - Salve
        # via Gathering (4105) collects Fel Creep (11514) from Felwood's
        # Sungrass (herbalism 230), Salve via Mining (4104) Tainted Vitriol
        # (11513) from Mithril Deposits (mining 175 and a pick).
        objects = read_pack(CATALOG / "qobjects.pack").values()
        self.assertEqual([o["entry"] for o in self.quests[4105]["objectives"]], [11514])
        self.assertEqual([o["entry"] for o in self.quests[4104]["objectives"]], [11513])
        herb = [o for o in objects if o.get("kind") == "resource" and any(r.get("itemId") == 11514 for r in o["lootTable"])]
        ore = [o for o in objects if o.get("kind") == "resource" and any(r.get("itemId") == 11513 for r in o["lootTable"])]
        self.assertTrue(herb and all(o["requiredSkillId"] == 182 and "toolItemIds" not in o for o in herb))
        self.assertIn((176636, 230), {(o["entry"], o["requiredSkill"]) for o in herb})  # Sungrass
        self.assertTrue(ore and all(o["requiredSkillId"] == 186 and 2901 in o["toolItemIds"] for o in ore))
        # No catalog object stands on a spawn the reviewed content places.
        reviewed = {(o["mapId"], o["entry"], round(o["x"], 2), round(o["y"], 2)) for o in self.reviewed_objects}
        # 4.1523 this tool's kinds only: the event spawn catalog's decorations and chairs (4.1342) are another tool's.
        self.assertFalse([o["id"] for o in objects if o.get("kind", "chest") in ("chest", "resource", "questgiver", "goober")
                          and (o["mapId"], o["entry"], round(o["x"], 2), round(o["y"], 2)) in reviewed])

    def test_no_rep_spillover_335(self):
        # 3.35 QUEST_SPECIAL_FLAGS_NO_REP_SPILLOVER: the cloth donations of the
        # capital cities (A Donation of Wool, 7791) enter the catalog with the
        # flag; their reputation spills to no other faction.
        flagged = {qid for qid, q in self.quests.items() if q.get("noRepSpillover")}
        self.assertIn(7791, flagged)
        self.assertEqual(len(flagged), 40)
        self.assertNotIn("noRepSpillover", self.quests[12])

    def test_recipe_items_337(self):
        # 3.37 Player::CastItemUseSpell's learning case: Pattern: Mooncloth
        # (14526, tailoring 250), sold by Qia (11189), casts Learning (483, 3 s)
        # and teaches Mooncloth (18560); Sacred Cloth (6032) collects the
        # Mooncloth (14342) the recipe makes.
        items = read_pack(CATALOG / "items.pack")
        self.assertEqual(items[14526]["teachRecipe"], {"spellId": 18560, "learningSpellId": 483, "castTimeMs": 3000,
                                                       "interruptFlags": 15, "requiredSkill": 197, "requiredSkillRank": 250})
        self.assertEqual([o["entry"] for o in self.quests[6032]["objectives"]], [14342])
        # 4.1171 Qia sells the pattern, so the merchant's recipe makes Mooncloth a crafted item (sold_recipe_spells).
        self.assertEqual(self.report["otherSourceItems"]["14342"], "craft")
        # A holiday recipe or one behind a specialisation spell teaches nothing
        # locally; every recipe teaches a profession spell.
        rows = {r["entry"]: r for r in pq.load_tables(pq.HERE / "world_source_sql.tar.gz",
                                                      pq.HERE / "world_script_source_sql.tar.gz")["item_template"]}
        for entry, item in items.items():
            if "teachRecipe" in item:
                self.assertFalse(rows[entry]["holidayid"] or rows[entry]["requiredspell"], entry)
                self.assertEqual(rows[entry]["spellid_2"], item["teachRecipe"]["spellId"])
        self.assertEqual(self.report["teachingRecipes"], sum("teachRecipe" in i for i in items.values()))

    def test_cast_flag_340(self):
        # 3.40 QUEST_SPECIAL_FLAGS_CAST (32) is what ObjectMgr::LoadQuests sets
        # on every quest with a RequiredNpcOrGo anyway: Finding the Source (974,
        # special flags 32) enters with Krakle's Thermometer's credit (10541)
        # and the thermometer it collects; the flag alone refuses nothing.
        self.assertEqual([(o["type"], o["entry"]) for o in self.quests[974]["objectives"]], [("kill", 10541), ("collect", 12472)])
        # 4.1523 as of 4.1520: the event quests later rounds admitted left 85 of the 232.
        # 4.1799 as of 4.1798 (the event and exploration quests rounds 4.1523-4.1798 admitted).
        # 4.1938 as of the regeneration after 4.1930 (the rounds through 4.1930 admitted 17 more: 11878, 24749-24757, 10922, ...).
        # P15 4 after the P14 rows that credit Deathblow to the Legion 10409, Trail of Fire 11241, Blast the Gateway 11516 and Residue
        # Rendezvous 24878's 72162.
        self.assertEqual(self.report["refusedReasons"]["event/exploration/monthly special flag"], 4)

    def test_containers_288(self):
        # A container that opens: the Gnarlpine Necklace (8049) holds
        # Tallonkai's Jewel (8050); every container names catalog items only.
        items = read_pack(CATALOG / "items.pack")
        self.assertEqual(items[8049]["contents"][0]["itemId"], 8050)
        for item in items.values():
            refs = item.get("contentRefs", {})
            for row in item.get("contents", []):
                if row.get("reference"):  # P15 a native reference row names one of the container's reference tables
                    self.assertEqual(row["itemId"], 0)
                    self.assertIn(str(row["reference"]), refs)
                else:
                    self.assertIn(row["itemId"], items)
            for rows in refs.values():
                for row in rows:
                    self.assertIn(row["itemId"], items)
        # P15 the Bag of Fishing Treasures (46007): its four references, the 1 % Stormjewel one among them, and its conditioned
        # rows - the Waterlogged Recipes (cooking 300; 48679 after 24431) and reference 10016's Sealed Vial of Poison.
        bag = items[46007]
        self.assertEqual(sorted(bag["contentRefs"]), ["10016", "10017", "10018", "10019"])
        self.assertEqual([r["chance"] for r in bag["contents"] if r.get("reference") == 10019], [1])
        conds = {r["itemId"]: r.get("conditions") for r in bag["contents"] if r["itemId"]}
        self.assertEqual([c["type"] for c in conds[49667]], [7])
        self.assertEqual(sorted(c["type"] for c in conds[48679]), [7, 47])
        vial = [r for r in bag["contentRefs"]["10016"] if r["itemId"] == 46004][0]
        self.assertEqual(vial["conditions"], [{"elseGroup": 0, "negative": True, "type": 8, "value1": 13845, "value2": 0, "value3": 0}])

    def test_holiday_rules_284(self):
        # Lunar Festival (7) and Noblegarden (9) are scheduled world events.
        content = json.loads((ROOT / "assets/local_realm/reviewed_original_content.json").read_text())
        events = {e["id"] - 0x70000000: e for e in content["worldEvents"]}
        self.assertEqual((events[7]["holidayId"], events[9]["holidayId"]), (327, 181))
        # 2.88: an event without installed objects needs no phase bit.
        self.assertTrue(all(e["activePhaseMask"] == 0 or e["activePhaseMask"] >= 1 << 16 for e in events.values()))
        self.assertEqual((events[8]["holidayId"], events[5]["holidayId"], events[77]["holidayId"]), (423, 375, 376))

    def test_objects_and_exploration_272(self):
        # 2.72: every object objective names a placed goober; every explored
        # quest has one event objective and at most four triggers.
        objects = read_pack(CATALOG / "qobjects.pack")
        goobers = {o["entry"] for o in objects.values() if o.get("kind") == "goober"}
        # 4.1523 open-world goobers the instance catalog places (iobjects.pack: Bubbling Fissure, Thaurissan Relic, ...).
        goobers |= {o["entry"] for o in self.instance_objects.values() if o.get("usable")}
        # 4.1173 and the goobers installed SmartAI rows summon (the generator report's objects: the Ceremonial
        # Dragonflayer Harpoons of 11244).
        goobers |= set(json.loads((ROOT / "tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json").read_text()).get("objects", ()))
        for qid, q in self.quests.items():
            for o in q["objectives"]:
                if o["type"] == "object":
                    self.assertIn(o["entry"], goobers, qid)
                    self.assertTrue(o["text"])
            if q.get("exploreTriggers"):
                self.assertEqual(sum(o["type"] == "event" for o in q["objectives"]), 1, qid)
                self.assertLessEqual(len(q["exploreTriggers"]), 4)
                for t in q["exploreTriggers"]:
                    self.assertTrue(t["radius"] > 0 or (t["boxX"] > 0 and t["boxY"] > 0 and t["boxZ"] > 0), qid)
        # The Fargodeep Mine (62): a 10 yd sphere; Thwarting Kolkar Aggression
        # (786): three attack plans.
        self.assertEqual(self.quests[62]["exploreTriggers"][0]["radius"], 10.0)
        self.assertEqual([o["entry"] for o in self.quests[786]["objectives"]], [3189, 3190, 3192])
        self.assertGreaterEqual(self.report["exploration"], 25)

    def test_event_spawns_273(self):
        # 2.73: the holiday spawns of the scheduled world events.
        import struct
        from patch_trigger_catalog import read_spawns
        data = (CATALOG / "eventspawns.idx").read_bytes()
        magic, count, width = struct.unpack_from("<8sII", data)
        self.assertEqual((magic, width), (b"WPEVSP1\0", 8))
        rows = [struct.unpack_from("<II", data, 16 + i * 8) for i in range(count)]
        self.assertEqual(rows, sorted(rows))
        content = json.loads((ROOT / "assets/local_realm/reviewed_original_content.json").read_text())
        events = {e["id"] - 0x70000000 for e in content["worldEvents"]} | set(content.get("forcedEvents", []))
        # 4.1795 a negative membership's row carries its event with the absence bit (patch_event_spawn_catalog).
        self.assertTrue({e & 0x7fffffff for _, e in rows} <= events)
        spawned = {r[0]: r[1] for cells in read_spawns(CATALOG).values() for r in cells}
        for guid, _ in rows:
            self.assertIn(spawned[guid], self.npcs)
        gates = dict(rows)
        self.assertEqual(gates[90512], 1)   # the Stormwind Master Fire Eater, Midsummer
        # 4.1795 Pyrewood Village's daytime villagers leave while its nights (25) run.
        absences = [(g, e & 0x7fffffff) for g, e in rows if e & 0x80000000]
        self.assertIn(25, {e for _, e in absences})
        self.assertEqual(spawned[90512], 25975)
        report = json.loads((ROOT / "tools/tests/fixtures/EVENT_SPAWN_CATALOG_REPORT.json").read_text())
        self.assertEqual(report["eventSpawns"] + report["eventAbsences"], count)

    def test_second_run_is_identical(self):
        with tempfile.TemporaryDirectory() as directory:
            catalog = Path(directory) / "catalog"
            shutil.copytree(CATALOG, catalog)
            tables = pq.load_tables(ROOT / "tools/local_realm/world_source_sql.tar.gz",
                                    ROOT / "tools/local_realm/world_script_source_sql.tar.gz")
            # 2.94: with the event quests installed SmartAI rows credit.
            events = frozenset(json.loads((ROOT / "tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json").read_text())["eventQuests"])
            # 4.1523 and the other event credits main() adds (4.1154 runes, 4.1197 ports, 4.1233 spell scripts,
            # 4.1265 runtime, 4.1167 casts).
            events |= pq.rune_script_credits(self.factions) | pq.port_quest_events() | frozenset(pq.SPELL_SCRIPT_QUEST_EVENTS) | \
                frozenset(pq.RUNTIME_QUEST_EVENTS) | pq.area_quest_completes(ROOT / "include/game") | \
                pq.cast_quest_events(ROOT / "include/game", self.factions.spells)  # 4.1799 and main()'s 4.1647 area completes
            pq.prime_loot_condition_items(ROOT / "include/game", tables, self.factions)  # 4.1859 main()'s loot-condition items
            report = pq.patch(catalog, tables, self.factions, pq.credited_kills(ROOT / "include/game", self.factions.spells), events)
            # 4.1799 the pipeline then adds the quest texts (patch_quest_texts.py) the committed quests.pack carries.
            import patch_quest_texts  # noqa: E402
            patch_quest_texts.patch(catalog, *patch_quest_texts.tables(ROOT / "tools/local_realm/world_source_sql.tar.gz"))
            # The rerun recomputes the 'expanded' quests into the same packs.
            self.assertEqual(report["added"], self.report["added"])
            self.assertEqual(report["quests"], len(self.quests))
            for name in ("quests.pack", "npcs.pack", "contacts.pack", "qobjects.pack", "qobjects.idx"):
                self.assertEqual((catalog / name).read_bytes(), (CATALOG / name).read_bytes(), name)


if __name__ == "__main__":
    unittest.main()
