#!/usr/bin/env python3
"""A creature's combat data beside its catalog damage (3.54).

import_world_catalog.npc_record bakes a creature's melee damage into one
number, (damage_base + AttackPower / 14) x 2.0 x DamageModifier, and keeps
two of the five creature_immunities columns (SchoolMask, MechanicsMask). A
character's spells now reach what the rest decides:

- `attackPower`: creature_classlevelstats.attackpower of the definition's
  level and unit class (the compiler's lookup, the class-1 row when the class
  has none) - the BASE_VALUE of UNIT_MOD_ATTACK_POWER that Creature::SelectLevel
  sets. Unit::GetTotalAttackPowerValue floors the total at zero, so an attack
  power reduction (Demoralizing Shout, SPELL_AURA_MOD_ATTACK_POWER) takes at
  most this much off.
- `damageModifier`: creature_template.DamageModifier, the multiplier
  Creature::CalculateMinMaxDamage applies to the attack power's share as to
  the weapon's; written when it is not 1.
- `immuneEffects` / `immuneAuras`: the set's Effects and Auras lists, which
  Creature::LoadTemplateImmunities applies as IMMUNITY_EFFECT and
  IMMUNITY_STATE (Unit::IsImmunedToSpellEffect) - the taunt immunity of
  bosses (SPELL_EFFECT_ATTACK_ME 114, SPELL_AURA_MOD_TAUNT 11) among them.
- `immuneAoE`: the set's ImmuneAoE, which WorldObjectSpellAreaTargetCheck
  reads to leave the creature out of every area search.

ImmuneChain is zero on every set; DispelTypeMask is zero on every set. Every
other field is left as it is. The manifest fingerprint is refreshed; a rerun
writes the same files.
"""
from __future__ import annotations
import argparse, collections, json, math
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402
from patch_vehicle_catalog import load_tables as load_world  # noqa: E402

FIELDS = ('attackPower', 'damageModifier', 'immuneEffects', 'immuneAuras', 'immuneAoE')
TAUNT_EFFECT, TAUNT_AURA = 114, 11


def id_list(text, bound, what, set_id):
    if not text:
        return []
    values = sorted({int(v) for v in str(text).split(',') if v.strip()})
    if any(not 0 < v < bound for v in values):
        raise ValueError(f'creature_immunities {set_id}: invalid {what} {values}')
    return values


def patch(catalog: Path, tables):
    templates = {r['entry']: r for r in tables['creature_template']}
    stats = {(r['level'], r['class']): r for r in tables['creature_classlevelstats']}
    sets = {}
    for r in tables['creature_immunities']:
        if r['immunechain']:
            raise ValueError(f"creature_immunities {r['id']}: ImmuneChain is not carried")
        sets[r['id']] = {'effects': id_list(r['effects'], 165, 'effect', r['id']),
                         'auras': id_list(r['auras'], 317, 'aura', r['id']), 'aoe': bool(r['immuneaoe'])}
    npcs = read_pack(catalog / 'npcs.pack')
    counts = collections.Counter()
    taunt_immune = []
    for entry, npc in sorted(npcs.items()):
        t = templates.get(entry)
        if t is None:
            raise ValueError(f'catalog creature {entry} has no creature_template row')
        for field in FIELDS:
            npc.pop(field, None)
        level = npc['level']
        st = stats.get((level, t['unit_class']), stats.get((level, 1)))
        if not st:
            raise ValueError(f'Missing level stats: {entry}/{level}')
        if st['attackpower'] > 0:
            npc['attackPower'] = int(st['attackpower']); counts['attackPower'] += 1
        modifier = float(t['damagemodifier'])
        if not math.isfinite(modifier) or modifier < 0:
            raise ValueError(f'creature {entry}: DamageModifier {modifier}')
        if modifier != 1:
            npc['damageModifier'] = modifier; counts['damageModifier'] += 1
        immunity = sets.get(t['creatureimmunitiesid']) if t['creatureimmunitiesid'] else None
        if t['creatureimmunitiesid'] and immunity is None:
            raise ValueError(f"creature {entry} names a missing creature_immunities set {t['creatureimmunitiesid']}")
        if immunity:
            if immunity['effects']:
                npc['immuneEffects'] = immunity['effects']; counts['immuneEffects'] += 1
            if immunity['auras']:
                npc['immuneAuras'] = immunity['auras']; counts['immuneAuras'] += 1
            if immunity['aoe']:
                npc['immuneAoE'] = True; counts['immuneAoE'] += 1
            if TAUNT_EFFECT in immunity['effects'] or TAUNT_AURA in immunity['auras']:
                taunt_immune.append(entry)
    write_pack(catalog / 'npcs.pack', npcs)
    fingerprint = refresh_manifest(catalog)
    return {'definitions': len(npcs), 'withAttackPower': counts['attackPower'], 'damageModifierNotOne': counts['damageModifier'],
            'immuneEffects': counts['immuneEffects'], 'immuneAuras': counts['immuneAuras'], 'immuneAoE': counts['immuneAoE'],
            'tauntImmune': len(taunt_immune), 'tauntImmuneEntries': taunt_immune, 'fingerprint': fingerprint}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/CREATURE_COMBAT_CATALOG_REPORT.json')
    args = parser.parse_args()
    report = patch(args.catalog, load_world(args.world_archive))
    args.output_report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'tauntImmuneEntries'}))


if __name__ == '__main__':
    main()
