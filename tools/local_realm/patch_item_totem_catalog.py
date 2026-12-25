#!/usr/bin/env python3
"""The tool categories of the world catalog's items (3.82).

Spell::CheckItems asks, for every Spell.dbc TotemCategory of a spell, whether
the caster carries an item Player::IsTotemCategoryCompatiableWith accepts: the
item_template `TotemCategory` names a TotemCategory.dbc row of the same type
whose mask holds the required one, and the item's `RequiredSkill` is at its
`RequiredSkillRank`. This tool copies those three columns from the pinned
item_template.sql of world_source_sql.tar.gz into every catalog item that has
a TotemCategory, as `totemCategory`, `requiredSkill` and `requiredSkillRank`
(the skill pair only where it is set), and leaves the keys out everywhere
else, so an item without a tool category keeps its record byte for byte. The
manifest fingerprint is refreshed; a rerun writes the same files.
"""
from __future__ import annotations
import argparse, tarfile, tempfile
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402


def item_tools(world: Path):
    with tempfile.TemporaryDirectory() as directory, tarfile.open(world) as tar:
        member = tar.getmember('item_template.sql')
        tar.extract(member, directory, filter='data')
        rows = list(sql_rows(Path(directory) / 'item_template.sql', 'item_template'))
    out = {}
    for row in rows:
        category = row['totemcategory']
        if not category:
            continue
        skill, rank = row['requiredskill'], row['requiredskillrank']
        if not 0 < category <= 65535 or not 0 <= skill <= 65535 or not 0 <= rank <= 65535:
            raise ValueError(f'item {row["entry"]}: TotemCategory {category} / RequiredSkill {skill} {rank} out of range')
        out[row['entry']] = (category, skill, rank if skill else 0)
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    args = parser.parse_args()
    tools = item_tools(args.world_archive)
    items = read_pack(args.catalog / 'items.pack')
    categorized = skilled = changed = 0
    for entry, item in items.items():
        category, skill, rank = tools.get(entry, (0, 0, 0))
        before = (item.get('totemCategory', 0), item.get('requiredSkill', 0), item.get('requiredSkillRank', 0))
        for key in ('totemCategory', 'requiredSkill', 'requiredSkillRank'):
            item.pop(key, None)
        if category:
            item['totemCategory'] = category
            categorized += 1
            if skill:
                item['requiredSkill'] = skill
                item['requiredSkillRank'] = rank
                skilled += 1
        if before != (category, skill, rank):
            changed += 1
    write_pack(args.catalog / 'items.pack', items)
    fingerprint = refresh_manifest(args.catalog)
    print(f'{len(items)} catalog items: {categorized} with a TotemCategory, {skilled} of them with a RequiredSkill, '
          f'{changed} changed; fingerprint {fingerprint}')


if __name__ == '__main__':
    main()
