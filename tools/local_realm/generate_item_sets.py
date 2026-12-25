#!/usr/bin/env python3
"""Item set bonuses (4.873).

AddItemsSetItem (Item.cpp) counts the worn items whose item_template.ItemSet
names a set - a broken one too - and casts each ItemSet.dbc SetSpellID whose
SetThreshold the count reaches (Player::ApplyEquipSpell), when the wearer's
RequiredSkill reaches RequiredSkillRank; RemoveItemsSetItem takes a spell off
when the count drops below its threshold again.

A bonus spell becomes rows the realm applies the way it applies an
enchantment's equip spell (tools/local_realm/generate_item_enchant_spells.py
equip_effects: the stat, rating, resistance, skill, threat, speed and the
other pseudo types of local_item_enchant.hpp), plus:

  * MOD_DAMAGE_DONE and MOD_HEALING_DONE of the same amount on the magic
    schools (126): ITEM_MOD_SPELL_POWER (STAT 45);
  * MOD_ATTACK_POWER and MOD_RANGED_ATTACK_POWER of the same amount: STAT 38;
  * ADD_FLAT_MODIFIER / ADD_PCT_MODIFIER (107 / 108) of the class mask: the
    Player::ApplySpellMod modifier, read with the talents' and glyphs'.

A spell with any other effect (proc triggers, dummies a script reads) is left
out. Output:

    include/game/local_item_sets_generated.inc
        kLocalItemSetItems   {item, set}
        kLocalItemSets       {set, requiredSkill, requiredSkillRank}
        kLocalItemSetEffects {set, threshold, spell, type, amount, arg}
        kLocalItemSetMods    {set, threshold, spell, family, operation, percentage, amount, {mask x3}}
        kLocalItemSetProcs   {set, threshold, spell, chance x100, procsPerMinute x1000, cooldownMs, family, {mask x3}}
                             (4.884 a bonus of one PROC_TRIGGER_SPELL aura at the wearer, spell_proc's values)

A rerun writes the same file.

Usage: generate_item_sets.py <client dbc directory> [--azerothcore <checkout>]
"""
from __future__ import annotations
import argparse
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import generate_item_enchant_spells as enchant  # noqa: E402
from generate_item_use_spells import item_rows  # noqa: E402
from import_azerothcore import sql_rows  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'


def bonus(spells, spell_id):
    """(effects, mods) of a set bonus spell, or None when the realm cannot hold it."""
    q = spells.get(spell_id)
    if not q:
        return None
    mods = []
    effects = enchant.equip_effects(spells, spell_id, mods)
    if effects is not None and not mods:
        return effects, []
    if q[34] or q[36]:
        return None
    effects, mods = [], []
    used = [j for j in range(3) if q[71 + j]]
    if not used:
        return None
    for j in used:
        if q[71 + j] != 6 or q[86 + j] not in (0, 1) or q[89 + j] or q[74 + j] > 1 or q[116 + j]:
            return None
    auras = {q[95 + j]: j for j in used}
    amount = lambda j: enchant.i32(q[80 + j]) + 1  # noqa: E731
    misc = lambda j: enchant.i32(q[110 + j])  # noqa: E731
    rest = list(used)
    # 4.881 MOD_POWER_REGEN of mana (85): ITEM_MOD_MANA_REGENERATION (STAT 43, per 5 s);
    # MOD_RANGED_ATTACK_POWER alone (124): STAT 39; MOD_HEALING_DONE (135): type 135, its school mask.
    if len(used) == 1 and 85 in auras and misc(used[0]) == 0 and amount(used[0]) > 0:
        return [(5, amount(used[0]), 43)], []
    if len(used) == 1 and 124 in auras and misc(used[0]) == 0 and amount(used[0]) > 0:
        return [(5, amount(used[0]), 39)], []
    if len(used) == 1 and 135 in auras and 0 <= misc(used[0]) < 128 and amount(used[0]) > 0:
        return [(135, amount(used[0]), misc(used[0]) or 127)], []
    # MOD_DAMAGE_DONE + MOD_HEALING_DONE of the magic schools: ITEM_MOD_SPELL_POWER.
    if 13 in auras and 135 in auras and len(used) == 2:
        a, b = auras[13], auras[135]
        if misc(a) == 126 and misc(b) == 126 and amount(a) == amount(b) > 0:
            return [(5, amount(a), 45)], []
        # 4.881 the healing items: MOD_DAMAGE_DONE and MOD_HEALING_DONE of their own amounts.
        if 0 < misc(a) < 128 and not misc(a) & 1 and 0 <= misc(b) < 128 and amount(a) > 0 and amount(b) > 0:
            return [(113, amount(a), misc(a)), (135, amount(b), misc(b) or 127)], []
        return None
    # MOD_ATTACK_POWER + MOD_RANGED_ATTACK_POWER: ITEM_MOD_ATTACK_POWER.
    if 99 in auras and 124 in auras and len(used) == 2:
        a, b = auras[99], auras[124]
        if not misc(a) and not misc(b) and amount(a) == amount(b) > 0:
            return [(5, amount(a), 38)], []
        return None
    for j in rest:
        aura = q[95 + j]
        mask = tuple(q[122 + 3 * j + m] for m in range(3))
        if aura in (107, 108) and q[208] and any(mask) and 0 <= misc(j) < 29 and amount(j):
            mods.append((q[208], misc(j), 1 if aura == 108 else 0, amount(j)) + mask)
        else:
            return None
    return effects, mods


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dbc', type=Path)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--include', type=Path, default=HERE.parent.parent / 'include/game')
    parser.add_argument('--azerothcore', type=Path)
    args = parser.parse_args()
    if args.azerothcore:
        for table in ('spell_script_names.sql', 'spell_scripts.sql'):
            text = (args.azerothcore / 'data/sql/base/db_world' / table).read_text(errors='replace')
            enchant.SCRIPTED.update(abs(int(x)) for x in re.findall(r'\(\s*(-?\d+)\s*,', text))
        for path in (args.azerothcore / 'src/server').rglob('*.[ch]*'):
            enchant.SCRIPTED.update(int(x) for x in re.findall(r'\b(\d{3,6})\b', path.read_text(errors='replace')))
    else:
        enchant.SCRIPTED.add(-1)
    spells, sets = enchant.dbc(args.dbc, 'Spell'), enchant.dbc(args.dbc, 'ItemSet')
    items = sorted((r['entry'], r['itemset']) for r in item_rows(args.world_archive) if r['itemset'] in sets)
    used_sets = sorted({s for _, s in items})
    set_rows, effect_rows, mod_rows, proc_rows = [], [], [], []
    procs = {}
    if args.azerothcore:
        for r in sql_rows(args.azerothcore / 'data/sql/base/db_world/spell_proc.sql', 'spell_proc'):
            procs[r['spellid']] = r
    held = total = 0
    for sid in used_sets:
        r = sets[sid]
        set_rows.append((sid, r[51], r[52]))
        for k in range(8):
            spell, threshold = r[35 + k], r[43 + k]
            if not spell or not threshold:
                continue
            total += 1
            got = bonus(spells, spell)
            if got is None:
                q = spells.get(spell)
                used = [j for j in range(3) if q and q[71 + j]]
                pr = procs.get(spell, {})
                if len(used) == 1 and q[71 + used[0]] == 6 and q[95 + used[0]] == 42 and q[86 + used[0]] == 1 and q[116 + used[0]]:
                    # 4.885 the family filter: spell_proc's SpellFamilyName / SpellFamilyMask, else the spell's family and
                    # the effect's SpellClassMask (SpellMgr::LoadSpellProcs' generated entry).
                    if pr:
                        family, mask = pr.get('spellfamilyname', 0), [pr.get(f'spellfamilymask{m}', 0) & 0xffffffff for m in range(3)]
                    else:
                        mask = [q[122 + 3 * used[0] + m] for m in range(3)]
                        family = q[208] if any(mask) else 0
                    proc_rows.append((sid, threshold, spell, int(round(float(pr.get('chance', 0)) * 100)),
                                      int(round(float(pr.get('procsperminute', 0)) * 1000)), int(pr.get('cooldown', 0)), family, *mask))
                continue
            held += 1
            for type_, amount, arg in got[0]:
                effect_rows.append((sid, threshold, spell, type_, amount, arg))
            for family, op, pct, amount, *mask in got[1]:
                mod_rows.append((sid, threshold, spell, family, op, pct, amount, *mask))
    head = '// AzerothCore ' + PIN + ' item_template.ItemSet and the client ItemSet.dbc set bonuses; generated by ' \
           'tools/local_realm/generate_item_sets.py.'
    out = [head, '#ifdef LOCAL_ITEM_SET_ITEMS']
    out += ['{%du,%du},' % r for r in items]
    out += ['#endif', '#ifdef LOCAL_ITEM_SETS']
    out += ['{%du,%du,%du},' % r for r in set_rows]
    out += ['#endif', '#ifdef LOCAL_ITEM_SET_EFFECTS']
    out += ['{%du,%du,%du,%du,%d,%du},' % (s, t, sp, ty, a, arg & 0xffffffff) for s, t, sp, ty, a, arg in effect_rows]
    out += ['#endif', '#ifdef LOCAL_ITEM_SET_MODS']
    out += ['{%du,%du,%du,%du,%du,%du,%d,{%du,%du,%du}},' % r for r in mod_rows]
    out += ['#endif', '#ifdef LOCAL_ITEM_SET_PROCS']
    out += ['{%du,%du,%du,%du,%du,%du,%du,{%du,%du,%du}},' % r for r in proc_rows]
    out += ['#endif']
    (args.include / 'local_item_sets_generated.inc').write_text('\n'.join(out) + '\n', encoding='utf-8')
    print(len(items), 'set items,', len(set_rows), 'sets,', held, 'of', total, 'bonuses,', len(effect_rows), 'effects,',
          len(mod_rows), 'modifiers,', len(proc_rows), 'proc candidates')


if __name__ == '__main__':
    main()
