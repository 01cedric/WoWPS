#!/usr/bin/env python3
"""3.54: the combat data patch_creature_combat_catalog.py adds to every catalog
creature - its base attack power, DamageModifier and creature_immunities'
Effects, Auras and ImmuneAoE - and the compiler's damage it is consistent with."""
import json
import sys
import tempfile
import shutil
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
CATALOG = ROOT / "assets/local_realm/catalog"


class CreatureCombatCatalog(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import patch_creature_combat_catalog as p
        from patch_reputation_catalog import read_pack
        cls.p = p
        cls.tables = p.load_world(ROOT / "tools/local_realm/world_source_sql.tar.gz")
        cls.npcs = read_pack(CATALOG / "npcs.pack")
        cls.templates = {r["entry"]: r for r in cls.tables["creature_template"]}
        cls.stats = {(r["level"], r["class"]): r for r in cls.tables["creature_classlevelstats"]}
        cls.sets = {r["id"]: r for r in cls.tables["creature_immunities"]}
        cls.report = json.loads((ROOT / "tools/tests/fixtures/CREATURE_COMBAT_CATALOG_REPORT.json").read_text())

    def test_every_creature_carries_the_template_values(self):
        self.assertEqual(len(self.npcs), self.report["definitions"])
        for entry, npc in self.npcs.items():
            t = self.templates[entry]
            st = self.stats.get((npc["level"], t["unit_class"]), self.stats.get((npc["level"], 1)))
            self.assertEqual(npc.get("attackPower", 0), max(0, st["attackpower"]))
            self.assertEqual(npc.get("damageModifier", 1.0), float(t["damagemodifier"]))
            immunity = self.sets.get(t["creatureimmunitiesid"]) if t["creatureimmunitiesid"] else None
            effects = sorted({int(v) for v in str(immunity["effects"]).split(",") if v.strip()}) if immunity and immunity["effects"] else []
            auras = sorted({int(v) for v in str(immunity["auras"]).split(",") if v.strip()}) if immunity and immunity["auras"] else []
            self.assertEqual(npc.get("immuneEffects", []), effects)
            self.assertEqual(npc.get("immuneAuras", []), auras)
            self.assertEqual(npc.get("immuneAoE", False), bool(immunity and immunity["immuneaoe"]))

    def test_the_damage_holds_the_same_attack_power_and_modifier(self):
        # import_world_catalog.npc_record: (damage_base + AttackPower / 14) x 2.0 x DamageModifier.
        checked = 0
        for entry, npc in self.npcs.items():
            t = self.templates[entry]
            st = self.stats.get((npc["level"], t["unit_class"]), self.stats.get((npc["level"], 1)))
            expected = max(1, round((st["damage_base"] + st["attackpower"] / 14) * 2 * t["damagemodifier"]))
            if npc["damage"] == expected:
                checked += 1
        self.assertGreater(checked, 0.95 * len(self.npcs))

    def test_report_and_known_rows(self):
        self.assertEqual(self.report["immuneAoE"], 6)  # the 20020 creatures of the full catalog (16983 had 2)
        self.assertEqual(self.report["tauntImmune"], len(self.report["tauntImmuneEntries"]))
        self.assertIn(12017, self.report["tauntImmuneEntries"])  # Broodlord Lashlayer
        broodlord = self.npcs[12017]
        self.assertEqual((broodlord["attackPower"], broodlord["damageModifier"]), (268, 25.0))
        self.assertIn(114, broodlord["immuneEffects"])
        self.assertIn(11, broodlord["immuneAuras"])
        self.assertTrue(self.npcs[18703].get("immuneAoE"))
        self.assertFalse(any(r["immunechain"] for r in self.tables["creature_immunities"]))

    def test_a_rerun_writes_the_same_files(self):
        with tempfile.TemporaryDirectory() as directory:
            copy = Path(directory) / "catalog"
            shutil.copytree(CATALOG, copy)
            report = self.p.patch(copy, self.tables)
            self.assertEqual((copy / "npcs.pack").read_bytes(), (CATALOG / "npcs.pack").read_bytes())
            self.assertEqual((copy / "manifest.json").read_bytes(), (CATALOG / "manifest.json").read_bytes())
            self.assertEqual(report, self.report)


if __name__ == "__main__":
    unittest.main()
