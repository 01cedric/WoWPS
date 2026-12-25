#!/usr/bin/env python3
"""Admission checks for the pinned Tainted Keg smoke-cleanup GO script."""
import sys
import tarfile
import tempfile
import unittest
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "tools/local_realm"
sys.path.insert(0, str(TOOLS))
import generate_npc_spell_profiles as profiles  # noqa: E402
from import_azerothcore import sql_rows  # noqa: E402
import patch_object_catalog  # noqa: E402


class GoSmartKillUnitAdmission(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with tempfile.TemporaryDirectory() as temp:
            with tarfile.open(TOOLS / "world_script_source_sql.tar.gz") as archive:
                archive.extract("smart_scripts.sql", temp, filter="data")
            rows = sql_rows(Path(temp) / "smart_scripts.sql", "smart_scripts")
            cls.row = next(row for row in rows if row["source_type"] == 1 and
                           row["entryorguid"] == 1730 and row["id"] == 3)

    def test_real_tainted_keg_smoke_cleanup_row_is_admitted(self):
        row = self.row
        self.assertEqual((row["event_type"], row["event_param1"], row["action_type"],
                          row["target_type"], row["target_param1"]), (59, 1, 51, 10, 15892))
        ctx = {"go_conditions": defaultdict(list), "go_world": False,
               "go_transient": True, "go_map": 0}
        self.assertIsNone(profiles.go_row_blocker(row, 1730, ctx))

    def test_kill_unit_rejects_invoker_and_nonzero_parameters(self):
        row = dict(self.row)
        ctx = {"go_conditions": defaultdict(list), "go_world": False,
               "go_transient": True, "go_map": 0}
        self.assertEqual(profiles.go_row_blocker(dict(row, target_type=7), 1730, ctx),
                         "unsupported action parameters")
        self.assertEqual(profiles.go_row_blocker(dict(row, action_param1=1), 1730, ctx),
                         "unsupported action parameters")

    def test_pinned_tainted_keg_chain_imports_both_summoned_scripts(self):
        tables = profiles.load_tables()
        profiles.OBJECTS.clear()
        profiles.OBJECTS.update(patch_object_catalog.catalog_objects(ROOT / "assets/local_realm/catalog"))
        ctx = {"go_lists": set(), "lists": defaultdict(list), "dbc": None,
               "scripted": set(), "spell_conditions": {}}
        rows, _, refused = profiles.go_profiles(
            tables, ctx, {1: {"entry": 1728, "mapId": 0}}, {1728: [1]}, {}, {})
        owners = {row["owner"] for row in rows}
        self.assertIn(1728, owners)
        self.assertIn(1729, owners)
        self.assertIn(1730, owners)
        self.assertNotIn(1729, refused)
        self.assertNotIn(1730, refused)


if __name__ == "__main__":
    unittest.main()
