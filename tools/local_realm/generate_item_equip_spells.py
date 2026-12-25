#!/usr/bin/env python3
"""Item equip spells (4.881).

Player::_ApplyItemMods casts each item_template spell of ITEM_SPELLTRIGGER_ON_EQUIP
(spelltrigger 1) on the wearer while the item is worn and not broken
(Player::ApplyItemEquipSpell). A spell becomes the rows the realm applies the
way it applies an item set bonus (tools/local_realm/generate_item_sets.py
bonus: the enchantment equip-spell types, spell power, attack power, mana per
five, healing done and the Player::ApplySpellMod modifiers); a spell the realm
cannot hold yet (a proc trigger, a script's dummy) is left out. Output
include/game/local_item_equip_spells_generated.inc:

    #ifdef LOCAL_ITEM_EQUIP_EFFECTS {item, spell, type, amount, arg}
    #ifdef LOCAL_ITEM_EQUIP_MODS    {item, spell, family, operation, percentage, amount, {mask x3}}
    #ifdef LOCAL_ITEM_EQUIP_PROCS   {item, spell, chance x100, procsPerMinute x1000, cooldownMs, family, {mask x3}}
    #ifdef LOCAL_ITEM_EQUIP_FAKE_INEBRIATION {item, spell, amount}
        (4.1557 an equip spell whose every effect is APPLY_AURA SPELL_AURA_MOD_FAKE_INEBRIATE (304) at the wearer:
         AuraEffect::HandleAuraModFakeInebriation adds the amount to PLAYER_FAKE_INEBRIATION - the Synthebrew Goggles)
    #ifdef LOCAL_ITEM_EQUIP_REACTIONS {item, spell, faction, rank, invisibility type, invisibility amount}
        (4.1667 an equip spell whose every effect is APPLY_AURA at the wearer of SPELL_AURA_FORCE_REACTION (139, one) or
         SPELL_AURA_MOD_INVISIBILITY_DETECT (19, at most one): ReputationMgr::ApplyForceReaction and
         AuraEffect::HandleModInvisibilityDetect while worn - the Spectrecles' 37468)
        (4.882 an equip spell of one PROC_TRIGGER_SPELL aura at the wearer: AuraEffect::HandleProcTriggerSpellAuraProc;
         spell_proc's Chance, ProcsPerMinute and Cooldown where it has a row, else 0 - the Spell.dbc ProcChance)

sorted by item. A rerun writes the same file.

Usage: generate_item_equip_spells.py <client dbc directory> --azerothcore <checkout>
"""
from __future__ import annotations
import argparse
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import generate_item_enchant_spells as enchant  # noqa: E402
from generate_item_sets import bonus  # noqa: E402
from generate_item_use_spells import item_rows  # noqa: E402
from import_azerothcore import sql_rows  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'


def enchant_signed(v):
    return v - (1 << 32) if v & 0x80000000 else v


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
    spells = enchant.dbc(args.dbc, 'Spell')
    effects, mods, procs, cache = [], [], [], {}
    fake_drunk = []  # 4.1557
    reactions = []  # 4.1667
    proc_rows = {}
    if args.azerothcore:
        for r in sql_rows(args.azerothcore / 'data/sql/base/db_world/spell_proc.sql', 'spell_proc'):
            proc_rows[r['spellid']] = r

    # 4.1916 the AuraScripts the runtime carries (kLocalItemScriptedProcs): an aura of theirs may name no trigger spell at all.
    header = (args.include / 'local_item_equip_spells.hpp').read_text()
    block = header.split('kLocalItemScriptedProcs[] = {', 1)[1].split('};', 1)[0]
    scripted_procs = {int(m.group(1)) for m in re.finditer(r'^\s*\{(\d+),', block, re.M)}

    def proc_shape(spell):
        q = spells.get(spell)
        if not q:
            return False
        used = [j for j in range(3) if q[71 + j]]
        return len(used) == 1 and q[71 + used[0]] == 6 and q[95 + used[0]] == 42 and q[86 + used[0]] == 1 and \
            (q[116 + used[0]] or spell in scripted_procs)

    def inert_trigger_marker(spell):
        q = spells.get(spell)
        if not q or q[34] or q[36] or spell not in (37386, 38297):
            return None
        used = [j for j in range(3) if q[71 + j]]
        trig = [j for j in used if q[95 + j] == 42]
        if len(trig) != 1 or q[116 + trig[0]] in spells or any(q[71 + j] != 6 or q[86 + j] != 1 or q[89 + j] for j in used):
            return None
        rows = []
        for j in used:
            amount = enchant.i32(q[80 + j]) + q[74 + j]
            if j == trig[0]:
                continue
            if q[95 + j] == 13 and amount > 0 and 0 < q[110 + j] < 128:
                rows.append((113, amount, q[110 + j]))
            elif not (q[95 + j] == 29 and amount == 0):
                return None
        return rows

    def family_filter(spell):
        # 4.885 spell_proc's SpellFamilyName / SpellFamilyMask, else the spell's family and the effect's SpellClassMask.
        q, r = spells[spell], proc_rows.get(spell)
        if r:
            return [r.get('spellfamilyname', 0)] + [r.get(f'spellfamilymask{m}', 0) & 0xffffffff for m in range(3)]
        j = [k for k in range(3) if q[71 + k]][0]
        mask = [q[122 + 3 * j + m] for m in range(3)]
        return [q[208] if any(mask) else 0] + mask
    total = held = 0
    for item in sorted(item_rows(args.world_archive), key=lambda r: r['entry']):
        # ObjectMgr::LoadItemTemplates: a heirloom's ScalingStatDistribution replaces its stats, not its spells.
        for k in range(1, 6):
            spell = item.get(f'spellid_{k}', 0)
            if spell <= 0 or item.get(f'spelltrigger_{k}') != 1:
                continue
            total += 1
            q = spells.get(spell)
            used = [j for j in range(3) if q and q[71 + j]]
            if used and all(q[71 + j] == 6 and q[95 + j] == 304 and q[86 + j] == 1 and not q[89 + j] for j in used):
                amount = sum(enchant_signed(q[80 + j]) + q[74 + j] for j in used)
                if amount > 0:
                    fake_drunk.append((item['entry'], spell, amount))  # 4.1557
                continue
            # 4.1667 FORCE_REACTION (139) beside at most one MOD_INVISIBILITY_DETECT (19), every effect at the wearer; the amount
            # BasePoints + DieSides (the rank 0..7, the detection 1..100000).
            if used and spell not in enchant.SCRIPTED and all(q[71 + j] == 6 and q[95 + j] in (19, 139) and q[86 + j] == 1 and not q[89 + j]
                                                                for j in used):
                force = [j for j in used if q[95 + j] == 139]
                detect = [j for j in used if q[95 + j] == 19]
                values = {j: enchant_signed(q[80 + j]) + q[74 + j] for j in used}
                if len(force) == 1 and len(detect) <= 1 and 0 < q[110 + force[0]] <= 0xffff and 0 <= values[force[0]] <= 7 and \
                        all(q[110 + j] < 15 and 0 < values[j] <= 100000 for j in detect):
                    reactions.append((item['entry'], spell, q[110 + force[0]], values[force[0]],
                                      q[110 + detect[0]] if detect else 0, values[detect[0]] if detect else 0))
                    continue
            if spell not in cache:
                cache[spell] = bonus(spells, spell)
            got = cache[spell]
            if got is None:
                # P4 a pet-scaling marker (Void Star Talisman 37386, Leggings of Beast Mastery 38297): a PROC_TRIGGER_SPELL of a
                # spell Spell.dbc lacks (18350) under ProcFlags 0 - SpellMgr::LoadSpellProcs generates no entry, it never procs -
                # beside MOD_DAMAGE_DONE (its spell damage, type 113) or a MOD_STAT of amount 0 (inert); spell_warl_generic_scaling
                # / spell_hun_generic_scaling read the aura (Unit::HasAura) for the pet's bonus. The proc row carries the aura.
                marker = inert_trigger_marker(spell)
                if marker is not None:
                    held += 1
                    effects.extend((item['entry'], spell, t, a, arg) for t, a, arg in marker)
                    procs.append((item['entry'], spell, 0, 0, 0, 0, 0, 0, 0))
                    continue
                if proc_shape(spell):
                    r = proc_rows.get(spell, {})
                    procs.append((item['entry'], spell, int(round(float(r.get('chance', 0)) * 100)),
                                  int(round(float(r.get('procsperminute', 0)) * 1000)), int(r.get('cooldown', 0)), *family_filter(spell)))
                continue
            held += 1
            for type_, amount, arg in got[0]:
                effects.append((item['entry'], spell, type_, amount, arg))
            for family, op, pct, amount, *mask in got[1]:
                mods.append((item['entry'], spell, family, op, pct, amount, *mask))
    # 4.936 the consumables' enchantments of a proc EQUIP_SPELL (local_item_enchantments_generated.inc's type 3):
    # keyed by kLocalEnchantEquipProcKey | the enchantment, after every item.
    text = (args.include / 'local_item_enchantments_generated.inc').read_text()
    for m in re.finditer(r'^\{(\d+)u,\d+u,\d+u,\d+u,\{(\d+)u,(\d+)u,(\d+)u\},\{[-\d,]+\},\{(\d+)u,(\d+)u,(\d+)u\}\},', text, re.M):
        eid = int(m.group(1))
        for t, a in zip(map(int, m.group(2, 3, 4)), map(int, m.group(5, 6, 7))):
            if t == 3 and enchant.proc_equip_spell(spells, a):
                r = proc_rows.get(a, {})
                procs.append((0x80000000 | eid, a, int(round(float(r.get('chance', 0)) * 100)),
                              int(round(float(r.get('procsperminute', 0)) * 1000)), int(r.get('cooldown', 0)), *family_filter(a)))
    # 4.974 the meta gems' (local_gems_generated.inc colour 1) proc EQUIP_SPELL, keyed the same way; the gem's
    # EnchantmentCondition gates it at run time like its other effects.
    enchants = enchant.dbc(args.dbc, 'SpellItemEnchantment')
    gems = (args.include / 'local_gems_generated.inc').read_text()
    for eid in sorted({int(m.group(1)) for m in re.finditer(r'^\{\d+u,(\d+)u,1u\},', gems, re.M)}):
        e = enchants.get(eid)
        for t, a in zip(e[2:5], e[11:14]) if e else ():
            if t == 3 and enchant.proc_equip_spell(spells, a):
                r = proc_rows.get(a, {})
                procs.append((0x80000000 | eid, a, int(round(float(r.get('chance', 0)) * 100)),
                              int(round(float(r.get('procsperminute', 0)) * 1000)), int(r.get('cooldown', 0)), *family_filter(a)))
    procs.sort()
    out = ['// AzerothCore ' + PIN + ' item_template ON_EQUIP spells; generated by tools/local_realm/generate_item_equip_spells.py.',
           '#ifdef LOCAL_ITEM_EQUIP_EFFECTS']
    out += ['{%du,%du,%du,%d,%du},' % (i, s, t, a, arg & 0xffffffff) for i, s, t, a, arg in effects]
    out += ['#endif', '#ifdef LOCAL_ITEM_EQUIP_MODS']
    out += ['{%du,%du,%du,%du,%du,%d,{%du,%du,%du}},' % r for r in mods]
    out += ['#endif', '#ifdef LOCAL_ITEM_EQUIP_PROCS']
    out += ['{%du,%du,%du,%du,%du,%du,{%du,%du,%du}},' % r for r in procs]
    out += ['#endif', '#ifdef LOCAL_ITEM_EQUIP_FAKE_INEBRIATION']
    out += ['{%du,%du,%du},' % r for r in fake_drunk]
    out += ['#endif', '#ifdef LOCAL_ITEM_EQUIP_REACTIONS']
    out += ['{%du,%du,%du,%du,%du,%du},' % r for r in reactions]
    out += ['#endif']
    (args.include / 'local_item_equip_spells_generated.inc').write_text('\n'.join(out) + '\n', encoding='utf-8')
    print(held, 'of', total, 'item equip spells held,', len(effects), 'effects,', len(mods), 'modifiers,', len(procs), 'proc candidates,', len(fake_drunk), 'fake inebriations,', len(reactions), 'forced reactions')


if __name__ == '__main__':
    main()
