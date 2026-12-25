#!/usr/bin/env python3
"""2.79: the innkeepers' Trick or Treat (include/game/local_holiday.hpp)
against the pinned Spell.dbc, SpellDuration.dbc, spell_script_names and
spell_scripts. Needs WOWPS_DBC_DIR (the client DBC folder)."""
import os
import struct
import sys
import tarfile
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
DBC = os.environ.get("WOWPS_DBC_DIR")
EFFECT_APPLY_AURA, EFFECT_SCRIPT, EFFECT_CREATE_ITEM, AURA_DUMMY = 6, 77, 24, 4


@unittest.skipUnless(DBC, "WOWPS_DBC_DIR not set")
class TrickOrTreat(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import generate_npc_spell_profiles as g
        cls.g = g
        cls.dbc = g.Dbc(Path(DBC))
        data = (Path(DBC) / "SpellDuration.dbc").read_bytes()
        _, n, _, size, _ = struct.unpack_from("<4s4I", data)
        cls.durations = {struct.unpack_from("<I", data, 20 + i * size)[0]: struct.unpack_from("<i", data, 24 + i * size)[0] for i in range(n)}
        with tempfile.TemporaryDirectory() as d, tarfile.open(g.HERE / "spell_script_source_sql.tar.gz") as t:
            t.extract("spell_scripts.sql", d, filter="data")
            cls.db_scripts = {r["id"] & 0xffffff for r in g.sql_rows(Path(d) / "spell_scripts.sql", "spell_scripts")}

    def test_script_bindings(self):
        names = self.g.spell_script_names()
        self.assertEqual(names[24751], frozenset({"spell_hallows_end_trick_or_treat"}))
        # The costume script is bound elsewhere; Trick (24714) has no script.
        self.assertEqual({s for s, v in names.items() if "spell_hallows_end_trick" in v}, {24720, 24750})
        self.assertNotIn(24714, names)
        self.assertNotIn(24714, self.db_scripts)
        self.assertNotIn(24714, self.g.SCRIPT_EFFECT_CODED)
        trick = self.dbc.spells[24714]
        self.assertEqual((trick[71], trick[72], trick[73]), (EFFECT_SCRIPT, 0, 0))

    def test_treat_and_marker(self):
        treat = self.dbc.spells[24715]
        self.assertEqual((treat[71], treat[107], treat[72], treat[73]), (EFFECT_CREATE_ITEM, 20393, 0, 0))
        marker = self.dbc.spells[24755]
        self.assertEqual((marker[71], marker[95], self.durations[marker[40]]), (EFFECT_APPLY_AURA, AURA_DUMMY, 3600000))
        self.assertTrue(marker[7] & 0x100000, "Tricked or Treated is SPELL_ATTR3_DEATH_PERSISTENT")
        header = (ROOT / "include/game/local_holiday.hpp").read_text()
        self.assertIn("kLocalTrickOrTreatSpell = 24751, kLocalTreatItem = 20393, kLocalTrickedOrTreatedSpell = 24755", header)
        self.assertIn("kLocalTrickedOrTreatedMs = 3600000", header)

    def test_generator_admits_it(self):
        tot = self.dbc.spells[24751]
        self.assertEqual((tot[71], tot[72], tot[73]), (EFFECT_SCRIPT, 0, 0))
        self.assertTrue(self.g.trick_or_treat(24751))
        self.assertIsNone(self.g.spell_blocker(24751, self.dbc, {24751}, {}))
        self.assertEqual(self.g.SPELL_INFO[24751]["kinds"], ["trickOrTreat"])
        self.assertFalse(self.g.trick_or_treat(24750))


if __name__ == "__main__":
    unittest.main()
