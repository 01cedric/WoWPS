#!/usr/bin/env python3
"""Package 5 (forms, companions, totems) measured against AzerothCore 4e80596 and the client tables.

Plain mean of the classes below; each is carried / total, the total taken from AzerothCore's world data or the
client's own Spell / SkillLineAbility / Talent tables, the carried side from what the realm ships or what its
client spell import accepts (the client spell audit, tools/local_realm/run_client_spell_audit.sh <dbc> <out.json>):

- shapeshiftForms: the class spells the client spell import reads (importAudit) with an APPLY_AURA of
  SPELL_AURA_MOD_SHAPESHIFT (36); carried when imported.
- totems: those with a SPELL_EFFECT_SUMMON (28) whose SummonProperties slot is a totem slot (1-4); carried when
  imported.
- classPetSummons: those with SPELL_EFFECT_SUMMON_PET (56) or a SUMMON of SummonProperties category pet / puppet
  (2, 3) - the warlock's demons, the hunter's Call Pet, Raise Dead, Feral Spirit, ...; carried when imported.
- tameableCreatures: creature_template rows CreatureTemplate::IsTameable admits (type beast, a family,
  CREATURE_TYPE_FLAG_TAMEABLE); carried when local_tameable_creatures_generated.inc holds the entry.
- petAbilities: the abilities Pet::InitLevelupSpellsForLevel teaches (SpellMgr::LoadPetLevelupSpellMap: the
  SkillLineAbility rows of a hunter family's or a warlock demon family's skill lines with AcquireMethod
  LEARNED_ON_SKILL_LEARN and a SpellLevel); carried when local_hunter_pet_abilities_generated.inc holds the spell, or
  the Imp's Firebolt table (local_pet_spell.hpp) or the passive levelup auras (local_hunter_pet.hpp) do.
- petTalentRanks: the hunter pet talent rank spells (Talent.dbc rows of the pet TalentTabs); carried when the rank's
  every effect is an APPLY_AURA the pet stat model applies (local_pet_talents.hpp: the auras localPetTalentMods
  reads, from local_pet_talent_effects_generated.inc), the rank is a pet ability the realm carries, or the pet ports
  name the rank's id (local_hunter_pet.hpp's active talents, local_hunter_pet_runtime.inc's passives).
- companions: the distinct spells AzerothCore's companion items teach (item_template class 15 subclass 2, Learning
  in slot 1, ITEM_SPELLTRIGGER_LEARN_SPELL_ID in slot 2); carried when the client spell import keeps the taught
  spell as a companion (the audit's retained definitions, which hold the kLocalCompanionItems spells it accepted).

Usage: forms_pets_totems_census.py --azerothcore <checkout> --dbc <client dbc> --spell-audit <audit.json>
       [--report tools/tests/fixtures/FORMS_PETS_TOTEMS_CENSUS_REPORT.json]
"""
from __future__ import annotations

import argparse
import json
import re
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from build_updated_source_archives import PinnedWorld  # 4.1900 the AzerothCore side as the pinned database (updates applied)

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
# The talent auras the pet runtime reads from kLocalPetTalentEffects: localPetTalentMods (local_pet_talents.hpp) and
# SPELL_AURA_MECHANIC_DURATION_MOD 232 (petMechanicDurationPct, local_pet_controls.inc: Lionhearted).
PET_TALENT_AURAS = {137, 101, 49, 79, 52, 87, 118, 9, 31, 187, 197, 232}
LEARNING = {483, 55884}


def dbc(directory: Path, name: str):
    blob = (directory / f'{name}.dbc').read_bytes()
    magic, count, fields, size, _ = struct.unpack_from('<4s4I', blob)
    if magic != b'WDBC' or size != fields * 4:
        raise ValueError(name)
    return {r[0]: r for r in (struct.unpack_from(f'<{fields}I', blob, 20 + i * size) for i in range(count))}


def shipped(name: str, pattern: str = r'^\{(\d+)u?,'):
    text = (ROOT / 'include/game' / name).read_text(encoding='utf-8')
    return {int(m.group(1)) for m in re.finditer(pattern, text, re.M)}


def share(carried, total):
    return [carried, total, round(100.0 * carried / total, 2) if total else 100.0]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--azerothcore', type=Path, required=True)
    ap.add_argument('--dbc', type=Path, required=True)
    ap.add_argument('--spell-audit', type=Path, required=True)
    ap.add_argument('--report', type=Path, default=ROOT / 'tools/tests/fixtures/FORMS_PETS_TOTEMS_CENSUS_REPORT.json')
    a = ap.parse_args()
    audit = json.loads(a.spell_audit.read_text())
    spells = dbc(a.dbc, 'Spell')
    props = dbc(a.dbc, 'SummonProperties')
    classes, detail = {}, {}

    # The class spells the import reads, by what they do.
    forms, totems, summons = [], [], []
    for row in audit['importAudit']:
        q = spells.get(row['spellId'])
        if not q:
            continue
        ok = row['firstResult'].startswith('Supported')
        effects = [(q[71 + j], q[95 + j], q[113 + j]) for j in range(3) if q[71 + j]]
        if any(e == 6 and aura == 36 for e, aura, _ in effects):
            forms.append((row['spellId'], ok))
        if any(e == 28 and props.get(b) and 1 <= props[b][4] <= 4 for e, _, b in effects):
            totems.append((row['spellId'], ok))
        elif any(e == 56 or (e == 28 and props.get(b) and props[b][1] in (2, 3)) for e, _, b in effects):
            summons.append((row['spellId'], ok))
    for key, rows in (('shapeshiftForms', forms), ('totems', totems), ('classPetSummons', summons)):
        classes[key] = share(sum(ok for _, ok in rows), len(rows))
        detail[key] = sorted(s for s, ok in rows if not ok)

    # Tameable creatures.
    tame = set()
    for r in sql_rows(PinnedWorld(a.azerothcore) / 'creature_template.sql', 'creature_template'):
        if int(r['type']) == 1 and int(r['family']) and int(r['type_flags']) & 1:
            tame.add(int(r['entry']))
    held = shipped('local_tameable_creatures_generated.inc', r'^\{(\d+),')
    classes['tameableCreatures'] = share(len(tame & held), len(tame))
    detail['tameableCreatures'] = sorted(tame - held)[:50]

    # Pet abilities (SpellMgr::LoadPetLevelupSpellMap).
    families = dbc(a.dbc, 'CreatureFamily')
    skills = {}
    for v in families.values():
        if v[8] == 0xFFFFFFFF and v[0] not in (15, 16, 17, 23, 29):
            continue
        for skill in (v[5], v[6]):
            if skill:
                skills.setdefault(skill, set()).add(v[0])
    abilities = set()
    for r in dbc(a.dbc, 'SkillLineAbility').values():
        if r[1] in skills and r[9] == 2 and r[2] in spells and spells[r[2]][38]:
            abilities.add(r[2])
    carried_abilities = shipped('local_hunter_pet_abilities_generated.inc')
    # The Imp's Firebolt ranks are carried by the reviewed pet spell table (local_pet_spell.hpp, kLocalPetFireboltRanks).
    firebolt = (ROOT / 'include/game/local_pet_spell.hpp').read_text(encoding='utf-8')
    firebolt = firebolt[firebolt.index('kLocalPetFireboltRanks[]'):]
    carried_abilities |= {int(m.group(1)) for m in re.finditer(r'\{(\d+), \d+, \d+u\}', firebolt[:firebolt.index('};')])}
    # 4.1900 the passive levelup auras (local_hunter_pet.hpp, kLocalPetLevelupPassives: Avoidance, Tamed Pet Passive).
    passives = (ROOT / 'include/game/local_hunter_pet.hpp').read_text(encoding='utf-8')
    passives = passives[passives.index('kLocalPetLevelupPassives[]'):]
    carried_abilities |= {int(m.group(1)) for m in re.finditer(r'\{(\d+), \d+, \d+, \d+, \d+, -?\d+\}', passives[:passives.index('};')])}
    classes['petAbilities'] = share(len(abilities & carried_abilities), len(abilities))
    detail['petAbilities'] = sorted(abilities - carried_abilities)

    # Pet talent ranks.
    tabs = {t[0] for t in dbc(a.dbc, 'TalentTab').values() if t[21] and not t[21] & (t[21] - 1) and t[21] < 8}  # petTalentMask
    ranks = set()
    for t in dbc(a.dbc, 'Talent').values():
        if t[1] in tabs:
            ranks.update(s for s in t[4:13] if s)
    effects = {}
    for m in re.finditer(r'^\{(\d+)u,(\d+)u,', (ROOT / 'include/game/local_pet_talent_effects_generated.inc').read_text(), re.M):
        effects.setdefault(int(m.group(1)), set()).add(int(m.group(2)))

    # The rank's port: an active talent in local_hunter_pet.hpp's ability table, or a passive whose effect the pet
    # runtime applies by the rank's id (local_hunter_pet_runtime.inc: Guard Dog's threat, Bloodthirsty's chance, ...).
    ported = set()
    for name in ('local_hunter_pet.hpp', 'local_hunter_pet_runtime.inc'):
        ported |= {int(x) for x in re.findall(r'(?<![\w.])(\d{4,6})(?![\w.])', (ROOT / 'include/game' / name).read_text(encoding='utf-8'))}

    def talent_carried(s):
        if s in carried_abilities or s in ported:
            return True
        q = spells.get(s)
        if not q:
            return False
        auras = [q[95 + j] for j in range(3) if q[71 + j]]
        return bool(auras) and all(q[71 + j] == 6 for j in range(3) if q[71 + j]) and \
            all(x in PET_TALENT_AURAS and x in effects.get(s, ()) for x in auras)
    held_ranks = {s for s in ranks if talent_carried(s)}
    classes['petTalentRanks'] = share(len(held_ranks), len(ranks))
    detail['petTalentRanks'] = sorted(ranks - held_ranks)

    # Companions.
    sys.path.insert(0, str(HERE))
    from generate_item_use_spells import item_rows
    taught = set()
    for r in item_rows(HERE / 'world_source_sql.tar.gz'):
        if r['class'] == 15 and r['subclass'] == 2 and r['spellid_1'] in LEARNING and r['spellid_2'] > 0 and \
                r['spelltrigger_2'] == 6:
            taught.add(int(r['spellid_2']))
    table = shipped('local_companion_items_generated.inc', r'^\{\d+u?,(\d+)u?,')
    accepted = {d['spellId'] for d in audit['retainedDefinitions'] if d.get('decoderAccepted')}
    held_companions = taught & table & accepted
    classes['companions'] = share(len(held_companions), len(taught))
    detail['companions'] = sorted(taught - held_companions)

    mean = round(sum(v[2] for v in classes.values()) / len(classes), 2)
    report = {'pin': PIN, 'classes': classes, 'share': mean, 'missing': detail}
    a.report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    print(json.dumps(classes), 'share', mean)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
