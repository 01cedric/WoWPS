#!/usr/bin/env python3
"""3.45: generate_spell_linked_table.py - spell_linked_spell of the pin."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class SpellLinkedTableTests(unittest.TestCase):
    def test_second_run_is_identical(self):
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory)
            subprocess.run([sys.executable, str(ROOT / "tools/local_realm/generate_spell_linked_table.py"),
                            "--output", str(out), "--report", str(out / "report.json")], check=True, capture_output=True)
            name = "local_spell_linked_generated.inc"
            self.assertEqual((out / name).read_text(), (ROOT / "include/game" / name).read_text())
            self.assertEqual(json.loads((out / "report.json").read_text()),
                             json.loads((ROOT / "tools/tests/fixtures/SPELL_LINKED_TABLE_REPORT.json").read_text()))

    def test_rows(self):
        report = json.loads((ROOT / "tools/tests/fixtures/SPELL_LINKED_TABLE_REPORT.json").read_text())
        self.assertEqual((report["rows"], report["castLinks"], report["byType"]), (603, 134, {"0": 329, "1": 182, "2": 92}))  # P16 the updates delete six rows
        table = (ROOT / "include/game/local_spell_linked_generated.inc").read_text()
        for trigger, effect in ((15237, 23455), (48078, 48076), (25331, 25329)):   # Holy Nova's heals
            self.assertIn("\n{%d,%d,0u},\n" % (trigger, effect), table)
        self.assertIn("\n{-21178,-57339,0u},\n", table)   # an aura's removal removes another


if __name__ == "__main__":
    unittest.main()
