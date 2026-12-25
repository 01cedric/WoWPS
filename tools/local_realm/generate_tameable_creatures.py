#!/usr/bin/env python3
"""4.122: the tameable creatures of AzerothCore 4e80596 as a generated table.

include/game/local_tameable_creatures_generated.inc: every creature_template row
CreatureTemplate::IsTameable(true) admits (type CREATURE_TYPE_BEAST, a family,
CREATURE_TYPE_FLAG_TAMEABLE 0x1) as {entry, family, exotic} - exotic is
CREATURE_TYPE_FLAG_TAMEABLE_EXOTIC 0x10000 (CreatureTemplate::IsExotic); sorted.
include/game/local_creature_families_generated.inc: the player's own
CreatureFamily.dbc rows with a pet talent type (the hunter families) as {id,
petFoodMask, petTalentType, skillLine[0], "name"} - Pet::CreateBaseAtCreature
names a tamed pet after its family; sorted.
include/game/local_pet_food_items_generated.inc (4.123): every item_template row
with a FoodType as {entry, FoodType, ItemLevel} - Pet::HaveInDiet and
Pet::GetCurrentFoodBenefitLevel; sorted.
include/game/local_hunter_pet_abilities_generated.inc (4.124): the family
abilities Pet::InitLevelupSpellsForLevel teaches (SpellMgr::LoadPetLevelupSpellMap:
SkillLineAbility rows of a family's skill lines with AcquireMethod
LEARNED_ON_SKILL_LEARN and a SpellLevel) in the reviewed shapes - kind 1 the
basic attacks (one SCHOOL_DAMAGE at TARGET_UNIT_TARGET_ENEMY: Claw, Bite,
Smack), kind 2 Growl (one THREAT), kind 3 (4.125) a family special with one
SCHOOL_DAMAGE at the enemy (Lightning Breath, Gore, Swipe) - as {spell,
firstRank, family, level, kind, min, max, focus, cooldownMs, gcdMs,
apBonus x 1e6, spBonus x 1e6, maxRange x 100, DmgClass, SchoolMask, (4.126)
dotAmount, dotIntervalMs, durationMs, dotApBonus x 1e6, dotSpBonus x 1e6,
takenPct, threat, (4.130) childSpell, childMs, radius x 100, (4.131) ManaCostPercentage, (4.132) costIsHealth, (P4) canReflect[,
DispelType of a reflectable one that has it]}; kind 10
Sacrifice (the master's SCHOOL_ABSORB, paid in the pet's health) (spell_bonus_data).
4.130 kinds (and 4.131 kind 9 WEAPON_DAMAGE with a chain - Felguard Cleave, its
target count in `threat`): 7 INTERRUPT_CAST at the enemy and a TRIGGER_SPELL of its
MOD_SILENCE (Spell Lock), 8 THREAT on the enemies around the pet (Suffering). 4.126 kinds: 4 a special with a
SCHOOL_DAMAGE and a PERIODIC_DAMAGE at the enemy (Fire Breath, Rake, Savage
Rend, Spirit Strike), 5 a PERIODIC_DAMAGE at the enemy beside a THREAT or an
unread aura (Poison Spit, Scorpid Poison), 6 the pet's own
MOD_DAMAGE_PERCENT_TAKEN (Cower, Shell Shield).
Usage: generate_tameable_creatures.py <azerothcore checkout> <client dbc dir>
"""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402

def main() -> int:
    source = Path(sys.argv[1]) / 'data/sql/base/db_world/creature_template.sql'
    rows = []
    for row in sql_rows(source, 'creature_template'):
        flags = int(row['type_flags'])
        if int(row['type']) == 1 and int(row['family']) and flags & 1:
            rows.append((int(row['entry']), int(row['family']), 1 if flags & 0x10000 else 0))
    rows.sort()
    out = HERE.parents[1] / 'include/game/local_tameable_creatures_generated.inc'
    with out.open('w', encoding='utf-8') as f:
        f.write('// Generated from AzerothCore 4e80596cdaa21fa31830522f6f2d7ed8750bfffd by\n')
        f.write('// tools/local_realm/generate_tameable_creatures.py; see assets/local_realm/NOTICE.txt.\n')
        for entry, family, exotic in rows:
            f.write(f'{{{entry},{family},{exotic}}},\n')
    foods = sorted((int(r['entry']), int(r['foodtype']), int(r['itemlevel']))
                   for r in sql_rows(Path(sys.argv[1]) / 'data/sql/base/db_world/item_template.sql', 'item_template')
                   if int(r['foodtype']))
    out = HERE.parents[1] / 'include/game/local_pet_food_items_generated.inc'
    with out.open('w', encoding='utf-8') as f:
        f.write('// Generated from AzerothCore 4e80596cdaa21fa31830522f6f2d7ed8750bfffd by\n')
        f.write('// tools/local_realm/generate_tameable_creatures.py; see assets/local_realm/NOTICE.txt.\n')
        for entry, food, level in foods:
            f.write(f'{{{entry},{food},{level}}},\n')
    print(len(foods), 'pet food items')
    import struct
    blob = (Path(sys.argv[2]) / 'CreatureFamily.dbc').read_bytes()
    count, fields, size, _ = struct.unpack('<4I', blob[4:20])
    strings = blob[20 + count * size:]
    families = []
    for i in range(count):
        v = struct.unpack(f'<{fields}I', blob[20 + i * size:20 + i * size + fields * 4])
        if v[8] == 0xFFFFFFFF:
            continue
        name = strings[v[10]:strings.index(b'\0', v[10])].decode('utf-8')
        families.append((v[0], v[7], v[8], v[5], name.replace('"', '')))
    families.sort()
    out = HERE.parents[1] / 'include/game/local_creature_families_generated.inc'
    with out.open('w', encoding='utf-8') as f:
        f.write('// Generated from the client CreatureFamily.dbc by\n')
        f.write('// tools/local_realm/generate_tameable_creatures.py.\n')
        for fid, food, talent, skill, name in families:
            f.write(f'{{{fid},{food},{talent},{skill},"{name}"}},\n')
    def dbc(name):
        blob = (Path(sys.argv[2]) / f'{name}.dbc').read_bytes()
        n, nf, rs, _ = struct.unpack('<4I', blob[4:20])
        data = {}
        for i in range(n):
            v = struct.unpack(f'<{nf}I', blob[20 + i * rs:20 + i * rs + nf * 4])
            data[v[0]] = v
        return data, blob[20 + n * rs:]
    spells, spell_strings = dbc('Spell')
    abilities, _ = dbc('SkillLineAbility')
    casts, _ = dbc('SpellCastTimes')
    signed = lambda x: x - (1 << 32) if x >= 1 << 31 else x
    name_of = lambda v: spell_strings[v[136]:spell_strings.index(b'\0', v[136])].decode('utf-8')
    bonus = {}
    direct = {}
    dot = {}
    apdot = {}
    durations, _ = dbc('SpellDuration')
    radii, _ = dbc('SpellRadius')
    ranges, _ = dbc('SpellRange')
    import re
    text = (Path(sys.argv[1]) / 'data/sql/base/db_world/spell_bonus_data.sql').read_text(encoding='utf-8')
    for m in re.finditer(r"\((\d+),([-\d.]+),([-\d.]+),([-\d.]+),([-\d.]+),'", text):
        bonus[int(m.group(1))] = float(m.group(4))
        direct[int(m.group(1))] = float(m.group(2))
        dot[int(m.group(1))] = float(m.group(3))
        apdot[int(m.group(1))] = float(m.group(5))
    previous = {}
    for a in abilities.values():
        if a[8]:
            previous[a[8]] = a[2]
    def first_rank(spell):
        seen = set()
        while spell in previous and spell not in seen:
            seen.add(spell)
            spell = previous[spell]
        return spell
    skill_families = {}
    blob = (Path(sys.argv[2]) / 'CreatureFamily.dbc').read_bytes()
    count, fields, size, _ = struct.unpack('<4I', blob[4:20])
    for i in range(count):
        v = struct.unpack(f'<{fields}I', blob[20 + i * size:20 + i * size + fields * 4])
        # 4.129 the warlock's demon families (Felhunter, Voidwalker, Succubus,
        # Imp, Felguard) learn the same way; they have no pet talent type.
        if v[8] == 0xFFFFFFFF and v[0] not in (15, 16, 17, 23, 29):
            continue
        for skill in (v[5], v[6]):
            if skill:
                skill_families.setdefault(skill, []).append(v[0])
    out_rows = set()
    for a in abilities.values():
        if a[1] not in skill_families or a[9] != 2 or a[2] not in spells:
            continue
        v = spells[a[2]]
        if not v[38]:
            continue
        name = name_of(v)
        kind = 0
        others = not v[72] and not v[73]
        # 4.129 an instant demon ability paid in mana (4.131 or a base-mana
        # percentage; 4.132 or POWER_HEALTH: a percentage of its base health)
        demon = v[41] in (0, 0xFFFFFFFE) and (v[28] == 1 or name_of(v) == 'Seduction')
        if not (v[41] == 2 or demon):
            continue
        if name in ('Claw', 'Bite', 'Smack') and v[71] == 2 and v[86] == 6 and others and v[225] == 1 and v[41] == 2:
            kind = 1
        elif name in ('Growl', 'Torment', 'Anguish') and v[71] == 63 and v[86] == 6 and others and signed(v[80]) >= 0:
            kind = 2
        elif v[71] == 2 and v[86] == 6 and not v[89] and not v[92] and others and not v[116] and v[28] == 1:
            kind = 3
        effects = [(v[71 + k], v[95 + k], v[86 + k], k) for k in range(3) if v[71 + k]]

        def inert_trigger(k):  # 4.844 a TRIGGER_SPELL at the enemy whose spell is one DUMMY (the breaths' visual)
            c = spells.get(v[116 + k])
            return v[71 + k] == 64 and v[86 + k] == 6 and c is not None and c[71] == 3 and not c[72] and not c[73]

        def interrupt_child(k):  # 4.844 a TRIGGER_SPELL whose spell is one INTERRUPT_CAST at the enemy
            c = spells.get(v[116 + k])
            return c is not None and c[71] == 68 and c[86] == 6 and not c[72] and not c[73]
        damage_slot = next((k for e, a_, t, k in effects if e == 2 and t == 6), None)
        dot_slot = next((k for e, a_, t, k in effects if e == 6 and a_ == 3 and t == 6), None)
        if not kind and len(effects) == 2 and damage_slot is not None and dot_slot is not None and not any(v[116 + k] for k in range(3)):
            kind = 4
        elif not kind and len(effects) == 2 and dot_slot is not None and damage_slot is None and \
                all((e == 6 and a_ in (3, 216) and t == 6) or (e in (63, 3) and t == 6) for e, a_, t, k in effects):  # 4.844 or a DUMMY (Scorpid Poison 5-7)
            kind = 5
        elif not kind and len(effects) == 2 and v[71] == 68 and v[86] == 6 and v[72] == 64 and v[87] == 6 and v[117] in spells and \
                spells[v[117]][71] == 6 and spells[v[117]][95] == 27 and spells[v[117]][86] == 6 and not spells[v[117]][72]:
            kind = 7
        elif not kind and v[71] == 63 and v[86] == 22 and v[89] == 15 and v[92] and \
                (len(effects) == 1 or (len(effects) == 2 and v[72] == 6 and v[96] == 54 and v[87] == 22 and v[90] == 15)):
            kind = 8  # 4.845 Suffering 5-7: and MOD_HIT_CHANCE on every enemy it reaches
        elif not kind and len(effects) == 2 and v[71] == 6 and v[95] == 69 and v[86] == 27 and v[110] == 127 and v[72] == 3 and v[41] == 0xFFFFFFFE:
            kind = 10  # 4.132 Sacrifice: SCHOOL_ABSORB of every school on the master, paid in the pet's health
        elif not kind and len(effects) == 1 and v[71] == 58 and v[86] == 6 and not v[89] and v[104] >= 1:
            kind = 9  # 4.131 Felguard Cleave: WEAPON_DAMAGE at the enemy and its chain
        elif not kind and name != 'Seduction' and effects and (v[41] == 2 or not v[42]) and not any(v[116 + k] and not inert_trigger(k) for k in range(3)) and \
                sum(1 for e, a_, t, k in effects if e == 6 and a_ in (101, 99, 67, 12, 26, 33, 216, 255)) == 1 and \
                all((e == 2 and t == 6) or (e == 6 and t == 6 and a_ in (101, 67, 12, 26, 33, 3, 216, 255) and (a_ != 101 or v[110 + k] == 1)) or
                    (e == 6 and a_ == 99 and t == 22 and v[89 + k] == 15) or inert_trigger(k) for e, a_, t, k in effects) and \
                sum(1 for e, a_, t, k in effects if e == 2) <= 1 and sum(1 for e, a_, t, k in effects if a_ == 3) <= 1:
            kind = 30  # 4.843 a special whose hit carries an aura at the enemy (armour, attack power, disarm, stun, root, snare)
            # (P4 not Seduction: its 1.5 s cast and channel - CastingTimeIndex 16, SPELL_ATTR1_IS_CHANNELED - are kind 22's)
        elif not kind and v[41] == 2 and effects and all((e == 68 and t == 6) or (e == 2 and t == 6) or (e == 64 and t == 6 and interrupt_child(k))
                                                       for e, a_, t, k in effects) and \
                sum(1 for e, a_, t, k in effects if e == 68 or e == 64) == 1 and sum(1 for e, a_, t, k in effects if e == 2) <= 1:
            kind = 31  # 4.844 INTERRUPT_CAST at the enemy, its own (Pummel) or its TRIGGER_SPELL's (Nether Shock), with a SCHOOL_DAMAGE
        elif not kind and v[41] == 2 and len(effects) == 2 and v[71] == 2 and v[86] == 6 and v[72] == 64 and v[117] in spells and \
                spells[v[117]][71] == 6 and spells[v[117]][95] == 79 and spells[v[117]][86] == 1 and spells[v[117]][110] == 1:
            kind = 33  # 4.844 Monstrous Bite: SCHOOL_DAMAGE, then (SpellInfoCorrections: TARGET_UNIT_CASTER) the stacking MOD_DAMAGE_PERCENT_DONE
        elif not kind and name == 'Bad Attitude' and len(effects) == 1 and v[71] == 6 and v[95] == 15 and v[86] == 1:
            kind = 34  # 4.845 the pet's DAMAGE_SHIELD on itself: its value at every attacker whose melee lands on it
        elif not kind and name == 'Serenity Dust' and len(effects) == 2 and v[71] == 6 and v[95] == 8 and v[86] == 1 and \
                v[72] == 6 and v[96] == 166 and v[87] == 1:
            kind = 35  # 4.845 the moth's PERIODIC_HEAL and MOD_ATTACK_POWER_PCT on itself
        elif not kind and name == 'Serenity Dust' and len(effects) == 2 and v[71] == 6 and v[95] == 8 and v[86] == 1 and \
                v[72] == 6 and v[96] == 166 and v[87] == 21 and v[46] == 1:
            kind = 47  # 4.1902 rank 52014: the PERIODIC_HEAL on itself, MOD_ATTACK_POWER_PCT at TARGET_UNIT_TARGET_ALLY
        elif not kind and name == 'Furious Howl' and len(effects) == 2 and all(e == 6 and t == 20 for e, a_, t, k in effects) and \
                v[95] == 99 and v[96] == 124:
            kind = 32  # 4.844 MOD_ATTACK_POWER / MOD_RANGED_ATTACK_POWER on the pet and its master (spell_hun_target_self_and_pet)
        elif not kind and name in ('Phase Shift', 'Lesser Invisibility') and len(effects) == 1 and v[71] == 6 and \
                v[95] in (93, 18) and v[86] == 1:
            kind = 29  # 4.842 the demon's MOD_UNATTACKABLE (Phase Shift) / MOD_INVISIBILITY (Lesser Invisibility) on itself
        elif not kind and name == 'Fire Shield' and v[71] == 6 and v[95] == 15 and v[86] == 57 and \
                (not v[72] or (v[72] == 6 and v[96] == 143 and v[87] == 57 and v[111] == 4)) and not v[73]:
            kind = 27  # 4.841 the imp's DAMAGE_SHIELD at a friendly unit (ranks 6-7: fire resistance)
        elif not kind and name == 'Intercept' and v[71] == 96 and v[72] == 64 and v[86] == 6 and v[87] == 6 and v[117] in spells and \
                spells[v[117]][71] == 6 and spells[v[117]][95] == 12 and spells[v[117]][72] == 2 and not v[73]:
            kind = 28  # 4.841 the felguard's CHARGE and its TRIGGER_SPELL: MOD_STUN and SCHOOL_DAMAGE at the enemy
        elif not kind and name == 'Consume Shadows' and v[71] == 6 and v[95] == 8 and v[86] == 1 and (v[5] & 0x44) and v[98] and \
                (not v[72] or (v[72] == 6 and v[96] == 42 and v[87] == 1)) and not v[73]:
            kind = 24  # 4.840 the voidwalker's channelled PERIODIC_HEAL on itself (54501's party detection is not carried)
        elif not kind and name == 'Soothing Kiss' and v[71] == 63 and v[86] == 6 and signed(v[80]) < 0 and \
                (not v[72] or (v[72] == 6 and v[96] == 138 and v[87] == 6)) and not v[73]:
            kind = 25  # 4.840 THREAT below zero at the enemy (rank 5: its MOD_MELEE_HASTE)
        elif not kind and name == 'Devour Magic' and len(effects) == 1 and v[71] == 38 and v[86] == 25 and v[110] == 1:
            kind = 26  # 4.840 one magic aura off the enemy; the felhunter's 19658 heal on success
        elif not kind and name in ('Blood Pact', 'Fel Intelligence') and effects and \
                all(e == 65 and a_ in (230, 29) and t == 1 for e, a_, t, k in effects) and not v[42] and not v[204]:
            kind = 23  # 4.839 the demon's APPLY_AREA_AURA_PARTY (max health, intellect/spirit), indefinite once cast
        elif not kind and name == 'Seduction' and len(effects) == 1 and v[71] == 6 and v[95] == 12 and v[86] == 6 and \
                v[17] == 64 and (v[5] & 0x4) and v[204] and not v[42]:
            kind = 22  # 4.837 Seduction: a cast whose channelled MOD_STUN holds the humanoid enemy, paid in base mana
        elif not kind and len(effects) == 1 and v[71] == 64 and v[86] == 53 and v[89] == 16 and v[116] in spells and \
                spells[v[116]][71] == 6 and spells[v[116]][95] == 54 and spells[v[116]][86] == 22 and spells[v[116]][89] == 15:
            kind = 36  # 4.867 Dust Cloud: its TRIGGER_SPELL's MOD_HIT_CHANCE on every enemy around the pet
        elif not kind and name == 'Warp' and len(effects) == 3 and v[71] == 63 and v[86] == 6 and v[72] == 64 and v[87] == 6 and \
                v[117] in spells and spells[v[117]][71] == 5 and spells[v[117]][86] == 1 and spells[v[117]][89] == 65 and \
                v[73] == 6 and v[97] == 184 and v[88] == 1:
            kind = 37  # 4.867 Warp: THREAT, the TELEPORT_UNITS behind the enemy, MOD_ATTACKER_MELEE_HIT_CHANCE on itself
        elif not kind and name == 'Prowl' and len(effects) == 3 and all(e == 6 and t == 1 for e, a_, t, k in effects) and \
                v[95] == 16 and v[96] == 33 and v[97] == 79:
            kind = 38  # 4.867 the cat's Prowl: MOD_STEALTH on itself (its MOD_DECREASE_SPEED, MOD_DAMAGE_PERCENT_DONE beside it)
        elif not kind and name == 'Spore Cloud' and len(effects) == 2 and v[71] == 27 and v[95] == 3 and v[86] == 53 and \
                v[72] == 27 and v[96] == 101 and v[111] == 1 and v[92] and v[93] == v[92]:
            kind = 39  # 4.867 the sporebat's PERSISTENT_AREA_AURA at the enemy: PERIODIC_DAMAGE and MOD_RESISTANCE_PCT armour inside
        elif not kind and effects and all(e == 6 and a_ in (87, 33) and t == 1 for e, a_, t, k in effects) and \
                any(a_ == 87 and v[110 + k] == 127 for e, a_, t, k in effects):
            kind = 6
        if not kind:
            continue
        slot = damage_slot if kind in (3, 4) else 0
        if kind in (3, 4):
            base, die = signed(v[80 + slot]), v[74 + slot]
        else:
            base, die = signed(v[80]), v[74]
        low, high = base + (1 if die else 0), base + die
        if kind == 2:
            low = high = base + 1
        dot_amount = dot_interval = duration = taken = threat = apdot_micro = 0
        if kind in (4, 5):
            dot_amount = signed(v[80 + dot_slot]) + (1 if v[74 + dot_slot] else 0)
            dot_interval = v[98 + dot_slot]
            if kind == 5:
                low = high = 0
            for e, a_, t, k in effects:
                if e == 63:
                    threat = signed(v[80 + k]) + v[74 + k]
                # P4 a MOD_CASTING_SPEED_NOT_STACK beside the damage over time (Poison Spit: -25) in `taken` - the client import
                # keeps no row of the creature-cast ability, so this amount is the one a reflection holds on the pet.
                if e == 6 and a_ == 216:
                    taken = signed(v[80 + k]) + (1 if v[74 + k] else 0)
        if kind in (4, 5, 6):
            d = durations.get(v[40])
            duration = signed(d[1]) if d else 0
        child = child_ms = radius_cm = 0
        if kind == 7:
            low = high = 0
            child = v[117]
            cd_ = durations.get(spells[child][40])
            child_ms = signed(cd_[1]) if cd_ else 0
            d = durations.get(v[40])
            duration = signed(d[1]) if d else 0
        if kind == 10:
            low = high = signed(v[80]) + (1 if v[74] else 0)
            d = durations.get(v[40])
            duration = signed(d[1]) if d else 0
        if kind == 9:
            base = signed(v[80])
            low = high = base + (1 if v[74] else 0)
            threat = v[104]  # the chain's target count
        if kind == 8:
            threat = low
            low = high = 0
            radius_cm = int(round(struct.unpack('<f', struct.pack('<I', radii[v[92]][1]))[0] * 100)) if v[92] in radii else 0
        if kind == 30:
            dmg = next((k for e, a_, t, k in effects if e == 2), None)
            low = high = 0
            if dmg is not None:
                b, dd = signed(v[80 + dmg]), v[74 + dmg]
                low, high = b + (1 if dd else 0), b + dd
            per = next((k for e, a_, t, k in effects if e == 6 and a_ == 3), None)
            if per is not None:
                dot_amount = signed(v[80 + per]) + (1 if v[74 + per] else 0)
                dot_interval = v[98 + per]
                if v[74 + per] > 1:
                    threat = v[74 + per]  # the dot's die
            d = durations.get(v[40])
            duration = signed(d[1]) if d else 0
            # P4 the hit's MOD_DECREASE_SPEED (Tendon Rip, Froststorm Breath: -50) in `taken` - the client import's snare
            # decoder takes no creature-cast row, so this amount is the one the runtime reads (applyCharacterSnare).
            slow = next((k for e, a_, t, k in effects if e == 6 and a_ == 33), None)
            if slow is not None:
                taken = signed(v[80 + slow]) + (1 if v[74 + slow] else 0)
            area = next((k for e, a_, t, k in effects if a_ == 99), None)
            if area is not None:
                radius_cm = int(round(struct.unpack('<f', struct.pack('<I', radii[v[92 + area]][1]))[0] * 100)) if v[92 + area] in radii else 0
        if kind == 33:
            b, dd = signed(v[80]), v[74]
            low, high = b + (1 if dd else 0), b + dd
            c = spells[v[117]]
            child = v[117]
            cd_ = durations.get(c[40])
            child_ms = signed(cd_[1]) if cd_ else 0
            taken = signed(c[80]) + (1 if c[74] else 0)  # the damage done percentage per stack
            threat = c[49]  # its StackAmount
        if kind in (34, 35, 47):
            low, high = signed(v[80]) + (1 if v[74] else 0), signed(v[80]) + v[74]
            d = durations.get(v[40])
            duration = signed(d[1]) if d else 0
            if kind in (35, 47):
                dot_interval = v[98]
                taken = signed(v[81]) + (1 if v[75] else 0)  # MOD_ATTACK_POWER_PCT
        if kind == 32:
            low = signed(v[80]) + (1 if v[74] else 0)
            high = signed(v[81]) + (1 if v[75] else 0)
            d = durations.get(v[40])
            duration = signed(d[1]) if d else 0
            radius_cm = int(round(struct.unpack('<f', struct.pack('<I', radii[v[92]][1]))[0] * 100)) if v[92] in radii else 0
        if kind == 31:
            dmg = next((k for e, a_, t, k in effects if e == 2), None)
            low = high = 0
            if dmg is not None:
                b, dd = signed(v[80 + dmg]), v[74 + dmg]
                low, high = b + (1 if dd else 0), b + dd
            via = next((k for e, a_, t, k in effects if e == 64), None)
            src = spells[v[116 + via]] if via is not None else v
            child = v[116 + via] if via is not None else 0
            d = durations.get(src[40])
            duration = signed(d[1]) if d else 0  # the school lockout
        if kind == 29:
            low = high = v[95]  # the aura: 93 unattackable, 18 invisible
            d = durations.get(v[40])
            duration = max(0, signed(d[1])) if d else 0  # -1: until cancelled
            taken = v[32]  # AuraInterruptFlags
        if kind == 27:
            low = high = signed(v[80]) + (1 if v[74] else 0)
            if v[72]:
                high = signed(v[81]) + (1 if v[75] else 0)  # MOD_RESISTANCE_EXCLUSIVE fire
            else:
                high = 0
            d = durations.get(v[40])
            duration = signed(d[1]) if d else 0
        if kind == 28:
            cv = spells[v[117]]
            low = high = signed(cv[81]) + (1 if cv[75] else 0)
            child = v[117]
            cd_ = durations.get(cv[40])
            child_ms = signed(cd_[1]) if cd_ else 0
            radius_cm = int(round(struct.unpack('<f', struct.pack('<I', ranges[v[46]][1]))[0] * 100)) if v[46] in ranges else 0  # the minimum range
        if kind == 24:
            low = high = signed(v[80]) + (1 if v[74] else 0)
            dot_interval = v[98]
            d = durations.get(v[40])
            duration = signed(d[1]) if d else 0
            child = v[37]  # the MaxLevel of RealPointsPerLevel's term
            apdot_micro = int(round(struct.unpack('<f', struct.pack('<I', v[77]))[0] * 1e6))
        if kind == 25:
            low = high = signed(v[80]) + (1 if v[74] else 0)
            if v[72]:
                threat = signed(v[81]) + (1 if v[75] else 0)
                d = durations.get(v[40])
                duration = signed(d[1]) if d else 0
        if kind == 26:
            low = high = signed(v[81]) + (1 if v[75] else 0)  # EFFECT_1's CalcValue, the heal
        if kind == 23:
            low = signed(v[80]) + (1 if v[74] else 0)
            high = signed(v[81]) + (1 if v[75] else 0) if v[72] else 0
            radius_cm = int(round(struct.unpack('<f', struct.pack('<I', radii[v[92]][1]))[0] * 100)) if v[92] in radii else 0
        if kind == 22:
            low = high = 0
            d = durations.get(v[40])
            duration = signed(d[1]) if d else 0
            child_ms = casts[v[28]][1] if v[28] in casts else 0  # its cast time
        if kind == 36:
            c = spells[v[116]]
            child = v[116]
            low = high = signed(c[80]) + (1 if c[74] else 0)
            cd_ = durations.get(c[40])
            child_ms = signed(cd_[1]) if cd_ else 0
            radius_cm = int(round(struct.unpack('<f', struct.pack('<I', radii[c[92]][1]))[0] * 100)) if c[92] in radii else 0
        if kind == 37:
            c = spells[v[117]]
            child = v[117]
            low = high = signed(v[82]) + (1 if v[76] else 0)
            threat = signed(v[80]) + (1 if v[74] else 0)
            d = durations.get(v[40])
            duration = signed(d[1]) if d else 0
            radius_cm = int(round(struct.unpack('<f', struct.pack('<I', radii[c[92]][1]))[0] * 100)) if c[92] in radii else 0
        if kind == 38:
            low = signed(v[80]) + (1 if v[74] else 0)  # the stealth value
            high = signed(v[81]) + (1 if v[75] else 0)  # the speed
            d = durations.get(v[40])
            duration = max(0, signed(d[1])) if d else 0  # -1: until cancelled
            taken = v[32]  # AuraInterruptFlags
        if kind == 39:
            dot_interval = v[98]
            taken = signed(v[81]) + (1 if v[75] else 0)  # the armour percentage
            d = durations.get(v[40])
            duration = signed(d[1]) if d else 0
            radius_cm = int(round(struct.unpack('<f', struct.pack('<I', radii[v[92]][1]))[0] * 100)) if v[92] in radii else 0
        if kind == 6:
            for e, a_, t, k in effects:
                if a_ == 87:
                    taken = signed(v[80 + k]) + v[74 + k]
            low = high = 0
        cooldown = max(v[29], v[30])
        key = a[2] if a[2] in bonus else first_rank(a[2])
        reach = struct.unpack('<f', struct.pack('<I', ranges[v[46]][4]))[0] if v[46] in ranges else 0.0
        # P4 Spell::m_canReflect: DmgClass MAGIC, not SPELL_ATTR0_IS_ABILITY (0x10) / PASSIVE (0x40) /
        # NO_IMMUNITIES (0x20000000), not SPELL_ATTR1_NO_REFLECTION (0x80)
        reflect = 1 if v[213] == 1 and not v[4] & 0x20000050 and not v[5] & 0x80 else 0
        for family in skill_families[a[1]]:
            out_rows.add((a[2], first_rank(a[2]), family, v[38], kind, low, high, v[42], cooldown, v[206],
                          int(round(bonus.get(key, 0.0) * 1e6)), int(round(direct.get(key, 0.0) * 1e6)),
                          int(round(reach * 100)), v[213], v[225], dot_amount, dot_interval, duration,
                          apdot_micro if kind == 24 else int(round(apdot.get(key, 0.0) * 1e6)), int(round(dot.get(key, 0.0) * 1e6)), taken, threat,
                          child, child_ms, radius_cm, v[204], 1 if v[41] == 0xFFFFFFFE else 0, reflect) +
                         # P4 a reflectable ability's DispelType (the aura a reflection leaves on the pet), only where it has one
                         ((v[2],) if reflect and v[2] else ()))
    out = HERE.parents[1] / 'include/game/local_hunter_pet_abilities_generated.inc'
    with out.open('w', encoding='utf-8') as f:
        f.write('// Generated from the client Spell.dbc / SkillLineAbility.dbc and AzerothCore\n')
        f.write('// 4e80596 spell_bonus_data by tools/local_realm/generate_tameable_creatures.py.\n')
        for row in sorted(out_rows, key=lambda r: (r[2], r[3], r[0])):
            f.write('{' + ','.join(str(x) for x in row) + '},\n')
    print(len(rows), 'tameable creatures,', len(families), 'pet families,', len(out_rows), 'family ability rows')
    return 0

if __name__ == '__main__':
    raise SystemExit(main())
