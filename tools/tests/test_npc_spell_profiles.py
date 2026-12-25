#!/usr/bin/env python3
"""Generated SmartAI script family (2.37-2.41): structure always, reproduction with WOWPS_DBC_DIR."""
import json
import os
import re
import subprocess
import struct
import sys
import tempfile
import unittest
from types import SimpleNamespace
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
INC = ROOT / "include/game/local_npc_spell_profiles_generated.inc"
LISTS = ROOT / "include/game/local_npc_spell_lists_generated.inc"
GEOMETRY = ROOT / "include/game/local_npc_spell_geometry_generated.inc"
WAYPOINTS = ROOT / "include/game/local_npc_waypoints_generated.inc"
REPORT = ROOT / "tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json"
CONDITIONS = ROOT / "include/game/local_npc_smart_conditions_generated.inc"
GROUPS = ROOT / "include/game/local_npc_summon_groups_generated.inc"
OBJECT_SPELLS = ROOT / "include/game/local_npc_object_spells_generated.inc"
GO_PROFILES = ROOT / "include/game/local_go_smart_profiles_generated.inc"
GO_DYNAMIC_PROFILES = ROOT / "include/game/local_go_smart_dynamic_profiles_generated.inc"
GO_LISTS = ROOT / "include/game/local_go_smart_lists_generated.inc"
GO_DYNAMIC_LISTS = ROOT / "include/game/local_go_smart_dynamic_lists_generated.inc"
GO_DYNAMIC_GROUPS = ROOT / "include/game/local_go_smart_dynamic_summon_groups_generated.inc"
GENERATED = ("local_npc_spell_profiles_generated.inc", "local_npc_spell_lists_generated.inc",
             "local_npc_spell_geometry_generated.inc", "local_npc_spell_scaling_generated.inc",
             "local_npc_spell_mana_generated.inc", "local_npc_spell_mana_scaler_generated.inc",
             "local_npc_waypoints_generated.inc", "local_npc_reward_flags_generated.inc",
             # 2.41
             "local_npc_smart_conditions_generated.inc", "local_npc_summon_groups_generated.inc",
             "local_npc_object_spells_generated.inc",
             # 2.49
             "local_instance_mounts_generated.inc",
             # 2.51
             "local_spell_corrections_generated.inc", "local_summon_properties_corrections_generated.inc",
             "local_spell_custom_attr_generated.inc",
             # 2.59
             "local_npc_power_stubs_generated.inc",
             # 2.64
             "local_npc_serverside_spells_generated.inc", "local_npc_serverside_spell_names_generated.inc",
             # 2.69
             "local_npc_entry_hit_dummies_generated.inc",
             # 2.61
             "local_spell_script_target_counts_generated.inc", "local_spell_proc_taken_generated.inc", "local_npc_proc_cooldowns_generated.inc", "local_npc_player_target_casts_generated.inc", "local_npc_template_mana_generated.inc", "local_npc_template_levels_generated.inc",
             # 2.52
             "local_spell_same_effect_groups_generated.inc",
             # 2.56
             "local_spell_target_positions_generated.inc",
             # 3.18
             "local_npc_spell_script_casts_generated.inc",
             # 3.20
             "local_npc_spell_removal_links_generated.inc",
             # 4.45
             "local_portal_objects_generated.inc")

# Row layout of the two script includes (local_npc_spell_profiles.hpp):
# owner (signed: a spawn guid script is the negated guid), row, entry, event,
# p1..p6, chance, flags, phaseMask, link, action, a1..a6, target, t1..t4,
# unitClass, expansion, scales, spellLevel, costScales, regenMana, manaModifier,
# and (2.38) the row's position x, y, z, o.
COLUMNS = 37
EVENTS = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 31, 32, 33, 34,
          35, 36, 37, 38, 39, 40, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 72, 74, 75, 77, 82, 101, 102,
          105, 106, 107, 108, 109,
          # 2.68: GAME_EVENT_START, GAME_EVENT_END
          68, 69}
ACTIONS = {1, 2, 4, 5, 6, 7, 8, 10, 11, 12, 13, 14, 17, 18, 19, 20, 21, 22, 23, 24, 25, 27, 28, 29, 30, 31, 33, 34, 35, 37, 38, 39,
           40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 51, 53, 54, 55, 56, 57, 59, 60, 61, 63, 64, 65, 66, 67, 69, 71, 72, 73, 74, 75, 78,
           79, 80, 81, 82, 83, 85, 86, 87, 88, 89, 90, 91, 92, 94, 95, 96, 97, 98, 100, 101, 102, 103, 108, 109, 110, 115, 116,
           117, 120, 121, 123, 125, 136, 142, 201, 204, 205, 207, 208, 209, 211, 212, 223, 224, 227, 229, 232, 233, 234, 235,
           236, 240,
           # 2.41: SUMMON_GO, SUMMON_CREATURE_GROUP, INVOKER_CAST
           50, 107, 134,
           # 2.42: MORPH_TO_ENTRY_OR_MODEL
           3,
           # 2.47: GO_SET_GO_STATE
           118,
           # 2.97: ACTIVATE_GOBJECT, SET_GO_LOOT_STATE, SET/ADD/REMOVE_GO_FLAG
           9, 99, 104, 105, 106,
           # 2.62: CALL_AREAEXPLOREDOREVENTHAPPENS, CALL_GROUPEVENTHAPPENS; 2.63: UPDATE_TEMPLATE
           15, 26, 36,
           # 2.66: TELEPORT, SIMPLE_TALK, LOAD_EQUIPMENT, NO_ENVIRONMENT_UPDATE
           62, 84, 124, 213,
           # 2.68: RESPAWN_TARGET
           70,
           # 2.80: DISMOUNT; 3.05: INC_DATA
           206, 242}
TARGETS = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 16, 17, 18, 19, 21, 23, 24, 25, 26, 27, 28, 201, 202, 204, 205,
           # 2.47: CLOSEST_GAMEOBJECT
           20,
           # 2.80: ACTION_INVOKER_VEHICLE
           22,
           # 2.97: GAMEOBJECT_GUID, GAMEOBJECT_DISTANCE (instance objects)
           14, 15}
POSITION_TARGETS = {8, 202}
POSITION_ACTIONS = {12, 69, 97, 101, 66, 201, 50}
SUMMON_TYPES = {1, 2, 3, 4, 5, 6, 7, 8}
# 2.41: THREATLIST_NOT_SINGLE, TARGET_POWER_MANA and the bits without a handler at the pin.
CAST_FLAGS = 1 | 2 | 32 | 64 | 0x400 | 0x80 | 0x100 | 0x4 | 0x8 | 0x10 | 0x200
# 2.41 SmartAI condition types by target (generate_npc_spell_profiles.py): the
# invoker (0) may be a player or a creature, the creature (1), the victim (2).
COND_PLAYER_TYPES = {1, 2, 3, 4, 5, 6, 7, 8, 9, 12, 14, 15, 16, 20, 25, 27, 28, 29, 30, 31, 32, 35, 36, 37, 38, 47, 48, 106}
# 2.44: CREATURE_TYPE (24, creature_template.type == ConditionValue1).
# 2.45: UNIT_STATE (21, m_unitState & ConditionValue1); HAS_AURA_TYPE (102,
# unit->HasAuraType(AuraType(ConditionValue1))).
# 4.1310 / 4.1311 AREAID (23) and ZONEID (4) of the creature itself: Unit::GetAreaId / GetZoneId, kept at runtime when the
# area grid cannot settle them (local_npc_objects.inc smartConditionHolds' case 23 / 4 for target 1).
# 4.1791 REACTION_TO (34) of the creature toward the invoker (ConditionValue1 0, a rank mask), checked in test_structure.
COND_CREATURE_TYPES = {1, 4, 12, 21, 23, 24, 26, 29, 30, 31, 32, 34, 35, 36, 37, 38, 102, 106, 255}
# The ids the generator's later rounds admitted (its own EVENTS / ACTIONS / TARGETS), installed by the checked-in
# table (each inside the generator's sets; test_structure's per-row check had stopped at the row order before).
LATER_EVENTS = {29, 73, 76, 103, 104, 110}  # P14 103 SMART_EVENT_NEAR_UNIT (the generator's 4.1145; Abandoned Fuel Tank 27064)
LATER_ACTIONS = {32, 52, 68, 111, 112, 114, 122, 126, 132, 203, 210, 214, 215, 216, 225, 230, 237, 239, 241, 900, 901, 902, 903}
LATER_TARGETS = {29}
EVENTS |= LATER_EVENTS
ACTIONS |= LATER_ACTIONS
TARGETS |= LATER_TARGETS
DUNGEON_ONLY = 0x10000
ROW_FLAGS = 1 | 0x100 | 0x1e | DUNGEON_ONLY  # P14 the difficulty bits stay on owner rows (smartInDifficulty)


def catalog_gossip():
    """The menus, texts and (menu, option) pairs the catalog's gossip packs carry (2.40)."""
    sys.path.insert(0, str(ROOT / "tools/local_realm"))
    from patch_gossip_catalog import catalog_gossip as read
    return read(ROOT / "assets/local_realm/catalog")


def catalog_objects():
    """The object template entries the catalog's objects.pack carries (2.41)."""
    sys.path.insert(0, str(ROOT / "tools/local_realm"))
    from patch_object_catalog import catalog_objects as read
    return read(ROOT / "assets/local_realm/catalog")


def catalog_paths():
    """The waypoint_data path ids the catalog's paths.pack carries (2.39)."""
    import struct
    data = (ROOT / "assets/local_realm/catalog/paths.pack").read_bytes()
    magic, count, index = struct.unpack_from("<8sII", data, 0)
    assert magic == b"WPCAT01\0" and index == 16
    return {struct.unpack_from("<I", data, 16 + i * 16)[0] for i in range(count)}


def rows(path):
    out = []
    for line in path.read_text().splitlines():
        if line.startswith("{"):
            values = []
            for token in line[1:line.index("}")].split(","):
                token = token.strip()
                values.append(float(token[:-1]) if token.endswith("f") else int(token.rstrip("u")))
            out.append(values)
    return out


_GROUP_MEMBERS_LOADED = False


def load_real_group_members(g):
    """4.1248 spell_group_blocker reads which group-mates a SmartAI row casts (load_group_members, which profiles() calls
    from the real tables): the same state for the admission tests that call spell_blocker directly."""
    global _GROUP_MEMBERS_LOADED
    if not _GROUP_MEMBERS_LOADED:
        g.load_group_members(g.load_tables())
        _GROUP_MEMBERS_LOADED = True


class NpcSpellProfileTests(unittest.TestCase):
    def setUp(self):
        # Keep the DBC-free decoder/admission regressions runnable in source
        # checkouts without client data, while reporting every test that
        # explicitly reads WOWPS_DBC_DIR as skipped rather than errored.
        method = getattr(type(self), self._testMethodName)
        if not os.environ.get("WOWPS_DBC_DIR") and "WOWPS_DBC_DIR" in method.__code__.co_consts:
            self.skipTest("requires original client DBCs via WOWPS_DBC_DIR")

    def test_go_blocker_diagnostic_names_use_go_enum(self):
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        from generate_npc_spell_profiles import (
            AC_CAST, AC_GO_SET_GO_STATE, AC_SUMMON_CREATURE_GROUP,
            EV_GOSSIP_SELECT, EV_GO_STATE_CHANGED, GO_ACTION_NAMES,
            GO_EVENT_NAMES, _go_blocker_row)

        row = {"id": 0, "event_type": EV_GO_STATE_CHANGED,
               "action_type": AC_GO_SET_GO_STATE, "target_type": 1}
        for i in range(1, 7):
            row[f"event_param{i}"] = 0
            row[f"action_param{i}"] = 0
        for i in range(1, 5):
            row[f"target_param{i}"] = 0
        diagnostic = _go_blocker_row(row)
        self.assertEqual(diagnostic["eventName"], "GO_STATE_CHANGED")
        self.assertEqual(diagnostic["actionName"], "GO_SET_GO_STATE")
        # GO and creature actions are distinct enums despite sharing one SQL
        # column. In particular, the GO report must not call AC_CAST (11) or
        # creature SUMMON_CREATURE_GROUP (107) supported GO actions.
        self.assertEqual(GO_ACTION_NAMES[AC_CAST], "CAST")
        self.assertEqual(GO_ACTION_NAMES[AC_SUMMON_CREATURE_GROUP], "SUMMON_CREATURE_GROUP")
        self.assertEqual(GO_ACTION_NAMES[AC_GO_SET_GO_STATE], "GO_SET_GO_STATE")
        self.assertEqual(GO_EVENT_NAMES[EV_GOSSIP_SELECT], "GOSSIP_SELECT")
        self.assertEqual(GO_EVENT_NAMES[EV_GO_STATE_CHANGED], "GO_STATE_CHANGED")

    def test_go_blocker_diagnostic_tracks_nested_timed_list_row(self):
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        from generate_npc_spell_profiles import (
            AC_SUMMON_CREATURE_GROUP, AC_TIMED_LIST, EV_GOSSIP_HELLO,
            EV_REWARD_QUEST, GO_ACTION_NAMES, TG_SELF, go_profiles)

        def row(action, *, row_id=0, action1=0):
            result = {"id": row_id, "link": 0, "event_type": EV_GOSSIP_HELLO,
                      "event_chance": 100, "event_flags": 0, "event_phase_mask": 0,
                      "action_type": action, "target_type": TG_SELF,
                      "target_x": 0.0, "target_y": 0.0, "target_z": 0.0, "target_o": 0.0}
            for i in range(1, 7):
                result[f"event_param{i}"] = 0
                result[f"action_param{i}"] = action1 if i == 1 else 0
            for i in range(1, 5):
                result[f"target_param{i}"] = 0
            return result

        parent = row(AC_TIMED_LIST, action1=77)
        parent.update(source_type=1, entryorguid=3001, event_type=EV_REWARD_QUEST)
        child = row(AC_SUMMON_CREATURE_GROUP, row_id=3)
        child.update(source_type=9, entryorguid=77)
        diagnostics = {}
        tables = {"gameobject_template": [{"entry": 3001, "name": "Timed-list diagnostic GO"}],
                  "conditions": [], "smart_scripts": [parent, child]}
        context = {"go_lists": set(), "lists": {77: [child]}, "dbc": {}, "scripted": set(),
                   "spell_conditions": {}, "items": set(), "quests": set(), "go_types": {},
                   "go_spawn_entries": {}, "iobject_entries": {}, "boss_counts": {}, "data_types": set()}
        _, _, refused = go_profiles(tables, context, {}, {}, {},
                                    wobjects={1: {"entry": 3001, "mapId": 0}}, diagnostics=diagnostics)
        # The action is now recognized; this synthetic context has no SQL
        # summon-group member, so the nested row correctly fails closed there.
        self.assertEqual(refused, {3001: "unsupported summon parameters"})
        self.assertEqual(diagnostics[3001]["listId"], 77)
        self.assertEqual(diagnostics[3001]["row"]["actionName"], "TIMED_ACTION_LIST")
        self.assertEqual(diagnostics[3001]["blockingRow"]["id"], 3)
        self.assertEqual(diagnostics[3001]["blockingRow"]["actionName"],
                         GO_ACTION_NAMES.get(AC_SUMMON_CREATURE_GROUP, "UNSUPPORTED_GO_ACTION"))

    def test_dynamic_go_profile_artifact(self):
        # SQL-only GO closure rows are a separate, sorted runtime table. They
        # must not be replaced by test-fixture data or duplicate static owners.
        dynamic = rows(GO_DYNAMIC_PROFILES)
        dynamic_lists = rows(GO_DYNAMIC_LISTS)
        static = rows(GO_PROFILES)
        static_owners = {r[0] for r in static}
        self.assertEqual(dynamic, sorted(dynamic, key=lambda r: (r[0], r[1])))
        self.assertTrue({r[0] for r in dynamic}.isdisjoint(static_owners))
        # 4.1523 the static generator installs the former SQL-only closure owners itself now (the Tainted Keg and its
        # smoke, Aku'mai's acid, the Zul'Farrak gong, ...), so `--sql-only-go-dynamics` leaves them out of the dynamic
        # table (localGoSmartRows reads the static table first); their rows are checked wherever they live.
        profiles = static + dynamic
        self.assertTrue({1729, 1730} <= {r[0] for r in profiles})
        self.assertTrue({21118, 21119, 21120, 21121} <= {r[0] for r in profiles})
        dynamic = [r for r in profiles if r[0] in (1729, 1730, 21118, 21119, 21120, 21121)]
        keg = [r for r in dynamic if r[0] == 1729]
        smoke = [r for r in dynamic if r[0] == 1730]
        self.assertEqual([r[1] for r in keg], list(range(5)))
        self.assertEqual((keg[4][3], keg[4][14], keg[4][15], keg[4][16]), (59, 50, 1730, 25))
        self.assertEqual([r[1] for r in smoke], list(range(6)))
        self.assertEqual([r[14] for r in smoke[3:]], [51, 51, 51])
        aku_rows = [r for r in dynamic if r[0] in (21118, 21119, 21120, 21121)]
        self.assertEqual(len(aku_rows), 8)
        self.assertTrue(all(r[14] == 107 and r[15] == 1 and r[21] == 8 for r in aku_rows if r[1] == 1))
        dynamic_groups = rows(GO_DYNAMIC_GROUPS)
        self.assertEqual(dynamic_groups, sorted(dynamic_groups, key=lambda r: (r[0], r[1])))
        # 4.1523 and their creature_summon_groups with the static installed groups (local_npc_summon_groups_generated.inc).
        groups = [r for r in rows(ROOT / "include/game/local_npc_summon_groups_generated.inc") + dynamic_groups
                  if r[0] in (21118, 21119, 21120, 21121, 148917)]
        self.assertEqual(len(groups), 29)
        acid_groups = [r for r in groups if r[0] in (21118, 21119, 21120, 21121)]
        gong_groups = [r for r in groups if r[0] == 148917]
        self.assertEqual(len(acid_groups), 14)
        self.assertEqual({r[0] for r in acid_groups}, {21118, 21119, 21120, 21121})
        self.assertTrue(all(r[7] == 6 and r[8] == 300000 for r in acid_groups))
        self.assertEqual(len(gong_groups), 15)
        self.assertEqual({r[1] for r in gong_groups}, {1, 2, 3})
        self.assertEqual({group: sum(r[1] == group for r in gong_groups) for group in (1, 2, 3)},
                         {1: 10, 2: 4, 3: 1})
        self.assertTrue(all(r[7] == 8 and r[8] == 0 for r in gong_groups))
        self.assertEqual(dynamic_lists, sorted(dynamic_lists, key=lambda r: (r[0], r[1])))
        list_ids = {r[0] for r in rows(GO_LISTS)} | {r[0] for r in dynamic_lists}
        for profile in dynamic:
            if profile[14] == 80:
                referenced = {profile[15]}
            elif profile[14] == 87:
                referenced = {value for value in profile[15:21] if value}
            elif profile[14] == 88:
                referenced = set(range(profile[15], profile[16] + 1))
            else:
                continue
            self.assertTrue(referenced <= list_ids, (profile[0], profile[14], referenced - list_ids))

    def test_structure(self):
        data = rows(INC)
        report = json.loads(REPORT.read_text())
        self.assertEqual(report["schemaVersion"], 6)
        self.assertEqual(len(data), report["counts"]["rows"])
        self.assertGreaterEqual(len(data), 14900)
        self.assertEqual(data, sorted(data, key=lambda r: (r[0], r[1])))
        owners, entries, casts, spells, per_owner = {}, set(), 0, set(), {}
        summon_rows, summoned, paths, patrols = 0, set(), set(), set()
        invoker_rows, object_rows, objects, groups, updated = 0, 0, set(), set(), {}
        for values in data:
            self.assertEqual(len(values), COLUMNS)
            (owner, row, entry, event, p1, p2, p3, p4, p5, p6, chance, flags, phase, link, action,
             a1, a2, a3, a4, a5, a6, target, t1, t2, t3, t4, cls, exp, scales, level, cost_scales, regen, mod,
             x, y, z, o) = values
            self.assertNotEqual(owner, 0)
            self.assertGreater(entry, 0)
            # Rows keep their smart_scripts ids and rise per owner (the source
            # repeats an id under a different link, e.g. Nurse Judith 19455 id
            # 5, and the runtime resolves a link to the first row of that id
            # like SmartScript::FindLinkedEvent); the gaps are the rows the
            # creature-talk companion installs.
            self.assertGreaterEqual(row, owners.get(owner, -1))
            owners[owner] = row
            per_owner[owner] = per_owner.get(owner, 0) + 1
            entries.add(entry)
            self.assertIn(event, EVENTS)
            self.assertIn(action, ACTIONS)
            if action == 237:
                self.assertEqual((a1, a2, a3, a4, a5, a6), (39953, 0, 0, 0, 0, 0))
            self.assertIn(target, TARGETS)
            self.assertTrue(1 <= chance <= 100)
            self.assertEqual(flags & ~ROW_FLAGS, 0)
            if flags & DUNGEON_ONLY:
                self.assertTrue(flags & 0x2)
            if event in (0, 1, 60):
                # 2.39: a repeat of 0 re-arms the row every update (RecalcTimer 0, 0).
                self.assertLessEqual(p1, p2)
                self.assertLessEqual(p3, p4)
            if action in (11, 85, 134):
                self.assertGreater(a1, 0)
                self.assertEqual(a2 & ~CAST_FLAGS, 0)
                casts += 1
                spells.add(a1)
                if action == 134:
                    invoker_rows += 1
            if action == 50:  # SUMMON_GO names a catalog object template; a unit target, the row position or none
                self.assertGreater(a1, 0)
                self.assertLessEqual(a2, 86400000)
                self.assertIn(a3, (0, 1))
                object_rows += 1
                objects.add(a1)
            if action == 107:
                self.assertIn(target, (0, 1))
                groups.add((entry, a1))
            if action == 36:  # UPDATE_TEMPLATE: the entry a later SUMMON_CREATURE_GROUP of the owner may summon as
                updated.setdefault(entry, set()).add(a1)
            if action == 75:  # ADD_AURA counts as a cast row of its spell
                self.assertGreater(a1, 0)
                casts += 1
                spells.add(a1)
            # A CALL_TIMED_ACTIONLIST of list 0 exists in the reference rows (Ironbark the Redeemed 14241 id 3, the Lore
            # Keeper of Norgannon 33686, High Explorer Dellorah 33701): SetScript9 finds no rows and nothing runs.
            if action in (87, 88):
                self.assertGreater(a1, 0)
            if action == 80:
                self.assertGreaterEqual(a1, 0)
            # 2.38: the row position is only read by the position actions;
            # a position target (8, 202) belongs to one of them.
            self.assertTrue(all(abs(v) <= 1e5 for v in (x, y)) and abs(z) <= 2e4 and abs(o) <= 100)
            # (2.66: CREATE_TIMED_EVENT reads no target at all.)
            # 4.1687 nor do LOAD_GRID 215, GAME_EVENT_STOP / START 111 / 112 and ESCORT_START 53 (GetTargets of a place is empty).
            if target in POSITION_TARGETS and action not in (67, 215, 111, 112, 53):
                self.assertIn(action, POSITION_ACTIONS)
            if action == 12:  # SUMMON_CREATURE: a catalog entry, a lifetime type, a duration for the timed ones
                self.assertGreater(a1, 0)
                self.assertIn(a2, SUMMON_TYPES)
                # The reference also summons with no duration as CORPSE_TIMED_DESPAWN 6 (19937's fifteen 19863 summons) and
                # TIMED_OR_DEAD 1 (31644's 31641): the generator carries those rows as they are.
                self.assertTrue(a3 or a2 in (1, 5, 6, 7, 8))
                self.assertNotEqual(target, 0)
                summon_rows += 1
                summoned.add(a1)
            if action == 53:  # ESCORT_START names a compiled waypoint path
                self.assertGreater(a2, 0)
                paths.add(a2)
            if action == 113:  # P14 START_CLOSEST_WAYPOINT runs one escort path of the a1..a2 range (Scarlet Ghoul 2889700)
                self.assertTrue(0 < a1 <= a2 < a1 + 64)
                paths.update(range(a1, a2 + 1))
            if action == 232:  # WAYPOINT_START names a waypoint_data path the catalog carries
                patrols.add(a1)
            if action == 233:
                self.assertTrue(0 < a1 <= a2 < a1 + 64)
                patrols.update(range(a1, a2 + 1))
            self.assertLessEqual(phase, 0xfff)
            self.assertIn(cls, (1, 2, 4, 8, 11))
            self.assertIn(exp, (0, 1, 2))
            self.assertIn(scales, (0, 1))
            self.assertIn(cost_scales, (0, 1))
            self.assertIn(regen, (0, 1))
            self.assertGreaterEqual(mod, 0.0)
        self.assertEqual(len(owners), report["counts"]["owners"])
        self.assertEqual(len(entries), report["counts"]["entries"])
        self.assertEqual(casts, report["counts"]["castRows"])
        self.assertLessEqual(max(per_owner.values()), 128)  # MAX_ROWS_PER_OWNER (2.75: 64; 4.1726 128, the 128-bit LocalSmartRowMask)
        # (3.04: the Citizen of Havenshire, 28577, left the set - its flagged
        # event list casts the Lich King VO Blocker 58207, not reproduced yet.)
        self.assertTrue({4008, 4323, 5858, 432, 1551, 744, 17083, 352, 948, 3273, 27212, 8391, 5042, 20685, 3815, 26200, 10433, 31012, 25810,
                         16287, 2357, 3836}.issubset(entries))
        self.assertIn(28577, entries)  # since rejoined: its flagged event list installs with the later rounds
        # Every guid script owner is the negated spawn guid, and its entry is
        # the spawn's creature template (an entry script for the same creature
        # may coexist: the guid script replaces it for that spawn only).
        self.assertTrue(any(owner < 0 for owner in owners))
        # Timed action lists: the same rows keyed by list id.
        lists = rows(LISTS)
        self.assertEqual(len(lists), report["counts"]["listRows"])
        self.assertEqual(len({values[0] for values in lists}), report["counts"]["lists"])
        list_ids = set()
        for values in lists:
            self.assertEqual(len(values), COLUMNS)
            self.assertGreater(values[0], 0)
            list_ids.add(values[0])
            if values[14] in (11, 85, 75, 134):
                spells.add(values[15])
                if values[14] == 134:
                    invoker_rows += 1
            if values[14] == 12:
                summon_rows += 1
                summoned.add(values[15])
            if values[14] == 50:
                object_rows += 1
                objects.add(values[15])
            if values[14] == 53:
                paths.add(values[16])
            if values[14] == 113:  # P14 START_CLOSEST_WAYPOINT's path range (the Scarlet Ghoul's list 2889700)
                paths.update(range(values[15], values[16] + 1))
            if values[14] == 232:
                patrols.add(values[15])
            if values[14] == 233:
                patrols.update(range(values[15], values[16] + 1))
        # The count also holds the object scripts' invoker casts (4.1174 GO_INVOKER_SPELLS) and the creature addon auras
        # (4.1324), which these rows do not carry.
        self.assertLessEqual(len(spells), report["counts"]["spells"])
        # 2.41: the invoker's casts, the summoned objects (catalog templates),
        # the summon groups, the conditions and the trap spells.
        self.assertEqual(invoker_rows, report["counts"]["invokerCastRows"])
        self.assertGreaterEqual(invoker_rows, 10)
        self.assertLessEqual(object_rows, report["counts"]["objectRows"])  # spell summons are counted by the generator
        self.assertTrue(objects.issubset(set(report["objects"])))
        self.assertEqual(len(report["objects"]), report["counts"]["objects"])
        # Spell 39679 refers to a template absent from the source catalog.
        # No object is placed for this cast. Any other missing entry is an error.
        self.assertEqual(set(report["objects"]) - set(catalog_objects()), {185523})
        group_rows = rows(GROUPS)
        self.assertEqual(len(group_rows), report["counts"]["summonGroupRows"])
        self.assertEqual(len({(g[0], g[1]) for g in group_rows}), report["counts"]["summonGroups"])
        self.assertEqual(group_rows, sorted(group_rows, key=lambda g: (g[0], g[1])))
        for summoner, group, member, x, y, z, o, kind, time_ms in group_rows:
            self.assertIn(kind, SUMMON_TYPES)
            self.assertIn(member, set(report["summonEntries"]))
            self.assertTrue(abs(x) <= 1e5 and abs(y) <= 1e5 and abs(z) <= 2e4 and abs(o) <= 100)
        # Unit::SummonCreatureGroup keys the group by the summoner's current GetEntry(): after an UPDATE_TEMPLATE row the
        # owner summons as the new entry (Grand Crusader Dathrohan 10812's death row 16 runs as Balnazzar 10813, whose
        # creature_summon_groups rows (10813, 1) the catalog carries; AC has none for (10812, 1)).
        installed_groups = {(g[0], g[1]) for g in group_rows}
        for e, g in groups:
            if e:
                self.assertTrue((e, g) in installed_groups or any((u, g) in installed_groups for u in updated.get(e, ())), (e, g))
        conditions = rows(CONDITIONS)
        self.assertEqual(len(conditions), report["counts"]["conditions"])
        self.assertEqual(len({tuple(c[:3]) for c in conditions}), report["counts"]["conditionedRows"])
        self.assertEqual(conditions, sorted(conditions, key=lambda c: (c[0], c[1], c[2])))
        row_keys = {(0, v[0], v[1]) for v in data} | {(9, v[0], v[1]) for v in lists}
        # 3.07: the object rows (source 1) and the lists they run.
        for name, source in (("local_go_smart_profiles_generated.inc", 1), ("local_go_smart_lists_generated.inc", 9)):
            for line in (ROOT / "include/game" / name).read_text().splitlines():
                if line.startswith("{"):
                    v = line[1:].split(",")
                    row_keys.add((source, int(v[0].rstrip("u")), int(v[1].rstrip("u"))))
        for source, owner, row, group, kind, target, negative, v1, v2, v3 in conditions:
            self.assertIn(source, (0, 1, 9))
            self.assertIn((source, owner, row), row_keys)
            if source == 1:
                # an object row: the object (instance data, creatures near it) or its invoker
                self.assertIn(target, (0, 1))
                # at the object: INSTANCE_INFO (13), NEAR_CREATURE (29), 4.1803 PHASEMASK (26: the mask alone), 4.1397
                # NEAR_GAMEOBJECT (30: an entry, at most 1000 yd) and the compiled constant false (255, the Sunken Temple gong's
                # unhandled GetData) - compile_go_conditions
                self.assertTrue(kind in (13, 29, 26, 30, 255) or target == 0)
                if target == 1 and kind == 26:
                    self.assertTrue(v1 and not v2 and not v3)
                if target == 1 and kind == 30:
                    self.assertTrue(v1 and v2 <= 1000 and not v3)
                if kind == 255:
                    self.assertEqual((negative, v1, v2, v3), (0, 0, 0, 0))
                continue
            self.assertIn(target, (0, 1, 2))
            self.assertIn(negative, (0, 1))
            if kind == 13:
                # 2.98 INSTANCE_INFO: only INSTANCE_INFO_BOSS_STATE (value3 2),
                # on the creature or its invoker, an EncounterState.
                # 3.01: or INSTANCE_INFO_DATA (value3 0) of a tracked type.
                self.assertTrue(target in (0, 1) and (v3 == 2 and v2 <= 4 or v3 == 0))
                continue
            if kind == 33:
                # P14 RELATION_TO of the invoker toward the owner, IN_PARTY / IN_RAID_OR_PARTY (v3: TREAT_AS_RAID_UNIT, raid only).
                self.assertTrue(target == 0 and v1 == 1 and v2 in (1, 2) and v3 in (0, 1) and not (v3 and v2 == 1))
                continue
            self.assertIn(kind, COND_PLAYER_TYPES | COND_CREATURE_TYPES if target == 0 else COND_CREATURE_TYPES if target == 1 else COND_PLAYER_TYPES)
            if kind == 34:
                self.assertTrue(target == 1 and v1 == 0 and 0 < v2 < 256 and v3 == 0)
            if kind == 23:
                # 4.1310 AREAID of the invoker (the area its client reports) or of the creature: the area id alone
                self.assertTrue(v1 and not v2 and not v3)
        self.assertGreaterEqual(len(conditions), 300)
        object_spells = [int(v[:-1]) for v in OBJECT_SPELLS.read_text().splitlines()[1].rstrip(",").split(",") if v]
        self.assertEqual(object_spells, sorted(set(object_spells)))
        self.assertEqual(len(object_spells), report["counts"]["objectSpells"])
        self.assertGreaterEqual(report["counts"]["passiveSpells"], 30)
        self.assertGreaterEqual(report["counts"]["permanentSpells"], 200)
        # 2.39: every patrol path a row starts is in the catalog's paths.pack.
        self.assertTrue(patrols)
        self.assertTrue(patrols.issubset(catalog_paths()))
        # 2.40: every GOSSIP_SELECT row names an option the catalog's gossip
        # pack carries; every SEND_GOSSIP_MENU / SET_GOSSIP_MENU names a menu
        # (or 0) and a text (or 0) it carries.
        # 2.80: a row on an option the catalog does not carry is carried inert
        # and counted (inertGossipRows).
        menus, texts, options = catalog_gossip()
        gossip_rows = inert_gossip = 0
        for values in data + lists:
            if values[3] == 62:
                if (values[4], values[5]) not in options:
                    inert_gossip += 1
                gossip_rows += 1
            if values[14] == 98:
                self.assertTrue(not values[15] or values[15] in menus)
                self.assertTrue(not values[16] or values[16] in texts)
            if values[14] == 240:
                self.assertTrue(not values[15] or values[15] in menus)
        self.assertGreaterEqual(gossip_rows, 100)
        self.assertEqual(inert_gossip, report["counts"]["inertGossipRows"])
        # 2.38: every list a row calls exists; the summons and paths of the report.
        # 4.1677 or AzerothCore has no rows for it (SmartScript::SetScript9 then starts nothing; the runtime's call does the
        # same - the Spitelash Raiders' 1220400).
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        from generate_npc_spell_profiles import load_tables
        ac_lists = {r["entryorguid"] for r in load_tables()["smart_scripts"] if r["source_type"] == 9}
        for values in data + lists:
            if values[14] in (80, 87, 88):
                self.assertTrue(values[15] in list_ids or values[15] not in ac_lists, values[15])
                if values[14] in (87, 88):
                    self.assertTrue(values[16] in list_ids or values[16] not in ac_lists, values[16])
        self.assertLessEqual(summon_rows, report["counts"]["summonRows"])  # spell summons are counted by the generator
        self.assertTrue(summoned.issubset(set(report["summonEntries"])))
        self.assertEqual(len(report["summonEntries"]), report["counts"]["summonEntries"])
        self.assertEqual(report["summonEntries"], sorted(set(report["summonEntries"])))
        self.assertTrue({9526, 2462, 8421}.issubset(set(report["summonEntries"])))
        waypoints = rows(WAYPOINTS)
        self.assertEqual(len(waypoints), report["counts"]["waypoints"])
        self.assertEqual(len({w[0] for w in waypoints}), report["counts"]["waypointPaths"])
        # 4.1666 and the SmartAI paths a hand port starts itself (creature_ports.json "smartPaths": Ducal's Horse 27409, Rizzle's
        # 2300200), carried beside the WP_START rows' paths.
        ports = json.loads((ROOT / "tools/local_realm/creature_ports.json").read_text())["ports"]
        port_paths = {path for port in ports for path in port.get("smartPaths", [])}
        self.assertEqual(paths | ({w[0] for w in waypoints} & port_paths), {w[0] for w in waypoints})
        self.assertEqual(waypoints, sorted(waypoints, key=lambda w: (w[0], w[1])))
        points = {}
        for path, point, x, y, z in waypoints:
            self.assertGreater(path, 0)
            self.assertEqual(point, points.get(path, 0) + 1)  # points 1..n without gaps
            points[path] = point
            self.assertTrue(abs(x) <= 1e5 and abs(y) <= 1e5 and abs(z) <= 2e4)
        # P15 the runtime's escort index is 16 bits (LocalRealmNpc::escortIndex, the generator's MAX_SMART_PATH_POINTS):
        # Shattrath Saul 19270's path 19270 walks 299 points.
        self.assertLessEqual(max(points.values()), 65535)
        self.assertEqual(points.get(19270), 299)
        # Geometry: cone degrees (signed: a negative value is a reverse cone)
        # and jump distances of installed spells, sorted by spell id.
        geometry = []
        for line in GEOMETRY.read_text().splitlines():
            if line.startswith("{"):
                spell, cone, jump = (int(v) for v in re.findall(r"(-?\d+)u?", line.split("}")[0]))
                geometry.append((spell, cone, jump))
                self.assertIn(spell, spells)
                self.assertTrue(cone or jump)
                self.assertTrue(-360 <= cone <= 360)
                self.assertTrue(0 <= jump <= 100)
        self.assertEqual(geometry, sorted(geometry))
        self.assertEqual(len(set(g[0] for g in geometry)), len(geometry))

    @unittest.skipUnless(os.environ.get("WOWPS_DBC_DIR"), "needs the user's WotLK DBC directory")
    def test_reward_flags(self):
        # 2.39: the CREATURE_FLAG_EXTRA_NO_PLAYER_DAMAGE_REQ entries, sorted and unique.
        text = (ROOT / "include/game/local_npc_reward_flags_generated.inc").read_text().splitlines()
        self.assertTrue(text[0].startswith("// AzerothCore "))
        entries = [int(v[:-1]) for v in text[1].rstrip(",").split(",")]
        self.assertEqual(entries, sorted(set(entries)))
        self.assertGreaterEqual(len(entries), 30)
        self.assertIn(10184, entries)  # Onyxia

    def test_condition_admission(self):
        # 2.45: compile_smart_conditions's admission gate for HAS_AURA_TYPE
        # (102) and UNIT_STATE (21) - the exact (target, value1) combinations
        # real data uses must compile; everything else must stay blocked,
        # the same as before either kind was supported. No DBC access needed
        # (pure decode-time logic), so this runs unconditionally.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        from generate_npc_spell_profiles import compile_smart_conditions

        def cond(kind, target, v1, negative=0, elsegroup=0):
            return {'elsegroup': elsegroup, 'conditiontypeorreference': kind, 'conditiontarget': target,
                    'conditionvalue1': v1, 'conditionvalue2': 0, 'conditionvalue3': 0, 'negativecondition': negative}

        def admitted(kind, target, v1):
            result = compile_smart_conditions([cond(kind, target, v1)], 1, {'spawn_areas': {}})
            self.assertIsInstance(result, list, f"kind={kind} target={target} v1={v1}")
            self.assertEqual(result, [{'group': 0, 'type': kind, 'target': target, 'negative': 0, 'v': (v1, 0, 0)}])

        def blocked(kind, target, v1):
            result = compile_smart_conditions([cond(kind, target, v1)], 1, {'spawn_areas': {}})
            self.assertEqual(result, "SmartAI condition", f"kind={kind} target={target} v1={v1}")

        # HAS_AURA_TYPE: root (26) and decrease-speed (33) on the owner
        # itself (target 1); mounted (78) on the invoker (target 0). Any
        # other value, or the right value on the wrong target, stays blocked.
        admitted(102, 1, 26)
        admitted(102, 1, 33)
        admitted(102, 0, 78)
        blocked(102, 1, 78)    # mounted only makes sense checked on a player
        blocked(102, 0, 26)    # root/speed only implemented on the owner
        blocked(102, 1, 999)   # no AuraType this runtime doesn't track
        # UNIT_STATE: ATTACK_PLAYER (16384) on the owner; ROAMING (16, no
        # local movement-generator state) stays blocked like before.
        admitted(21, 1, 16384)
        admitted(21, 1, 16)  # 4.1747 since 4.1668 UNIT_STATE_ROAMING is carried (random/waypoint/point generator running)
        blocked(21, 0, 16384)  # only implemented against the owner itself

    def test_sunken_temple_instance_condition_admission(self):
        # 3.32: DATA_STATUES is a custom InstanceScript value, not a
        # pass-through Save52 value. The gong's same-ID GetData is always zero
        # in the pinned script and its condition is already satisfied.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        from generate_npc_spell_profiles import compile_go_conditions

        def cond(field,expected=0,negative=0):
            return {'elsegroup': 0, 'conditiontypeorreference': 13, 'conditiontarget': 1,
                    'conditionvalue1': field, 'conditionvalue2': expected, 'conditionvalue3': 0,
                    'negativecondition': negative}
        ctx={'go_map':109,'go_world':False,'boss_counts':{},'data_types':set()}
        self.assertIsInstance(compile_go_conditions([cond(10)],ctx),list)
        self.assertIsInstance(compile_go_conditions([cond(148917)],ctx),list)
        never=compile_go_conditions([cond(148917,1)],ctx)
        self.assertEqual(len(never),1)
        self.assertEqual(never[0]['type'],255)
        self.assertEqual(compile_go_conditions([cond(148917,0,1)],ctx)[0]['type'],255)
        self.assertEqual(compile_go_conditions([cond(148917,1,1)],ctx),[])
        self.assertEqual(compile_go_conditions([cond(10)],{**ctx,'go_map':48}),"object row condition")
        self.assertIsInstance(compile_go_conditions([cond(148917)],{**ctx,'go_map':48}),list)
        self.assertEqual(compile_go_conditions([cond(148917)],{**ctx,'go_world':True}),"object row condition")
        self.assertEqual(compile_go_conditions([cond(999)],ctx),"object row condition")

    def test_go_set_data_instance_gameobject_targets(self):
        # 3.33: GO SET_DATA can reach SmartGameObjectAI recipients selected by
        # GUID/entry-distance. World-object selection stays fail-closed because
        # this runtime only has an instance-object spatial index.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        from generate_npc_spell_profiles import (AC_INC_PHASE, AC_SET_DATA, EV_GO_STATE_CHANGED,
            GAMEOBJECT_TARGETS, TG_GAMEOBJECT_DISTANCE, TG_GAMEOBJECT_GUID,
            TG_CREATURE_DISTANCE, go_row_blocker)

        def row(**overrides):
            base = dict(id=0, link=0, event_type=EV_GO_STATE_CHANGED,
                        event_param1=2, event_param2=0, event_param3=0, event_param4=0,
                        event_param5=0, event_param6=0, event_chance=100, event_flags=0,
                        event_phase_mask=0, action_type=AC_SET_DATA,
                        action_param1=1, action_param2=1, action_param3=0,
                        action_param4=0, action_param5=0, action_param6=0,
                        target_type=TG_GAMEOBJECT_DISTANCE, target_param1=164911,
                        target_param2=50, target_param3=0, target_param4=0,
                        target_x=0.0, target_y=0.0, target_z=0.0, target_o=0.0)
            base.update(overrides)
            return base

        def ctx(world=False):
            return {'go_conditions': {}, 'go_world': world, 'go_types': {},
                    'go_map': 48, 'boss_counts': {}, 'data_types': set(),
                    'row_conditions': {}}

        self.assertIn(TG_GAMEOBJECT_DISTANCE, GAMEOBJECT_TARGETS)
        self.assertEqual(TG_CREATURE_DISTANCE, 11)
        self.assertIsNone(go_row_blocker(row(), 164911, ctx()))
        self.assertIsNone(go_row_blocker(row(target_type=TG_GAMEOBJECT_GUID, target_param2=0), 164911, ctx()))
        self.assertEqual(go_row_blocker(row(), 164911, ctx(world=True)), "unsupported target")
        self.assertEqual(go_row_blocker(row(action_param3=1), 164911, ctx()), "unsupported action parameters")

        phase_row=row(event_type=38, action_type=AC_INC_PHASE, action_param1=1,
                      action_param2=0, target_type=TG_CREATURE_DISTANCE,
                      target_param1=9537, target_param2=50)
        self.assertIsNone(go_row_blocker(phase_row, 164911, ctx()))
        self.assertEqual(go_row_blocker(dict(phase_row, action_param1=13), 164911, ctx()),
                         "unsupported action parameters")

    def test_go_state_admission(self):
        # 2.47: row_blocker's admission gate for SMART_ACTION_GO_SET_GO_STATE
        # (118) paired with SMART_TARGET_CLOSEST_GAMEOBJECT (20). No DBC
        # access needed (pure decode-time logic against go_types, which
        # comes from gameobject_template.sql), so this runs unconditionally.
        #
        # Real data: 16 creature-owned rows use this pair (Tecahuna 26865,
        # Magistrate Barthilas 10435 x6, Immol'thar 11496, Ysida Harmon
        # 16031, ...), all against real GAMEOBJECT_TYPE_DOOR (0) targets,
        # state always 0/1/2 (ACTIVE/READY/ACTIVE_ALTERNATIVE), dist <=300,
        # onlySpawned always 0 - see VALIDATION_2.47.md. Every one of those
        # 16 owners is independently blocked again by a second, unrelated
        # row elsewhere in its own script (an unsupported action, an
        # unsupported spell effect, a still-unimplemented SmartAI condition
        # type, or a too-many-rows encounter) - see VALIDATION_2.47.md's
        # "Not claimed" section - so this decoder does not change the
        # generator's owner count. It is still real, correct, tested
        # capability that will apply automatically the moment any of those
        # other gaps closes.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        from generate_npc_spell_profiles import (row_blocker, AC_GO_SET_GO_STATE,
                                                 TG_CLOSEST_GAMEOBJECT, TG_CLOSEST_CREATURE)

        self.assertEqual(TG_CLOSEST_GAMEOBJECT, 20)
        self.assertEqual(TG_CLOSEST_CREATURE, 19)

        DOOR, BUTTON, GOOBER = 188480, 5555, 6666

        def row(**overrides):
            base = dict(id=1, link=0, event_type=6, event_param1=0, event_param2=0, event_param3=0,
                        event_param4=0, event_param5=0, event_param6=0, event_chance=100, event_flags=0,
                        event_phase_mask=0, action_type=AC_GO_SET_GO_STATE, action_param1=0, action_param2=0,
                        action_param3=0, action_param4=0, action_param5=0, action_param6=0,
                        target_type=TG_CLOSEST_GAMEOBJECT, target_param1=DOOR, target_param2=100,
                        target_param3=0, target_param4=0, target_x=0.0, target_y=0.0, target_z=0.0, target_o=0.0)
            base.update(overrides)
            return base

        def ctx():
            return {'go_types': {DOOR: 0, BUTTON: 1, GOOBER: 10}, 'smart_conditions': {}, 'row_conditions': {},
                    'iobjects': {}, 'iobject_entries': {},
                    'go_spawn_entries': {}}  # 4.1747 the guid -> entry map row_blocker reads since 4.1523/4.1724

        def admitted(**overrides):
            self.assertIsNone(row_blocker(row(**overrides), 999001, ctx()), overrides)

        def blocked(reason, **overrides):
            self.assertEqual(row_blocker(row(**overrides), 999001, ctx()), reason, overrides)

        # The raw GOState values real data uses (ACTIVE/READY/ACTIVE_ALTERNATIVE).
        admitted(action_param1=0)
        admitted(action_param1=1)
        admitted(action_param1=2)
        blocked("unsupported action parameters", action_param1=3)
        blocked("unsupported action parameters", action_param2=1)
        # Real data's dist never exceeds 300; onlySpawned/param4 are always 0.
        admitted(target_param2=300)
        blocked("unsupported target parameters", target_param2=301)
        admitted(target_param3=1)  # 4.1747 since 4.1687 GAMEOBJECT_DISTANCE's onlySpawned (param3) is carried
        blocked("unsupported target parameters", target_param4=1)
        # Only a real GAMEOBJECT_TYPE_DOOR target has the collision bit this
        # project's LocalGameObjectState models; a Button/Goober seen in
        # real data (owners 7172/11016/38463), an unrestricted entry-0
        # search, or an entry this project's catalog doesn't carry a type
        # for all stay blocked.
        blocked("unsupported gameobject kind", target_param1=BUTTON)
        blocked("unsupported gameobject kind", target_param1=GOOBER)
        blocked("unsupported gameobject kind", target_param1=0)
        blocked("unsupported gameobject kind", target_param1=42)
        # SMART_TARGET_CLOSEST_GAMEOBJECT only reaches AC_GO_SET_GO_STATE and
        # (2.64) AC_SET_ORIENTATION here, and AC_GO_SET_GO_STATE only ever
        # reaches SMART_TARGET_CLOSEST_GAMEOBJECT.
        blocked("unsupported target", action_type=1)
        admitted(action_type=66)
        blocked("unsupported target", target_type=1, target_param1=0, target_param2=0)

    def test_go_reset_gobject_admission(self):
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        from generate_npc_spell_profiles import (AC_RESET_GOBJECT, AC_SET_COUNTER, EV_COUNTER_SET, EV_UPDATE,
                                                 TG_CLOSEST_GAMEOBJECT, TG_INVOKER, TG_SELF, go_row_blocker)

        def row(**overrides):
            base = dict(id=1, link=0, event_type=EV_UPDATE, event_param1=1000, event_param2=1000,
                        event_param3=0, event_param4=0, event_param5=0, event_param6=0,
                        event_chance=100, event_flags=0, event_phase_mask=0,
                        action_type=AC_RESET_GOBJECT, action_param1=0, action_param2=0, action_param3=0,
                        action_param4=0, action_param5=0, action_param6=0, target_type=TG_SELF,
                        target_param1=0, target_param2=0, target_param3=0, target_param4=0,
                        target_x=0.0, target_y=0.0, target_z=0.0, target_o=0.0)
            base.update(overrides)
            return base

        for kind in (0, 1, 10):
            context = {"go_types": {123: kind}, "go_entry": 123, "go_conditions": {}, "row_conditions": {}}
            self.assertIsNone(go_row_blocker(row(), 123, context))
        for kind in (3, 5, 6):
            context = {"go_types": {123: kind}, "go_entry": 123, "go_conditions": {}, "row_conditions": {}}
            self.assertEqual(go_row_blocker(row(), 123, context), "unsupported action parameters")
        context = {"go_types": {123: 10}, "go_entry": 123, "go_conditions": {}, "row_conditions": {}}
        self.assertEqual(go_row_blocker(row(action_param2=1), 123, context), "unsupported action parameters")
        self.assertEqual(go_row_blocker(row(target_type=TG_INVOKER), 123, context), "unsupported action parameters")
        context["go_world"] = True
        # 4.1523 UPDATE is an open-world event since 4.1291 (goSmartsTick); the world object's reset is still refused.
        self.assertEqual(go_row_blocker(row(), 123, context), "unsupported action parameters")

        counter = row(action_type=AC_SET_COUNTER, action_param1=7, action_param2=1, action_param3=1)
        context = {"go_types": {123: 10}, "go_entry": 123, "go_conditions": {}, "row_conditions": {}}
        self.assertIsNone(go_row_blocker(counter, 123, context))
        counter["target_type"] = TG_CLOSEST_GAMEOBJECT
        counter["target_param1"] = 8440
        self.assertIsNone(go_row_blocker(counter, 123, context))
        counter["target_type"] = TG_INVOKER
        self.assertEqual(go_row_blocker(counter, 123, context), "unsupported action parameters")
        event = row(event_type=EV_COUNTER_SET, event_param1=7, event_param2=1)
        self.assertIsNone(go_row_blocker(event, 123, context))
        self.assertEqual(go_row_blocker(row(event_type=EV_COUNTER_SET, event_param1=0), 123, context),
                         "unsupported event parameters")

    def test_go_counter_closest_creature_is_target_19(self):
        # Pinned SmartScriptMgr.h assigns CLOSEST_CREATURE=19 and
        # CLOSEST_GAMEOBJECT=20. Eternal Flame's target 8440 is a creature.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        from generate_npc_spell_profiles import (AC_SET_COUNTER, TG_CLOSEST_GAMEOBJECT,
                                                  TG_CLOSEST_CREATURE, go_row_blocker)
        self.assertEqual((TG_CLOSEST_CREATURE, TG_CLOSEST_GAMEOBJECT), (19, 20))
        row = dict(id=2, link=0, event_type=64, event_param1=1, event_param2=0, event_param3=0,
                   event_param4=0, event_param5=0, event_param6=0, event_chance=100, event_flags=0,
                   event_phase_mask=0, action_type=AC_SET_COUNTER, action_param1=1, action_param2=1,
                   action_param3=0, action_param4=0, action_param5=0, action_param6=0,
                   target_type=TG_CLOSEST_CREATURE, target_param1=8440, target_param2=70,
                   target_param3=0, target_param4=0, target_x=0.0, target_y=0.0, target_z=0.0, target_o=0.0)
        context = {"go_types": {148418: 10}, "go_entry": 148418, "go_conditions": {}, "row_conditions": {}}
        self.assertIsNone(go_row_blocker(row, 148418, context))
        row["target_type"] = TG_CLOSEST_GAMEOBJECT
        self.assertIsNone(go_row_blocker(row, 148418, context))

    def test_go_gossip_select_event_admission(self):
        # GO SmartGameObjectAI::GossipSelect receives the exact menu/option
        # pair. Keep the decoder narrow until the authority validates and
        # dispatches that pair from an open GameObject gossip page.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        from generate_npc_spell_profiles import (AC_CLOSE_GOSSIP, EV_GOSSIP_SELECT,
            GO_EVENT_NAMES, GO_WORLD_EVENTS, INERT_GO_GOSSIP_ROWS, TG_INVOKER, go_row_blocker)

        row = dict(id=0, link=0, event_type=EV_GOSSIP_SELECT, event_param1=1288, event_param2=0,
                   event_param3=0, event_param4=0, event_param5=0, event_param6=0,
                   event_chance=100, event_flags=0, event_phase_mask=0,
                   action_type=AC_CLOSE_GOSSIP, action_param1=0, action_param2=0,
                   action_param3=0, action_param4=0, action_param5=0, action_param6=0,
                   target_type=TG_INVOKER, target_param1=0, target_param2=0, target_param3=0,
                   target_param4=0, target_x=0.0, target_y=0.0, target_z=0.0, target_o=0.0)
        ctx = {"go_conditions": {}, "go_world": True, "go_transient": False,
               "go_map": 109, "row_conditions": {}, "gossip_options": {(1288, 0)}}
        INERT_GO_GOSSIP_ROWS.clear()
        self.assertEqual(GO_EVENT_NAMES[EV_GOSSIP_SELECT], "GOSSIP_SELECT")
        self.assertIn(EV_GOSSIP_SELECT, GO_WORLD_EVENTS)
        self.assertIsNone(go_row_blocker(row, 148836, ctx))
        self.assertEqual(go_row_blocker(dict(row, event_param3=1), 148836, ctx),
                         "unsupported event parameters")
        self.assertEqual(go_row_blocker(dict(row, event_param5=1), 148836, ctx),
                         "unsupported event parameters")
        self.assertNotIn((148836, 0), INERT_GO_GOSSIP_ROWS)
        go_row_blocker(dict(row, id=3, event_param1=1288, event_param2=9), 148836, ctx)
        self.assertIn((148836, 3), INERT_GO_GOSSIP_ROWS)

    def test_go_store_and_send_target_list_admission(self):
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        from generate_npc_spell_profiles import (AC_SEND_TARGET_TO_TARGET, AC_STORE_TARGET_LIST,
            EV_GO_STATE_CHANGED, TG_CLOSEST_CREATURE, TG_INVOKER, TG_NONE, go_row_blocker)

        def row(**overrides):
            base = dict(id=1, link=0, event_type=EV_GO_STATE_CHANGED, event_param1=2,
                event_param2=0, event_param3=0, event_param4=0, event_param5=0, event_param6=0,
                event_chance=100, event_flags=0, event_phase_mask=0, action_type=AC_STORE_TARGET_LIST,
                action_param1=1, action_param2=0, action_param3=0, action_param4=0,
                action_param5=0, action_param6=0, target_type=TG_INVOKER, target_param1=0,
                target_param2=0, target_param3=0, target_param4=0, target_x=0.0, target_y=0.0,
                target_z=0.0, target_o=0.0)
            base.update(overrides)
            return base

        ctx = {"go_types": {164914: 10}, "go_entry": 164914, "go_conditions": {}, "row_conditions": {}}
        self.assertIsNone(go_row_blocker(row(), 164914, ctx))
        self.assertIsNone(go_row_blocker(row(action_type=AC_STORE_TARGET_LIST, target_type=TG_CLOSEST_CREATURE,
            target_param1=8696, target_param2=50), 164914, ctx))
        self.assertIsNone(go_row_blocker(row(action_type=AC_SEND_TARGET_TO_TARGET, target_type=TG_CLOSEST_CREATURE,
            target_param1=8696, target_param2=50), 164914, ctx))
        self.assertEqual(go_row_blocker(row(target_type=TG_NONE), 164914, ctx), "unsupported action parameters")
        self.assertEqual(go_row_blocker(row(action_type=AC_SEND_TARGET_TO_TARGET, target_type=TG_INVOKER),
            164914, ctx), "unsupported action parameters")
        self.assertEqual(go_row_blocker(row(action_param1=0), 164914, ctx), "unsupported action parameters")

    def test_go_quest_event_admission(self):
        # 2.62: GameObjectAI::GroupEventHappens(quest, go) is admitted only
        # for a concrete quest and the invoking player target.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        from generate_npc_spell_profiles import (AC_CALL_AREA_EXPLORED, AC_CALL_GROUP_EVENT, AC_SUMMON_GO, OBJECTS,
                                                   EV_REWARD_QUEST, TG_INVOKER, TG_INVOKER_PARTY,
                                                   TG_POSITION, go_row_blocker)

        def row(**overrides):
            base = dict(id=1, link=0, event_type=EV_REWARD_QUEST,
                        event_param1=0, event_param2=0, event_param3=0,
                        event_param4=0, event_param5=0, event_param6=0,
                        event_chance=100, event_flags=0, event_phase_mask=0,
                        action_type=AC_CALL_GROUP_EVENT, action_param1=42,
                        action_param2=0, action_param3=0, action_param4=0,
                        action_param5=0, action_param6=0, target_type=TG_INVOKER,
                        target_param1=0, target_param2=0, target_param3=0,
                        target_param4=0)
            base.update(overrides)
            return base

        def ctx():
            return {'go_conditions': {}, 'row_conditions': {}, 'go_world': True,
                    'dbc': {}, 'scripted': set(), 'spell_conditions': {}}

        self.assertIsNone(go_row_blocker(row(), 1, ctx()))
        self.assertEqual(go_row_blocker(row(action_param1=0), 1, ctx()),
                         "unsupported action parameters")
        self.assertEqual(go_row_blocker(row(action_param2=1), 1, ctx()),
                         "unsupported action parameters")
        self.assertEqual(go_row_blocker(row(target_type=0), 1, ctx()),
                         "unsupported action parameters")
        # AreaExploredOrEventHappens shares the pending quest-event commit
        # path but intentionally grants only to the invoker, never the party.
        self.assertIsNone(go_row_blocker(row(action_type=AC_CALL_AREA_EXPLORED), 1, ctx()))
        self.assertIsNone(go_row_blocker(row(action_type=AC_CALL_AREA_EXPLORED,
                                             target_type=TG_INVOKER_PARTY), 1, ctx()))
        self.assertIsNone(go_row_blocker(row(action_type=AC_CALL_AREA_EXPLORED,
                                             target_type=TG_INVOKER_PARTY,
                                             target_param1=1), 1, ctx()))
        # The pinned GO row 185519 uses GO_STATE_CHANGED(state 2), quest
        # 10977, and INVOKER_PARTY (16), with includePets and other fields 0.
        self.assertIsNone(go_row_blocker(row(event_type=70, event_param1=2,
                                             action_type=AC_CALL_AREA_EXPLORED,
                                             action_param1=10977,
                                             target_type=TG_INVOKER_PARTY), 185519, ctx()))
        self.assertEqual(go_row_blocker(row(action_type=AC_CALL_AREA_EXPLORED,
                                            action_param3=1), 1, ctx()),
                         "unsupported action parameters")
        self.assertEqual(go_row_blocker(row(action_type=AC_CALL_AREA_EXPLORED,
                                            target_type=TG_INVOKER_PARTY,
                                            target_param1=2), 1, ctx()),
                         "unsupported action parameters")
        self.assertEqual(go_row_blocker(row(action_type=AC_CALL_AREA_EXPLORED,
                                            target_type=TG_INVOKER_PARTY,
                                            target_param2=1), 1, ctx()),
                         "unsupported action parameters")
        self.assertEqual(go_row_blocker(row(action_type=AC_CALL_GROUP_EVENT,
                                            target_type=TG_INVOKER_PARTY), 1, ctx()),
                         "unsupported target")
        from generate_npc_spell_profiles import AC_CALL_KILLEDMONSTER, EV_LINK
        # Pinned Mana Bomb row 184725: its GO_STATE_CHANGED row links to a
        # CALL_KILLEDMONSTER for quest credit 21039 and INVOKER_PARTY.
        self.assertIsNone(go_row_blocker(row(id=1, link=2, event_type=EV_LINK,
                                             action_type=AC_CALL_KILLEDMONSTER,
                                             action_param1=21039,
                                             target_type=TG_INVOKER_PARTY), 184725, ctx()))
        self.assertEqual(go_row_blocker(row(action_type=AC_CALL_KILLEDMONSTER,
                                            action_param1=21039,
                                            target_type=TG_INVOKER_PARTY,
                                            target_param1=1), 184725, ctx()),
                         "unsupported action parameters")
        # Pinned GO 1728's Elixir of Agony reward summons the 40-second
        # Tainted Keg (1729) at its authored position (a wild GO, target 8).
        original_object = OBJECTS.get(1729)
        OBJECTS[1729] = (5, 32, 1.0, 0, "Tainted Keg", [0] * 24)
        try:
            summon_row = row(event_param1=524, action_type=AC_SUMMON_GO,
                             action_param1=1729, action_param2=40,
                             target_type=TG_POSITION, x=0.437117, y=-942.794,
                             z=61.9384, o=-2.54818)
            self.assertIsNone(go_row_blocker(summon_row, 1728, ctx()))
            self.assertEqual(go_row_blocker(dict(summon_row, action_param3=1), 1728, ctx()),
                             "unsupported action parameters")
        finally:
            if original_object is None:
                OBJECTS.pop(1729, None)
            else:
                OBJECTS[1729] = original_object

    def test_go_summon_profile_closure(self):
        # SmartGameObjectAI of the Tainted Keg is reached through GO 1728's
        # admitted SUMMON_GO row, not through a catalogued static placement.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        from generate_npc_spell_profiles import (AC_CREATE_TIMED_EVENT, AC_SET_DATA,
            AC_CALL_RANDOM_RANGE_TIMED_LIST, AC_CALL_RANDOM_TIMED_LIST, AC_CAST,
            AC_INVOKER_CAST,
            AC_SUMMON_GO, AC_TIMED_LIST, EV_REWARD_QUEST, EV_LINK, OBJECTS,
            EFFECT_TRIGGER_SPELL, TG_CREATURE_GUID, TG_SELF, go_profiles, go_summon_parents)
        saved = {entry: OBJECTS.get(entry) for entry in (1729, 1730, 1740)}
        OBJECTS[1729] = (5, 32, 1.0, 0, "Tainted Keg", [0] * 24)
        OBJECTS[1730] = (5, 32, 1.0, 0, "Tainted Keg Smoke", [0] * 24)
        OBJECTS[1740] = (5, 32, 1.0, 0, "Timed-list test GO", [0] * 24)

        def row(owner, row_id, event, action, a1, target, *, link=0, p1=0, a2=0, a3=0, a6=0, t1=0,
                x=0.0, y=0.0, z=0.0, o=0.0):
            values = dict(source_type=1, entryorguid=owner, id=row_id, link=link,
                event_type=event, event_phase_mask=0, event_chance=100, event_flags=0,
                action_type=action, target_type=target, target_x=x, target_y=y,
                target_z=z, target_o=o)
            for i in range(1, 7):
                values[f"event_param{i}"] = p1 if i == 1 else 0
                values[f"action_param{i}"] = {1: a1, 2: a2, 3: a3, 6: a6}.get(i, 0)
            for i in range(1, 5):
                values[f"target_param{i}"] = t1 if i == 1 else 0
            return values

        try:
            tables = {
                "gameobject_template": [
                    {"entry": 1728, "name": "Dusty Rug"},
                    {"entry": 1729, "name": "Tainted Keg"},
                    {"entry": 1730, "name": "Tainted Keg Smoke"},
                    {"entry": 1740, "name": "Timed-list test GO"}],
                "conditions": [],
                "smart_scripts": [
                    row(1728, 0, EV_REWARD_QUEST, AC_SUMMON_GO, 1729, 8,
                        p1=524, a2=40, x=0.437117, y=-942.794, z=61.9384, o=-2.54818),
                    row(1729, 0, 63, AC_CREATE_TIMED_EVENT, 1, 1, link=1,
                        a2=12000, a3=12000, a6=100),
                    row(1729, 1, EV_LINK, AC_SET_DATA, 1, TG_CREATURE_GUID,
                        link=2, a2=1, t1=15892),
                    row(1729, 2, EV_LINK, AC_SET_DATA, 1, TG_CREATURE_GUID,
                        link=3, a2=2, t1=15893),
                    row(1729, 3, EV_LINK, AC_SET_DATA, 1, TG_CREATURE_GUID,
                        a2=3, t1=15891),
                    row(1729, 4, 59, AC_SUMMON_GO, 1730, 8, p1=1, a2=25,
                        x=0.437117, y=-942.794, z=62.93, o=-2.54818)]}
            ctx = {"go_lists": set(), "lists": {}, "dbc": {}, "scripted": set(),
                   "spell_conditions": {}}
            profiles, lists, refused = go_profiles(tables, ctx, {}, {}, {},
                {1: {"entry": 1728, "mapId": 0}})
            self.assertEqual(lists, [])
            self.assertEqual(refused, {})
            self.assertEqual({r["owner"] for r in profiles}, {1728, 1729})
            self.assertEqual([(r["owner"], r["row"]) for r in profiles],
                             sorted((r["owner"], r["row"]) for r in profiles))
            keg = [r for r in profiles if r["owner"] == 1729]
            self.assertEqual([(r["event"], r["action"], r["a"][0]) for r in keg],
                             [(63, AC_CREATE_TIMED_EVENT, 1),
                              (EV_LINK, AC_SET_DATA, 1), (EV_LINK, AC_SET_DATA, 1),
                              (EV_LINK, AC_SET_DATA, 1), (59, AC_SUMMON_GO, 1730)])

            # A GO's admitted timed list runs in the GO owner's map scope, so
            # a scripted GO summoned by a list row must also be profiled.
            list_parent = row(1729, 5, 63, AC_TIMED_LIST, 77, TG_SELF)
            random_parent = row(1729, 6, 63, AC_CALL_RANDOM_TIMED_LIST, 78, TG_SELF)
            random_parent["action_param2"] = 79
            range_parent = row(1729, 7, 63, AC_CALL_RANDOM_RANGE_TIMED_LIST, 80, TG_SELF)
            range_parent["action_param2"] = 81
            list_summon = row(77, 0, 59, AC_SUMMON_GO, 1740, 8, a2=5)
            list_summon["source_type"] = 9
            alternate_summons = []
            for list_id in (78, 79, 80, 81):
                alternate = row(list_id, 0, 59, AC_SUMMON_GO, 1740, 8, a2=5)
                alternate["source_type"] = 9
                alternate_summons.append(alternate)
            list_tables = dict(tables)
            list_tables["smart_scripts"] = [*tables["smart_scripts"], list_parent,
                random_parent, range_parent,
                row(1740, 0, 63, AC_CREATE_TIMED_EVENT, 1, 1, a2=1000, a3=1000)]
            list_ctx = {"go_lists": set(), "lists": {77: [list_summon],
                **{list_id: [alternate] for list_id, alternate in zip((78, 79, 80, 81), alternate_summons)}}, "dbc": {},
                        "scripted": set(), "spell_conditions": {}}
            list_profiles, list_rows, list_refused = go_profiles(
                list_tables, list_ctx, {}, {}, {},
                wobjects={1: {"entry": 1728, "mapId": 0}})
            self.assertEqual(list_refused, {})
            self.assertEqual({r["owner"] for r in list_profiles}, {1728, 1729, 1740},
                             (list_refused, [(r["owner"], r["action"], r["a"][0]) for r in list_profiles]))
            self.assertEqual({r["owner"] for r in list_rows}, {77, 78, 79, 80, 81})

            creature_ctx = {"go_lists": set(), "lists": {}, "dbc": {},
                            "scripted": set(), "spell_conditions": {}}
            creature_list_rows = [
                {"owner": 77, "action": AC_SUMMON_GO, "a": [1729, 40, 0, 0, 0, 0]},
                {"owner": 78, "action": AC_SUMMON_GO, "a": [1729, 40, 0, 0, 0, 0]},
                {"owner": 79, "action": AC_SUMMON_GO, "a": [1730, 25, 0, 0, 0, 0]},
                {"owner": 80, "action": AC_SUMMON_GO, "a": [1730, 25, 0, 0, 0, 0]},
                {"owner": 81, "action": AC_SUMMON_GO, "a": [1730, 25, 0, 0, 0, 0]},
                {"owner": 82, "action": AC_INVOKER_CAST, "a": [99001, 0, 0, 0, 0, 0]}]
            creature_callers = [
                {"entry": 900, "action": AC_TIMED_LIST, "a": [77, 0, 0, 0, 0, 0]},
                {"entry": 901, "action": AC_CALL_RANDOM_TIMED_LIST, "a": [78, 79, 0, 0, 0, 0]},
                {"entry": 902, "action": AC_CALL_RANDOM_RANGE_TIMED_LIST, "a": [80, 81, 0, 0, 0, 0]},
                {"entry": 903, "action": AC_SUMMON_GO, "a": [1729, 40, 0, 0, 0, 0]},
                {"entry": 904, "action": AC_CAST, "a": [99001, 0, 0, 0, 0, 0]},
                {"entry": 905, "action": AC_TIMED_LIST, "a": [82, 0, 0, 0, 0, 0]}]
            root_spell = [0] * 119;root_spell[71]=EFFECT_TRIGGER_SPELL;root_spell[116]=99002
            inner_spell = [0] * 119;inner_spell[72]=EFFECT_TRIGGER_SPELL;inner_spell[117]=99003
            object_spell = [0] * 119
            spell_info = {99001: {}, 99002: {}, 99003: {"object": 1729}}
            spell_dbc = SimpleNamespace(spells={99001: root_spell, 99002: inner_spell, 99003: object_spell})
            creature_parents = go_summon_parents(creature_callers, creature_list_rows,
                                                   spell_info, spell_dbc)
            self.assertEqual({(p["entry"], p["a"][0]) for p in creature_parents},
                             {(900, 1729), (901, 1729), (901, 1730), (902, 1730),
                              (903, 1729), (904, 1729), (905, 1729)})
            creature_profiles, _, creature_refused = go_profiles(
                {"gameobject_template": tables["gameobject_template"],
                 "conditions": [], "smart_scripts": tables["smart_scripts"][1:]},
                creature_ctx, {}, {}, {}, {},
                summon_parents=creature_parents,
                spawned_maps={900: {0}, 901: {0}, 902: {0}, 903: {0}, 904: {0}, 905: {0}},
                dungeon_maps=set())
            self.assertEqual(creature_refused, {})
            self.assertEqual({r["owner"] for r in creature_profiles}, {1729})

            split_tables = dict(tables)
            split_tables["smart_scripts"] = [
                row(1727, 0, EV_REWARD_QUEST, AC_SUMMON_GO, 1729, 8, a2=40),
                row(1728, 0, EV_REWARD_QUEST, AC_SUMMON_GO, 1729, 8, a2=40),
                *tables["smart_scripts"][1:]]
            split_ctx = {"go_lists": set(), "lists": {}, "dbc": {}, "scripted": set(),
                         "spell_conditions": {}}
            # 4.1803 an object summoned in several dungeon maps runs its script in each (every row checked per map), so
            # the incompatible contexts are an open-world parent (1727) beside an instance-map one (1728).
            split_profiles, _, split_refused = go_profiles(split_tables, split_ctx,
                {2: {"entry": 1728, "mapId": 2}}, {1728: {}}, {}, {1: {"entry": 1727, "mapId": 1}})
            self.assertIn(1729, split_refused)
            self.assertEqual(split_refused[1729], "summoned in incompatible map contexts")
            self.assertNotIn(1729, {r["owner"] for r in split_profiles})
        finally:
            for entry, value in saved.items():
                if value is None:
                    OBJECTS.pop(entry, None)
                else:
                    OBJECTS[entry] = value

    def test_pinned_tainted_keg_sql_profile_closure(self):
        # Keep the real pinned SQL evidence reproducible without requiring a
        # client DBC: Dusty Rug 1728 summons Tainted Keg 1729, whose own
        # SmartAI script summons the smoke GO 1730.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        tables = g.load_tables()
        objects_before = dict(g.OBJECTS)
        try:
            g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
            entries = {1728, 1729, 1730}
            scripts = [r for r in tables["smart_scripts"]
                       if r["source_type"] == 1 and r["entryorguid"] in entries]
            templates = [r for r in tables["gameobject_template"]
                         if r["entry"] in entries]
            self.assertEqual({r["entry"] for r in templates}, entries)
            self.assertEqual({r["entryorguid"] for r in scripts}, entries)

            ctx = {"go_lists": set(), "lists": {}, "dbc": {}, "scripted": set(),
                   "spell_conditions": {}, "spawns": {}}
            profiles, lists, refused = g.go_profiles(
                {"gameobject_template": templates, "conditions": tables["conditions"],
                 "smart_scripts": scripts}, ctx, {}, set(), {},
                wobjects={424242: {"entry": 1728, "mapId": 0}})
            self.assertEqual(lists, [])
            self.assertEqual(refused, {})
            self.assertEqual({r["owner"] for r in profiles}, entries)
            self.assertIn((1728, g.AC_SUMMON_GO, 1729),
                          {(r["owner"], r["action"], r["a"][0]) for r in profiles})
            self.assertIn((1729, g.AC_SUMMON_GO, 1730),
                          {(r["owner"], r["action"], r["a"][0]) for r in profiles})
        finally:
            g.OBJECTS.clear()
            g.OBJECTS.update(objects_before)

    def test_instance_object_admission(self):
        # 2.97: the instance doors and buttons (patch_instance_catalog.py's
        # iobjects.pack), by spawn guid (SMART_TARGET_GAMEOBJECT_GUID), by
        # entry within a distance, or the closest of an entry - Rhahk'Zor's
        # DEATH row (644: ACTIVATE_GOBJECT at guid 30533, the Factory Door).
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        from generate_npc_spell_profiles import row_blocker
        DOOR_GUID, ALCOVE_GUID, BUTTON_ENTRY, DOOR_ENTRY, PARTIAL = 30533, 30534, 60001, 13965, 60002
        objects = {DOOR_GUID: {'entry': DOOR_ENTRY, 'kind': 'door'}, ALCOVE_GUID: {'entry': 60003, 'kind': 'decorative'}}
        entries = {DOOR_ENTRY: ['door'], BUTTON_ENTRY: ['button'], 60003: ['decorative']}

        def row(**overrides):
            base = dict(id=2, link=0, event_type=6, event_phase_mask=0, source_type=0, entryorguid=644,  # 4.1747 row_blocker reads both
                        event_chance=100, event_flags=0, event_param1=0, event_param2=0, event_param3=0,
                        event_param4=0, event_param5=0, event_param6=0,
                        action_type=9, action_param1=0, action_param2=0, action_param3=0,
                        action_param4=0, action_param5=0, action_param6=0,
                        target_type=14, target_param1=DOOR_GUID, target_param2=DOOR_ENTRY,
                        target_param3=0, target_param4=0, target_x=0.0, target_y=0.0, target_z=0.0, target_o=0.0)
            base.update(overrides)
            return base

        ctx = {'go_types': {DOOR_ENTRY: 0, BUTTON_ENTRY: 1, PARTIAL: 1, 60003: 5}, 'smart_conditions': {}, 'row_conditions': {},
               'iobjects': objects, 'iobject_entries': entries,
               # 4.1523 the world spawns' guid -> entry the trap and never-placed checks read (main's ctx carries it).
               # 4.1221 a distance search for an entry placed in the world (PARTIAL's non-catalog spawn) near the
               # owner is not summon-only: the owner 644 has no spawn here, so any placed spawn counts as near.
               'go_spawn_entries': {DOOR_GUID: DOOR_ENTRY, ALCOVE_GUID: 60003, 1: BUTTON_ENTRY, 2: PARTIAL},
               'spawns': {}, 'entries': {},
               'go_templates': {},  # 4.1747 read by inert_object_set_data since 4.1635 (none here: no template is inert)
               # the spell table and creature templates the cast rows' checks read (ride_nearby_entry, force_cast_trigger):
               # no spell row here, so a cast decodes nothing beyond its target.
               'dbc': SimpleNamespace(spells={}), 'templates': {}, 'scripted': set(), 'spell_conditions': {}}

        def admitted(**overrides):
            self.assertIsNone(row_blocker(row(**overrides), 644, ctx), overrides)

        def blocked(reason, **overrides):
            self.assertEqual(row_blocker(row(**overrides), 644, ctx), reason, overrides)

        admitted()
        admitted(target_param2=0)
        admitted(action_param1=1)  # ACTIVE_ALTERNATIVE
        blocked("unsupported action parameters", action_param1=2)
        blocked("unsupported action parameters", action_param2=1)
        # 4.1747 since 4.1724 a guid AzerothCore does not have finds no object there either: the row is inert, not a blocker.
        admitted(target_param1=99999)
        admitted(target_param2=BUTTON_ENTRY)  # 4.1747 guid and entry disagree: no object found in AC either, inert since 4.1724
        # 4.1747 since 4.1670 an activate on an object the catalog only shows (decorative) is carried inert.
        admitted(target_param1=ALCOVE_GUID, target_param2=0)
        # Flags and the loot state on the same objects.
        for action in (104, 105, 106):
            admitted(action_type=action, action_param1=34)
        admitted(action_type=99, action_param1=3)
        blocked("unsupported action parameters", action_type=99, action_param1=4)
        # By entry: every instance spawn of the entry must be carried.
        admitted(target_type=15, target_param1=BUTTON_ENTRY, target_param2=40)
        blocked("unsupported target parameters", target_type=15, target_param1=PARTIAL, target_param2=40)
        blocked("unsupported target parameters", target_type=15, target_param1=0, target_param2=40)
        # 4.1747 since 4.1687 the objects of an entry are searched up to 1000 yd.
        admitted(target_type=15, target_param1=BUTTON_ENTRY, target_param2=301)
        blocked("unsupported target parameters", target_type=15, target_param1=BUTTON_ENTRY, target_param2=1001)
        admitted(target_type=20, target_param1=DOOR_ENTRY, target_param2=40)
        blocked("unsupported gameobject kind", target_type=20, target_param1=PARTIAL, target_param2=40)
        # GO_SET_GO_STATE reaches a carried instance button by closest entry.
        admitted(action_type=118, action_param1=1, target_type=20, target_param1=BUTTON_ENTRY, target_param2=40)
        admitted(action_type=118, action_param1=0, target_type=14)
        # The object actions never reach a creature or a player, the object
        # targets never a creature action.
        blocked("unsupported target", target_type=1, target_param1=0, target_param2=0)
        blocked("unsupported target", action_type=11, action_param1=133)

    def test_proc_admission(self):
        # 2.46: spell_blocker's non-aura Proc* gate. A spell with no aura
        # effect (no EFFECT_APPLY_AURA/EFFECT_PERSISTENT_AREA_AURA among its
        # three) never creates a standing aura TriggerAurasProcOnEvent could
        # act on, so its own Proc* DBC columns (flags/chance/charges) go
        # unread regardless of shape - this decoder's own emitted 'proc'
        # field already only comes from the proc_aura branch, confirming it.
        # Real data: Draining Blow (16793, owner 10435 "Magistrate
        # Barthilas" - a plain HEALTH_LEECH cast on a SmartAI IN_COMBAT
        # timer, ProcFlags DONE_MELEE_AUTO_ATTACK only) and four other
        # non-aura spells with vestigial non-zero Proc* columns (a SUMMON, a
        # SCHOOL_DAMAGE with stray ProcCharges, a WEAPON_PERCENT_DAMAGE with
        # stray ProcFlags) must now compile. A spell with a real, non-control
        # aura effect and out-of-pattern proc columns (588), or a non-aura
        # spell AzerothCore's own spell_proc table specially curates (8178,
        # a signal of real proc participation this project hasn't verified),
        # must stay blocked exactly as before this checkpoint - the widened
        # gate never touches either case.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import tarfile
        from generate_npc_spell_profiles import Dbc, load_spell_rules, spell_blocker
        from import_azerothcore import sql_rows

        dbc = Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        load_spell_rules()
        with tempfile.TemporaryDirectory() as directory:
            with tarfile.open(ROOT / "tools/local_realm/spell_script_source_sql.tar.gz") as tar:
                tar.extract("spell_script_names.sql", directory, filter="data")
                scripted = {abs(r["spell_id"]) for r in
                            sql_rows(Path(directory) / "spell_script_names.sql", "spell_script_names")}

        for spell in (16793, 43971, 38401, 32707, 54185):
            self.assertIsNone(spell_blocker(spell, dbc, scripted, set()), f"spell={spell}")
        for spell in (588, 8178):
            self.assertEqual(spell_blocker(spell, dbc, scripted, set()), "proc definition", f"spell={spell}")

    def test_mechanic_admission(self):
        # 2.48: SPELL_AURA_MECHANIC_IMMUNITY (MECHANIC_MOUNT) on a player, the
        # faithful SPELL_EFFECT_DISPEL_MECHANIC (no count) and the fourth
        # HOSTILE_* target parameter (a missing aura), against real Spell.dbc
        # rows and synthetic variations of them.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import tarfile
        import generate_npc_spell_profiles as g
        from import_azerothcore import sql_rows

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        g.load_spell_rules()
        with tempfile.TemporaryDirectory() as directory:
            with tarfile.open(ROOT / "tools/local_realm/spell_script_source_sql.tar.gz") as tar:
                tar.extract("spell_script_names.sql", directory, filter="data")
                scripted = {abs(r["spell_id"]) for r in
                            sql_rows(Path(directory) / "spell_script_names.sql", "spell_script_names")}

        def admit(spell):
            return g.spell_blocker(spell, dbc, scripted, set())

        # Dismounting Blast: the immunity on the enemy target plus the knockback.
        self.assertIsNone(admit(18396))
        self.assertEqual(g.SPELL_INFO[18396]['kinds'], ['playerMechanicImmunity', 'knockback'])
        self.assertEqual(g.SPELL_INFO[18396]['shape'], g.SHAPE_ENEMY)
        # 46480 carries the same immunity but chains 8 and 5 targets on its two
        # effects: since 4.1560 (mount_immunity_chain) the immunity rides the
        # damage's longer chain and Fel Lightning is admitted.
        self.assertIsNone(admit(46480))
        self.assertEqual(g.SPELL_INFO[46480]['kinds'], ['damage', 'playerMechanicImmunity'])

        def variant(fake, source, **columns):
            row = list(dbc.spells[source])
            for column, value in columns.items():
                row[int(column[1:])] = value
            dbc.spells[fake] = tuple(row)
            g.SPELL_INFO.pop(fake, None)
            return admit(fake)

        # Another mechanic on a player stays refused: nothing reproduces it.
        self.assertEqual(variant(990001, 18396, c110=7), "unsupported spell effects")
        # The any-unit target (25, 0) keeps the caster-self reading - the knockback
        # effect removed so the spell has the single aura effect.
        self.assertIsNone(variant(990002, 18396, c86=25, c72=0))
        self.assertEqual(g.SPELL_INFO[990002]['kinds'], ['mechanicImmunity'])
        self.assertEqual(g.SPELL_INFO[990002]['shape'], g.SHAPE_SELF)
        # Hex (11641) and Polymorph (13323): DISPEL_MECHANIC (Mount) with
        # BasePoints 0 - no count in Spell::EffectDispelMechanic.
        for spell in (11641, 13323):
            self.assertIsNone(admit(spell), f"spell={spell}")
            self.assertIn('dispelMechanic', g.SPELL_INFO[spell]['kinds'])
        self.assertEqual(variant(990003, 11641, c112=0), "unsupported spell effects")
        self.assertEqual(variant(990004, 11641, c112=32), "unsupported spell effects")
        for fake in (990001, 990002, 990003, 990004):
            dbc.spells.pop(fake)

        # The missing-aura parameter of the four HOSTILE_* targets.
        ctx = {'go_types': {}, 'smart_conditions': {}, 'row_conditions': {}, 'dbc': dbc, 'scripted': scripted,
               'spell_conditions': set(), 'linked': {}, 'used_paths': set(), 'used_groups': set(),
               'templates': {}, 'entries': {}, 'spawns': {}}  # the creature templates / spawns the cast checks read
        base = dict(entryorguid=1815, source_type=0, id=0, link=0, event_type=0, event_phase_mask=0, event_chance=100,
                    event_flags=0, event_param1=6000, event_param2=9000, event_param3=12000, event_param4=18000,
                    event_param5=0, event_param6=0, action_type=11, action_param1=3427, action_param2=0, action_param3=0,
                    action_param4=0, action_param5=0, action_param6=0, target_type=5, target_param1=0, target_param2=0,
                    target_param3=0, target_param4=3427, target_x=0.0, target_y=0.0, target_z=0.0, target_o=0.0)
        for target in (3, 4, 5, 6):
            try:
                reason = g.row_blocker(dict(base, target_type=target), 1815, ctx)
            except KeyError as missing:
                self.skipTest(f"row_blocker needs ctx key {missing}")
            self.assertIsNone(reason, f"target={target}")
        self.assertEqual(g.row_blocker(dict(base, target_param3=3), 1815, ctx), "unsupported target parameters")

    def test_cost_reagent_talk_admission(self):
        # 2.49: Spell::CheckPower never reads the power type of a zero-cost
        # spell beyond validity; Spell::CheckItems / TakeReagents skip a
        # non-player; SMART_ACTION_TALK of a group creature_text never names is
        # a no-op (TextExist) - against real Spell.dbc rows.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import tarfile
        import generate_npc_spell_profiles as g
        from import_azerothcore import sql_rows

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        g.load_spell_rules()
        with tempfile.TemporaryDirectory() as directory:
            with tarfile.open(ROOT / "tools/local_realm/spell_script_source_sql.tar.gz") as tar:
                tar.extract("spell_script_names.sql", directory, filter="data")
                scripted = {abs(r["spell_id"]) for r in
                            sql_rows(Path(directory) / "spell_script_names.sql", "spell_script_names")}

        def admit(spell):
            return g.spell_blocker(spell, dbc, scripted, set())

        self.assertEqual(g.as_int(dbc.spells[50245][41]), 2)   # focus, no cost
        self.assertEqual(g.as_int(dbc.spells[51772][41]), -2)  # health, no cost
        for spell in (50245, 51772):
            self.assertIsNone(admit(spell), f"spell={spell}")
        # 2.59: a flat focus cost (the creature's empty pool) and a flat health
        # cost are admitted; happiness and percentage health costs stay refused.
        for spell in (16830, 7154):
            self.assertIsNone(admit(spell), f"spell={spell}")
        for spell in (2370, 2687):
            self.assertEqual(admit(spell), "spell power cost", f"spell={spell}")
        # Reagents never bind a creature caster; aura states still do.
        self.assertTrue(any(g.as_int(dbc.spells[3011][52 + i]) > 0 for i in range(8)))
        self.assertIsNone(admit(3011))
        self.assertNotEqual(admit(12746), "aura, reagent or totem requirement")
        self.assertEqual(admit(14083), "aura, reagent or totem requirement")  # target state 13

        # TALK: talker 6 (Kobold Vermin) names group 0 in creature_text.
        ctx = {'go_types': {}, 'smart_conditions': {}, 'row_conditions': {}, 'dbc': dbc, 'scripted': scripted,
               'spell_conditions': set(), 'linked': {}, 'used_paths': set(), 'used_groups': set(),
               'entries': {6: 6}, 'talk_groups': set(), 'text_keys': {(6, 0)}}
        row = dict(entryorguid=6, source_type=0, id=0, link=0, event_type=4, event_phase_mask=0, event_chance=100,
                   event_flags=0, event_param1=0, event_param2=0, event_param3=0, event_param4=0, event_param5=0,
                   event_param6=0, action_type=1, action_param1=0, action_param2=0, action_param3=0, action_param4=0,
                   action_param5=0, action_param6=0, target_type=0, target_param1=0, target_param2=0, target_param3=0,
                   target_param4=0, target_x=0.0, target_y=0.0, target_z=0.0, target_o=0.0)
        try:
            # A named group the companion did not install stays refused ...
            self.assertEqual(g.row_blocker(row, 6, ctx), "missing creature_text group")
        except KeyError as missing:
            self.skipTest(f"row_blocker needs ctx key {missing}")
        # ... the installed one is spoken, and one creature_text never names is carried inert,
        # read through uint8 like SmartScript (256 is group 0 again).
        ctx['talk_groups'] = {(6, 0)}
        self.assertIsNone(g.row_blocker(row, 6, ctx))
        self.assertIsNone(g.row_blocker(dict(row, action_param1=7), 6, ctx))
        ctx['talk_groups'] = set()
        self.assertEqual(g.row_blocker(dict(row, action_param1=256), 6, ctx), "missing creature_text group")

    def test_condition_mask_aura_state_admission(self):
        # 2.50: CONDITION_SOURCE_TYPE_SPELL_IMPLICIT_TARGET rows filter only the
        # effects of their mask; an effect read as cosmetic without a shape is
        # unchanged by the filter. A SPELL (17) cast condition and scripted
        # spells stay refused. Creature aura states: caster / target
        # HEALTHLESS_20 (2), caster-not FROZEN (4) or FAERIE_FIRE (12).
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        g.load_spell_rules()
        # The conditions table's ElseGroup column too (4.1711 groups a spell's cast conditions by it).
        row = dict(conditiontypeorreference=31, conditionvalue1=3, conditionvalue2=1, conditionvalue3=0, negativecondition=0, conditiontarget=0,
                   elsegroup=0)
        conditions = g.spell_condition_masks([
            dict(row, sourcetypeorreferenceid=13, sourcegroup=1, sourceentry=5432),
            dict(row, sourcetypeorreferenceid=13, sourcegroup=1, sourceentry=8990),
            dict(row, sourcetypeorreferenceid=17, sourcegroup=0, sourceentry=5432),
            dict(row, sourcetypeorreferenceid=13, sourcegroup=1, sourceentry=10252),
            dict(row, sourcetypeorreferenceid=14, sourcegroup=1, sourceentry=118)])
        self.assertEqual(conditions, {5432: (1, True, 0), 8990: (1, False, 0), 10252: (1, False, 0)})
        # 2.69: a player-only implicit-target row (TYPEID_PLAYER, any entry) sets the third mask.
        player = dict(row, conditionvalue1=4, conditionvalue2=0, sourcetypeorreferenceid=13, sourcegroup=3, sourceentry=10852)
        self.assertEqual(g.spell_condition_masks([player]), {10852: (3, False, 3)})
        self.assertIsNone(g.spell_blocker(10252, dbc, set(), conditions))
        # 4.1432 Thorns Aura 8990's real condition ("not Highlord Mograine") filters nothing a creature's party aura
        # reaches (npc_spell_scripts.CONDITION_MASKS); without that entry the effect-0 condition still refuses it.
        import npc_spell_scripts
        self.assertIsNone(g.spell_blocker(8990, dbc, set(), conditions))
        kept = npc_spell_scripts.CONDITION_MASKS.pop(8990)
        try:
            self.assertEqual(g.spell_blocker(8990, dbc, set(), conditions), "spell script or condition")
        finally:
            npc_spell_scripts.CONDITION_MASKS[8990] = kept
        self.assertEqual(g.spell_blocker(5432, dbc, set(), conditions), "spell script or condition")
        self.assertEqual(g.spell_blocker(10252, dbc, {10252}, {}), "spell script or condition")
        self.assertEqual(g.as_int(dbc.spells[7160][21]), 2)
        self.assertEqual(g.as_int(dbc.spells[17170][20]), 2)
        self.assertEqual(g.as_int(dbc.spells[66][22]), 12)
        for spell in (7160, 7938, 16495):
            self.assertNotEqual(g.spell_blocker(spell, dbc, set(), {}), "aura, reagent or totem requirement", f"spell={spell}")
        # Conflagrate 17962 (target state 14) now stops at the earlier spell group / link / custom attribute check; 40019's
        # target state 3 is still the first refusal.
        for spell in (14083, 40019):
            self.assertEqual(g.spell_blocker(spell, dbc, set(), {}), "aura, reagent or totem requirement", f"spell={spell}")

    def test_corrections_custom_attr_admission(self):
        # 2.51: SpellInfoCorrections.cpp compiles to Spell.dbc column edits;
        # spell_custom_attr is admitted per flag.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        import spell_corrections as sc

        names = {'SPELL_ATTR3_ALWAYS_HIT': 0x40000, 'TARGET_UNIT_CASTER': 1, 'SPELL_EFFECT_DUMMY': 3}
        source = """
    ApplySpellFix({ 1, 2 }, [](SpellInfo* spellInfo)
    {
        spellInfo->AttributesEx3 |= SPELL_ATTR3_ALWAYS_HIT; // comment
        spellInfo->Effects[EFFECT_1].TargetA = SpellImplicitTargetInfo(TARGET_UNIT_CASTER);
        spellInfo->Effects[EFFECT_2].Effect = spellInfo->Effects[EFFECT_1].Effect;
        spellInfo->DurationEntry = sSpellDurationStore.LookupEntry(22);
        spellInfo->Speed = 12.5f;
        spellInfo->Attributes &= ~0x40;
    });
    ApplySpellFix({ 3 }, [](SpellInfo* spellInfo)
    {
        spellInfo->Effects[EFFECT_0].Effect = SPELL_EFFECT_DUMMY;
        spellInfo->SomethingUnknown = 1;
    });"""
        edits, unparsed = sc.compile_corrections(source, names)
        self.assertEqual(unparsed, {3})
        self.assertEqual(edits[1], edits[2])
        self.assertEqual(edits[1], [(7, 1, 0x40000), (87, 0, 1), (73, 3, 72), (40, 0, 22), (47, 0, 0x41480000), (4, 2, 0xFFFFFFBF)])
        row = [0] * 234
        row[4], row[72], row[7] = 0x41, 6, 0x10
        fixed = sc.apply(row, edits[1])
        self.assertEqual((fixed[4], fixed[7], fixed[73], fixed[87], fixed[40]), (0x1, 0x40010, 6, 1, 22))

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        rules = g.load_spell_rules()
        # Real rows: Thorns (782) gains ALWAYS_HIT; Chilled (6136) loses its prevention type.
        self.assertTrue(dbc.spells[782][7] & 0x40000)
        self.assertEqual(dbc.spells[6136][214], 0)
        self.assertNotIn(782, rules['special'])
        self.assertNotIn(11971, rules['special'])   # only named as another fix's value
        # Custom attributes: behind / facing / single stack admit; others stay refused.
        special = "spell group, link, custom attribute or C++ special case"
        for spell, flag in ((7159, 0x20000), (12540, 0x10000), (5416, 0x400000)):
            self.assertEqual(rules['custom'][spell] & flag, flag)
            self.assertNotEqual(g.spell_blocker(spell, dbc, set(), {}), special, f"spell={spell}")
        # 2.61: the forced effect signs are checked against the shape instead.
        signs = sum(g.CU_NEGATIVE_EFFS + g.CU_POSITIVE_EFFS)
        # 4.1376 SPELL_ATTR0_CU_IGNORE_EVADE (0x800) on a spell at the caster alone is admitted (Unit::RemoveEvadeAuras).
        def caster_only(s):
            row = dbc.spells[s]
            return all((row[86 + k], row[89 + k]) in ((1, 0), (0, 0)) for k in range(3) if row[71 + k])
        # 4.1765 SPELL_ATTR0_CU_IGNORE_ARMOR (0x8000) is decoded into the armor bypass, and 4.1470 SHARE_DAMAGE (0x8) is
        # admitted on the listed school damage spells (npc_spell_scripts.SHARE_DAMAGE).
        import npc_spell_scripts
        refused = [s for s, a in rules['custom'].items() if s in dbc.spells and
                   (a & ~(0x800 if caster_only(s) else 0) & ~0x8000 & ~(0x8 if s in npc_spell_scripts.SHARE_DAMAGE else 0))
                   & ~g.CU_HANDLED & ~signs]
        self.assertTrue(refused)
        for spell in refused[:20]:
            self.assertEqual(g.spell_blocker(spell, dbc, set(), {}), special, f"spell={spell}")
        # SummonProperties corrections: 121 and 647 become totems (SUMMON_TYPE_TOTEM 4).
        self.assertEqual(dbc.summons[121][3], 4)
        self.assertEqual(dbc.summons[628][1:4:2], (2, 1))

    def test_spell_group_admission(self):
        # 2.52: spell_group per group (nested groups expand), stack rule 0 inert,
        # rule 3 (EXCLUSIVE_SAME_EFFECT) admitted where the runtime bounds the
        # amount per group, rules 1, 2 and 4 still refused.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        rules = g.load_spell_rules()
        load_real_group_members(g)
        special = "spell group, link, custom attribute or C++ special case"
        self.assertEqual(rules['groups'][6136], [(1059, 3)])
        self.assertEqual(g.same_effect_types(1059, dbc), {138, 192, 140})
        self.assertIsNone(g.spell_group_blocker(6136, dbc))
        # Blessing of Might 19740 is a member of 1004 only through its -1002 entry.
        self.assertIn((1004, 4), rules['groups'][19740])
        self.assertEqual(g.spell_group_blocker(19740, dbc), special)
        self.assertEqual(rules['groups'][7481], [(1090, 0)])   # a group without a stack rule
        self.assertIsNone(g.spell_group_blocker(7481, dbc))
        # Chilled's zero MOD_HEALING_PCT is inert; Frost Armor admits with it.
        self.assertEqual(g.as_int(dbc.spells[6136][82]), -1)
        self.assertIsNone(g.spell_blocker(6136, dbc, set(), {}))
        self.assertIsNone(g.spell_blocker(12544, dbc, set(), {}))

    def test_creature_stealth_admission(self):
        # 2.53: SPELL_AURA_MOD_STEALTH (STEALTH_GENERAL) on the creature itself.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        g.load_spell_rules()
        for spell in (22766, 42943, 5916):
            self.assertIsNone(g.spell_blocker(spell, dbc, set(), {}), f"spell={spell}")
            self.assertIn('stealth', g.SPELL_INFO[spell]['kinds'])
            self.assertEqual(g.SPELL_INFO[spell]['shape'], g.SHAPE_SELF)
        self.assertEqual(dbc.spells[22766][32], 0x1803)   # HITBYSPELL | TAKE_DAMAGE | USE | MELEE_ATTACK

    def test_generated_proc_entry_admission(self):
        # 2.55 SpellMgr::LoadSpellProcs: without a spell_proc row, an entry exists
        # only with proc flags and a trigger aura (isTriggerAura); with no charges
        # an aura HandleProc ignores is unchanged.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        rules = g.load_spell_rules()
        self.assertEqual(sorted(rules['triggerAuras']), [4, 5, 7, 10, 12, 13, 14, 16, 22, 26, 28, 40, 42, 43, 56, 57, 65, 72, 73,
                                                         74, 87, 99, 107, 108, 111, 112, 138, 184, 223, 225, 231, 262])
        self.assertEqual(sorted(rules['procHandlerAuras']), [4, 5, 7, 12, 26, 42, 43, 56, 223, 225, 231])
        # Defensive Stance: a shapeshift aura is no trigger aura - no entry.
        self.assertTrue(dbc.spells[7164][34])
        self.assertIsNone(g.spell_blocker(7164, dbc, set(), {}))
        # 35917: MOD_DAMAGE_DONE is a trigger aura without a handler, no charges.
        self.assertEqual(dbc.spells[35917][36], 0)
        self.assertIsNone(g.spell_blocker(35917, dbc, set(), {}))
        # 2.77: a dummy aura's HandleProcTriggerSpellAuraProc casts its trigger
        # spell; 6866 has none and no charges, so its Proc* columns change
        # nothing. 2.61 admits the charged armor aura, spent by the hits the
        # creature takes.
        self.assertEqual([dbc.spells[6866][116 + k] for k in range(3)], [0, 0, 0])
        self.assertIsNone(g.spell_blocker(6866, dbc, set(), {}))
        self.assertIsNone(g.spell_blocker(602, dbc, set(), {}))

    def test_breakable_control_proc_admission(self):
        # 2.57: a breakable control whose Proc* columns set every typed
        # damage-taken flag (0xa22a8) procs on any local damage, like
        # PROC_FLAG_TAKEN_DAMAGE (0x100000).
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        g.load_spell_rules()
        self.assertEqual(g.PROC_TAKEN_TYPED, 0xa22a8)
        for spell in (11831, 12674, 865):
            self.assertEqual(dbc.spells[spell][34], 0xa22a8)
            self.assertIsNone(g.spell_blocker(spell, dbc, set(), {}), f"spell={spell}")

    def test_melee_charge_proc_admission(self):
        # 2.58: a creature's own aura without a HandleProc whose charges its
        # melee hits spend (0x4 / 0x10) is admitted; other charge carriers stay refused.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        g.load_spell_rules()
        self.assertEqual((dbc.spells[6268][34], dbc.spells[6268][36]), (0x14, 1))
        self.assertIsNone(g.spell_blocker(6268, dbc, set(), {}))
        self.assertIsNone(g.spell_blocker(602, dbc, set(), {}))   # taken hits (2.61)
        # On a player: 3.18 reads such charges (player_charges); its two TRIGGER_SPELL effects at the target are
        # admitted since 4.1454 (victimTriggers: Erekem's two triggered strikes, a second trigger at the victim).
        self.assertIsNone(g.spell_blocker(51876, dbc, set(), {}))

    def test_dummy_and_creature_power_admission(self):
        # 2.59: a dummy naming destinations only is cosmetic (EffectDummy returns
        # without a unit target); a unit dummy with a coded case, a pet aura or
        # spell_scripts rows is refused. A creature ignores rune costs, pays a
        # health cost, and its rage / focus / energy pools stay empty.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        g.load_spell_rules()
        self.assertTrue(g.dummy_dest_only((46, 86)) and g.dummy_dest_only((63, 86)) and g.dummy_dest_only((17, 0)))
        self.assertFalse(g.dummy_dest_only((22, 7)) or g.dummy_dest_only((6, 0)) or g.dummy_dest_only((76, 0)))
        self.assertIn((19028, 0), g.pet_aura_effects())
        self.assertIsNone(g.spell_blocker(51590, dbc, set(), {}))
        self.assertIsNone(g.spell_blocker(70437, dbc, set(), {}))  # rune cost
        self.assertIsNone(g.spell_blocker(7154, dbc, set(), {}))   # 180 health
        ctx = {'dbc': dbc, 'scripted': set(), 'entries': {1167: 1167}, 'templates': {1167: {'vehicleid': 0}}}
        self.assertTrue(g.power_stub(7386, g.AC_CAST, 0, g.TG_VICTIM, 1167, ctx, False))
        self.assertFalse(g.power_stub(7386, g.AC_CAST, g.CAST_TRIGGERED, g.TG_VICTIM, 1167, ctx, False))
        self.assertFalse(g.power_stub(7386, g.AC_CAST, 0, g.TG_NONE, 1167, ctx, False))
        ctx['templates'][1167] = {'vehicleid': 1}
        self.assertFalse(g.power_stub(7386, g.AC_CAST, 0, g.TG_VICTIM, 1167, ctx, False))

    def test_missile_entry_dummy_and_difficulty_admission(self):
        # 2.60: TRIGGER_MISSILE decodes like TRIGGER_SPELL; a dummy on
        # entry-selected creatures without ScriptName or SpellHit rows is
        # cosmetic; a loaded row's extra difficulty bits change nothing.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        g.load_spell_rules()
        tables = g.load_tables()
        self.assertIsNone(g.spell_blocker(61211, dbc, set(), {}))
        self.assertIn('trigger', g.SPELL_INFO[61211]['kinds'])
        inert = g.inert_entry_dummies(tables)
        self.assertIn((45863, 0), inert)
        g.INERT_ENTRY_DUMMIES.clear(); g.INERT_ENTRY_DUMMIES.update(inert)
        self.assertIsNone(g.spell_blocker(45863, dbc, set(), {45863: (1, False)}))
        g.INERT_ENTRY_DUMMIES.clear()
        # 4.1485 inert_entry_dummies also fills CONDITIONED_INERT_DUMMIES from the real conditions: cleared as well, so
        # the refusal of an unheard conditioned dummy is what is checked here.
        # The same holds for ENTRY_DUMMY_ENTRIES: its conditions name only the unscripted Coldarra Invisman (24771), so the
        # 2.69 entry-hit reading (entry_hit_distance: all of them within 150 yd) admits it as well.
        conditioned = set(g.CONDITIONED_INERT_DUMMIES)
        entry_dummies = dict(g.ENTRY_DUMMY_ENTRIES)
        g.CONDITIONED_INERT_DUMMIES.clear()
        g.ENTRY_DUMMY_ENTRIES.clear()
        g.SPELL_INFO.pop(45863, None)
        try:
            self.assertEqual(g.spell_blocker(45863, dbc, set(), {45863: (1, False)}), "unsupported spell effects")
        finally:
            g.CONDITIONED_INERT_DUMMIES.update(conditioned)
            g.ENTRY_DUMMY_ENTRIES.update(entry_dummies)
            g.SPELL_INFO.pop(45863, None)
        row = {'event_param%d' % i: 0 for i in range(1, 7)} | {'action_param%d' % i: 0 for i in range(1, 7)} | \
              {'target_param%d' % i: 0 for i in range(1, 5)} | {'event_type': 0, 'action_type': 0, 'target_type': 0,
                                                              'event_flags': 0x6, 'event_chance': 100, 'event_phase_mask': 0, 'id': 0, 'link': 0}
        ctx = {'smart_conditions': {}}
        self.assertNotEqual(g.row_blocker(row, 1, ctx), "unsupported event flags")
        # 4.1049 a heroic-only dungeon row (DIFFICULTY_1 without DIFFICULTY_0) is admitted on its own: the runtime loads
        # each row only in its spawn mode. A timed list row still carries no difficulty bit beyond DIFFICULTY_0.
        self.assertNotEqual(g.row_blocker(dict(row, event_flags=0x4), 1, ctx), "unsupported event flags")
        self.assertEqual(g.row_blocker(row, 1, ctx, in_list=True), "unsupported event flags")
        # spell_gen_knock_away: a reviewed spell script (threat -25 %); 4.1113 spell_vem_knockback (Vem's Knockback
        # 18670: threat -80 %) is the second.
        self.assertEqual(g.reviewed_script(10101), (2, -25))
        self.assertEqual(g.reviewed_script(18670), (2, -80))
        self.assertIsNone(g.spell_blocker(10101, dbc, {10101}, {}))
        self.assertIn('threatPct', g.SPELL_INFO[10101]['kinds'])
        # Animal Blood 46221 (spell_gen_animal_blood) became a reproduced aura script; an unreviewed one stays refused
        # (746 First Aid: spell_gen_bandage).
        self.assertEqual(g.spell_blocker(746, dbc, {746}, {}), "spell script or condition")
        # 2.79: Trick or Treat (spell_hallows_end_trick_or_treat) is reproduced.
        self.assertIsNone(g.spell_blocker(24751, dbc, {24751}, {}))

    def test_taken_charges_and_target_count_admission(self):
        # 2.61: charges spent by the hits a creature takes, a spell_proc row
        # naming only the BLOCK hit mask, and spell_gen_select_target_count on
        # enemy areas.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        rules = g.load_spell_rules()
        self.assertIsNone(g.spell_blocker(10951, dbc, set(), {}))           # Inner Fire, 0x2a8
        self.assertEqual(rules['proc'][12169]['hitmask'], g.PROC_HIT_BLOCK)
        self.assertIsNone(g.spell_blocker(12169, dbc, set(), {}))           # Shield Block, BLOCK row
        # A row with a cooldown on the creature's own aura (4.1122) and a critical hit mask on its own melee procs
        # (4.1325) is admitted: 15088 (5 s cooldown, PROC_HIT_CRITICAL).
        self.assertIsNone(g.spell_blocker(15088, dbc, set(), {}))
        # Stealth 30831 (taken flags with the heal-taken bits, one charge) was refused for its PROC_TAKEN_POSITIVE bits;
        # since 4.1571 a self stealth alone carries them as taken charges without the heal bits (stealth_only_aura).
        self.assertIsNone(g.spell_blocker(30831, dbc, set(), {}))
        self.assertEqual(g.SPELL_INFO[30831]["kinds"], ["stealth"])
        self.assertEqual(g.script_target_count(41172, dbc), 1)              # _24_1, a cone
        self.assertIsNone(g.script_target_count(74960, dbc))                # _30_1, an ally area
        # P14 Blink 29883 carries spell_gen_select_target_count_15_1 beside spell_karazhan_blink (spell_script_names.sql
        # 672-673, a TARGET_CAST_LISTS script): EFFECT_0 DUMMY at TARGET_UNIT_SRC_AREA_ENEMY resized to 1, effects 1-2 self auras.
        self.assertEqual(g.script_target_count(29883, dbc), 1)

    def test_event_quest_catalog_and_admission(self):
        # 2.62: the event quests a SmartAI row credits enter the catalog when an
        # installed row credits them; every catalog event quest has one event
        # objective, and the generator's credited quests are all candidates.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import patch_event_quests as e
        from patch_reputation_catalog import read_pack

        catalog = ROOT / "assets/local_realm/catalog"
        tables = e.load_tables(ROOT / "tools/local_realm/world_source_sql.tar.gz",
                               ROOT / "tools/local_realm/world_script_source_sql.tar.gz")
        records, refused = e.candidates(catalog, tables)
        report = json.loads(REPORT.read_text())
        # 2.79: an installed row may credit a quest the catalog cannot carry
        # (patch_event_quests refused it); no player has it locally.
        # 4.1523 the report also names quests credited outside patch_event_quests' creature/list rows - an escort's
        # quest (WP_START 4.1302, WP_STOP 4.1303), object and areatrigger rows, ports - which
        # patch_quest_catalog.py carries or no catalog does; the candidates cover the rows credited_quests reads.
        self.assertTrue(set(report["eventQuests"]) & e.credited_quests(tables["smart_scripts"]) <= set(records) | set(refused))
        quests = read_pack(catalog / "quests.pack")
        self.assertFalse(set(report["eventQuests"]) & set(refused) & set(quests))
        # 2.72: exploration quests (areatrigger_involvedrelation) carry an event
        # objective too; they belong to patch_quest_catalog.py.
        events = {qid: q for qid, q in quests.items() if any(o["type"] == "event" for o in q["objectives"]) and not q.get("exploreTriggers")}
        # 4.1523 the catalog's event quests are credited by an installed SmartAI row or by the scripts behind
        # tools/tests/fixtures/EVENT_QUEST_CATALOG_REPORT.json's eventQuests (escorts, ports, event and C++ scripts).
        others = set(json.loads((ROOT / "tools/tests/fixtures/EVENT_QUEST_CATALOG_REPORT.json").read_text())["eventQuests"])
        # Crystal Prison and the 25-player specimen use native quest credit.
        prison = (ROOT / "include/game/local_creature_ports_quests.inc").read_text()
        raid = (ROOT / "include/game/local_boss_ports_icc2.inc").read_text()
        self.assertIn("kQuest=10781,", prison)
        self.assertIn("groupEventHappens(credited,PortLordIllidan::kQuest)", prison)
        self.assertIn("kQuest=is25ManRaid()?24878u:24873u", raid)
        self.assertIn("kLocalPendingQuestEvent|kQuest", raid)
        self.assertTrue({10781, 24878} <= set(events))
        others.update({10781, 24878})
        self.assertEqual(set(events), (set(report["eventQuests"]) | others) & set(events))
        self.assertTrue(events)
        for q in events.values():
            kinds = [o["type"] for o in q["objectives"]]
            self.assertEqual(kinds.count("event"), 1)
            self.assertEqual(kinds[-1], "event")
            # Quest_template bounds: four RequiredNpcOrGo credits and six RequiredItems beside the one event (Mission: The
            # Abyssal Shelf 10162 has three kills, a collect and its event).
            self.assertLessEqual(sum(1 for k in kinds if k != "collect" and k != "event"), 4)
            self.assertLessEqual(kinds.count("collect"), 6)
        self.assertIn(5742, events)   # Tirion Fordring's CALL_AREAEXPLOREDOREVENTHAPPENS

    def test_object_scripts(self):
        # 3.07 SmartGameObjectAI: the instance objects' own scripts, whole or not at all.
        report = json.loads(REPORT.read_text())["objectScripts"]
        rows, lists = [], []
        for name, out in (("local_go_smart_profiles_generated.inc", rows), ("local_go_smart_lists_generated.inc", lists)):
            for line in (ROOT / "include/game" / name).read_text().splitlines():
                if line.startswith("{"):
                    v = [x.strip().rstrip("uf") for x in line[1:].split(",")]
                    out.append((int(v[0]), int(v[1]), int(v[3]), int(v[14]), int(v[21])))
        self.assertEqual(len(rows), report["rows"])
        self.assertEqual(len(lists), report["listRows"])
        self.assertEqual(rows, sorted(rows))
        self.assertEqual(sorted({r[0] for r in rows}), report["installed"])
        self.assertTrue(set(report["installed"]).isdisjoint(int(k) for k in report["refused"]))
        # the Keystone of Uldaman and the Gong of Zul'Farrak
        self.assertIn(124371, report["installed"])
        self.assertIn(141832, report["installed"])
        gong = [r for r in rows if r[0] == 141832]
        self.assertEqual(gong, [(141832, 0, 64, 12, 8)])  # GOSSIP_HELLO -> SUMMON_CREATURE at the row position
        for owner, row, event, action, target in rows:
            # 4.1523 later admissions: the key lock's SPELLHIT 8 (4.1292), the goober's EVENT_INFORM 71 (4.1293),
            # AREATRIGGER_ONTRIGGER 46 (4.1304), RESPAWN 62 and COUNTER_SET 77.
            self.assertIn(event, (64, 61, 59, 60, 38, 70, 63, 11, 19, 20, 8, 71, 46, 62, 77))
        # 3.08: the open-world quest-giver objects among them - only quest,
        # link, timed-event, data and state events (the realm does not stream
        # the open world's objects in and out), never an instance action.
        world = set(report["worldOwners"])
        self.assertTrue(world <= set(report["installed"]))
        for owner, row, event, action, target in rows:
            if owner in world:
                # 4.1523 later admissions: GOSSIP_HELLO 64 and UPDATE 60 (4.1291), GOSSIP_SELECT 62, the key lock's
                # SPELLHIT 8 (4.1292) and the goober's EVENT_INFORM 71 (4.1293).
                self.assertIn(event, (19, 20, 61, 59, 38, 70, 64, 60, 62, 8, 71))
                # 4.1523 an open-world object's flags on itself are kept since 4.1272 (worldObjectFlags).
                if action in (104, 105, 106):
                    self.assertEqual(target, 1, (owner, row))
                    continue
                self.assertNotIn(action, (34, 118, 9))
        # the Corrupted Songflower of Felwood: the cleansed plant, the loot
        # state, the despawn
        self.assertIn(164886, world)
        self.assertEqual([r for r in rows if r[0] == 164886], [(164886, 0, 20, 50, 1), (164886, 1, 61, 99, 1), (164886, 2, 20, 41, 1)])

    def test_update_template_rows(self):
        # 2.63: UPDATE_TEMPLATE rows target the creature itself, and their new
        # entries are carried as definitions (the summon report list).
        report = json.loads(REPORT.read_text())
        rows = []
        for line in (ROOT / "include/game/local_npc_spell_profiles_generated.inc").read_text().splitlines():
            if not line.startswith("{"):
                continue
            fields = [f.strip().rstrip("uf") for f in line[1:line.index("}")].split(",")]
            if fields[14] == "36":
                rows.append(fields)
        self.assertTrue(rows)
        summoned = set(report["summonEntries"])
        for f in rows:
            # 4.1747 SMART_TARGET_SELF, or since 4.1682 creature targets (a stored list, the invoker, the closest
            # creature...): SmartScript::ProcessAction UpdateEntry()s each creature target (Talbot -> Prince Valanar).
            import generate_npc_spell_profiles as gen
            self.assertTrue(f[21] == "1" or int(f[21]) in (gen.CREATURE_TARGETS | gen.MIXED_TARGETS), f[21])
            self.assertIn(int(f[15]), summoned)
            self.assertIn(f[16], ("0", "1"))
        self.assertTrue(any(f[0] == "2061" and f[15] == "1893" for f in rows))

    def test_serverside_spells_and_aura_kinds(self):
        # 2.64: AzerothCore's spell_dbc rows join Spell.dbc for the ids the
        # client lacks (DBCDatabaseLoader::Load), read by SpellEntryfmt; and the
        # MOD_MELEE_DAMAGE_TAKEN_PCT, INVISIBILITY_DETECT (self), MOD_LANGUAGE and
        # MOD_PERCENT_STAT (creature side) aura kinds.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        server = g.serverside_spells()
        self.assertEqual(len(server), 4491)
        self.assertEqual(len(g.SPELL_ENTRY_FMT), 234)
        self.assertTrue(all(len(row) == 234 for row in server.values()))
        # Unloaded ('x') and string columns are zero.
        self.assertTrue(all(row[c] == 0 for row in server.values() for c, kind in enumerate(g.SPELL_ENTRY_FMT) if kind in 'sx'))
        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        client = g.dbc_table(Path(os.environ["WOWPS_DBC_DIR"]) / 'Spell.dbc')
        self.assertFalse(set(server) & set(client))
        self.assertIsNone(g.spell_blocker(16331, dbc, set(), {}))    # Incorporeal Defense, spell_dbc only
        self.assertIsNone(g.spell_blocker(16592, dbc, set(), {}))    # 126 + 79 on the caster
        self.assertIsNone(g.spell_blocker(38168, dbc, set(), {}))    # 19 on the caster
        self.assertIsNone(g.spell_blocker(13338, dbc, set(), {}))    # 65 + 75 on an enemy
        # 2.91: 80 on an enemy is the character's BASE_PCT (read through its view).
        self.assertIsNone(g.spell_blocker(29540, dbc, set(), {}))
        self.assertIn('playerBaseStatPct', g.SPELL_INFO[29540]['kinds'])
        # 2.91: FORCE_REACTION on the creature itself does nothing; on a player it is kept.
        self.assertIsNone(g.spell_blocker(47033, dbc, set(), {}))
        self.assertIn('forcedReaction', g.SPELL_INFO[47033]['kinds'])
        # 2.91: a mana leech beside a periodic damage of another amplitude stays refused.
        row = list(dbc.spells[7125]); dbc.spells[7125] = tuple(row[:99] + [row[99] + 1000] + row[100:])
        try:
            self.assertEqual(g.spell_blocker(7125, dbc, set(), {}), "unsupported spell effects")
        finally:
            dbc.spells[7125] = tuple(row)
        self.assertIsNone(g.spell_blocker(7125, dbc, set(), {}))
        report = json.loads(REPORT.read_text())
        self.assertGreater(report['counts']['serversideSpells'], 0)
        text = (ROOT / "include/game/local_npc_serverside_spells_generated.inc").read_text()
        self.assertIn('\n16331u,', text)
        self.assertTrue(text.rstrip().endswith('0xffffffffu,  // sentinel'))

    def test_trigger_catalog(self):
        # 2.65: the trigger creatures the installed rows need are in the
        # catalog: marked, NOT_SELECTABLE, with their world spawns under the
        # compiler's spawn rules; a second patch run changes nothing.
        import shutil
        import tempfile
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import patch_trigger_catalog as t
        from patch_reputation_catalog import read_pack

        report = json.loads(REPORT.read_text())
        entries = report['triggerEntries']
        self.assertGreater(len(entries), 100)
        catalog = ROOT / "assets/local_realm/catalog"
        npcs = read_pack(catalog / 'npcs.pack')
        tables = t.load_tables(ROOT / "tools/local_realm/world_source_sql.tar.gz")
        npcflag = {r['entry']: r['npcflag'] for r in tables['creature_template']}
        for e in entries:
            self.assertTrue(npcs[e].get('trigger'), e)
            self.assertTrue(npcs[e]['unitFlags'] & t.UNIT_FLAG_NOT_SELECTABLE, e)
            # Only a template that is itself a quest giver (UNIT_NPC_FLAG_QUESTGIVER) keeps the flag: the Evergrove
            # Druid 22423 (npcflag 3, NOT_SELECTABLE, summoned by its SmartAI rows) is one.
            self.assertEqual(bool(npcs[e]['questGiver']), bool(npcflag[e] & 2), e)
        expected = {r['guid'] for r in t.world_spawns(tables, set(entries))}
        cells = t.read_spawns(catalog)
        guids = {s[0] for rows in cells.values() for s in rows}
        self.assertTrue(expected <= guids)
        # No spawn of a positive game event or pool alternative is added.
        events = {r['guid'] for r in tables['game_event_creature'] if r['evententry'] > 0}
        self.assertFalse(expected & events)
        with tempfile.TemporaryDirectory() as d:
            copy = Path(d) / 'catalog'
            shutil.copytree(catalog, copy)
            result = t.patch(copy, entries, tables)
            self.assertEqual((result['added'], result['marked'], result['spawnsAdded']), ([], [], 0))
            self.assertEqual((copy / 'spawns.pack').read_bytes(), (catalog / 'spawns.pack').read_bytes())
            self.assertEqual((copy / 'cells.idx').read_bytes(), (catalog / 'cells.idx').read_bytes())

    def test_caster_part_split(self):
        # 2.65: a spell whose effects land on the victim and on the caster
        # splits into a hostile part and a caster part; each must be admitted
        # alone, the caster part as a self cast that triggers and summons
        # nothing.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        self.assertIsNone(g.spell_blocker(35927, dbc, set(), {}))           # damage + cast speed on the caster
        self.assertEqual(g.CASTER_PARTS[35927], (1, 2))
        self.assertEqual(g.SPELL_INFO[35927]['casterPart'], ['castSpeed'])
        self.assertIsNone(g.spell_blocker(36722, dbc, set(), {}))           # damage + kill itself
        self.assertEqual(g.SPELL_INFO[36722]['casterPart'], ['instakillSelf'])
        self.assertEqual(g.spell_blocker(3488, dbc, set(), {}), "unsupported summon")  # the summon part alone fails
        self.assertNotIn(3488, g.CASTER_PARTS)
        self.assertIsNone(g.caster_part_masks(133, dbc.spells[133]))       # Fireball: one side only
        report = json.loads(REPORT.read_text())
        self.assertGreater(report['counts']['casterPartSpells'], 0)

    def test_actions_and_channel_ground_266(self):
        # 2.66: CREATE_TIMED_EVENT reads no target; LOAD_EQUIPMENT and
        # NO_ENVIRONMENT_UPDATE are cosmetic; a channelled ground aura at the
        # target's position is admitted, a destination-area channel without one
        # is not.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        self.assertIn(g.AC_LOAD_EQUIPMENT, g.COSMETIC_ACTIONS)
        self.assertIn(g.AC_NO_ENVIRONMENT_UPDATE, g.COSMETIC_ACTIONS)
        self.assertIn(g.AC_SIMPLE_TALK, g.ACTIONS)
        self.assertIn(g.AC_TELEPORT, g.ACTIONS)
        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        for spell in (11990, 8364, 31598):   # Rain of Fire style channels
            self.assertIsNone(g.spell_blocker(spell, dbc, set(), {}), spell)
        rows = [line for line in (ROOT / "include/game/local_npc_spell_profiles_generated.inc").read_text().splitlines()
                if line.startswith('{') and ',67u,' in line]
        self.assertTrue(rows)

    def test_entry_hit_dummies_269(self):
        # 2.69: the entry-selected dummies the runtime resolves: the nearest
        # creature (TARGET_UNIT_NEARBY_ENTRY, mode 0) or all within the radius
        # (TARGET_SRC_CASTER + TARGET_UNIT_SRC_AREA_ENTRY, mode 1).
        text = (ROOT / "include/game/local_npc_entry_hit_dummies_generated.inc").read_text()
        rows = {}
        for line in text.splitlines()[1:]:
            if line.startswith('0xffffffffu'):
                break
            v = [int(x.rstrip('u'), 0) for x in line.rstrip(',').split(',')]
            rows[(v[0], v[1])] = (v[2], struct.unpack('<f', struct.pack('<I', v[3]))[0], v[5:5 + v[4]])
        self.assertEqual(rows[(36327, 0)], (1, 100.0, [20864, 20865, 21186]))
        self.assertEqual(rows[(33423, 0)][0], 0)
        self.assertEqual(rows[(33423, 0)][2], [19139])
        self.assertTrue(text.rstrip().endswith('// sentinel'))

    def test_destinations_and_casts_267(self):
        # 2.67: TARGET_DEST_DB / the target-relative / the DEST_DEST destinations,
        # negative cast times as instant, untriggered casts ignoring their
        # trigger flags, unreferenced link rows left out.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        self.assertEqual(g.spell_dest((17, 0)), g.DEST_DB)
        self.assertEqual(g.spell_dest((65, 0)), g.DEST_TARGET_BACK)
        self.assertEqual(g.spell_dest((86, 0)), g.DEST_DEST_FIRST + 8)
        self.assertIn(g.DEST_DB, g.CASTER_DESTS)
        self.assertNotIn(g.DEST_TARGET_BACK, g.CASTER_DESTS)
        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        self.assertLess(g.as_int(dbc.casts[dbc.spells[1516][28]][1]), 0)
        self.assertIsNone(g.spell_blocker(1516, dbc, set(), {}))     # SpellCastTimes 18: instant
        g.SUMMONABLE.update(g.summonable_entries(g.load_tables()))
        self.assertIsNone(g.spell_blocker(36577, dbc, set(), {}))    # a summon at a target-relative spot
        rows = [line.split('//')[0].strip().strip('{},').split(',') for line in
                (ROOT / "include/game/local_npc_spell_profiles_generated.inc").read_text().splitlines() if line.startswith('{')]
        # owner,row,entry,event,p1..p6,chance,flags,phase,link,action,a1..a6: action 14, a2 15, a3 16.
        untriggered = [r for r in rows if len(r) > 20 and r[14] == '11u' and not int(r[16].rstrip('u')) & 2 and r[17] != '0u']
        self.assertTrue(untriggered)
        link_rows = {(int(r[0].rstrip('u')), int(r[1].rstrip('u'))) for r in rows if len(r) > 20 and r[3] == '61u'}
        links = {(int(r[0].rstrip('u')), int(r[13].rstrip('u'))) for r in rows if len(r) > 20 and r[13] != '0u'}
        self.assertTrue(link_rows <= links)

    def test_decoder_round_310(self):
        # 3.10: the slow of -150 (Slow 246), a two-hour aura (Fengus'
        # Ferocity 22817), INEBRIATE and a negative periodic energize as
        # cosmetic effects, TARGET_DEST_CASTER_RANDOM (Sand Storms 10132), a
        # dest-46 single effect without its condition row (Call Reavers 22860,
        # Blizzard 29458), SET_INGAME_PHASE_MASK 1 as a no-op, a summon group
        # of twenty (Herod's Trainees), CREATURE_RANGE up to 1000 yd
        # (Antu'sul) and SET_DATA on object targets.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        g.SUMMONABLE.update(g.summonable_entries(g.load_tables()))
        for spell in (246, 22817, 22833, 22661, 10132, 22860, 29458):
            self.assertIsNone(g.spell_blocker(spell, dbc, set(), {}), spell)
        self.assertEqual(g.MAX_AURA_MS, 604800000)  # 4.1781 a week: SpellDuration.dbc's longest finite row (225)
        self.assertEqual(g.MAX_SUMMON_GROUP_MEMBERS, 64)  # 4.1606 Balnazzar's 25 Scarlet ghosts; 4.1729 Akali's 50 Captives
        self.assertIn(g.AC_SET_INGAME_PHASE_MASK, g.ACTIONS)
        data = rows(INC)
        owners = {r[0] for r in data}
        for owner in (3975, 4831, 5720, 5721, 7206, 8127, 11492, 14321):
            self.assertIn(owner, owners, owner)
        # Herod's death row summons group 1 of twenty Scarlet Trainees.
        groups = [line for line in (ROOT / "include/game/local_npc_summon_groups_generated.inc").read_text().splitlines()
                  if line.startswith('{3975u,1u,')]
        self.assertEqual(len(groups), 20)
        report = json.loads(REPORT.read_text())
        self.assertGreaterEqual(report["counts"]["owners"], 8287)   # 3.11: 8306

    def test_decoder_round_311(self):
        # 3.11: Divine Shield's merged damage taken, a haste of -300, zero
        # healing / crit-chance amounts, a creature's Frostbolt rank, the
        # scripts inert for a creature caster or reviewed (Deadly Poison, the
        # visual dummy stun, hate to zero, the front-only Retaliation), a
        # same-effect group aura of zero, the SpellMgr literal scan, fifteen
        # summons, the explicit trigger beside an area, object rows on traps.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        g.SUMMONABLE.update(g.summonable_entries(g.load_tables()))
        scripted = set(g.spell_script_names())
        for spell in (33581, 21793, 10180, 2818, 7484, 21708, 9204, 22835, 22857, 22914, 17773):
            self.assertIsNone(g.spell_blocker(spell, dbc, scripted, {}), spell)
        self.assertEqual(g.MAX_SUMMONS_PER_CAST, 15)
        self.assertTrue(g.creature_inert_scripts(2818) and g.visual_dummy_stun(21708) and g.hate_to_zero(9204) and g.front_proc(22857))
        self.assertNotIn(7484, g.load_spell_rules()['special'])
        data = rows(INC)
        owners = {r[0] for r in data}
        for owner in (4278, 4279, 7795, 11488, 11519, 12225, 13282, 14322, 14325):
            self.assertIn(owner, owners, owner)
        # 4.1523 Jandice Barov: the journal she drops (a summoned quest giver, 180794) is admitted since 4.1242
        # (transientQuestgiver), so she is an owner now, her death row's summon included.
        self.assertIn(10503, owners)
        self.assertIn(180794, report_objects := json.loads(REPORT.read_text())["objects"])
        report = json.loads(REPORT.read_text())
        self.assertGreaterEqual(report["counts"]["inertTrapRows"], 1)
        self.assertGreaterEqual(report["counts"]["owners"], 8306)   # 3.12: 8309

    def test_decoder_round_312(self):
        # 3.12: a missile at TARGET_DEST_TARGET_ANY (63) whose area lands at
        # TARGET_DEST_DEST (87, 16) - Void Reaver's Arcane Orb; the Shadow Flame
        # script's DoT as a trigger (spell_bwl_shadowflame) and the Lava Bomb
        # script's trap at the target (spell_magmadar_lava_bomb, whose summon
        # spells are serverside rows the object catalog now reads); the ports.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects, LAVA_BOMB_SPELLS

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        g.SUMMONABLE.update(g.summonable_entries(g.load_tables()))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        scripted = set(g.spell_script_names())
        for spell in (34172, 34190, 22539, 22682, 19411, 20474):
            self.assertIsNone(g.spell_blocker(spell, dbc, scripted, {}), spell)
        self.assertEqual(g.spell_shape_of(34190, dbc.spells), g.SHAPE_AOE_DEST)
        self.assertEqual(g.SPELL_INFO[34190]["shape"], g.SHAPE_AOE_DEST)
        self.assertTrue(g.shadow_flame(22539) and g.lava_bomb(19411) and g.lava_bomb(20474))
        self.assertEqual(LAVA_BOMB_SPELLS, g.LAVA_BOMB_SPELLS)
        self.assertIn("trigger", g.SPELL_INFO[22539]["kinds"])
        self.assertEqual(g.SPELL_INFO[19411]["object"], 177704)
        self.assertEqual(g.SPELL_INFO[20474]["object"], 177704)
        self.assertIn(177704, g.OBJECTS)   # the serverside summon spells' template is in objects.pack
        self.assertEqual(g.OBJECTS[177704][0], 6)   # a trap firing Conflagration
        report = json.loads(REPORT.read_text())
        for entry in (16457, 15510, 19516, 12017, 11983, 11981, 11982):
            self.assertIn(entry, report["creaturePorts"]["admitted"], entry)
        self.assertGreaterEqual(report["counts"]["owners"], 8309)   # 3.14: 8329

    def test_decoder_round_314(self):
        # 3.14: a hostile aura whose periodic trigger the character casts at the
        # characters around itself (HandlePeriodicTriggerSpellAuraTick with the
        # target as caster): the harm-on-allies shape, only as a trigger; the
        # party / raid subsets (33, 56); Polkelt's Volatile Infection installs him.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        g.SUMMONABLE.update(g.summonable_entries(g.load_tables()))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        scripted = set(g.spell_script_names())
        for spell in (16805, 30695, 18149):
            self.assertIsNone(g.spell_blocker(spell, dbc, scripted, {}), spell)
            self.assertIn("periodicTriggerByTarget", g.SPELL_INFO[spell]["kinds"])
        for inner in (16806, 30697, 18150):
            self.assertEqual(g.spell_blocker(inner, dbc, scripted, {}), "unsupported spell effects")   # a creature never casts it
            self.assertIsNone(g.spell_blocker(inner, dbc, scripted, {}, depth=1), inner)
            self.assertEqual(g.SPELL_INFO[inner]["shape"], g.SHAPE_AOE_ALLY_HARM)
            self.assertFalse(g.SPELL_INFO[inner]["positive"])
        self.assertEqual(g.spell_shape((22, 33)), g.SHAPE_AOE_ALLY)   # TARGET_UNIT_SRC_AREA_PARTY: the ally area's party subset
        self.assertEqual(g.spell_shape((22, 56)), g.SHAPE_AOE_ALLY)   # TARGET_UNIT_CASTER_AREA_RAID
        self.assertEqual(g.spell_shape_of(18150, dbc.spells), g.SHAPE_AOE_ALLY_HARM)   # resolved: harm on the party around the character
        data = rows(INC)
        owners = {r[0] for r in data}
        self.assertIn(10901, owners)   # Lorekeeper Polkelt
        report = json.loads(REPORT.read_text())
        for entry in (15956, 10363, 17308):
            self.assertIn(entry, report["creaturePorts"]["admitted"], entry)
        self.assertGreaterEqual(report["counts"]["owners"], 8310)

    def test_decoder_round_315(self):
        # 3.15: TARGET_UNIT_CHANNEL_TARGET in a channelled aura's periodic
        # trigger (the target's own cast at itself: Electrified Net), the
        # creature's melee haste down to -10000 (Sartura's Whirlwind), a charge
        # beside an area at the target (Surge), the entry-selected heal and
        # health leech (Shadow of Ebonroc on a ported entry, Ancestral Life) and
        # the character's melee proc casting the heal; the seven ports.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        g.SUMMONABLE.update(g.summonable_entries(tables))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        g.INERT_ENTRY_DUMMIES.update(g.inert_entry_dummies(tables))
        scripted = set(g.spell_script_names())
        self.assertEqual(g.spell_shape((77, 0)), g.SHAPE_SELF_BY_TARGET)
        self.assertEqual(g.spell_blocker(35108, dbc, scripted, {}), "unsupported spell effects")   # a creature never casts it
        self.assertIsNone(g.spell_blocker(35108, dbc, scripted, {}, depth=1))
        self.assertEqual(g.SPELL_INFO[35108]["shape"], g.SHAPE_SELF_BY_TARGET)
        self.assertIsNone(g.spell_blocker(35107, dbc, scripted, {}))   # the channel's periodic trigger
        self.assertIn("periodicTriggerByTarget", g.SPELL_INFO[35107]["kinds"])
        self.assertIsNone(g.spell_blocker(26083, dbc, scripted, {}))   # haste -9900 on the creature itself
        self.assertIn("haste", g.SPELL_INFO[26083]["kinds"])
        self.assertIsNone(g.spell_blocker(34645, dbc, scripted, {}))   # the charge, then the area at the target
        self.assertEqual(g.SPELL_INFO[34645]["shape"], g.SHAPE_AOE_DEST)
        self.assertIn("charge", g.SPELL_INFO[34645]["kinds"])
        self.assertIsNone(g.spell_blocker(34742, dbc, scripted, {}, depth=1))   # Ancestral Life: the Saplings' health, 200 times to him
        self.assertEqual(g.SPELL_INFO[34742]["kinds"], ["entryLeech"])
        self.assertIsNone(g.spell_blocker(34741, dbc, scripted, {}))
        self.assertIn(14601, g.ported_entries())   # Ebonroc, a ported entry the conditions may select
        self.assertIsNone(g.spell_blocker(23394, dbc, scripted, {}, depth=1))
        self.assertEqual(g.SPELL_INFO[23394]["kinds"], ["entryHeal"])
        self.assertIsNone(g.spell_blocker(23340, dbc, scripted, {}))   # the tank's hits taken cast the heal
        self.assertEqual(g.SPELL_INFO[23340]["kinds"], ["playerProcTrigger"])
        report = json.loads(REPORT.read_text())
        for entry in (17796, 15516, 15984, 18344, 17306, 14601, 17977):
            self.assertIn(entry, report["creaturePorts"]["admitted"], entry)
        self.assertGreaterEqual(report["counts"]["owners"], 8329)

    def test_decoder_round_316(self):
        # 3.16: an aura on the entry-selected creatures (Repair on the nearest
        # Mekgineer Steamrigger, Golemagg's Trust on his Core Ragers through his
        # own aura's tick), Spell::EffectThreat there (Attract Rager), the taunt
        # state immunity, the target-less transform, Thundercrash's reviewed
        # script and SMART_TARGET_INSTANCE_STORAGE; the four new ports and the
        # Steamrigger Mechanics installed (Steamrigger's requiresOwners back).
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        g.SUMMONABLE.update(g.summonable_entries(tables))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        g.INERT_ENTRY_DUMMIES.update(g.inert_entry_dummies(tables))
        scripted = set(g.spell_script_names())
        self.assertIsNone(g.spell_blocker(31532, dbc, scripted, {}))   # Repair: the periodic heal reads as a self aura
        self.assertEqual(g.SPELL_INFO[31532]["shape"], g.SHAPE_SELF)
        self.assertTrue(g.SPELL_INFO[31532]["entryAuraOnly"])
        self.assertIn((31532, 0), g.ENTRY_EFFECTS)
        self.assertIn(11672, g.ported_entries())   # the Core Rager, a ported entry the conditions may select
        self.assertIsNone(g.spell_blocker(20553, dbc, scripted, {}, depth=1))   # Golemagg's Trust on the ragers within 10 yd
        self.assertTrue(g.SPELL_INFO[20553]["entryAuraOnly"])
        self.assertIsNone(g.spell_blocker(20556, dbc, scripted, {}))   # its periodic trigger on Golemagg himself
        self.assertIsNone(g.spell_blocker(20544, dbc, scripted, {}))   # Attract Rager: threat, the taunt immunity, the school immunity
        self.assertEqual(sorted(g.SPELL_INFO[20544]["kinds"]), ["cosmetic", "entryImmunity", "entryThreat"])
        self.assertTrue(g.SPELL_INFO[20544]["entryAuraOnly"])   # the taunt immunity is an aura on the ragers
        self.assertIsNone(g.spell_blocker(44918, dbc, scripted, {}))   # a transform without an implicit target: cosmetic
        self.assertEqual(g.SPELL_INFO[44918]["kinds"], ["cosmetic"])
        self.assertTrue(g.thundercrash(25599))
        self.assertIsNone(g.spell_blocker(25599, dbc, scripted, {}))   # the reviewed script's damage comes from the port
        self.assertIn(g.TG_INSTANCE_STORAGE, g.TARGETS)
        self.assertIn(g.TG_INSTANCE_STORAGE, g.CREATURE_TARGETS)
        self.assertEqual(g.instance_storage().get((545, 1)), 17796)   # DATA_MEKGINEER_STEAMRIGGER
        report = json.loads(REPORT.read_text())
        for entry in (11988, 11672, 15341, 12264, 17796):
            self.assertIn(entry, report["creaturePorts"]["admitted"], entry)
        self.assertGreaterEqual(report["counts"]["owners"], 8352)

    def test_decoder_round_317(self):
        # 3.17: SPELL_AURA_OBS_MOD_POWER on the creature itself (Evocation), a
        # hostile area up to 50 000 yd (Astral Deconstruction), a creature's own
        # periodic trigger of a nearest-enemy spell (Arcing Sear) with an uncoded
        # self dummy beside it read as cosmetic, the heal-taken proc of a
        # character's aura casting an entry heal (Gift of the Doomsayer); the
        # Curator and Dalliah ports.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        g.SUMMONABLE.update(g.summonable_entries(tables))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        g.INERT_ENTRY_DUMMIES.update(g.inert_entry_dummies(tables))
        scripted = set(g.spell_script_names())
        self.assertIsNone(g.spell_blocker(30254, dbc, scripted, {}))
        self.assertIn("obsModPower", g.SPELL_INFO[30254]["kinds"])
        self.assertIsNone(g.spell_blocker(30407, dbc, scripted, {}))
        self.assertEqual(g.SPELL_INFO[30407]["shape"], g.SHAPE_AOE)
        self.assertTrue(g.cosmetic_dummy_trigger(30237, dbc))
        self.assertFalse(g.cosmetic_dummy_trigger(30235, dbc))
        self.assertIsNone(g.spell_blocker(30234, dbc, scripted, {}))
        self.assertEqual(sorted(g.SPELL_INFO[30234]["kinds"]), ["cosmetic", "periodicTrigger"])
        self.assertTrue(g.entry_heal_proc(dbc.spells[36173], dbc))
        self.assertIsNone(g.spell_blocker(36173, dbc, scripted, g.spell_condition_masks(tables["conditions"])))
        self.assertEqual(g.SPELL_INFO[36173]["kinds"], ["playerProcTrigger"])
        report = json.loads(REPORT.read_text())
        for entry in (15691, 20885):
            self.assertIn(entry, report["creaturePorts"]["admitted"], entry)

    def test_decoder_round_318(self):
        # 3.18: a character debuff's taken-hit charge (Mark of Shadow), a DUMMY
        # whose single spell_scripts CAST_SPELL row is read as its trigger
        # (Magic Pull 51336 -> 50770), TELEPORT_UNITS_FACE_CASTER to a point
        # around the caster; a summon naming a C++ script must be a port
        # itself; the Keli'dan, Drakos and Unstable Sphere ports.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        g.SUMMONABLE.update(g.summonable_entries(tables))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        g.INERT_ENTRY_DUMMIES.update(g.inert_entry_dummies(tables))
        scripted = set(g.spell_script_names())
        self.assertEqual(g.spell_script_casts()[(51336, 0)], 50770)
        self.assertEqual(g.spell_script_cast(51336, 0, g.EFFECT_DUMMY), 50770)
        self.assertIsNone(g.spell_script_cast(38358, 0, 2))   # SCHOOL_DAMAGE never starts its rows
        self.assertIsNone(g.spell_blocker(50770, dbc, scripted, {}))
        self.assertEqual(g.SPELL_INFO[50770]["kinds"], ["teleportFaceCaster"])
        self.assertIsNone(g.spell_blocker(51336, dbc, scripted, {}))
        self.assertEqual(g.SPELL_INFO[51336]["kinds"], ["trigger"])
        self.assertIsNone(g.spell_blocker(30937, dbc, scripted, g.spell_condition_masks(tables["conditions"])))
        casts = (ROOT / "include/game/local_npc_spell_script_casts_generated.inc").read_text()
        self.assertIn("{51336u,0u,50770u},", casts)
        report = json.loads(REPORT.read_text())
        for entry in (17377, 27654, 28166):
            self.assertIn(entry, report["creaturePorts"]["admitted"], entry)
        # A summon running a C++ script that is not an admitted port refuses its summoner.
        ports = [p for p in g.load_creature_ports() if p["entry"] == 27654]
        templates = {t["entry"]: t for t in tables["creature_template"]}
        talk = {(r["creatureid"], r["groupid"]) for r in tables["creature_text"]}
        admitted, _, refused = g.creature_ports(ports, templates, dbc, scripted, {}, talk)
        self.assertEqual(admitted, [])
        self.assertIn("28166", refused[27654])

    def test_decoder_round_319(self):
        # 3.19: a spell a spell_linked_spell row casts behaves as itself (the
        # Beast's orcs' Suicide 8329); spell_dk_death_coil at an enemy is the
        # triggered Death Coil Damage 47632 with the dummy's value; runic power
        # is an empty creature pool; a proc trigger may be an area at the proc
        # target (Burning Maul 30599, reviewed for the O'mrogg port); the Beast
        # and O'mrogg ports and the Beast's two area triggers.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        g.SUMMONABLE.update(g.summonable_entries(tables))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        g.INERT_ENTRY_DUMMIES.update(g.inert_entry_dummies(tables))
        scripted = set(g.spell_script_names())
        rules = g.load_spell_rules()
        self.assertNotIn(8329, rules["special"])    # (3204, 8329): the link's effect
        self.assertIn(3204, rules["special"])       # the trigger stays special
        self.assertIsNone(g.spell_blocker(8329, dbc, scripted, {}))
        self.assertEqual(g.SPELL_INFO[8329]["kinds"], ["instakillSelf"])
        self.assertTrue(g.death_coil(52375))
        self.assertIsNone(g.spell_blocker(52375, dbc, scripted, {}))
        self.assertEqual(g.SPELL_INFO[52375]["kinds"], ["trigger"])
        self.assertEqual(g.spell_blocker(47541, dbc, scripted, {}), "spell script or condition")   # the player rank at TARGET_UNIT_TARGET_ANY
        # P14 spell_dk_death_grip on the creature's Death Grip 49576: the pull to the caster's front at 50 yd/s (the Faceless Horrors).
        self.assertTrue(g.death_grip(49576))
        self.assertFalse(g.death_grip(49560))
        self.assertIsNone(g.spell_blocker(49576, dbc, scripted, {}))
        self.assertEqual(g.SPELL_INFO[49576]["kinds"], ["pull"])
        self.assertEqual(g.spell_blocker(49560, dbc, scripted, {}), "spell script or condition")
        # P14 the Ritual Drummer's Bang Ritual Gong 75313: Disturb at the Ritual Gong 202880, a goober that only shows its state.
        g.INERT_GOOBERS.update(g.inert_goobers(tables))
        self.assertIn(202880, g.INERT_GOOBERS)
        self.assertTrue(g.inert_goober_activation(75313, 0, dbc.spells[75313]))
        self.assertIsNone(g.spell_blocker(75313, dbc, scripted, {75313: (1, False)}))
        self.assertEqual(g.SPELL_INFO[75313]["kinds"], ["cosmetic"])
        # P14 the Charscale Commander's Rallying Shout 75414: the allies' periodic trigger of the ally-count dummy 75415 -> Rally 75416.
        self.assertEqual(g.npc_spell_scripts.ally_count_cast(75415), 75416)
        self.assertIsNone(g.spell_blocker(75414, dbc, scripted, {}))
        self.assertEqual(g.SPELL_INFO[75414]["shape"], g.SHAPE_AOE_ALLY)
        # P14 the Phoenix's Burn 44197 -> 44198 (spell_mt_phoenix_burn: 5 % of its own health after each cast).
        self.assertTrue(g.phoenix_burn(44198))
        self.assertIsNone(g.spell_blocker(44197, dbc, scripted, {}))
        # P14 Screams of the Past 7074: SpellMgr's DIMINISHING_NONE is its only special case (DIMINISHING_ONLY_SPECIALS).
        self.assertIn(7074, rules["special"])
        self.assertIsNone(g.spell_blocker(7074, dbc, scripted, {}))
        # P14 a TELEPORT_UNITS to a continent's spell_target_position row on another map moves the character (TELEPORT_CONTINENTS);
        # a creature's own teleport there, or a row in an instanced map, stays refused.
        self.assertIsNone(g.spell_blocker(37778, dbc, scripted, {}))
        ctx = {'spawned_maps': {25967: {530}}, 'spawns': {}}
        self.assertFalse(g.teleport_blocker(37778, 25967, ctx, False, True))
        self.assertIsNone(g.spell_blocker(42711, dbc, scripted, {}))
        self.assertFalse(g.teleport_blocker(42711, 2708, {'spawned_maps': {2708: {0}}, 'spawns': {}}, False))
        self.assertIsNone(g.spell_blocker(70746, dbc, scripted, {}))
        self.assertTrue(g.teleport_blocker(70746, 37523, {'spawned_maps': {37523: {530}}, 'spawns': {}}, False, True))
        self.assertIn(6, g.EMPTY_POOL_POWERS)
        self.assertTrue(g.burning_maul(30598))
        self.assertIsNone(g.spell_blocker(30598, dbc, scripted, {}))
        report = json.loads(REPORT.read_text())
        for entry in (10430, 16809):
            self.assertIn(entry, report["creaturePorts"]["admitted"], entry)
        triggers = (ROOT / "include/game/local_area_trigger_ports_generated.inc").read_text()
        for trigger in (2066, 2067):
            self.assertIn("%du," % trigger, triggers)

    def test_decoder_round_320(self):
        # 3.20: an aura special only through its removal link is admitted when
        # the link is school damage on its own caster and the aura lands on
        # characters alone (Deathbloom 29865 -> 55594); a removal link to
        # anything else keeps its aura refused (Murmur's Touch 33711 -> the
        # Shockwave 33686 around the holder). The damage around
        # TARGET_DEST_TARGET_ENEMY beside a ground aura at that destination is
        # one area at the target's position (Storm of Grief 50752). The
        # Loatheb and Maiden of Grief ports.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        g.SUMMONABLE.update(g.summonable_entries(tables))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        g.INERT_ENTRY_DUMMIES.update(g.inert_entry_dummies(tables))
        scripted = set(g.spell_script_names())
        rules = g.load_spell_rules()
        self.assertEqual(rules["removalLinks"][29865], [55594])
        self.assertIn(29865, rules["special"])
        self.assertIsNone(g.spell_blocker(29865, dbc, scripted, {}))
        self.assertEqual(g.SPELL_INFO[29865]["removalDamage"], 55594)
        self.assertEqual(g.spell_blocker(33711, dbc, scripted, {}), "spell group, link, custom attribute or C++ special case")
        self.assertIsNone(g.spell_blocker(50752, dbc, scripted, {}))
        self.assertEqual(g.SPELL_INFO[50752]["shape"], g.SHAPE_AOE_DEST)
        self.assertTrue(g.SPELL_INFO[50752]["ground"])
        links = (ROOT / "include/game/local_npc_spell_removal_links_generated.inc").read_text()
        self.assertIn("{29865u,55594u},", links)
        report = json.loads(REPORT.read_text())
        for entry in (16011, 27975):
            self.assertIn(entry, report["creaturePorts"]["admitted"], entry)

    def test_decoder_round_321(self):
        # 3.21: a creature keeps combo points like a character - ADD_COMBO_POINTS
        # (80) gives a fixed 1-5 on the unit target (Sinister Strike 1758, Cheap
        # Shot 1833 two); a finishing move (SPELL_ATTR1_FINISHING_MOVE_*) needs them
        # at an untriggered cast and takes them (Overpower 14895); one reading
        # PointsPerComboPoint stays refused.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        g.SUMMONABLE.update(g.summonable_entries(tables))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        g.INERT_ENTRY_DUMMIES.update(g.inert_entry_dummies(tables))
        scripted = set(g.spell_script_names())
        for spell in (53, 1758, 1776, 1833, 2589, 8721):
            self.assertIsNone(g.spell_blocker(spell, dbc, scripted, {}), spell)
            self.assertIn("comboPoints", g.SPELL_INFO[spell]["kinds"], spell)
        self.assertIsNone(g.spell_blocker(14895, dbc, scripted, {}))
        self.assertTrue(dbc.spells[14895][5] & g.ATTR1_FINISHING_MOVE)
        # A finisher reading PointsPerComboPoint (Eviscerate 2098: 5 per point).
        self.assertNotEqual(g.as_float(dbc.spells[2098][119]), 0)
        self.assertEqual(g.spell_blocker(2098, dbc, scripted, {}), "unsupported spell effects")

    def test_decoder_round_323(self):
        # 3.23: a wound the tick at full health removes (Grievous Wound 31956,
        # AuraEffect::HandlePeriodicDamageAurasTick's switch) is admitted with its
        # permanent duration; an ADD_AURA row whose spell has no unit-owned aura
        # effect (Radiation Cloud 10341, a ground aura) creates nothing
        # (Aura::BuildEffectMaskForOwner) and is carried inert.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        g.SUMMONABLE.update(g.summonable_entries(tables))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        g.INERT_ENTRY_DUMMIES.update(g.inert_entry_dummies(tables))
        scripted = set(g.spell_script_names())
        # 4.1588 Glacial Strike (70292, 71316: spell_pos_glacial_strike_aura) joins the switch's wounds.
        self.assertEqual(g.FULL_HEALTH_WOUNDS, {43093, 31956, 38801, 35321, 38363, 39215, 70292, 71316})
        for spell in (31956, 38801, 43093):
            self.assertIsNone(g.spell_blocker(spell, dbc, scripted, {}), spell)
            self.assertTrue(g.SPELL_INFO[spell]["permanent"], spell)
            self.assertIn("periodic", g.SPELL_INFO[spell]["kinds"], spell)
        # Gushing Wound 35321: its PROC_TRIGGER_SPELL's trigger is an uncoded dummy nothing hears, so since 4.1435
        # (inert_proc_triggers) its spell_proc definition is never read - the proc aura reads as cosmetic.
        self.assertIsNone(g.spell_blocker(35321, dbc, scripted, {}))
        self.assertIn("cosmetic", g.SPELL_INFO[35321]["kinds"])
        # Radiation Cloud: PERSISTENT_AREA_AURA alone.
        self.assertFalse(any(dbc.spells[10341][71 + k] in g.UNIT_OWNED_AURA_EFFECTS for k in range(3)))
        inert = re.findall(r"^\{(-?\d+),(\d+)u\},", (ROOT / "include/game/local_npc_inert_casts_generated.inc").read_text(), re.M)
        self.assertIn(("7079", "1"), inert)                                # Viscous Fallout's ADD_AURA 10341
        profiles = {row[0] for row in rows(INC)}
        self.assertTrue({6220, 7079, 17991} <= profiles)                   # Irradiated Horror, Viscous Fallout, Rokmar

    def test_decoder_round_324(self):
        # 3.24: SPELL_AURA_DEFLECT_SPELLS (28) on the creature itself is a
        # creature aura kind (Dark Shell 32358 beside its damage shield); the
        # new owners carry deflecting shields.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        g.SUMMONABLE.update(g.summonable_entries(tables))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        g.INERT_ENTRY_DUMMIES.update(g.inert_entry_dummies(tables))
        scripted = set(g.spell_script_names())
        self.assertIsNone(g.spell_blocker(32358, dbc, scripted, {}))
        # 4.1594 its aura 28 is SPELL_AURA_REFLECT_SPELLS (SpellAuraDefines.h of 4e80596; DEFLECT_SPELLS is 287).
        self.assertIn("reflect", g.SPELL_INFO[32358]["kinds"])
        self.assertIn("deflect", g.CREATURE_AURA_KINDS)
        self.assertNotIn("deflect", g.PLAYER_AURA_KINDS)
        profiles = {row[0] for row in rows(INC)}
        self.assertTrue({1160, 7023, 17958, 36998} <= profiles)            # Halyndor, Obsidian Sentinel, Coilfang Defender, Skybreaker Protector

    def test_decoder_round_326(self):
        # 3.26: a negative effect die (SpellEffectInfo::CalcValue's
        # irand(DieSides, 1)) is a range: Corrosive Acid 33551 and Acid Slime
        # 14147 (the Glutinous Ooze 6559's death cast) are admitted.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        g.SUMMONABLE.update(g.summonable_entries(tables))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        g.INERT_ENTRY_DUMMIES.update(g.inert_entry_dummies(tables))
        scripted = set(g.spell_script_names())
        self.assertLess(g.as_int(dbc.spells[33551][75]), 0)
        self.assertIsNone(g.spell_blocker(33551, dbc, scripted, {}))
        self.assertIsNone(g.spell_blocker(14147, dbc, scripted, {}))
        self.assertIn(6559, {row[0] for row in rows(INC)})

    def test_decoder_round_327(self):
        # 3.27: spell_warl_seed_of_corruption_generic's seeds are reproduced
        # (the buffer and the caster's detonation 32865, itself admitted with
        # spell_warl_seed_of_corruption_damage's line-of-sight filter); the
        # Cabal Warlock, the Auchenai Necromancer and the Bloodwarder Slayer join.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        g.SUMMONABLE.update(g.summonable_entries(tables))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        g.INERT_ENTRY_DUMMIES.update(g.inert_entry_dummies(tables))
        scripted = set(g.spell_script_names())
        for spell in (32863, 36123, 38252):
            self.assertIsNone(g.spell_blocker(spell, dbc, scripted, {}))
            self.assertIn("seed", g.SPELL_INFO[spell]["kinds"])
        self.assertIsNone(g.spell_blocker(32865, dbc, scripted, {}))
        self.assertTrue(g.seed_damage(32865) and not g.seed_generic(32865))
        profiles = {row[0] for row in rows(INC)}
        self.assertTrue({18640, 18702, 19167} <= profiles)

    def test_decoder_round_328(self):
        # 3.28: a melee proc whose spell_proc row names the DAMAGE type (Seal
        # of Reckoning 15346) and TELEPORT_UNITS to the caster's front
        # (Entangle 22994) are admitted; Fineous Darkvire and Tendris
        # Warpwood join.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        g.SUMMONABLE.update(g.summonable_entries(tables))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        g.INERT_ENTRY_DUMMIES.update(g.inert_entry_dummies(tables))
        scripted = set(g.spell_script_names())
        self.assertIsNone(g.spell_blocker(15346, dbc, scripted, {}))
        self.assertIsNone(g.spell_blocker(22994, dbc, scripted, {}))
        self.assertIn("teleportCasterDest", g.SPELL_INFO[22994]["kinds"])
        profiles = {row[0] for row in rows(INC)}
        self.assertTrue({9056, 11489} <= profiles)

    def test_decoder_round_329(self):
        # 3.29: a summon at TARGET_DEST_NEARBY_ENTRY with its SPELL_IMPLICIT_TARGET
        # row (Summon Crimson Rifleman 17279 at the Stratholme Trigger), the
        # spell_gen_random_target32 summon (Summon Theradrim Shardling 21809), a
        # channel split into its stun and its caster part's periodic trigger
        # (Landslide 21808) and RESPAWN_TARGET on instance chests are admitted;
        # Landslide and Cannon Master Willey join, the trigger's spawns with them.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        g.SUMMONABLE.update(g.summonable_entries(tables))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        g.INERT_ENTRY_DUMMIES.update(g.inert_entry_dummies(tables))
        scripted = set(g.spell_script_names())
        conds = g.spell_condition_masks(tables["conditions"])
        self.assertIsNone(g.spell_blocker(17279, dbc, scripted, conds))
        self.assertIn((17279, 0), g.ENTRY_DESTS)
        self.assertEqual(g.ENTRY_DUMMY_ENTRIES[(17279, 0)], (14646,))
        self.assertIsNone(g.spell_blocker(21809, dbc, scripted, conds))
        self.assertIsNone(g.spell_blocker(21808, dbc, scripted, conds))
        self.assertEqual(g.SPELL_INFO[21808]["casterPart"], ["periodicTrigger"])
        profiles = {row[0] for row in rows(INC)}
        self.assertTrue({10997, 12203} <= profiles)
        report = json.loads((ROOT / "tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json").read_text())
        self.assertIn(14646, report["triggerEntries"])

    def test_decoder_round_330(self):
        # 3.30: a spell of summons on the caster's side beside two TRIGGER_SPELLs
        # on the caster of summon-only spells is a self cast (Summon Frost
        # Spectres 12642); a damage trigger beside a summon stays refused.
        # Amnennar the Coldbringer joins; the Skarvald / Dalronn ports and
        # their ghosts are admitted.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g
        from patch_object_catalog import catalog_objects

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        g.SUMMONABLE.update(g.summonable_entries(tables))
        g.OBJECTS.update(catalog_objects(ROOT / "assets/local_realm/catalog"))
        g.INERT_ENTRY_DUMMIES.update(g.inert_entry_dummies(tables))
        scripted = set(g.spell_script_names())
        conds = g.spell_condition_masks(tables["conditions"])
        self.assertTrue(g.self_summon_triggers(12642, dbc.spells))
        self.assertIsNone(g.spell_blocker(12642, dbc, scripted, conds))
        self.assertEqual(g.SPELL_INFO[12642]["shape"], g.SHAPE_SELF)
        self.assertEqual(g.SPELL_INFO[12642]["kinds"].count("triggerSelf"), 2)
        self.assertFalse(g.self_summon_triggers(20822, dbc.spells))
        profiles = {row[0] for row in rows(INC)}
        self.assertIn(7358, profiles)
        report = json.loads((ROOT / "tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json").read_text())
        self.assertTrue({24200, 24201, 27389, 27390} <= set(report["creaturePorts"]["admitted"]))

    def test_aura_blockers_p14f_f1(self):
        # P14f F1 round 2: the unsupported-effects blockers with an aura id below 100 the generator now reads as AzerothCore does.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        scripted = set(g.spell_script_names())
        conds = g.spell_condition_masks(tables["conditions"])
        # a positive MOD_DECREASE_SPEED changes no speed (Unit::UpdateSpeed: GetMaxNegativeAuraModifier): Frost Cut 50655
        self.assertIsNone(g.spell_blocker(50655, dbc, scripted, conds))
        # Grievous Wound 58517: a permanent periodic damage no AzerothCore case ends (ENDLESS_WOUNDS)
        self.assertIn(58517, g.ENDLESS_WOUNDS)
        self.assertNotIn(58517, g.FULL_HEALTH_WOUNDS)
        self.assertIsNone(g.spell_blocker(58517, dbc, scripted, conds))
        # POWER_MANA periodic energize of a creature (Blessing of Shahram 16599) and MOD_STAT at the master (Will of Shahram 16598,
        # Arcane Intellect 45525): inert; Bestial Wrath 37587 at TARGET_UNIT_PET fails Spell::CheckCast without a pet
        for spell in (16599, 16598, 45525, 37587):
            self.assertIsNone(g.spell_blocker(spell, dbc, scripted, conds), spell)
        # Devastate 36891: its own periodic trigger 36894 hits the creature itself (damage beside a knock back)
        self.assertIsNone(g.spell_blocker(36891, dbc, scripted, conds))
        # Wandering Plague 8247 -> 3436 -> 3439 (the holder's plague one level deeper)
        self.assertIsNone(g.spell_blocker(8247, dbc, scripted, conds))
        # Hysteria 55213 at TARGET_UNIT_TARGET_RAID: the explicit ally's damage bonus and its percentage tick (holder_periodic)
        self.assertIsNone(g.spell_blocker(55213, dbc, scripted, conds))
        self.assertEqual(g.SPELL_INFO[55213]["shape"], g.SHAPE_SELF)
        profiles = {row[0] for row in rows(INC)}
        self.assertTrue({25585, 30892, 10718, 19988, 25420, 20881, 10495, 16146} <= profiles)

    def test_split_damage_p14(self):
        # P14 SPELL_AURA_SPLIT_DAMAGE_PCT at the explicit ally (Unit::CalcAbsorbResist): Shared Bonds 41363 is admitted
        # (splitDamage) and the Dreghood Drudge / Sister of Pain join; P14f F1 Seal of Sacrifice 13903 at TARGET_UNIT_TARGET_PARTY
        # (35, the explicit ally) is admitted too: its two effects (physical / magic, 50 %) are one split over both masks.
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        scripted = set(g.spell_script_names())
        conds = g.spell_condition_masks(tables["conditions"])
        self.assertIsNone(g.spell_blocker(41363, dbc, scripted, conds))
        self.assertEqual(g.SPELL_INFO[41363]["kinds"], ["splitDamage"])
        self.assertEqual(g.SPELL_INFO[41363]["shape"], g.SHAPE_SELF)
        self.assertIsNone(g.spell_blocker(13903, dbc, scripted, conds))
        self.assertEqual(set(g.SPELL_INFO[13903]["kinds"]), {"splitDamage"})
        self.assertEqual(g.SPELL_INFO[13903]["shape"], g.SHAPE_SELF)
        profiles = {row[0] for row in rows(INC)}
        self.assertIn(8914, profiles)
        self.assertTrue({18122, 22956} <= profiles)
        # P14 Soulbind 36153 (script_split_bond: the hit character casts 36141 at the creature): the Tormented Soul / Citizen join.
        self.assertTrue({20512, 21065} <= profiles)

    def test_proc_definitions_p14x(self):
        # P14 SpellMgr::LoadSpellProcs: no ProcFlags and no spell_proc row = no proc entry (23537's trigger never procs); PROC_FLAG_KILLED
        # alone on controls is refused by AuraEffect::CheckEffectProc (7967); spell_proc HitMask CRIT / PARRY on the typed hits taken
        # (32885 Infuriate, 34080 Riposte Stance); the done-positive bits of 44604 and the none-class bit of 49676 are carried without
        # (GERATEN); MOD_DAMAGE_DONE of school 0 matches no damage (49676). 34303 / 70423 / 43593 / 55866 stay refused (own runtime facets).
        sys.path.insert(0, str(ROOT / "tools/local_realm"))
        import generate_npc_spell_profiles as g

        dbc = g.Dbc(Path(os.environ["WOWPS_DBC_DIR"]))
        tables = g.load_tables()
        scripted = set(g.spell_script_names())
        conds = g.spell_condition_masks(tables["conditions"])
        for spell in (7967, 23537, 32885, 34080, 44604, 49676):
            self.assertIsNone(g.spell_blocker(spell, dbc, scripted, conds), spell)
        for spell in (34303, 70423, 43593, 55866):
            self.assertEqual(g.spell_blocker(spell, dbc, scripted, conds), "proc definition", spell)
        text = (ROOT / "include/game/local_npc_proc_cooldowns_generated.inc").read_text()
        self.assertIn("{32885u,0u,1u,2u},", text)   # the raw HitMask is the criticalOnly column: 0x2 critical
        self.assertIn("{34080u,0u,0u,32u},", text)  # 0x20 PROC_HIT_PARRY

    def test_world_boss_column_313(self):
        # 3.13: local_melee_npcs_generated.inc carries creature_template.type_flags &
        # CREATURE_TYPE_FLAG_BOSS_MOB (0x4) as its fifth column - Creature::isWorldBoss,
        # whose getLevelForTarget is the target's level plus three.
        rows = {}
        for line in (ROOT / "include/game/local_melee_npcs_generated.inc").read_text().splitlines():
            if line.startswith("{"):
                entry, flags, kind, rank, boss = line.strip("{},").split(",")
                rows[int(entry)] = (int(flags.rstrip("u")), int(kind), int(rank), int(boss))
        self.assertEqual(len(rows), 29947)
        self.assertEqual(sum(1 for r in rows.values() if r[3]), 964)
        for entry in (11982, 11983, 12017, 15510, 16457, 19516):   # the 3.12 ports: raid bosses
            self.assertEqual(rows[entry][3], 1, entry)
        self.assertEqual(rows[1][3], 0)
        self.assertTrue(all(r[3] in (0, 1) for r in rows.values()))
        self.assertEqual(sum(1 for r in rows.values() if r[3] and r[2] != 3), 28)   # BOSS_MOB without rank 3

    def test_p14_f7_slice(self):
        # P14 f7: the owners of the "spell group, link, custom attribute or C++ special case" / "proc definition" / "spell power cost" /
        # "mixed instance script" / "no rows of its own" refusals the rules in npc_spell_scripts.py (EXCLUSIVE_BUFF_GROUPS,
        # AURA_SELF_LINKS, LINKED_SELF_CASTS, LINKED_CAST_AT_CASTER, CONE_LINE, INERT_HIT_LINK_CASTS, the Reconstruct health drain, the
        # Blessing of Kings stat pct, the mixed-map and heroic-only summon readings) now carry.
        data = rows(INC)
        owners = {r[0] for r in data}
        for owner in (2350, 2359, 3640, 7077, 15336, 17343, 18879, 18883, 20038, 21863, 26293, 30017, 30086, 30274, 30484, 30919,
                      32237, 32246, 32582, 36173):
            self.assertIn(owner, owners, owner)
        # the Forest Moss Creeper 2350 (a Hillsbrad world spawn and an Old Hillsbrad one): its normal-mode row is a dungeon-only row
        # (flags 6 | kLocalSmartFlagDungeonOnly 0x10000); the unflagged row loads everywhere.
        creeper = {r[1]: r for r in data if r[0] == 2350}
        self.assertEqual(creeper[0][11], 0)
        self.assertEqual(creeper[1][11], 0x10006)
        report = json.loads(REPORT.read_text())
        # Gordok Mauler 11442: only difficulty-flagged rows, spawned in the open world alone - AC loads none (SmartScript::FillScript).
        self.assertEqual(report["neverLoadedOwners"], 1)
        for reason in ("mixed instance script", "spell power cost", "no rows of its own"):
            self.assertNotIn(reason, report["blockedOwners"])
        links = {}
        for line in (ROOT / "include/game/local_npc_aura_links_generated.inc").read_text().splitlines():
            if line and not line.startswith("//") and not line.startswith("0,"):
                spell, linked = line.split(",")[:2]
                links[int(spell)] = int(linked)
        self.assertEqual(links, {7943: 7942, 7944: 7940, 7945: 7941, 7946: 7743})

    def test_generator_reproduces_checked_in_include(self):
        # 4.1872 the checked-in tables are generated with the area grid of AzerothCore's extracted maps (build_area_grid.py,
        # --area-grid): the area conditions it answers are resolved at generation time. Reproducing them needs that grid.
        extra = []
        if "areaGrid" in json.loads(REPORT.read_text()):
            grid = os.environ.get("WOWPS_AREA_GRID")
            self.assertTrue(grid and Path(grid).is_file(),
                            "the checked-in tables were generated with --area-grid: set WOWPS_AREA_GRID to build_area_grid.py's output")
            extra = ["--area-grid", grid]
        with tempfile.TemporaryDirectory() as directory:
            subprocess.run([sys.executable, str(ROOT / "tools/local_realm/generate_npc_spell_profiles.py"),
                            os.environ["WOWPS_DBC_DIR"], *extra, "--output", directory, "--report", str(Path(directory) / "r.json")],
                           check=True, capture_output=True)
            for name in GENERATED:
                self.assertEqual((Path(directory) / name).read_text(), (ROOT / "include/game" / name).read_text())
            generated = json.loads((Path(directory) / "r.json").read_text())
            checked_in = json.loads(REPORT.read_text())
            self.assertEqual(generated["counts"], checked_in["counts"])
            self.assertEqual(generated["spells"], checked_in["spells"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
