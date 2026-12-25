#!/usr/bin/env python3
"""The sockets and gems of the items (4.863).

WorldSession::HandleSocketOpcode puts a gem's enchantment (GemProperties.dbc's
SpellItemEnchantment) into the item's SOCK_ENCHANTMENT_SLOT of the socket it
fills; Player::ApplyEnchantment applies it while the item is worn, and the
item_template SocketBonus enchantment (BONUS_ENCHANTMENT_SLOT) once every
socket holds a gem of its colour (Item::GemsFitSockets). This tool copies the
pinned world_source_sql.tar.gz socket columns and the client GemProperties.dbc
(build 12340) into:

    include/game/local_item_sockets_generated.inc    {item, {color x3}, socketBonus},
    include/game/local_gems_generated.inc            {gem item, enchant, color},
    include/game/local_gem_enchantments_generated.inc
        the SpellItemEnchantment rows the gems and bonuses name that the item
        enchantment table does not hold, in its {id, requiredLevel,
        requiredSkill, requiredSkillRank, {type x3}, {amount x3}, {arg x3}} shape,

keeping the gems and bonuses whose every effect this realm applies (DAMAGE 2,
RESISTANCE 4, the STAT 5 modifiers of the stat model) and no
EnchantmentCondition (the meta gems' requirements are not implemented). A
rerun writes the same files.
"""
from __future__ import annotations
import argparse, re, struct
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from generate_item_use_spells import item_rows  # noqa: E402
from generate_item_enchant_spells import STAT_MODS  # noqa: E402
import generate_item_enchant_spells as enchant  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'


def dbc(directory: Path, name: str):
    blob = (directory / f'{name}.dbc').read_bytes()
    magic, count, fields, size, _ = struct.unpack_from('<4s4I', blob)
    if magic != b'WDBC' or size != fields * 4:
        raise ValueError(name)
    return {r[0]: r for r in (struct.unpack_from(f'<{fields}I', blob, 20 + i * size) for i in range(count))}


def i32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def supported(e):
    if not e or e[34]:
        return False
    effects = [(t, i32(n), a) for t, n, a in zip(e[2:5], e[5:8], e[11:14]) if t]
    return bool(effects) and all(t in (2, 4, 5) and n and not (t == 5 and a not in STAT_MODS) and not (t == 4 and a > 6)
                                 for t, n, a in effects)


# 4.972 the meta gems (GemProperties colour 1): an EnchantmentCondition (Player::EnchantmentFitsRequirements)
# and EQUIP_SPELL effects (Player::ApplyEnchantment casts the spell) flattened the way the consumables' are,
# plus MOD_CRIT_DAMAGE_BONUS (163 -> type 163, the school mask as arg). An effect this realm cannot hold
# is left out of the row; the rest of the gem still applies.
def condition_rows(directory: Path):
    blob = (directory / 'SpellItemEnchantmentCondition.dbc').read_bytes()
    magic, count, fields, size, _ = struct.unpack_from('<4s4I', blob)
    if magic != b'WDBC' or size != 64:
        raise ValueError('SpellItemEnchantmentCondition')
    out = {}
    for i in range(count):
        o = 20 + i * size
        out[struct.unpack_from('<I', blob, o)[0]] = (list(blob[o + 4:o + 9]), list(blob[o + 29:o + 34]),
                                                     list(blob[o + 34:o + 39]), list(struct.unpack_from('<5I', blob, o + 39)))
    return out


def meta_effects(e, spells):
    # 4.1492 None for a gem this realm cannot hold; a proc EQUIP_SPELL (Thundering Skyflare's 55380) is carried by
    # generate_item_equip_spells.py's enchantment procs, so a gem of procs alone is a row with no flat effects.
    out, procs = [], 0
    for t, n, a in zip(e[2:5], e[5:8], e[11:14]):
        if not t:
            continue
        n = i32(n)
        if t in (2, 4, 5) and n and not (t == 5 and a not in STAT_MODS) and not (t == 4 and a > 6):
            out.append((t, n, a))
        elif t == 3:
            q = spells.get(a)
            if enchant.proc_equip_spell(spells, a):
                procs += 1
                continue
            if q and [q[71 + j] for j in range(3)] == [6, 0, 0] and q[95] == 163 and q[86] == 1 and not q[34] and 0 < q[110] < 1024:
                out.append((163, i32(q[80]) + 1, q[110] & 127))
                continue
            # MECHANIC_DURATION_MOD (232 -> type 232, the mechanic's bit as arg): Unit::ModSpellDuration's sum.
            if q and all(q[71 + j] in (0, 6) for j in range(3)) and q[71] == 6 and not q[34] and \
                    all(q[95 + j] == 232 and q[86 + j] == 1 and 0 < i32(q[110 + j]) < 32 and -100 <= i32(q[80 + j]) + 1 < 0
                        for j in range(3) if q[71 + j]):
                out += [(232, i32(q[80 + j]) + 1, 1 << i32(q[110 + j])) for j in range(3) if q[71 + j]]
                continue
            # One aura at the wearer read by an existing total: MOD_TOTAL_STAT_PERCENTAGE (137, the stat's bit,
            # all for -1), MOD_BASE_RESISTANCE_PCT (142, school mask), MOD_SHIELD_BLOCKVALUE_PCT (150),
            # MOD_CRITICAL_HEALING_AMOUNT (50), MOD_INCREASE_ENERGY_PERCENT of mana (132), MOD_DAMAGE_PERCENT_TAKEN (87).
            if q and [q[71 + j] for j in range(3)] == [6, 0, 0] and q[86] == 1 and not q[34] and q[95] in (137, 142, 150, 50, 132, 87):
                aura, misc, amount = q[95], i32(q[110]), i32(q[80]) + 1
                if aura == 137 and -1 <= misc < 5:
                    out.append((137, amount, 31 if misc < 0 else 1 << misc))
                    continue
                if aura in (142, 87) and 0 < misc < 128:
                    out.append((aura, amount, misc))
                    continue
                if aura in (150, 50) or (aura == 132 and misc == 0):
                    out.append((aura, amount, 0))
                    continue
            flat = enchant.equip_effects(spells, a)
            if flat:
                out += flat
    return out if (out or procs) and len(out) <= 3 else None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dbc', type=Path)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--include', type=Path, default=HERE.parent.parent / 'include/game')
    args = parser.parse_args()
    gems_dbc, enchants = dbc(args.dbc, 'GemProperties'), dbc(args.dbc, 'SpellItemEnchantment')
    known = {int(m.group(1)) for m in re.finditer(r'^\{(\d+)u,', (args.include / 'local_item_enchantments_generated.inc').read_text(), re.M)}
    rows = item_rows(args.world_archive)
    spells, conditions, meta = enchant.dbc(args.dbc, 'Spell'), condition_rows(args.dbc), {}
    enchant.SCRIPTED.add(-1)
    used = set()
    sockets, gems = [], []
    for item in sorted(rows, key=lambda r: r['entry']):
        colors = [item[f'socketcolor_{k}'] for k in (1, 2, 3)]
        if any(colors):
            bonus = item['socketbonus'] if supported(enchants.get(item['socketbonus'])) else 0
            if bonus:
                used.add(bonus)
            sockets.append((item['entry'], *colors, bonus))
        g = gems_dbc.get(item['gemproperties']) if item['gemproperties'] else None
        if g and supported(enchants.get(g[1])) and g[4] in (2, 4, 6, 8, 10, 12, 14):
            gems.append((item['entry'], g[1], g[4]))
            used.add(g[1])
        elif g and g[4] == 1 and enchants.get(g[1]) and meta_effects(enchants[g[1]], spells) is not None:
            gems.append((item['entry'], g[1], 1))
            meta[g[1]] = meta_effects(enchants[g[1]], spells)
    out = ['// AzerothCore ' + PIN + ' item_template socket columns {item, {color x3}, socketBonus} (a bonus this realm '
           'cannot apply is 0); generated by tools/local_realm/generate_item_sockets.py.']
    out += ['{%du,{%du,%du,%du},%du},' % row for row in sockets]
    (args.include / 'local_item_sockets_generated.inc').write_text('\n'.join(out) + '\n')
    out = ['// AzerothCore ' + PIN + ' item_template GemProperties / client GemProperties.dbc {gem item, enchant, color}; '
           'generated by tools/local_realm/generate_item_sockets.py.']
    out += ['{%du,%du,%du},' % row for row in gems]
    (args.include / 'local_gems_generated.inc').write_text('\n'.join(out) + '\n')
    out = ['// Client SpellItemEnchantment.dbc (build 12340) rows of the gems and socket bonuses {id, requiredLevel, requiredSkill, '
           'requiredSkillRank, {type x3}, {amount x3}, {arg x3}}; generated by tools/local_realm/generate_item_sockets.py.']
    for eid in sorted(used - known):
        e = enchants[eid]
        out.append('{%du,%du,%du,%du,{%du,%du,%du},{%d,%d,%d},{%du,%du,%du}},' %
                   (eid, e[37], e[35], e[36], *e[2:5], *[i32(v) for v in e[5:8]], *e[11:14]))
    for eid in sorted(meta):
        e, fx = enchants[eid], meta[eid] + [(0, 0, 0)] * (3 - len(meta[eid]))
        out.append('{%du,%du,%du,%du,{%du,%du,%du},{%d,%d,%d},{%du,%du,%du}},' %
                   (eid, e[37], e[35], e[36], *[f[0] for f in fx], *[f[1] for f in fx], *[f[2] for f in fx]))
    head, rows_out = out[0], sorted(out[1:], key=lambda r: int(r[1:r.index('u')]))
    (args.include / 'local_gem_enchantments_generated.inc').write_text('\n'.join([head] + rows_out) + '\n')
    out = ['// Client SpellItemEnchantment.dbc EnchantmentCondition of the meta gems and SpellItemEnchantmentCondition.dbc '
           '(build 12340) {id, {colour x5}, {comparator x5}, {compare colour x5}, {value x5}}; generated by '
           'tools/local_realm/generate_item_sockets.py.', '#ifdef LOCAL_GEM_ENCHANT_CONDITIONS']
    out += ['{%du,%du},' % (eid, enchants[eid][34]) for eid in sorted(meta) if enchants[eid][34]]
    out += ['#else']
    for cid in sorted({enchants[eid][34] for eid in meta if enchants[eid][34]}):
        c = conditions[cid]
        out.append('{%du,{%s},{%s},{%s},{%s}},' % (cid, *[','.join('%du' % v for v in part) for part in c]))
    out += ['#endif']
    (args.include / 'local_gem_conditions_generated.inc').write_text('\n'.join(out) + '\n')
    print(f'{len(sockets)} socketed items, {len(gems)} gems ({len(meta)} meta), {len(used - known)} new enchantments')


if __name__ == '__main__':
    main()
