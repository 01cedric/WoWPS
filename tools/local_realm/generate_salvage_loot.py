#!/usr/bin/env python3
"""Disenchanting, prospecting and milling (4.868).

Spell::EffectDisEnchant, EffectProspecting and EffectMilling fill the caster's
loot from LootTemplates_Disenchant (keyed by item_template.DisenchantID),
LootTemplates_Prospecting and LootTemplates_Milling (keyed by the item entry);
the prospecting and milling rows mostly name reference_loot_template rows.
Spell::CheckCast admits an uncommon to epic weapon or armour piece with a
DisenchantID and RequiredDisenchantSkill not -1 (SKILL_ENCHANTING), and five of
an ITEM_FLAG_IS_PROSPECTABLE (0x40000) / ITEM_FLAG_IS_MILLABLE (0x20000000)
item whose RequiredSkillRank SKILL_JEWELCRAFTING / SKILL_INSCRIPTION reaches.

This tool copies the pinned item_template columns (world_source_sql.tar.gz)
and the AzerothCore base dumps of the four loot tables into:

    include/game/local_salvage_items_generated.inc  {item, disenchantId, disenchantSkill, kind, requiredSkillRank}
        kind 0 disenchant only, 1 prospectable, 2 millable;
    include/game/local_salvage_loot_generated.inc   {table, entry, item, reference, chance, lootMode, group, min, max}
        table 0 disenchant, 1 prospecting, 2 milling, 3 a reference those name, 4 fishing (4.869), 5 the
        gameobject_loot_template rows of the GAMEOBJECT_TYPE_FISHINGHOLE templates' data1 (4.875), 6 those of the
        summoned GAMEOBJECT_TYPE_CHEST templates objects.pack carries (4.1111);
    include/game/local_fishing_skill_generated.inc  {area or zone, skill} (skill_fishing_base_level, 4.869).

A rerun writes the same files.

Usage: generate_salvage_loot.py <azerothcore checkout>
"""
from __future__ import annotations
import argparse
import tarfile
import tempfile
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from generate_item_use_spells import item_rows  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
LOOT_QUEST_REQUIRED = 0x40000000  # 4.1111 kLocalLootQuestRequired
TABLES = (('disenchant_loot_template', 0), ('prospecting_loot_template', 1), ('milling_loot_template', 2), ('fishing_loot_template', 4))


def loot(ac: Path, table: str):
    # 4.1156 every QuestRequired row carries kLootQuestRequired in its mode (LootItem::AllowedForPlayer's
    # needs_quest: only a character the item's quest needs gets it - the fishing quests' catches).
    return [dict(r, lootmode=r['lootmode'] | (LOOT_QUEST_REQUIRED if r['questrequired'] else 0))
            for r in sql_rows(ac / 'data/sql/base/db_world' / f'{table}.sql', table)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('ac', type=Path)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--include', type=Path, default=HERE.parent.parent / 'include/game')
    parser.add_argument('--script-archive', type=Path, default=HERE / 'world_script_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    args = parser.parse_args()
    rows = []
    keyed = {0: set(), 1: set(), 2: set(), 4: set(), 5: set()}
    for table, kind in TABLES:
        for r in loot(args.ac, table):
            rows.append((kind, r))
            keyed[kind].add(r['entry'])
    # 4.875 the fishing holes' loot (GameObject::Use FISHINGHOLE: LOOT_FISHINGHOLE of data1).
    with tempfile.TemporaryDirectory() as directory, tarfile.open(args.script_archive) as tar:
        tar.extract(tar.getmember('gameobject_template.sql'), directory, filter='data')
        holes = {r['data1'] for r in sql_rows(Path(directory) / 'gameobject_template.sql', 'gameobject_template')
                 if r['type'] == 25 and r['data1']}
    # 4.1111 the summoned chests' loot (GameObject::Use CHEST: Player::SendLoot of data1) - the GAMEOBJECT_TYPE_CHEST
    # templates the catalog's objects.pack carries; QuestRequired rows carry kLootQuestRequired in their mode.
    from patch_object_catalog import catalog_objects
    chests = {v[5][1] for v in catalog_objects(args.catalog).values() if v[0] == 3 and v[5][1] > 0}
    for r in loot(args.ac, 'gameobject_loot_template'):
        if r['entry'] in holes:
            rows.append((5, r))
            keyed[5].add(r['entry'])
        if r['entry'] in chests:
            rows.append((6, r))
    references = {}
    for r in loot(args.ac, 'reference_loot_template'):
        references.setdefault(r['entry'], []).append(r)
    wanted, queue = set(), [r['reference'] for _, r in rows if r['reference'] > 0]
    while queue:
        ref = queue.pop()
        if ref in wanted or ref not in references:
            continue
        wanted.add(ref)
        queue.extend(r['reference'] for r in references[ref] if r['reference'] > 0)
    for ref in sorted(wanted):
        rows.extend((3, r) for r in references[ref])
    items = []
    for item in sorted(item_rows(args.world_archive), key=lambda r: r['entry']):
        de = item['disenchantid'] if item['disenchantid'] in keyed[0] and 2 <= item['quality'] <= 4 and \
            item['class'] in (2, 4) and item['requireddisenchantskill'] >= 0 else 0
        kind = 1 if item['flags'] & 0x40000 and item['entry'] in keyed[1] else \
            2 if item['flags'] & 0x20000000 and item['entry'] in keyed[2] else 0
        if de or kind:
            items.append((item['entry'], de, item['requireddisenchantskill'] if de else 0, kind, item['requiredskillrank'] if kind else 0))
    out = ['// AzerothCore ' + PIN + ' item_template {item, DisenchantID, RequiredDisenchantSkill, kind (1 prospectable, '
           '2 millable), RequiredSkillRank}; generated by tools/local_realm/generate_salvage_loot.py.']
    out += ['{%du,%du,%du,%du,%du},' % r for r in items]
    (args.include / 'local_salvage_items_generated.inc').write_text('\n'.join(out) + '\n', encoding='utf-8')

    def chance(v):
        text = repr(float(v))
        return text + 'f'
    out = ['// AzerothCore ' + PIN + ' disenchant/prospecting/milling_loot_template and the reference_loot_template rows '
           'they name {table, entry, item, reference, chance, lootMode, group, min, max}; generated by '
           'tools/local_realm/generate_salvage_loot.py.']
    for kind, r in sorted(rows, key=lambda x: (x[0], x[1]['entry'], x[1]['groupid'], x[1]['item'], x[1]['reference'])):
        out.append('{%d,%du,%du,%d,%s,%du,%du,%du,%du},' % (kind, r['entry'], r['item'], r['reference'], chance(r['chance']),
                                                          r['lootmode'], r['groupid'], r['mincount'], r['maxcount']))
    (args.include / 'local_salvage_loot_generated.inc').write_text('\n'.join(out) + '\n', encoding='utf-8')
    fishing = sorted((r['entry'], r['skill']) for r in sql_rows(args.ac / 'data/sql/base/db_world/skill_fishing_base_level.sql', 'skill_fishing_base_level'))
    out = ['// AzerothCore ' + PIN + ' skill_fishing_base_level {area or zone, skill}; generated by tools/local_realm/generate_salvage_loot.py.']
    out += ['{%du,%d},' % r for r in fishing]
    (args.include / 'local_fishing_skill_generated.inc').write_text('\n'.join(out) + '\n', encoding='utf-8')
    print(len(fishing), 'fishing areas,', end=' ')
    print(len(items), 'salvage items,', len(rows), 'loot rows,', len(wanted), 'references')


if __name__ == '__main__':
    main()
