#!/usr/bin/env python3
"""3.42: generate_spell_bonus_tables.py - spell_bonus_data and the equipment spell power."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
import generate_spell_bonus_tables as g  # noqa: E402

FILES = ("local_spell_bonus_generated.inc", "local_item_spell_power_generated.inc")


class SpellBonusTablesTests(unittest.TestCase):
    def test_second_run_is_identical(self):
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory)
            subprocess.run([sys.executable, str(ROOT / "tools/local_realm/generate_spell_bonus_tables.py"),
                            "--output", str(out), "--report", str(out / "report.json")], check=True, capture_output=True)
            for name in FILES:
                self.assertEqual((out / name).read_text(), (ROOT / "include/game" / name).read_text(), name)
            self.assertEqual(json.loads((out / "report.json").read_text()),
                             json.loads((ROOT / "tools/tests/fixtures/SPELL_BONUS_TABLES_REPORT.json").read_text()))

    def test_tables(self):
        report = json.loads((ROOT / "tools/tests/fixtures/SPELL_BONUS_TABLES_REPORT.json").read_text())
        self.assertEqual((report["spellBonusRows"], report["apBonusRows"], report["items"], report["itemsSpellPower"],
                          report["itemsSpellDamage"], report["itemsSpellHealing"]), (1270, 316, 2709, 2707, 2, 1))
        bonus = (ROOT / "include/game/local_spell_bonus_generated.inc").read_text()
        self.assertIn("\n{116u,0.172f,0.0f,0.0f,0.0f},\n", bonus)   # Frostbolt rank 1
        self.assertIn("\n{6572u,0.0f,0.0f,0.31f,0.0f},\n", bonus)   # Revenge: attack power only
        items = (ROOT / "include/game/local_item_spell_power_generated.inc").read_text()
        self.assertIn("\n{50731u,893,0,0},\n", items)
        self.assertIn("\n{34967u,0,5,4},\n", items)

    def test_item_rules(self):
        # Player::_ApplyItemBonuses: an heirloom (ScalingStatValue with a
        # ScalingStatDistribution) takes its stats from the distribution.
        with tempfile.TemporaryDirectory() as directory:
            columns = ['entry', 'ScalingStatDistribution', 'ScalingStatValue'] + \
                [f'stat_{k}{i}' for i in range(1, 11) for k in ('type', 'value')]
            rows = [(1, 0, 0) + (45, 10, 42, 3) + (0, 0) * 8, (2, 5, 7) + (45, 99) + (0, 0) * 9,
                    (3, 5, 0) + (41, 6) + (0, 0) * 9, (4, 0, 0) + (7, 10) + (0, 0) * 9]
            sql = 'CREATE TABLE `item_template` (\n' + ''.join(f'  `{c}` int NOT NULL,\n' for c in columns) + \
                  '  PRIMARY KEY (`entry`)\n) ENGINE=InnoDB;\nINSERT INTO `item_template` VALUES ' + \
                  ','.join('(' + ','.join(str(v) for v in r) + ')' for r in rows) + ';\n'
            path = Path(directory) / 'item_template.sql'
            path.write_text(sql)
            self.assertEqual(g.item_spell_power(path), [(1, 10, 3, 0), (3, 0, 0, 6)])


if __name__ == "__main__":
    unittest.main()
