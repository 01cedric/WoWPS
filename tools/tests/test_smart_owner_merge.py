#!/usr/bin/env python3
"""3.04 CREATURE_FLAG_EXTRA_DONT_OVERRIDE_ENTRY_SAI: the event lists
SmartScript::GetScript fills (tools/local_realm/smart_owner_merge.py)."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
import smart_owner_merge as merge  # noqa: E402

FLAG = merge.DONT_OVERRIDE_ENTRY_SAI


def row(owner, id, event=0, link=0):
    return {"source_type": 0, "entryorguid": owner, "id": id, "event_type": event, "link": link}


def condition(owner, group, value):
    return {"sourcetypeorreferenceid": 22, "sourceid": 0, "sourceentry": owner, "sourcegroup": group, "value": value}


def tables(rows, conditions=(), flags=FLAG):
    return {"creature_template": [{"entry": 5, "flags_extra": flags}, {"entry": 6, "flags_extra": 0}],
            "creature": [{"guid": 7, "id1": 5}, {"guid": 8, "id1": 6}],
            "smart_scripts": list(rows), "conditions": list(conditions)}


def script(out, owner):
    return [(r["id"], r["link"], r["event_type"]) for r in out["smart_scripts"] if r["entryorguid"] == owner]


class MergeTests(unittest.TestCase):
    def test_guid_rows_then_entry_rows(self):
        # mEvents: the guid rows, then the entry rows, each by id.
        out, stats = merge.merge(tables([row(5, 0, 0), row(5, 2, 4), row(-7, 1001, 11), row(-7, 1002, 58)]))
        self.assertEqual(script(out, -7), [(1001, 0, 11), (1002, 0, 58), (10000, 0, 0), (10002, 0, 4)])
        self.assertEqual(stats["guidOwners"], 1)

    def test_link_follows_the_first_event_with_the_id(self):
        # FindLinkedEvent: the entry row's link 1 reaches the guid row 1 (not
        # a LINK event: nothing runs); the entry's own LINK row 1 is never reached.
        out, stats = merge.merge(tables([row(5, 0, 0, link=1), row(5, 1, 61), row(-7, 1, 4), row(-7, 2, 0, link=3), row(5, 3, 61)]))
        self.assertEqual(script(out, -7), [(1, 0, 4), (2, 10003, 0), (10000, 1, 0), (10001, 0, 61), (10003, 0, 61)])
        self.assertEqual(stats["sharedIds"], 1 + 3)  # -7's entry row 1; the doubled entry's 0, 1 and 3

    def test_flagged_entry_without_guid_script_runs_twice(self):
        # GetScript: the spawn without a guid script (and a summon) fills the
        # entry script, then fills it again for the flag.
        out, stats = merge.merge(tables([row(5, 0, 0, link=1), row(5, 1, 61)]))
        self.assertEqual(script(out, 5), [(0, 1, 0), (1, 0, 61), (10000, 1, 0), (10001, 0, 61)])
        self.assertEqual(stats["doubledEntries"], 1)

    def test_unflagged_scripts_stay(self):
        rows = [row(6, 0, 0), row(-8, 3, 0), row(5, 0, 0), row(-7, 1, 0)]
        out, stats = merge.merge(tables(rows, flags=0))
        self.assertEqual(out["smart_scripts"], rows)
        self.assertEqual(stats, {"guidOwners": 0, "doubledEntries": 0, "rows": 0, "conditions": 0, "sharedIds": 0})

    def test_conditions_follow_the_rows(self):
        # ConditionMgr looks a row's conditions up by its own owner and id + 1.
        out, stats = merge.merge(tables([row(5, 0, 0), row(-7, 0, 0)], [condition(5, 1, "entry"), condition(-7, 1, "guid")]))
        by_key = {(c["sourceentry"], c["sourcegroup"]): c["value"] for c in out["conditions"]}
        self.assertEqual(by_key, {(5, 1): "entry", (-7, 1): "guid", (-7, 10001): "entry", (5, 10001): "entry"})
        self.assertEqual(stats["conditions"], 2)


if __name__ == "__main__":
    unittest.main()
