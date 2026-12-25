#!/usr/bin/env python3
"""The item enchantments of the consumables (4.135).

Player::CastItemUseSpell casts an armor kit's, a sharpening stone's or an
enchanting scroll's on-use spell at the item target the client picked; its one
effect is SPELL_EFFECT_ENCHANT_ITEM (53, Spell::EffectEnchantItemPerm: the
PERM_ENCHANTMENT_SLOT) or SPELL_EFFECT_ENCHANT_ITEM_TEMPORARY (54,
Spell::EffectEnchantItemTmp: the TEMP_ENCHANTMENT_SLOT for an hour), and
Spell::CheckItems gates the target item (Item::IsFitToSpellRequirements, the
spell's BaseLevel against the item's RequiredLevel or ItemLevel unless
SPELL_ATTR2_ALLOW_LOW_LEVEL_BUFF, a cast item's MaxLevel against its
ItemLevel). Player::ApplyEnchantment then adds the enchantment's effects while
the item is worn.

This tool reads the client Spell.dbc / SpellItemEnchantment.dbc (build 12340)
for every spell of include/game/local_item_use_spells_generated.inc whose only
effect is 53 or 54 with no unit target, and keeps the enchantments whose every
effect this realm applies - ITEM_ENCHANTMENT_TYPE_DAMAGE (2), RESISTANCE (4)
and the STAT (5) modifiers of the stat model (mana, health, the five
attributes, defense / dodge / parry / block / melee hit / melee crit /
expertise ratings, block value; 4.136 attack power, ranged attack power,
mana per 5 seconds, spell power; 4.140 hit, crit, resilience and haste ratings
of every attack type) - with no EnchantmentCondition and no
required skill; a temporary one must be a weapon's. The item_template levels of
the weapons and armor a level rule can refuse are copied from the pinned
world_source_sql.tar.gz. Output:

    include/game/local_item_enchant_spells_generated.inc
        {spell, enchant, permanent, itemClass, subclassMask, inventoryTypeMask,
         baseLevel, maxLevel, allowLowLevel, durationMs},
    include/game/local_item_enchantments_generated.inc
        {id, requiredLevel, {type x3}, {amount x3}, {arg x3}},
    include/game/local_item_enchant_levels_generated.inc
        {item, checkLevel (RequiredLevel or ItemLevel), itemLevel},

each sorted by its first column. A rerun writes the same files.
"""
from __future__ import annotations
import argparse, re, struct, tarfile, tempfile, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
STAT_MODS = {0, 1, 3, 4, 5, 6, 7, 12, 13, 14, 15, 16, 19, 31, 32, 35, 36, 37, 38, 39, 43, 44, 45, 46, 48}  # 4.196 46 health regen, 4.211 44 armor penetration
# Spell::EffectEnchantItemTmp's duration exceptions (seconds); the default is an hour.
TMP_DURATION = {37360: 300, 8087: 600, 8088: 600, 8089: 600, 8090: 600, 8532: 600, 9092: 600, 43699: 600, 45731: 600,
                3594: 1800, 3595: 1800, 6650: 1800, 38615: 1800}


def dbc(directory: Path, name: str):
    blob = (directory / f'{name}.dbc').read_bytes()
    magic, count, fields, size, _ = struct.unpack_from('<4s4I', blob)
    if magic != b'WDBC' or size != fields * 4:
        raise ValueError(name)
    return {r[0]: r for r in (struct.unpack_from(f'<{fields}I', blob, 20 + i * size) for i in range(count))}


def i32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


# 4.137 ITEM_ENCHANTMENT_TYPE_EQUIP_SPELL (3): Player::ApplyEnchantment casts the
# spell on the wearer. A spell whose every effect is APPLY_AURA on the caster
# with a fixed amount, no proc, of an aura the stat model applies becomes the
# enchantment's own effects: MOD_STAT (29: one stat, or all at MiscValue -1 -
# written as STAT arg 1000), MOD_INCREASE_HEALTH (34: STAT health),
# MOD_RESISTANCE (22: type 104, the school mask as arg) and MOD_DAMAGE_DONE of
# the magic schools (13: type 113, the school mask as arg).
AURA_STAT = {0: 4, 1: 3, 2: 7, 3: 5, 4: 6}


# 4.146 the CombatRating bits localTimedRating reads (SPELL_AURA_MOD_RATING, 189).
RATING_BITS = sum(1 << b for b in (1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 15, 16, 17, 18, 19, 23, 24))


# 4.219 the spell ids an AzerothCore script handles (spell_script_names, spell_scripts,
# or cited in its sources): a DUMMY aura of any other does nothing.
SCRIPTED = set()


def proc_equip_spell(spells, spell_id):
    # 4.936 one PROC_TRIGGER_SPELL (42) at the caster with a triggered spell, no other effect.
    q = spells.get(spell_id)
    if not q:
        return False
    used = [j for j in range(3) if q[71 + j]]
    return len(used) == 1 and q[71 + used[0]] == 6 and q[95 + used[0]] == 42 and q[86 + used[0]] == 1 and \
        not q[89 + used[0]] and q[116 + used[0]] != 0


# 4.939 spell_item_with_mount_speed: the equip DUMMY casts its effect spell while the wearer is level 70 or lower.
MOUNT_SPEED_SCRIPT = {7215: 59916, 48776: 48383, 48777: 48402}


def equip_effects(spells, spell_id, mods=None):
    q = spells.get(spell_id)
    # 4.939 the effect spell's MOD_MOUNTED_SPEED_NOT_STACK (172 -> type 240) and MOD_MOUNTED_SPEED_ALWAYS
    # (130 -> type 241), the level limit 70 as arg; its flight-speed twins (209, 211) are left to the flying model.
    if spell_id in MOUNT_SPEED_SCRIPT:
        child = spells.get(MOUNT_SPEED_SCRIPT[spell_id])
        if not child:
            return None
        out = []
        for j in range(3):
            if child[71 + j] == 6 and child[86 + j] == 1 and child[95 + j] in (130, 172) and child[74 + j] == 1:
                out.append((241 if child[95 + j] == 130 else 240, i32(child[80 + j]) + 1, 70))
        return out or None
    # 4.219 an equip spell of SPELL_AURA_DUMMY alone at the wearer that no script
    # handles (Minor Mount Speed 13927, Comfortable Insoles 32427): the enchantment
    # applies, the aura does nothing (AuraEffect::HandleAuraDummy).
    if q and spell_id not in SCRIPTED and not q[34] and not q[36] and \
            all(q[71 + j] == 6 and q[95 + j] == 4 and q[86 + j] == 1 and not q[89 + j] and not q[98 + j] and not q[116 + j]
                for j in range(3) if q[71 + j]) and q[71]:
        return []
    # 4.360 an equip spell of PROC_TRIGGER_SPELL alone at the wearer on a taken melee
    # swing or melee-class spell (procFlags 0x28) whose child is one SCHOOL_ABSORB at
    # the wearer for as long as it lasts (Minor / Lesser Absorption): type 42 (the
    # ProcChance, the child as arg) and type 69 (the child's amount, its school mask).
    if q and [q[71 + j] for j in range(3)] == [6, 0, 0] and q[95] == 42 and q[86] == 1 and not q[89] and \
            q[34] == 0x28 and 0 < q[35] <= 100 and not q[36] and q[116]:
        child = spells.get(q[116])
        if child and [child[71 + j] for j in range(3)] == [6, 0, 0] and child[95] == 69 and child[86] == 1 and \
                not child[89] and child[74] == 1 and 0 < child[110] < 128 and not child[34] and \
                i32(child[40]) == 21 and 0 < i32(child[80]) + 1 <= 100000:
            return [(42, q[35], q[116]), (69, i32(child[80]) + 1, child[110])]
    # 4.160 a DAMAGE_SHIELD's proc flags are never read (Unit::DealDamageShieldDamage).
    shield = q is not None and [q[71 + j] for j in range(3)] == [6, 0, 0] and q[95] == 43
    if not q or (q[34] and not shield) or q[36]:
        return None
    out = []
    for j in range(3):
        if not q[71 + j]:
            continue
        # 4.201 a later effect without a target lands on the explicit one: the wearer.
        if q[71 + j] != 6 or not (q[86 + j] == 1 or (j and not q[86 + j] and q[86] == 1)) or q[89 + j] or (q[74 + j] > 1 and not shield) or q[116 + j]:
            return None
        aura, misc, amount = q[95 + j], i32(q[110 + j]), i32(q[80 + j]) + 1
        if aura == 29 and misc == -1:
            out.append((5, amount, 1000))
        elif aura == 29 and misc in AURA_STAT:
            out.append((5, amount, AURA_STAT[misc]))
        elif aura == 34:
            out.append((5, amount, 1))
        elif aura == 22 and 0 < misc < 128:
            out.append((104, amount, misc))
        elif aura == 13 and 0 < misc < 128 and not misc & 1:
            out.append((113, amount, misc))
        # 4.146 MOD_RATING (type 189, the CombatRating mask as arg) and an
        # ADD_PCT_MODIFIER of SPELLMOD_DAMAGE / DOT (Firestone, Spellstone): the
        # modifier rides kLocalItemEnchantSpellMods while the item is worn.
        elif aura == 189 and misc > 0 and not misc & ~RATING_BITS:
            out.append((189, amount, misc))
        # 4.157 MOD_SKILL (a gathering glove's +skill: type 130, the skill as arg),
        # Player::GetSkillValue's temporary bonus.
        elif aura == 30 and 0 < misc < 1000 and amount > 0:
            out.append((130, amount, misc))
        # 4.158 MOD_THREAT of a school mask (type 110: ThreatMgr's per-school
        # multiplier) and MOD_INCREASE_SPEED (type 131: Unit::UpdateSpeed's
        # largest positive modifier).
        elif aura == 10 and 0 < misc < 128 and -100 < amount <= 100:
            out.append((110, amount, misc))
        # 4.160 DAMAGE_SHIELD (a shield spike: type 143, the equip spell as arg),
        # the amount the dice's midpoint as the local ruleset takes it.
        elif aura == 43 and not misc and q[213] == 0 and amount > 0:
            out.append((143, amount + (q[74 + j] - 1) // 2 if q[74 + j] > 1 else amount, spell_id))
        # 4.201 Unit::MeleeDamageBonusDone's creature-type terms (the slayers): MOD_DAMAGE_DONE_CREATURE
        # (type 159), MOD_MELEE / RANGED_ATTACK_POWER_VERSUS (202 / 231), the creature type mask as arg.
        # 4.202 MOD_SHIELD_BLOCKVALUE (158): the SHIELD_BLOCK_VALUE FLAT_MOD of ITEM_MOD_BLOCK_VALUE
        # (STAT 48); MOD_HEALTH_REGEN_IN_COMBAT (161, type 161): Player::RegenerateHealth's every-tick term.
        elif aura == 158 and not misc and amount > 0:
            out.append((5, amount, 48))
        elif aura == 161 and not misc and amount > 0:
            out.append((161, amount, 0))
        # 4.203 MECHANIC_DURATION_MOD_NOT_STACK (234, type 234, the mechanic's bit as arg): the weapon
        # chains' disarm reduction, Unit::CalcSpellDuration's strongest one.
        elif aura == 234 and 0 < misc < 32 and -100 <= amount < 0:
            out.append((234, amount, 1 << misc))
        # 4.204 MOD_STEALTH_LEVEL of STEALTH_GENERAL (154, type 154): AuraEffect::HandleModStealthLevel
        # adds it to m_stealth, read only while the wearer is stealthed.
        elif aura == 154 and not misc and amount > 0:
            out.append((154, amount, 0))
        elif aura in (59, 102, 131) and 0 < misc < 0x800 and amount > 0:
            out.append(({59: 159, 102: 202, 131: 231}[aura], amount, misc))
        elif aura == 31 and not misc and 0 < amount <= 100:
            out.append((131, amount, 0))
        # 4.265 MOD_FLAT_SPELL_DAMAGE_VERSUS (type 180, the creature type mask as arg):
        # Unit::SpellDamageBonusDone's DoneTotal at a victim of the type (Blessed Wizard Oil).
        elif aura == 180 and 0 < misc < 0x10000:
            out.append((180, amount, misc))
        # 4.159 MOD_TARGET_RESISTANCE of a school mask (type 123: the caster's
        # term in Unit::GetEffectiveResistChance - spell penetration is negative).
        elif aura == 123 and 0 < misc < 128 and -1000 <= amount < 0:
            out.append((123, amount, misc))
        elif aura == 108 and misc in (0, 22) and q[208] and mods is not None and \
                any(q[122 + 3 * j + m] for m in range(3)):
            mods.append((q[208], misc, 1, amount) + tuple(q[122 + 3 * j + m] for m in range(3)))
        else:
            return None
    return out or (None if mods is None or not mods else [])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dbc', type=Path)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--include', type=Path, default=HERE.parent.parent / 'include/game')
    # 4.148 the pinned AzerothCore spell_enchant_proc_data.sql: without it the
    # COMBAT_SPELL enchantments (type 1) are left out.
    parser.add_argument('--enchant-proc-sql', type=Path)
    # 4.219 the pinned AzerothCore checkout: its scripted spell ids.
    parser.add_argument('--azerothcore', type=Path)
    args = parser.parse_args()
    if args.azerothcore:
        for table in ('spell_script_names.sql', 'spell_scripts.sql'):
            text = (args.azerothcore / 'data/sql/base/db_world' / table).read_text(errors='replace')
            SCRIPTED.update(abs(int(x)) for x in re.findall(r'\(\s*(-?\d+)\s*,', text))
        for path in (args.azerothcore / 'src/server').rglob('*.[ch]*'):
            SCRIPTED.update(int(x) for x in re.findall(r'\b(\d{3,6})\b', path.read_text(errors='replace')))
    else:
        SCRIPTED.add(-1)  # without the checkout no dummy is taken as inert
    use = (args.include / 'local_item_use_spells_generated.inc').read_text()
    spell_ids = {int(m.group(1)) for m in re.finditer(r'^\{\d+u,(\d+)u,', use, re.M)}
    # 4.983 the enchanter's own enchant spells (SkillLineAbility of Enchanting 333): the same item enchant
    # spell rows, cast from the trade skill at an item of the caster's.
    ability = (args.dbc / 'SkillLineAbility.dbc').read_bytes()
    _, count, fields, size, _ = struct.unpack_from('<4s4I', ability)
    for i in range(count):
        row = struct.unpack_from(f'<{fields}I', ability, 20 + i * size)
        if row[1] == 333:
            spell_ids.add(row[2])
    spell_ids = sorted(spell_ids)
    spells, enchants = dbc(args.dbc, 'Spell'), dbc(args.dbc, 'SpellItemEnchantment')
    imbue = (args.include / 'local_weapon_imbue_generated.inc').read_text()
    taken = {int(m.group(1)) for m in re.finditer(r'^\{(\d+)u,', imbue, re.M)}
    # 4.148 the rogue poisons' and weapon oils' COMBAT_SPELL enchantments keep their own path.
    poison = (args.include / 'local_rogue_poison_generated.inc').read_text()
    taken |= {int(m.group(1)) for m in re.finditer(r'^\{(\d+)u,', poison, re.M)} | {25, 26}
    rows, used, spell_mods = [], {}, {}
    procs, combat_procs = {}, {}
    if args.enchant_proc_sql:
        text = args.enchant_proc_sql.read_text()
        for m in re.finditer(r'\((\d+),(\d+),([\d.]+),(\d+),(\d+)\)', text):
            procs[int(m.group(1))] = (int(m.group(2)), float(m.group(3)), int(m.group(4)), int(m.group(5)))
    for sid in spell_ids:
        r = spells.get(sid)
        if not r:
            continue
        effects = [r[71 + k] for k in range(3)]
        if effects[0] not in (53, 54) or effects[1] or effects[2] or r[86] or r[89] or r[116]:
            continue
        e = enchants.get(r[110])
        # 4.218 a profession enchantment (requiredSkill, requiredSkillRank) is kept:
        # Player::ApplyEnchantment skips it below the rank.
        if not e or e[34] or e[0] in taken:
            continue
        effects_out, ok, mods, absent = [], True, [], False
        for t, n, a in zip(e[2:5], e[5:8], e[11:14]):
            # 4.1908 an EQUIP_SPELL / COMBAT_SPELL naming a spell neither the client Spell.dbc nor AzerothCore holds (the
            # Blessed / Righteous Weapon Coatings' 45396 / 45398, the Fel Firestone's 55157): Player::ApplyEnchantment's
            # CastSpell and Player::CastItemCombatSpell find no SpellInfo and do nothing - the slot is inert.
            if t in (1, 3) and a and a not in spells:
                absent = True
                continue
            if t == 3:
                resolved = equip_effects(spells, a, mods)
                if resolved is None and proc_equip_spell(spells, a):
                    # 4.936 an EQUIP_SPELL of one PROC_TRIGGER_SPELL at the wearer (Spellsurge, Black Magic):
                    # kept as type 3 with the spell; its proc rides the worn items' equip procs
                    # (generate_item_equip_spells.py keys it by the enchantment).
                    effects_out.append((3, 0, a))
                elif resolved is None:
                    ok = False
                else:
                    effects_out += resolved
            elif t == 1:
                # 4.148 ITEM_ENCHANTMENT_TYPE_COMBAT_SPELL (Player::CastItemCombatSpell):
                # a child cast at the struck unit (every effect at the enemy
                # target), no procEx / attributeMask filter in spell_enchant_proc_data.
                child = spells.get(a)
                proc = procs.get(e[0], (0, 0.0, 0, 0))
                # 4.149 or a positive child cast on the wearer (every effect at the
                # caster), spell_enchant_proc_data's attributeMask EXCLUSIVE (1) /
                # WHITE_HIT (2) kept for the proc.
                at_enemy = child and all(child[86 + j] == 6 and not child[89 + j] for j in range(3) if child[71 + j])
                at_self = child and all(child[86 + j] == 1 and not child[89 + j] for j in range(3) if child[71 + j])
                # 4.937 or a heal of the wearer's party around it (Battlemaster's 28005: HEAL at
                # TARGET_UNIT_CASTER_AREA_PARTY), cast triggered by the wearer.
                at_party = child and all(child[71 + j] == 10 and child[86 + j] == 20 and not child[89 + j] for j in range(3) if child[71 + j])
                # P13 or a strike at the enemies around the struck unit (Fiery Blaze 6297: SCHOOL_DAMAGE at TARGET_UNIT_DEST_AREA_ENEMY
                # alone - Spell::InitExplicitTargets puts the destination at the unit CastItemCombatSpell casts it at).
                at_area = child and child[71] and all(child[71 + j] == 2 and child[86 + j] == 16 and not child[89 + j]
                                                      for j in range(3) if child[71 + j])
                if not args.enchant_proc_sql or not child or proc[2] or proc[3] & ~3 or not (n or proc[0] or proc[1]) or \
                        not (at_enemy or at_self or at_party or at_area):
                    ok = False
                else:
                    effects_out.append((1, i32(n), a))
                    combat_procs[e[0]] = (proc[0], proc[1], proc[3])
            elif t == 7:
                # 4.361 ITEM_ENCHANTMENT_TYPE_USE_SPELL (Player::CastItemUseSpell's enchantment
                # loop): the worn item's use casts the child - a SCHOOL_DAMAGE at the enemy
                # alone (Hand-Mounted Pyro Rocket).
                # 4.362 or auras at the wearer alone (Flexweave Underlay's Parachute), or
                # spell_item_nitro_boots's DUMMY (55004: Nitro Boosts or its backfire); both scripted,
                # their scripts ported at the use (local_gameplay.cpp).
                child = spells.get(a)
                damage = child and [child[71 + j] for j in range(3)] == [2, 0, 0] and child[86] == 6 and not child[89]
                self_auras = child and child[71] and all((child[71 + j] == 6 and child[86 + j] == 1 and not child[89 + j])
                                                         for j in range(3) if child[71 + j])
                # 4.363 or auras at the enemies around the wearer (TARGET_SRC_CASTER /
                # UNIT_SRC_AREA_ENEMY: the Electromagnetic Pulse's stun of mechanicals).
                area = child and child[71] and all((child[71 + j] == 6 and child[86 + j] == 22 and child[89 + j] == 15)
                                                   or (child[71 + j] == 64 and not child[86 + j]) for j in range(3) if child[71 + j])
                if area:
                    effects_out.append((7, 0, a))
                elif a in (55001, 55004) and child:
                    effects_out.append((7, 0, a))
                elif not child or not (damage or self_auras) or child[116] or child[117] or child[118] or child[34] or a in SCRIPTED:
                    ok = False
                else:
                    effects_out.append((7, 0, a))
            elif t:
                if t not in (2, 4, 5) or (t == 5 and a not in STAT_MODS) or (t == 4 and a > 6) or not n:
                    ok = False
                effects_out.append((t, i32(n), a))
        inert = ok and not effects_out and not mods and (any(t == 3 for t in e[2:5]) or absent)
        if not ok or not (effects_out or mods or inert) or len(effects_out) > 3:
            continue
        cls = i32(r[68])
        permanent = effects[0] == 53
        # 4.264 Spell::EffectEnchantItemTmp puts a temporary enchantment on any item the spell
        # fits, armor too (Comfortable Insoles, Runes of Warding).
        if cls not in (2, 4):
            continue
        duration = 0 if permanent else TMP_DURATION.get(sid, 3600) * 1000
        rows.append((sid, e[0], 1 if permanent else 0, cls, r[69], r[70], r[38], r[37], 1 if r[6] & 0x8 else 0, duration))
        used[e[0]] = (e[37], e[35], e[36], effects_out + [(0, 0, 0)] * (3 - len(effects_out)))
        spell_mods[e[0]] = mods
    rows.sort()
    out = ['// AzerothCore ' + PIN + ' / client Spell.dbc (build 12340): the item enchant spells of the consumables '
           '{spell, enchant, permanent, itemClass, subclassMask, inventoryTypeMask, baseLevel, maxLevel, allowLowLevel, '
           'durationMs}; generated by tools/local_realm/generate_item_enchant_spells.py.']
    out += ['{%du,%du,%d,%d,0x%xu,0x%xu,%du,%du,%d,%du},' % row for row in rows]
    (args.include / 'local_item_enchant_spells_generated.inc').write_text('\n'.join(out) + '\n')
    out = ['// Client SpellItemEnchantment.dbc (build 12340) rows the item enchant spells name {id, requiredLevel, requiredSkill, requiredSkillRank, '
           '{type x3}, {amount x3}, {arg x3}}; generated by tools/local_realm/generate_item_enchant_spells.py.']
    for eid in sorted(used):
        level, skill, rank, fx = used[eid]
        out.append('{%du,%du,%du,%du,{%du,%du,%du},{%d,%d,%d},{%du,%du,%du}},' %
                   ((eid, level, skill, rank) + tuple(f[0] for f in fx) + tuple(f[1] for f in fx) + tuple(f[2] for f in fx)))
    (args.include / 'local_item_enchantments_generated.inc').write_text('\n'.join(out) + '\n')
    out = ['// Client Spell.dbc (build 12340): the ADD_PCT_MODIFIER spell modifiers of the item enchantments\' equip spells '
           '{enchant, spellFamily, operation, percentage, amount, {mask x3}}; generated by '
           'tools/local_realm/generate_item_enchant_spells.py.']
    for eid in sorted(spell_mods):
        for m in spell_mods[eid]:
            out.append('{%du,%du,%du,%d,%d,{0x%xu,0x%xu,0x%xu}},' % ((eid,) + tuple(m[:2]) + (m[2], m[3]) + tuple(m[4:])))
    (args.include / 'local_item_enchant_spell_mods_generated.inc').write_text('\n'.join(out) + '\n')
    out = ['// AzerothCore ' + PIN + ' spell_enchant_proc_data of the item enchantments\' COMBAT_SPELL effects '
           '{enchant, customChance, PPMChance, attributeMask}; generated by tools/local_realm/generate_item_enchant_spells.py.']
    for eid in sorted(combat_procs):
        if eid in used:
            out.append('{%du,%du,%sf,%du},' % (eid, combat_procs[eid][0], repr(float(combat_procs[eid][1])), combat_procs[eid][2]))
    (args.include / 'local_item_enchant_combat_procs_generated.inc').write_text('\n'.join(out) + '\n')
    top_base = max((row[6] for row in rows if not row[8]), default=0)
    caps = [row[7] for row in rows if row[7]]
    low_cap = min(caps, default=1 << 30)
    with tempfile.TemporaryDirectory() as directory, tarfile.open(args.world_archive) as tar:
        tar.extract(tar.getmember('item_template.sql'), directory, filter='data')
        items = list(sql_rows(Path(directory) / 'item_template.sql', 'item_template'))
    levels = []
    for item in items:
        if item['class'] not in (2, 4):
            continue
        check = item['requiredlevel'] or item['itemlevel']
        if check < top_base or item['itemlevel'] > low_cap:
            levels.append((item['entry'], min(check, 65535), min(item['itemlevel'], 65535)))
    levels.sort()
    out = ['// AzerothCore ' + PIN + ' item_template levels of the weapons and armor an item enchant spell\'s level '
           'rule can refuse {item, checkLevel, itemLevel}; generated by tools/local_realm/generate_item_enchant_spells.py.']
    out += ['{%du,%du,%du},' % row for row in levels]
    (args.include / 'local_item_enchant_levels_generated.inc').write_text('\n'.join(out) + '\n')
    print(f'{len(rows)} item enchant spells, {len(used)} enchantments, {len(levels)} item levels '
          f'(base level up to {top_base}, max level from {low_cap})')


if __name__ == '__main__':
    main()
