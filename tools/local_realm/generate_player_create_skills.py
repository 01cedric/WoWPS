#!/usr/bin/env python3
"""4.38: the weapon and armor skills a character is created with, as
AzerothCore 4e80596 gives them, and the spells those skills teach.

- include/game/local_player_create_skills_generated.inc:
  kLocalPlayerCreateSkills - playercreateinfo_skills as ObjectMgr::
  LoadPlayerInfo keeps it, the rows whose skill line is a weapon
  (SKILL_CATEGORY_WEAPON, 6) or armor (SKILL_CATEGORY_ARMOR, 8) line in the
  client's SkillLine.dbc: {raceMask, classMask, skill} (a zero mask is every
  race or class, Player::LearnDefaultSkills). kLocalInnateSkillSpells - the
  SkillLineAbility.dbc rows of those skills whose AcquireMethod is
  SKILL_LINE_ABILITY_LEARNED_ON_SKILL_VALUE (1, from MinSkillLineRank 1: the
  created skill's value) or SKILL_LINE_ABILITY_LEARNED_ON_SKILL_LEARN (2):
  Player::learnSkillRewardedSpells teaches them with the skill, at creation
  and again at every login (Player::_LoadSkills). {spell, skill, raceMask,
  classMask}, the two rows' masks intersected (zero: every one).
- 4.39 kLocalProficiencySpellLines - every SkillLineAbility.dbc row on a
  weapon or armor line: {spell, skill, raceMask, classMask}, and
  kLocalSkillRaceClassInfo - SkillRaceClassInfo.dbc's rows of those lines:
  {raceMask, classMask, skill}. Player::IsSpellFitByClassAndRace reads both
  (GetSkillRaceClassInfo) for a weapon master's offers.

The table is pinned in playercreateinfo_skills_source.sql
(data/sql/base/db_world at the pin); the DBC tables are the player's own
client files.
"""
from __future__ import annotations

import argparse
import hashlib
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from patch_quest_catalog import dbc_rows  # noqa: E402

SOURCE = HERE / 'playercreateinfo_skills_source.sql'
SOURCE_SHA256 = '23e6959f1cd5522795a277d70c2a257268f2367d711709053e56f33c15139899'
PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
SKILL_CATEGORY_WEAPON = 6
SKILL_CATEGORY_ARMOR = 8
RACEMASK_ALL_PLAYABLE = 0x6ff  # RACE_HUMAN .. RACE_DRAENEI, without the unplayable 9
CLASSMASK_ALL_PLAYABLE = 0x5ff  # CLASS_WARRIOR .. CLASS_DRUID, without 10


def intersect(a, b, every):
    """Two masks of which zero means every one: None when they share nothing,
    otherwise their intersection (zero again when it is every one)."""
    m = (a or every) & (b or every)
    if not m:
        return None
    return 0 if m == every else m


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dbc', type=Path)
    parser.add_argument('--output', type=Path, default=HERE.parent.parent / 'include/game')
    args = parser.parse_args()
    if hashlib.sha256(SOURCE.read_bytes()).hexdigest() != SOURCE_SHA256:
        raise ValueError('Unexpected playercreateinfo_skills source')
    lines = {r[0]: r for r in dbc_rows(args.dbc / 'SkillLine.dbc').values()}
    abilities = dbc_rows(args.dbc / 'SkillLineAbility.dbc')
    rows = []
    for r in sql_rows(SOURCE, 'playercreateinfo_skills'):
        line = lines.get(r['skill'])
        if line is None or line[1] not in (SKILL_CATEGORY_WEAPON, SKILL_CATEGORY_ARMOR):
            continue
        rows.append((r['racemask'], r['classmask'], r['skill']))
    rows.sort(key=lambda r: (r[2], r[0], r[1]))
    spells = set()
    for race, cls, skill in rows:
        for a in abilities.values():
            if a[1] != skill or a[9] not in (1, 2) or (a[9] == 1 and a[7] > 1):
                continue
            # Player::learnSkillRewardedSpells: the row's race and class, when set.
            r = intersect(race, a[3], RACEMASK_ALL_PLAYABLE)
            c = intersect(cls, a[4], CLASSMASK_ALL_PLAYABLE)
            if r is None or c is None:
                continue
            spells.add((a[2], skill, r, c))
    out = [f'// AzerothCore {PIN} playercreateinfo_skills (weapon and armor lines) and the',
           '// SkillLineAbility spells they teach (generate_player_create_skills.py).',
           '#ifdef LOCAL_PLAYER_CREATE_SKILLS',
           '// {raceMask, classMask, skill}; sorted by skill.']
    out += [f'{{{race}u,{cls}u,{skill}u}},' for race, cls, skill in rows]
    out += ['#endif', '#ifdef LOCAL_INNATE_SKILL_SPELLS', '// {spell, skill, raceMask, classMask}; sorted by spell.']
    out += [f'{{{s}u,{k}u,{r}u,{c}u}},' for s, k, r, c in sorted(spells)]
    out += ['#endif']
    proficiency = {line[0] for line in lines.values() if line[1] in (SKILL_CATEGORY_WEAPON, SKILL_CATEGORY_ARMOR)}
    spell_lines = sorted({(a[2], a[1], a[3], a[4]) for a in abilities.values() if a[1] in proficiency and a[2]})
    race_class = sorted({(r[1], r[2], r[3]) for r in dbc_rows(args.dbc / 'SkillRaceClassInfo.dbc').values() if r[1] in proficiency})
    out += ['#ifdef LOCAL_PROFICIENCY_SPELL_LINES', '// {spell, skill, raceMask, classMask}; sorted by spell.']
    out += [f'{{{s}u,{k}u,{r}u,{c}u}},' for s, k, r, c in spell_lines]
    out += ['#endif', '#ifdef LOCAL_SKILL_RACE_CLASS_INFO', '// {raceMask, classMask, skill}; sorted by skill.']
    out += [f'{{{r}u,{c}u,{k}u}},' for k, r, c in race_class]
    out += ['#endif']
    (args.output / 'local_player_create_skills_generated.inc').write_text('\n'.join(out) + '\n')
    print(len(rows), 'skills,', len(spells), 'spells,', len(spell_lines), 'proficiency rows,', len(race_class), 'race/class rows')


if __name__ == '__main__':
    main()
