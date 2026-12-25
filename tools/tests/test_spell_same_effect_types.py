#!/usr/bin/env python3
"""3.56: the guessed aura types of the EXCLUSIVE_SAME_EFFECT groups
(generate_spell_same_effect_types.py) - a rerun writes the same header, and the
groups the character debuffs meet hold the types the reference guesses."""
import os
import re
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
HEADER = ROOT / "include/game/local_spell_same_effect_types_generated.inc"
DBC = Path(os.environ.get("WOWPS_DBC_DIR", "Data/dbc"))


@unittest.skipUnless((DBC / "Spell.dbc").exists(), "needs the build-12340 DBC files (WOWPS_DBC_DIR)")
class SameEffectTypes(unittest.TestCase):
    def test_a_rerun_writes_the_same_header(self):
        import generate_spell_same_effect_types as gen
        with tempfile.TemporaryDirectory() as directory:
            gen.generate(DBC, Path(directory))
            self.assertEqual((Path(directory) / HEADER.name).read_text(), HEADER.read_text())

    def test_known_groups(self):
        rows = {tuple(int(v) for v in re.findall(r"\d+", line)) for line in HEADER.read_text().splitlines() if line.startswith("{")}
        self.assertIn((1015, 101, 0), rows)  # Sunder Armor / Expose Armor / Acid Spit: major armor
        self.assertIn((1019, 101, 0), rows)  # Faerie Fire / Curse of Weakness / Sting / Spore Cloud: minor armor
        self.assertIn((1101, 87, 0), rows)   # Curse of the Elements / Ebon Plague / Earth and Moon
        self.assertIn((1051, 186, 0), rows)  # Faerie Fire / Misery
        self.assertTrue({(1059, 138, 0), (1059, 140, 0), (1059, 192, 0)} <= rows)  # the haste subgroup
        # Faerie Fire and Faerie Fire (Feral) tie 101 and 186 in their own group.
        self.assertEqual({r for r in rows if r[0] == 1016}, {(1016, 101, 1), (1016, 186, 1)})


if __name__ == "__main__":
    unittest.main()
