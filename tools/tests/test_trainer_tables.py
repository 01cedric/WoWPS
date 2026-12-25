#!/usr/bin/env python3
"""3.38: generate_trainer_tables.py - the profession trainers of the pin."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
import generate_trainer_tables as g  # noqa: E402

DBC = Path(os.environ.get("WOWPS_DBC_DIR", "Data/dbc"))
FILES = ("local_trainer_creatures_generated.inc", "local_trainer_offers_generated.inc", "local_skill_rank_spells_generated.inc")


class TrainerTablesTests(unittest.TestCase):
    def test_second_run_is_identical(self):
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory)
            subprocess.run([sys.executable, str(ROOT / "tools/local_realm/generate_trainer_tables.py"), str(DBC),
                            "--output", str(out), "--report", str(out / "report.json")], check=True, capture_output=True)
            for name in FILES:
                self.assertEqual((out / name).read_text(), (ROOT / "include/game" / name).read_text(), name)
            self.assertEqual(json.loads((out / "report.json").read_text()),
                             json.loads((ROOT / "tools/tests/fixtures/TRAINER_TABLES_REPORT.json").read_text()))

    def test_tables(self):
        report = json.loads((ROOT / "tools/tests/fixtures/TRAINER_TABLES_REPORT.json").read_text())
        self.assertEqual((report["tradeskillTrainers"], report["classTrainers"], report["trainerCreatures"], report["offers"],
                          report["offersRefused"], report["rankOffers"], report["skillRankSpells"]), (78, 34, 774, 6386, 0, 253, 90))
        creatures = (ROOT / "include/game/local_trainer_creatures_generated.inc").read_text()
        self.assertIn("\n{514u,60u,2u,0u},\n", creatures)  # Smith Argus, Goldshire
        self.assertIn("\n{5497u,16u,0u,8u},\n", creatures)  # 3.39 Jennea Cannon, a mage trainer
        offers = (ROOT / "include/game/local_trainer_offers_generated.inc").read_text()
        # Apprentice, Journeyman (Apprentice Blacksmith known) and Expert Blacksmith.
        self.assertIn("\n{60u,2020u,10u,0u,0u,{0u,0u,0u},5u,164u,1u},\n", offers)
        self.assertIn("\n{60u,2021u,500u,164u,50u,{2018u,0u,0u},10u,164u,2u},\n", offers)
        self.assertIn("\n{60u,3539u,5000u,164u,125u,{3100u,0u,0u},20u,164u,3u},\n", offers)
        # 3.39 Fireball rank 2 after rank 1, from level 6, for a silver.
        self.assertIn("\n{16u,143u,100u,0u,0u,{133u,0u,0u},6u,0u,0u},\n", offers)
        ranks = (ROOT / "include/game/local_skill_rank_spells_generated.inc").read_text()
        self.assertIn("\n{2018u,164u,1u},\n", ranks)
        self.assertIn("\n{34090u,762u,3u},\n", ranks)  # Expert Riding

    def test_loader_rules(self):
        # ObjectMgr::LoadTrainers: a missing spell, a talent, an unknown skill
        # line or a missing required ability refuses the row; only Tradeskill
        # trainers (type 2) and class trainers with a class (3.39) are kept, and
        # their creatures.
        spells = {1: (0,) * 234, 2: (0,) * 234, 3: (0,) * 234}
        tables = {"trainer": [{"id": 7, "type": 2, "requirement": 0}, {"id": 8, "type": 0, "requirement": 0},
                              {"id": 9, "type": 3, "requirement": 0}],
                  "trainer_spell": [dict(trainerid=7, spellid=s, moneycost=1, reqskillline=l, reqskillrank=0, reqability1=a,
                                         reqability2=0, reqability3=0, reqlevel=0)
                                    for s, l, a in ((1, 0, 0), (2, 0, 0), (3, 99, 0), (1, 0, 5), (9, 0, 0))] +
                                   [dict(trainerid=t, spellid=1, moneycost=1, reqskillline=0, reqskillrank=0, reqability1=0,
                                         reqability2=0, reqability3=0, reqlevel=0) for t in (8, 9)],
                  "creature_default_trainer": [{"creatureid": 100, "trainerid": 7}, {"creatureid": 101, "trainerid": 8},
                                               {"creatureid": 102, "trainerid": 9}]}
        creatures, offers, refused = g.trainer_rows(tables, spells, {}, {2})
        self.assertEqual(creatures, [(100, 7, 2, 0)])
        self.assertEqual([o[1] for o in offers], [1])
        self.assertEqual(refused, 4)


if __name__ == "__main__":
    unittest.main()
