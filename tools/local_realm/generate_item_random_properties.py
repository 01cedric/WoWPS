#!/usr/bin/env python3
"""The items' random properties and suffixes (4.971).

Item::CreateItem gives every new item that is not a clone
Item::GenerateItemRandomPropertyId: an item_template RandomProperty group
picks an ItemRandomProperties.dbc row ("of the Bear"), a RandomSuffix group
an ItemRandomSuffix.dbc row (stored negative), each by GetItemEnchantMod over
item_enchantment_template's chances. A suffix item also takes
GenerateEnchSuffixFactor, the RandPropPoints.dbc points of its ItemLevel for
its quality and InventoryType column. Item::SetItemRandomProperties puts the
row's five enchantments into PROP_ENCHANTMENT_SLOT_0..4, and
Player::ApplyEnchantment applies them while the item is worn; a suffix
enchantment's STAT or RESISTANCE effect with no amount takes
AllocationPct * suffix factor / 10000.

Inputs: the pinned world_source_sql.tar.gz item_template, AzerothCore's
item_enchantment_template.sql and the client DBCs (build 12340). Output:

    include/game/local_item_random_items_generated.inc
        {item, group, suffix (0/1), suffixFactor},
    include/game/local_item_random_groups_generated.inc
        {group, enchant row, chance} in table order,
    include/game/local_item_random_rows_generated.inc
        {signed id (negative: suffix), {enchant x5}, {allocationPct x5}},
    include/game/local_random_enchantments_generated.inc
        the SpellItemEnchantment rows the properties name that no other table
        holds and whose every effect this realm applies.

A rerun writes the same files.
"""
from __future__ import annotations
import argparse, re, struct, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from generate_item_use_spells import item_rows  # noqa: E402
from generate_item_enchant_spells import STAT_MODS  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
# GenerateEnchSuffixFactor's point column by InventoryType.
COLUMN = {1: 0, 4: 0, 5: 0, 7: 0, 17: 0, 20: 0, 3: 1, 6: 1, 8: 1, 10: 1, 12: 1,
          2: 2, 9: 2, 11: 2, 14: 2, 16: 2, 23: 2, 13: 3, 21: 3, 22: 3, 15: 4, 25: 4, 26: 4}


def dbc(directory: Path, name: str):
    blob = (directory / f'{name}.dbc').read_bytes()
    magic, count, fields, size, _ = struct.unpack_from('<4s4I', blob)
    if magic != b'WDBC' or size != fields * 4:
        raise ValueError(name)
    return {r[0]: r for r in (struct.unpack_from(f'<{fields}I', blob, 20 + i * size) for i in range(count))}


def i32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def supported(e):
    # No EnchantmentCondition, and every effect one this realm applies; an
    # amount of 0 is a suffix's (AllocationPct x suffix factor).
    if not e or e[34]:
        return False
    effects = [(t, a) for t, a in zip(e[2:5], e[11:14]) if t]
    return bool(effects) and all(t in (2, 4, 5) and not (t == 5 and a not in STAT_MODS) and not (t == 4 and a > 6)
                                 for t, a in effects)


def suffix_factor(item, points):
    p = points.get(item['itemlevel'])
    column = COLUMN.get(item['inventorytype'])
    if not p or column is None:
        return 0
    return {2: p[11 + column], 3: p[6 + column], 4: p[1 + column]}.get(item['quality'], 0)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dbc', type=Path)
    parser.add_argument('enchantment_template', type=Path, help="AzerothCore data/sql/base/db_world/item_enchantment_template.sql")
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--include', type=Path, default=HERE.parent.parent / 'include/game')
    args = parser.parse_args()
    props, suffixes = dbc(args.dbc, 'ItemRandomProperties'), dbc(args.dbc, 'ItemRandomSuffix')
    points, enchants = dbc(args.dbc, 'RandPropPoints'), dbc(args.dbc, 'SpellItemEnchantment')
    groups = {}
    for row in sql_rows(args.enchantment_template, 'item_enchantment_template'):
        if 0.000001 < float(row['chance']) <= 100.0:
            groups.setdefault(row['entry'], []).append((row['ench'], float(row['chance'])))
    items, used_groups = [], set()
    for item in sorted(item_rows(args.world_archive), key=lambda r: r['entry']):
        prop, suffix = item['randomproperty'], item['randomsuffix']
        if not prop and not suffix or prop and suffix:
            continue  # GenerateItemRandomPropertyId: one of the two, never both
        group = prop or suffix
        if group not in groups:
            continue
        items.append((item['entry'], group, 1 if suffix else 0, suffix_factor(item, points) if suffix else 0))
        used_groups.add((group, 1 if suffix else 0))
    rows, used = {}, set()
    for group, is_suffix in used_groups:
        for ench, _ in groups[group]:
            source = suffixes if is_suffix else props
            r = source.get(ench)
            if not r:
                continue
            ids, alloc = (r[19:24], r[24:29]) if is_suffix else (r[2:7], (0,) * 5)
            rows[-ench if is_suffix else ench] = (ids, alloc)
            used.update(e for e in ids if e)
    known = set()
    for name in ('local_item_enchantments_generated.inc', 'local_gem_enchantments_generated.inc'):
        known |= {int(m.group(1)) for m in re.finditer(r'^\{(\d+)u,', (args.include / name).read_text(), re.M)}
    applied = sorted(e for e in used - known if supported(enchants.get(e)))
    out = ['// AzerothCore ' + PIN + ' item_template RandomProperty / RandomSuffix {item, item_enchantment_template group, '
           'suffix, GenerateEnchSuffixFactor}; generated by tools/local_realm/generate_item_random_properties.py.']
    out += ['{%du,%du,%du,%du},' % row for row in items]
    (args.include / 'local_item_random_items_generated.inc').write_text('\n'.join(out) + '\n')
    out = ['// AzerothCore ' + PIN + ' item_enchantment_template {entry, ench, chance} of the groups items use, in table '
           'order; generated by tools/local_realm/generate_item_random_properties.py.']
    out += ['{%du,%du,%rf},' % (g, e, c) for g in sorted({g for g, _ in used_groups}) for e, c in groups[g]]
    (args.include / 'local_item_random_groups_generated.inc').write_text('\n'.join(out) + '\n')
    out = ['// Client ItemRandomProperties.dbc / ItemRandomSuffix.dbc (build 12340) rows {id (negative: suffix), '
           '{enchant x5}, {AllocationPct x5}}; generated by tools/local_realm/generate_item_random_properties.py.']
    out += ['{%d,{%du,%du,%du,%du,%du},{%du,%du,%du,%du,%du}},' % (rid, *ids, *alloc) for rid, (ids, alloc) in sorted(rows.items())]
    (args.include / 'local_item_random_rows_generated.inc').write_text('\n'.join(out) + '\n')
    out = ['// Client SpellItemEnchantment.dbc (build 12340) rows of the random properties and suffixes {id, requiredLevel, '
           'requiredSkill, requiredSkillRank, {type x3}, {amount x3}, {arg x3}}; generated by '
           'tools/local_realm/generate_item_random_properties.py.']
    for eid in applied:
        e = enchants[eid]
        out.append('{%du,%du,%du,%du,{%du,%du,%du},{%d,%d,%d},{%du,%du,%du}},' %
                   (eid, e[37], e[35], e[36], *e[2:5], *[i32(v) for v in e[5:8]], *e[11:14]))
    (args.include / 'local_random_enchantments_generated.inc').write_text('\n'.join(out) + '\n')
    print(f'{len(items)} items, {len(rows)} property rows, {len(used)} enchantments '
          f'({len(applied)} new and applied, {len(used & known)} already known)')


if __name__ == '__main__':
    main()
