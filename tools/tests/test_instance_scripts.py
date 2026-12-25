#!/usr/bin/env python3
"""2.98 instance scripts (tools/local_realm/patch_instance_scripts.py)."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
import patch_instance_scripts as pis  # noqa: E402

INCLUDE = ROOT / "include/game"


def rows(name):
    return [tuple(int(v.rstrip("u")) for v in line.strip().strip("{},").split(","))
            for line in (INCLUDE / name).read_text().splitlines() if line.startswith("{")]


HEADER = """
enum DataTypes
{
    DATA_FIRST = 0,
    DATA_SECOND,
    DATA_THIRD      = DATA_SECOND + 2,   // 3
};
uint32 const EncounterCount = 4;
enum Objects { GO_ROOM = 0x10, GO_GATE = 200 };
#define RegisterTestCreatureAI(ai_name) RegisterCreatureAIWithFactory(ai_name, GetTestAI)
"""
INSTANCE = """
#include "test.h"
DoorData const doorData[] =
{
    { GO_ROOM, DATA_FIRST,  DOOR_TYPE_ROOM    },
    { GO_GATE, DATA_THIRD,  DOOR_TYPE_PASSAGE },
    { 0,       0,           DOOR_TYPE_ROOM    } // END
};
ObjectData const creatureData[] =
{
    { 10, DATA_FIRST  },
    { 30, DATA_THIRD  },
    { 31, DATA_THIRD  },
    { 0,  0           }
};
ObjectData const unusedData[] = { { 40, DATA_SECOND }, { 0, 0 } };
class instance_test : public InstanceMapScript
{
    struct instance_test_InstanceMapScript : public InstanceScript
    {
        instance_test_InstanceMapScript(Map* map) : InstanceScript(map)
        {
            SetBossNumber(EncounterCount);
            LoadDoorData(doorData);
            LoadObjectData(creatureData, nullptr);
        }
    };
};
void AddSC_instance_test() { RegisterInstanceScript(instance_test, 999); }
"""
BOSSES = """
#include "test.h"
struct boss_first : public BossAI
{
    boss_first(Creature* creature) : BossAI(creature, DATA_FIRST) { }
    void JustDied(Unit* killer) override { _JustDied(); Talk(0); }
};
struct boss_trio : public BossAI
{
    boss_trio(Creature* creature, uint32 bossId) : BossAI(creature, bossId) { }
    void JustDied(Unit*) override { /* the script decides later */ }
};
struct boss_third : public boss_trio
{
    boss_third(Creature* creature) : boss_trio(creature, DATA_THIRD) { }
    void Reset() override { events.Reset(); }
};
struct npc_helper : public BossAI
{
    npc_helper(Creature* creature) : BossAI(creature, DATA_SECOND) { }
};
void AddSC_bosses()
{
    RegisterTestCreatureAI(boss_first);
    RegisterTestCreatureAI(boss_third);
}
"""


class ParserTests(unittest.TestCase):
    def setUp(self):
        self.files = {name: pis.strip_comments(text) for name, text in
                      (("Dir/test.h", HEADER), ("Dir/instance_test.cpp", INSTANCE), ("Dir/boss_test.cpp", BOSSES))}

    def test_constants(self):
        consts = pis.file_constants(self.files, "Dir/instance_test.cpp")
        self.assertEqual((consts["DATA_SECOND"], consts["DATA_THIRD"], consts["EncounterCount"], consts["GO_ROOM"]), (1, 3, 4, 16))
        # 3.07: InstanceScript.h's EncounterState, outside the script archive.
        self.assertEqual((consts["NOT_STARTED"], consts["IN_PROGRESS"], consts["DONE"], consts["SPECIAL"]), (0, 1, 3, 4))

    def test_instance_and_doors(self):
        (inst,) = pis.instance_scripts(self.files)
        self.assertEqual((inst["script"], inst["bossCount"]), ("instance_test", 4))
        self.assertEqual(inst["doors"], [(16, 0, 0), (200, 3, 1)])
        # A script's own OnGameObjectCreate that never reaches AddDoor registers none.
        broken = dict(self.files)
        broken["Dir/instance_test.cpp"] = self.files["Dir/instance_test.cpp"].replace(
            "LoadDoorData(doorData);", "LoadDoorData(doorData); } void OnGameObjectCreate(GameObject* go) override { go->SetGoState(GO_STATE_READY);")
        (inst,) = pis.instance_scripts(broken)
        self.assertEqual(inst["doors"], [])

    def test_object_data(self):
        # 3.16: the loaded creature ObjectData alone (unusedData is never loaded).
        (inst,) = pis.instance_scripts(self.files)
        self.assertEqual(inst["storage"], [(10, 0), (30, 3), (31, 3)])
        # A script's own OnCreatureCreate that never reaches AddObject stores none.
        broken = dict(self.files)
        broken["Dir/instance_test.cpp"] = self.files["Dir/instance_test.cpp"].replace(
            "LoadObjectData(creatureData, nullptr);", "LoadObjectData(creatureData, nullptr); } void OnCreatureCreate(Creature* c) override { c->SetVisible(false);")
        (inst,) = pis.instance_scripts(broken)
        self.assertEqual(inst["storage"], [])

    def test_bosses(self):
        found = {b["struct"]: b for b in pis.boss_scripts(self.files)}
        # npc_helper is never registered; boss_trio is only a base class.
        self.assertEqual(set(found), {"boss_first", "boss_third"})
        self.assertEqual((found["boss_first"]["boss"], found["boss_first"]["flags"]), (0, 31))
        # boss_third hands DATA_THIRD up; its base's JustDied never reaches
        # BossAI and its own Reset drops the evade transition.
        self.assertEqual(found["boss_third"]["boss"], 3)
        self.assertEqual(found["boss_third"]["flags"], pis.FLAG_ENGAGE | pis.FLAG_SUMMON_TRACK | pis.FLAG_SUMMON_ZONE)

    def test_data_counter(self):
        # 3.22: a SetData case that counts (`++M`, Scholomance's
        # DATA_MINI_BOSSES) keeps the count GetData returns; a counter the
        # script writes elsewhere does not.
        script = """
#include "test.h"
class instance_count : public InstanceMapScript
{
    struct instance_count_InstanceMapScript : public InstanceScript
    {
        instance_count_InstanceMapScript(Map* map) : InstanceScript(map) { _kills = 0; _state = 0; _other = 0; }
        void SetData(uint32 type, uint32 data) override
        {
            switch (type)
            {
                case DATA_FIRST:
                    ++_kills;
                    if (_kills == 6)
                        DoSomething();
                    break;
                case DATA_SECOND:
                    _state = data;
                    break;
                case DATA_THIRD:
                    _other++;
                    break;
            }
            SaveToDB();
        }
        uint32 GetData(uint32 type) const override
        {
            switch (type)
            {
                case DATA_FIRST: return _kills;
                case DATA_SECOND: return _state;
                case DATA_THIRD: return _other;
            }
            return 0;
        }
        void OnPlayerEnter(Player* /*player*/) override { _other = 0; }
        void ReadSaveDataMore(std::istringstream& data) override { data >> _kills; }
        uint32 _kills, _state, _other;
    };
};
void AddSC_instance_count() { RegisterInstanceScript(instance_count, 998); }
"""
        files = dict(self.files)
        files["Dir/instance_count.cpp"] = pis.strip_comments(script)
        types = pis.instance_data_types(files)
        # (type, persisted, IN_PROGRESS loads NOT_STARTED, initial, counter, persistent only)
        self.assertEqual(types["instance_count"], [(0, 1, 0, 0, 1, 0), (1, 0, 0, 0, 0, 0)])

    def test_persistent_data(self):
        # 3.26: GetData returning GetPersistentData of its own type, stored by
        # the script's own code and not a SetData case (Shadow Labyrinth's
        # TYPE_RITUALISTS), is a persistent-only type; one without a store or
        # with a SetData case is not.
        script = """
#include "test.h"
class instance_keep : public InstanceMapScript
{
    struct instance_keep_InstanceMapScript : public InstanceScript
    {
        instance_keep_InstanceMapScript(Map* map) : InstanceScript(map) { SetPersistentDataCount(3); }
        void OnUnitDeath(Unit* unit) override
        {
            if (unit->GetEntry() == 5)
                StorePersistentData(DATA_FIRST, DONE);
        }
        void SetData(uint32 type, uint32 data) override
        {
            if (type == DATA_THIRD)
                StorePersistentData(DATA_THIRD, data);
        }
        uint32 GetData(uint32 type) const override
        {
            if (type == DATA_FIRST)
                return GetPersistentData(DATA_FIRST);
            else if (type == DATA_SECOND)
                return GetPersistentData(DATA_SECOND);
            else if (type == DATA_THIRD)
                return GetPersistentData(DATA_THIRD);
            return 0;
        }
    };
};
void AddSC_instance_keep() { RegisterInstanceScript(instance_keep, 997); }
"""
        files = dict(self.files)
        files["Dir/instance_keep.cpp"] = pis.strip_comments(script)
        types = pis.instance_data_types(files)
        self.assertEqual(types["instance_keep"], [(0, 1, 0, 0, 0, 1)])

    def test_build_and_reachability(self):
        templates = [{"entry": 10, "scriptname": "boss_first"}, {"entry": 30, "scriptname": "boss_third"}]
        instance_template = [{"map": 999, "script": "instance_test"}]
        counts, bosses, doors, _, _, storage, report, _ = pis.build(self.files, templates, instance_template, {(999, 10), (999, 30)})
        self.assertEqual(counts, {999: 4})
        # 3.16: index 3 is shared by two entries (P16 a row each: AddObject stores whichever was created).
        self.assertEqual(storage, [(999, 0, 10), (999, 3, 30), (999, 3, 31)])
        self.assertEqual(report["counts"]["sharedStorageIndices"], 1)
        self.assertEqual(bosses, {(999, 10): (0, 31), (999, 30): (3, pis.FLAG_ENGAGE | 24)})
        # The gate's passage boss has no local death: it keeps its spawn state.
        self.assertEqual(doors, [(999, 16, 0, 0)])
        self.assertEqual(report["skippedDoors"][0]["door"], 200)


class GeneratedTableTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.report = json.loads((ROOT / "tools/tests/fixtures/INSTANCE_SCRIPT_REPORT.json").read_text())
        cls.counts = rows("local_instance_boss_counts_generated.inc")
        cls.bosses = rows("local_instance_bosses_generated.inc")
        cls.doors = rows("local_instance_doors_generated.inc")
        cls.storage = rows("local_instance_storage_generated.inc")

    def test_tables(self):
        self.assertEqual(self.storage, sorted(set(self.storage)))
        self.assertEqual(len({(m, i) for m, i, _ in self.storage}), len(self.storage) - self.report["counts"]["sharedStorageIndices"])
        self.assertIn((668, 10, 30344), self.storage)                      # P16 Halls of Reflection: DATA_SHIP_CAPTAIN, both ships
        self.assertIn((668, 10, 30824), self.storage)
        self.assertEqual(len(self.storage), self.report["counts"]["storage"])
        self.assertIn((545, 1, 17796), self.storage)                       # Steam Vault: DATA_MEKGINEER_STEAMRIGGER
        self.assertEqual(self.counts, sorted(self.counts))
        self.assertEqual(self.bosses, sorted(self.bosses))
        self.assertEqual(self.doors, sorted(set(self.doors)))
        counts = dict(self.counts)
        self.assertTrue(all(0 < c <= pis.MAX_BOSSES for c in counts.values()))
        self.assertTrue(all(b < counts[m] and 0 < f <= 31 for m, _, b, f in self.bosses))
        self.assertTrue(all(b < counts[m] and t in (0, 1, 2) for m, _, b, t in self.doors))

    def test_instance_reset_releases_runtime_state_caches(self):
        runtime = (ROOT / "src/game/local_gameplay.cpp").read_text()
        reset_tick = (ROOT / "include/game/local_npc_objects.inc").read_text()
        smart = (ROOT / "include/game/local_npc_smart.inc").read_text()
        creature_ai = (ROOT / "include/game/local_creature_ai.inc").read_text()
        ports = (ROOT / "include/game/local_instance_ports.inc").read_text()
        self.assertEqual(runtime.count("g.forgetInstanceRuntimeState(it->id)"), 1)
        self.assertEqual(reset_tick.count("forgetInstanceRuntimeState(it->id)"), 1)
        helper = creature_ai.split("void forgetInstanceRuntimeState", 1)[1].split("\n}", 1)[0]
        for state in ("instanceData", "areaTriggersDone", "pendingGoStates",
                      "instancePortPlayersInside", "instanceResetWarnings",
                      "sunkenTempleStates", "shadowLabyrinthRitualists"):
            with self.subTest(state=state):
                source = smart if state == "instanceData" else ports if state in (
                    "instancePortPlayersInside", "sunkenTempleStates", "shadowLabyrinthRitualists") else creature_ai
                self.assertIn(state, source)
                self.assertIn(state, helper)
        self.assertEqual(len(self.bosses), self.report["counts"]["bosses"])
        self.assertEqual(len(self.doors), self.report["counts"]["doorRules"])
        self.assertEqual(self.report["problems"], [])

    def test_sunken_temple_forcefield_uses_saved_defender_counter(self):
        ports = (ROOT / "include/game/local_instance_ports.inc").read_text()
        objects = (ROOT / "include/game/local_npc_objects.inc").read_text()
        self.assertIn("kDataDefenderKilled=11", ports)
        self.assertIn("kDefenderCount=6", ports)
        self.assertIn("kForcefield=149431", ports)
        self.assertIn("kJammalan=5710", ports)
        self.assertIn("instancePortSetData(mapId,instanceId,field,data)",
                      (ROOT / "include/game/local_npc_smart.inc").read_text())
        self.assertIn("instanceDataValue(instanceId,109u,11u)==6u", objects)
        self.assertIn("o.entry==149431u", objects)

    def test_sunken_temple_eraniku_fight_is_scoped_to_loaded_spawned_dragonkin(self):
        ports = (ROOT / "include/game/local_instance_ports.inc").read_text()
        runtime_test = (ROOT / "tools/tests/local_go_smart_animation_test.cpp").read_text()
        go_fixture = (ROOT / "tools/tests/local_go_smart_profiles_fixture.inc").read_text()
        self.assertIn("kDataEranikusFight=12", ports)
        self.assertIn("kShadeOfEranikus=5709", ports)
        self.assertIn("type==SunkenTempleInstance::kDataEranikusFight", ports)
        fight = ports.split("} else if(type==SunkenTempleInstance::kDataEranikusFight)", 1)[1].split("\n    }", 1)[0]
        for guard in ("creature.mapId==SunkenTempleInstance::kMap",
                      "creature.instanceId==instanceId", "creature.spawnId",
                      "!creature.dead", "!creature.npcDespawned", "!creature.npcUnsummoned",
                      "creature.entry!=SunkenTempleInstance::kShadeOfEranikus",
                      "localNpcCreatureType(creature.entry)==2",
                      "smartSetInCombatWithZone(creature,0.f,players)"):
            with self.subTest(guard=guard):
                self.assertIn(guard, fight)
        self.assertIn("{900000u,0u,900000u,64u", go_fixture)
        self.assertIn("kLocalSmartActionSetInstData", (ROOT / "include/game/local_npc_spell_profiles.hpp").read_text())
        self.assertIn("runSunkenTempleEranikusFightRuntimeTest();", runtime_test)

    def test_sunken_temple_jammalan_death_unlocks_shade_in_same_instance(self):
        ports = (ROOT / "include/game/local_instance_ports.inc").read_text()
        gameplay = (ROOT / "src/game/local_gameplay.cpp").read_text()
        death = ports.split("void sunkenTempleUnitDeath(LocalRealmNpc& n)", 1)[1].split("\n}", 1)[0]
        self.assertIn("s.mapId==109u&&s.entry==5709u", gameplay)
        self.assertIn("n.npcUnitFlags=d.unitFlags|0x02000000u", gameplay)
        self.assertIn("n.entry!=SunkenTempleInstance::kJammalan", death)
        self.assertIn("instanceCreature(SunkenTempleInstance::kMap,n.instanceId,SunkenTempleInstance::kShadeOfEranikus)", death)
        self.assertIn("npcSetUnitFlags(*shade,0x02000000u,false)", death)
        self.assertIn("if(n.mapId==SunkenTempleInstance::kMap){sunkenTempleUnitDeath(n);return;}", ports)

    def test_reference_rows(self):
        counts = dict(self.counts)
        self.assertEqual((counts[229], counts[469]), (23, 8))           # Blackrock Spire, Blackwing Lair
        self.assertIn((229, 9196, 0, 31), self.bosses)                    # Highlord Omokk
        self.assertIn((469, 12435, 0, 15), self.bosses)                   # Razorgore the Untamed (his JustSummoned zones no summon)
        self.assertIn((469, 176964, 0, 0), self.doors)                    # his room door
        self.assertIn((469, 175946, 0, 1), self.doors)                    # his passage
        self.assertTrue({(469, 179117, 6, 1), (469, 179117, 7, 0)} <= set(self.doors))
        # Rend Blackhand keeps the Gyth exit shut in the reference. 4.1510: his C++ event is ported
        # (PortVictorNefariusUbrs / PortGyth set DATA_REND and DATA_GYTH), so the door is admitted now.
        self.assertNotIn(229, {d["map"] for d in self.report["skippedDoors"] if d["door"] == 175186})
        self.assertIn(175186, {d for m, d, _, _ in self.doors if m == 229})
        # 3.22 Scholomance's DATA_MINI_BOSSES: a saved counter from 0.
        self.assertIn((289, 1, 1, 0, 0, 1, 0), rows("local_instance_data_generated.inc"))
        # 3.26 Shadow Labyrinth's TYPE_RITUALISTS: persistent only, saved, from 0.
        self.assertIn((555, 0, 1, 0, 0, 0, 1), rows("local_instance_data_generated.inc"))
        # Sunken Temple's sixth defender counter is an incrementing saved value.
        self.assertIn((109, 11, 1, 0, 0, 1, 0), rows("local_instance_data_generated.inc"))


if __name__ == "__main__":
    unittest.main()
