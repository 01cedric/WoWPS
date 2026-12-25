#!/usr/bin/env python3
"""2.81: the vehicle creatures patch_vehicle_catalog.py adds to the world
catalog, and the casts at vehicle spawns the SmartAI family carries inert."""
import collections
import json
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/local_realm"))
CATALOG = ROOT / "assets/local_realm/catalog"


class VehicleCatalog(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import patch_vehicle_catalog as v
        from patch_reputation_catalog import read_pack
        from patch_trigger_catalog import read_spawns
        cls.v = v
        cls.tables = v.load_tables(ROOT / "tools/local_realm/world_source_sql.tar.gz")
        manifest = json.loads((CATALOG / "manifest.json").read_text())
        cls.maps = {m["id"] for m in manifest["maps"]}
        cls.npcs = read_pack(CATALOG / "npcs.pack")
        cls.items = read_pack(CATALOG / "items.pack")
        cls.cells = read_spawns(CATALOG)
        cls.present = {s[0]: s for values in cls.cells.values() for s in values}

    def test_every_vehicle_spawn_is_in_the_catalog(self):
        rows = self.v.vehicle_spawns(self.tables, self.maps)
        self.assertGreaterEqual(len(rows), 900)
        templates = {r["entry"]: r for r in self.tables["creature_template"]}
        for r in rows:
            self.assertIn(r["guid"], self.present)
            self.assertEqual(self.present[r["guid"]][1], r["id1"])
            self.assertTrue(templates[r["id1"]]["vehicleid"])
            self.assertIn(r["id1"], self.npcs)
        # the phase index carries the masks that are not 1
        data = (CATALOG / "phasespawns.idx").read_bytes()
        count = struct.unpack_from("<I", data, 8)[0]
        masks = dict(struct.unpack_from("<II", data, 16 + 8 * i) for i in range(count))
        phased = [r for r in rows if r["phasemask"] != 1]
        self.assertTrue(phased)
        for r in phased:
            self.assertEqual(masks.get(r["guid"]), r["phasemask"] & 0xffffffff)

    def test_loot_is_carried_items(self):
        rows = self.v.vehicle_spawns(self.tables, self.maps)
        for e in {r["id1"] for r in rows}:
            for stack in self.npcs[e].get("loot", []):
                self.assertIn(stack["itemId"], self.items)

    def test_inert_casts_target_vehicle_spawns(self):
        text = (ROOT / "include/game/local_npc_inert_casts_generated.inc").read_text().splitlines()
        keys = [tuple(int(x.rstrip("u")) for x in line.strip("{},").split("},")[0].split(","))
                for line in text if line.startswith("{") and "sentinel" not in line]
        self.assertEqual(keys, sorted(keys))
        report = json.loads((ROOT / "tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json").read_text())
        self.assertEqual(len(keys), report["counts"]["inertGuidCastRows"])
        import os
        dbc_dir = os.environ.get("WOWPS_DBC_DIR")
        dbc_spells = self.v.dbc_rows(Path(dbc_dir) / "Spell.dbc") if dbc_dir else None  # 4.1747
        smart = {(r["entryorguid"], r["id"]): r for r in self.tables_smart()}
        creature = {r["guid"]: r for r in self.tables["creature"]}
        templates = {r["entry"]: r for r in self.tables["creature_template"]}
        for owner, row in keys:
            r = smart.get((owner, row))
            self.assertIsNotNone(r)
            # 3.23: an ADD_AURA of a spell without a unit-owned aura effect
            # (Radiation Cloud 10341) is carried inert as well.
            if r["action_type"] == 75:
                # 4.1747 since 4.1462 the generator also carries an ADD_AURA of a phase aura (SPELL_AURA_PHASE 261,
                # player_phase_cast) inert - the runtime puts it on the targets (local_phasing_extras.inc), e.g.
                # Vol'jin's WGH Phase 59062. So it is Radiation Cloud 10341 or, where the DBC is available, a phase aura.
                # 4.1847 or the Flying Fiend's Scourge Disguise Instability 51971 at the character that summoned it: the runtime
                # carries spell_scourge_disguise_instability on the disguise it ends (SCOURGE_DISGUISE_INSTABILITY).
                import generate_npc_spell_profiles as g
                if r["action_param1"] == g.SCOURGE_DISGUISE_INSTABILITY:
                    self.assertIn(owner, g.CHARACTER_SUMMONED_OWNERS)
                    self.assertEqual(r["target_type"], 23)  # SMART_TARGET_OWNER_OR_SUMMONER
                    continue
                if r["action_param1"] != 10341:
                    from generate_npc_spell_profiles import UNIT_TARGETS
                    self.assertIn(r["target_type"], UNIT_TARGETS)
                    if dbc_spells is not None:
                        self.assertIn(261, [int(dbc_spells[r["action_param1"]][95 + k]) for k in range(3)])
                continue
            # 4.1510: the generator's inert cast rows grew past vehicle seats (invisible triggers at a guid, the
            # self/victim/stored-target casts of spells it carries inert), so only the cast action itself is pinned.
            self.assertIn(r["action_type"], (11, 85, 86, 134))  # CAST, SELF_CAST, CROSS_CAST, INVOKER_CAST
            if r["target_type"] == 10 and r["target_param1"] in creature:
                self.assertIn(creature[r["target_param1"]]["id1"], templates)

    @unittest.skipUnless(__import__("os").environ.get("WOWPS_DBC_DIR"), "WOWPS_DBC_DIR not set")
    def test_boarding_index(self):
        # 2.82: vehicles.idx - the boardable templates, their seats and click conditions.
        import os
        v = self.v
        dbc = Path(os.environ["WOWPS_DBC_DIR"])
        data = (CATALOG / "vehicles.idx").read_bytes()
        magic, count, width = struct.unpack_from("<8sII", data)
        self.assertEqual((magic, width), (v.VEHICLE_MAGIC, v.VEHICLE_WIDTH))
        rows, passengers, summoned = {}, {}, {}
        for i in range(count):
            e, vid, spell, seats, controller, usable, conds = struct.unpack_from("<IIIBBBB", data, 16 + width * i)
            rows[e] = (vid, spell, seats, controller, usable, conds)
            flag_bits = struct.unpack_from("<IB", data, 16 + width * i + width - 8)[1]  # write_vehicles' trailing flags
            passengers[e], summoned[e] = bool(flag_bits & 1), bool(flag_bits & 2)  # 4.1225 passenger seats, 4.1226 entered by a script
        self.assertEqual(list(rows), sorted(rows))
        self.assertGreaterEqual(len(rows), 15)
        templates = {r["entry"]: r for r in self.tables["creature_template"]}
        spells = v.dbc_rows(dbc / "Spell.dbc")
        durations = {k: struct.unpack("<i", struct.pack("<I", r[1]))[0] for k, r in v.dbc_rows(dbc / "SpellDuration.dbc").items()}
        seats_dbc = v.dbc_rows(dbc / "VehicleSeat.dbc")
        vehicles = v.dbc_rows(dbc / "Vehicle.dbc")
        clicks = {(r["npc_entry"], r["spell_id"]): r for r in v.vehicle_sources()["npc_spellclick_spells"]}
        # 4.1430 a ride at TARGET_UNIT_NEARBY_ENTRY finds the vehicle its implicit-target conditions name (CONDITION_OBJECT_ENTRY_GUID
        # of a creature), or 4.1781 without any such condition the clicked vehicle (cast_flags 1: SelectImplicitNearbyTargets'
        # explicit unit); cast_flags 3 (the clicker casts at itself) only for a named vehicle.
        named, conditioned = collections.defaultdict(set), set()
        for c in v.conditions_rows(ROOT / "tools/local_realm/vendor_source_sql.tar.gz"):
            if c["sourcetypeorreferenceid"] == 13:
                conditioned.add(c["sourceentry"])
                if c["conditiontypeorreference"] == 31 and c["conditionvalue1"] == 3 and not c["negativecondition"]:
                    named[c["sourceentry"]].add(c["conditionvalue2"])
        spawned = {r["id1"] for r in self.tables["creature"]}
        for e, (vid, spell, seats, controller, usable, conds) in rows.items():
            # A boarded template the world places has its definition. 4.1430 an item ride's second Vrykul Harpoon Gun 27993
            # (50331's condition names 27992 and 27993) has none: AzerothCore neither spawns nor summons it.
            if not (summoned[e] and e not in spawned):
                self.assertIn(e, self.npcs)
            self.assertEqual(templates[e]["vehicleid"], vid)
            if summoned[e]:
                # 4.1226 / 4.1430 / 4.1662 / 4.1788 a vehicle its summoning, an item's ride or a script boards (no click): the
                # ride is a CONTROL_VEHICLE spell.
                self.assertIn((v.EFFECT_APPLY_AURA, v.AURA_CONTROL_VEHICLE),
                              [(spells[spell][71 + k], spells[spell][95 + k]) for k in range(3)], e)
            else:
                flags = clicks[(e, spell)]["cast_flags"]
                nearby = e in named[spell] or (flags == 1 and spell not in conditioned)
                self.assertTrue(v.ride_spell(spell, spells, durations, nearby), e)
                # boarding(): cast_flags 0 / 1 (the vehicle or the clicker casts at the vehicle), 3 only for a named vehicle
                self.assertTrue(flags in (0, 1) or (flags == 3 and e in named[spell]), e)
                self.assertIn(clicks[(e, spell)]["user_type"], (0, 1), e)
            seat_ids = vehicles[vid][6:14]
            if passengers[e]:
                # 4.1225 seats a character only sits in (no free seat with SEAT_CAN_CONTROL, or a script / accessory / escort
                # moves the hull): the first usable seat, the creature's own AI flies it.
                self.assertEqual(controller, min(i for i in range(8) if usable >> i & 1), e)
            else:
                self.assertTrue(seats_dbc[seat_ids[controller]][1] & v.SEAT_CAN_CONTROL, e)
            for i in range(8):
                self.assertEqual(bool(usable >> i & 1), bool(i < seats and seat_ids[i] and v.seat_usable(seats_dbc[seat_ids[i]])))
        # Horde Siege Tank: four seats, driver 0, quest 11652 taken.
        self.assertEqual(rows[25334][:5], (26, 46598, 4, 0, 0xF))
        self.assertEqual(rows[25334][5], 1)
        report = json.loads((ROOT / "tools/tests/fixtures/VEHICLE_CATALOG_REPORT.json").read_text())
        self.assertEqual(report["boardable"], len(rows))

    @unittest.skipUnless(__import__("os").environ.get("WOWPS_DBC_DIR"), "WOWPS_DBC_DIR not set")
    def test_vehicle_kits(self):
        # 2.83: vehiclekits.idx - the action bars from creature_template_spell.
        import os
        v = self.v
        dbc = Path(os.environ["WOWPS_DBC_DIR"])
        data = (CATALOG / "vehiclekits.idx").read_bytes()
        magic, count, width = struct.unpack_from("<8sII", data)
        self.assertEqual((magic, width), (v.KIT_MAGIC, v.KIT_WIDTH))
        boarding = (CATALOG / "vehicles.idx").read_bytes()
        bcount = struct.unpack_from("<I", boarding, 8)[0]
        vehicle_ids = {struct.unpack_from("<I", boarding, 16 + v.VEHICLE_WIDTH * i + 4)[0] for i in range(bcount)}
        # 4.1580 a template's own bar (VEHICLE_ENTRY_KIT_BIT | entry) for a boarded entry; 4.1428 a puppet's bar.
        vehicle_ids |= {v.VEHICLE_ENTRY_KIT_BIT | struct.unpack_from("<I", boarding, 16 + v.VEHICLE_WIDTH * i)[0] for i in range(bcount)}
        vehicle_ids |= {v.POSSESS_VEHICLE_BIT | e for e in v.POSSESS_PORTED_SPELLS}
        vehicle_ids |= {v.VEHICLE_ENTRY_KIT_BIT | e for e in v.BAR_SWAP_TEMPLATES.values()}
        # 4.1591 a bar a script sets with no template behind it (SCRIPT_BARS) rides on VEHICLE_ENTRY_KIT_BIT | its bar entry.
        vehicle_ids |= {v.VEHICLE_ENTRY_KIT_BIT | alt for alt, _, _ in v.SCRIPT_BARS.values()}
        spells = v.dbc_rows(dbc / "Spell.dbc")
        kits = {}
        for i in range(count):
            base = 16 + width * i
            vid = struct.unpack_from("<I", data, base)[0]
            self.assertIn(vid, vehicle_ids)
            # 4.1227 each ability adds a u32 hit entry and a u32 credit entry (56 bytes, WPVKIT2).
            kits[vid] = [struct.unpack_from("<IIIIBBBBffffIIfII", data, base + 24 + 56 * s) for s in range(6)]
        self.assertEqual(sorted(kits), list(kits))
        casts = v.dbc_rows(dbc / "SpellCastTimes.dbc")
        templates = {r["entry"]: r for r in self.tables["creature_template"]}
        report = json.loads((ROOT / "tools/tests/fixtures/VEHICLE_CATALOG_REPORT.json").read_text())
        spell_keyed = {v.TOURNAMENT_DEFEND, v.TOURNAMENT_DEFEND_TOC, v.REFRESH_MOUNT} | set(v.PORTED_QUEST_ABILITIES)
        kinds = collections.Counter()
        for vid, abilities in kits.items():
            self.assertTrue(any(a[0] for a in abilities))
            for a in abilities:
                if not a[0]:
                    continue
                (spell, cost, cooldown, damage, seat_mask, school, power, interrupt, rng, speed, gravity, radius, lifetime,
                 cast_ms, area, hit, credit) = a
                row = spells[spell]
                effects = [(row[71 + k], row[86 + k], row[89 + k]) for k in range(3) if row[71 + k]]
                # Every ability: a seat, the spell's own recovery, range and area in bounds, the hull's power.
                self.assertTrue(0 < seat_mask < 256 and 100 <= cooldown <= v.MAX_VEHICLE_COOLDOWN_MS, spell)
                self.assertTrue(0 < rng <= 60 and 0 <= area <= 40 and power in (0, 1, 2) and (power or not cost), spell)
                # 4.1505 a cast time up to MAX_VEHICLE_CAST_MS is the spell's own (SpellCastTimes.dbc; the hull's cast bar),
                # broken by a move when the spell has SPELL_INTERRUPT_FLAG_MOVEMENT; an instant one never is.
                self.assertTrue(0 <= cast_ms <= v.MAX_VEHICLE_CAST_MS, spell)
                if cast_ms:
                    self.assertEqual(cast_ms, casts[row[28]][1], spell)
                    self.assertEqual(interrupt, 1 if row[31] & v.SPELL_INTERRUPT_FLAG_MOVEMENT else 0, spell)
                else:
                    self.assertEqual(interrupt, 0 if spell in v.IGB_CANNON_ABILITIES else 1, spell)
                if hit == v.NPC_CAST_ABILITY:                 # 4.1427 the hull casts it as a creature, by target kind
                    kinds["npc"] += 1
                    self.assertTrue(credit in (0, 1, 2, 4, 5) and not damage and not speed and not cast_ms, spell)
                elif hit == v.DELIVERY_ABILITY:               # 4.1430 a delivery: the credit where the focus allows
                    kinds["delivery"] += 1
                    self.assertTrue(spell in report["deliveries"] and not damage and not speed and credit < 0x1000000, spell)
                elif hit == v.SCRIPTED_ABILITY:               # 4.1436 a ported SpellScript, by script id
                    kinds["scripted"] += 1
                    self.assertEqual(credit, v.IGB_CANNON_ABILITIES.get(spell, v.SCRIPTED_VEHICLE_ABILITIES.get(spell)), spell)
                    self.assertFalse(speed, spell)
                elif hit == v.DESTINATION_ABILITY:            # 4.1543 the driver's ground point: the jump and / or impact
                    kinds["destination"] += 1
                    self.assertTrue(spell in report["destinations"] and not damage and not speed, spell)
                    self.assertLess(credit & ~v.DESTINATION_JUMP, 0x1000000, spell)
                elif hit == v.GROUND_IMPACT_ABILITY:          # P14 a ground aura zone, at a missile's landing point or the hull
                    kinds["ground"] += 1
                    self.assertTrue(damage > 0 and area > 0 and credit, spell)
                    if speed:
                        self.assertEqual(effects[0][:2], (v.EFFECT_TRIGGER_MISSILE, v.TARGET_DEST_TRAJ), spell)
                        self.assertAlmostEqual(gravity, v.MOVEMENT_GRAVITY, places=3)
                elif hit:                                     # 4.1227 a quest ability at the nearest creature of the entry
                    kinds["nearby"] += 1
                    self.assertTrue(hit in templates and not damage and not speed, spell)
                    self.assertLess(credit & ~v.QUEST_ABILITY_KILLS, 0x1000000, spell)
                elif speed:                                   # an aimed missile at TARGET_DEST_TRAJ
                    kinds["missile"] += 1
                    self.assertTrue(damage > 0, spell)
                    # Spell::EffectTriggerMissileSpell, or P14 a direct trajectory strike (SCHOOL_DAMAGE at TARGET_DEST_TRAJ)
                    self.assertIn(effects[0][:2], ((v.EFFECT_TRIGGER_MISSILE, v.TARGET_DEST_TRAJ), (v.EFFECT_SCHOOL_DAMAGE, v.TARGET_DEST_TRAJ)), spell)
                    self.assertAlmostEqual(gravity, v.MOVEMENT_GRAVITY, places=3)
                elif spell in spell_keyed:                    # the runtime keys these by spell (Defend, Refresh Mount, rescues)
                    kinds["keyed"] += 1
                    self.assertFalse(damage, spell)
                elif spell in v.PORTED_ABILITIES:             # 4.1252 the damage of the spell a ported script casts
                    kinds["ported"] += 1
                    self.assertTrue(damage > 0, spell)
                else:                                         # a direct strike: SCHOOL_DAMAGE only
                    kinds["direct"] += 1
                    self.assertTrue(damage > 0 and all(e[0] == v.EFFECT_SCHOOL_DAMAGE for e in effects), spell)
        self.assertEqual(sum(kinds.values()), report["abilities"])
        self.assertTrue(all(kinds[k] for k in ("npc", "delivery", "scripted", "destination", "ground", "nearby", "missile", "keyed",
                                               "ported", "direct")), kinds)
        # Valkyrion Harpoon Gun: Flaming Harpoon (55812 -> 55896: 657..843 Fire in 7 yd).
        harpoon = kits[213][0]
        self.assertEqual(harpoon[:4], (55812, 0, 2000, 750))
        self.assertEqual((harpoon[5], harpoon[9]), (4, 35.0))
        self.assertAlmostEqual(harpoon[14], 7.0)
        report = json.loads((ROOT / "tools/tests/fixtures/VEHICLE_CATALOG_REPORT.json").read_text())
        self.assertEqual(report["kits"], len(kits))

    def tables_smart(self):
        import generate_npc_spell_profiles as g
        return [r for r in g.load_tables()["smart_scripts"] if r["source_type"] in (0, 9)]


if __name__ == "__main__":
    unittest.main()
