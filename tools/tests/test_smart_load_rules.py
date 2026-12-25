#!/usr/bin/env python3
"""2.75: SmartAIMgr::LoadSmartAIFromDB's row admission (smart_load_rules.py).

The pinned smart_scripts must load whole in the reference: the generator
treats every row of an owner as part of its script, which is right only while
no row is one the loader skips. The mirror itself is checked on rows made
invalid on purpose. Needs WOWPS_DBC_DIR (the client DBC folder)."""
import os
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
DBC = os.environ.get("WOWPS_DBC_DIR")


@unittest.skipUnless(DBC, "WOWPS_DBC_DIR not set")
class SmartLoadRules(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import generate_npc_spell_profiles as g
        import smart_load_rules as s
        cls.tables = g.load_tables()
        dbc = g.Dbc(Path(DBC))
        cls.load = s.SmartLoad(cls.tables, Path(DBC), dbc.spells, s.load_extra_tables())
        cls.rows = [r for r in cls.tables["smart_scripts"] if r["source_type"] in (0, 9)]

    def test_reference_tables_parsed(self):
        ref, E = self.load.ref, self.load.E
        self.assertEqual(ref["actionParams"][E["SMART_ACTION_CAST"]], 4)
        self.assertEqual(ref["actionParams"][E["SMART_ACTION_TALK"]], 4)
        self.assertEqual(ref["eventParams"][E["SMART_EVENT_KILL"]], 4)
        self.assertEqual(ref["targetParams"][E["SMART_TARGET_SELF"]], 0)
        self.assertIn(E["SMART_EVENT_AGGRO"], ref["invokerEvents"])
        self.assertNotIn(E["SMART_EVENT_UPDATE_IC"], ref["invokerEvents"])
        # SmartAIEventMask is read by position: transport events are not creature events
        self.assertFalse(ref["eventTypeMask"][E["SMART_EVENT_TRANSPORT_ADDPLAYER"]] & 1)
        self.assertTrue(ref["eventTypeMask"][E["SMART_EVENT_UPDATE_IC"]] & 1)

    def test_every_pinned_row_loads(self):
        skipped = [(r["source_type"], r["entryorguid"], r["id"], self.load.reason(r)) for r in self.rows if self.load.reason(r)]
        self.assertEqual(skipped, [])

    def test_invalid_rows_are_skipped(self):
        E = self.load.E
        cast = next(r for r in self.rows if r["source_type"] == 0 and r["action_type"] == E["SMART_ACTION_CAST"] and r["event_type"] == E["SMART_EVENT_UPDATE_IC"])
        self.assertIsNone(self.load._reason(cast))
        self.assertEqual(self.load._reason(dict(cast, action_param1=99999999)), "action spell missing")
        self.assertEqual(self.load._reason(dict(cast, action_param5=1)), "unused action parameter")
        self.assertEqual(self.load._reason(dict(cast, event_param1=5, event_param2=1)), "event min/max")
        self.assertEqual(self.load._reason(dict(cast, target_type=E["SMART_TARGET_ACTION_INVOKER"])), "invoker target without invoker")
        self.assertEqual(self.load._reason(dict(cast, event_type=E["SMART_EVENT_TRANSPORT_ADDPLAYER"])), "event type not for creatures")
        talk = next(r for r in self.rows if r["source_type"] == 0 and r["entryorguid"] > 0 and r["action_type"] == E["SMART_ACTION_TALK"]
                    and r["target_type"] == E["SMART_TARGET_SELF"])
        self.assertIsNone(self.load._reason(talk))
        self.assertEqual(self.load._reason(dict(talk, action_param1=200)), "action text group")
        # LOS / KILL return IsSAIBoolValid early: the action is never checked
        los = dict(cast, event_type=E["SMART_EVENT_OOC_LOS"], event_param1=0, event_param2=10, event_param3=1000, event_param4=2000,
                   event_param5=0, action_param1=99999999)
        self.assertIsNone(self.load._reason(los))
        self.assertEqual(self.load._reason(dict(los, event_param5=2)), "boolean parameter")
        # a timed action list row: text is not checked, the event is UPDATE_OOC
        in_list = dict(talk, source_type=9, entryorguid=talk["entryorguid"] * 100, action_param1=200)
        self.assertIsNone(self.load._reason(in_list))


if __name__ == "__main__":
    unittest.main()
