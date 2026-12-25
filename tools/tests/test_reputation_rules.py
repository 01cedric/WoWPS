#!/usr/bin/env python3
"""3.35: generate_reputation_rules.py - the reputation tables of the pin."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
import generate_reputation_rules as g  # noqa: E402

DBC = Path(os.environ.get("WOWPS_DBC_DIR", "Data/dbc"))
FILES = ("local_reputation_spillover_generated.inc", "local_reputation_reward_rates_generated.inc",
         "local_reputation_racial_generated.inc", "local_reputation_onkill_generated.inc")


class ReputationRulesTests(unittest.TestCase):
    def test_second_run_is_identical(self):
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory)
            subprocess.run([sys.executable, str(ROOT / "tools/local_realm/generate_reputation_rules.py"), str(DBC),
                            "--output", str(out), "--report", str(out / "report.json")], check=True, capture_output=True)
            for name in FILES:
                self.assertEqual((out / name).read_text(), (ROOT / "include/game" / name).read_text(), name)
            self.assertEqual(json.loads((out / "report.json").read_text()),
                             json.loads((ROOT / "tools/tests/fixtures/REPUTATION_RULES_REPORT.json").read_text()))

    def test_tables(self):
        report = json.loads((ROOT / "tools/tests/fixtures/REPUTATION_RULES_REPORT.json").read_text())
        self.assertEqual((report["spilloverTemplates"], report["rewardRates"]), (26, 16))
        # Diplomacy (20599): +10 % reputation for humans (race mask 1).
        self.assertEqual(report["racialReputationGain"], [[20599, 1, 0, 10]])
        spill = (ROOT / "include/game/local_reputation_spillover_generated.inc").read_text()
        # Ironforge (47) spills a quarter to Stormwind, Gnomeregan, Darnassus, the Exodar.
        self.assertIn("{47u,{{72u,0.25f,7u},{54u,0.25f,7u},{69u,0.25f,7u},{930u,0.25f,7u},", spill)
        rates = (ROOT / "include/game/local_reputation_reward_rates_generated.inc").read_text()
        self.assertIn("{1090u,{1.3f,1.3f,1.3f,1.3f,1.3f,1.3f,1.3f}},", rates)  # Kirin Tor
        # 3.36 creature_onkill_reputation: every row of the pin; the Venture Co.
        # Strip Miner (674) gives Booty Bay 5 up to honored.
        self.assertEqual((report["onKill"], report["onKillRefused"]), (2070, 0))
        onkill = (ROOT / "include/game/local_reputation_onkill_generated.inc").read_text()
        self.assertIn("{674u,21u,0u,5u,0u,5.0f,0.0f,0u},", onkill)

    def test_loader_rules(self):
        # ObjectMgr::LoadReputationSpilloverTemplate: a faction without a team is refused.
        tables = {"reputation_spillover_template": [dict({"faction": 72}, **{f"faction{i}": 0 for i in range(1, 7)},
                                                        **{f"rate_{i}": 0 for i in range(1, 7)}, **{f"rank_{i}": 0 for i in range(1, 7)})]}
        self.assertEqual(g.spillover_rows(tables, {72: (72,) + (0,) * 22}), [])
        # ObjectMgr::LoadReputationRewardRate: a negative rate is refused.
        row = {"faction": 72, "quest_rate": -1, "quest_daily_rate": 1, "quest_weekly_rate": 1, "quest_monthly_rate": 1,
               "quest_repeatable_rate": 1, "creature_rate": 1, "spell_rate": 1}
        self.assertEqual(g.reward_rate_rows({"reputation_reward_rate": [row]}, {72: ()}), [])


if __name__ == "__main__":
    unittest.main()
