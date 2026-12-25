#!/usr/bin/env python3
"""3.38: the profession trainers of AzerothCore 4e80596 as generated tables.

- include/game/local_trainer_creatures_generated.inc: creature_default_trainer
  for the trainers of Trainer::Type::Tradeskill (2) and (3.39) Class (0) -
  ObjectMgr::GetTrainer: {creature, trainer, type, requirement (the class of
  a class trainer)}; sorted.
- include/game/local_trainer_offers_generated.inc: those trainers' trainer_spell
  rows as ObjectMgr::LoadTrainers keeps them (the spell in Spell.dbc, not a
  talent, the ReqSkillLine in SkillLine.dbc, every ReqAbility in Spell.dbc):
  {trainer, spell, moneyCost, reqSkillLine, reqSkillRank, {reqAbility x 3},
  reqLevel, learnSkill, learnStep} - learnSkill / learnStep name the skill
  rank a spell with SPELL_EFFECT_LEARN_SPELL teaches (its learned spell's
  SPELL_EFFECT_SKILL: MiscValue and BasePoints + 1), zero for a recipe;
  sorted by trainer and spell.
- include/game/local_skill_rank_spells_generated.inc: every spell whose
  SPELL_EFFECT_SKILL (118) raises a profession or riding to a step - what
  Player::HasSpell of a rank spell (a trainer's ReqAbility, the previous rank)
  answers for a character that has the skill at that cap: {spell, skill, step};
  sorted.

The tables are pinned in trainer_source_sql.tar.gz (data/sql/base/db_world at
the pin); the DBC tables are the player's own client files.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import sys
import tarfile
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from patch_quest_catalog import dbc_rows, PROFESSION_SKILLS  # noqa: E402

ARCHIVE = HERE / 'trainer_source_sql.tar.gz'
ARCHIVE_SHA256 = '05a31565bd6f3d9ff79d4967c64e1e11cc590aecf8facf8d1f94eaa1622f16db'
PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
TRAINER_TYPE_CLASS = 0  # 3.39
TRAINER_TYPE_TRADESKILL = 2
TRAINER_TYPES = (TRAINER_TYPE_CLASS, TRAINER_TYPE_TRADESKILL)
SPELL_EFFECT_LEARN_SPELL = 36
SPELL_EFFECT_SKILL = 118
SKILL_RIDING = 762


def load_tables():
    data = ARCHIVE.read_bytes()
    if hashlib.sha256(data).hexdigest() != ARCHIVE_SHA256:
        raise ValueError('Unexpected trainer source archive')
    tables = {}
    with tempfile.TemporaryDirectory() as directory, tarfile.open(ARCHIVE) as tar:
        for table in ('trainer', 'trainer_spell', 'creature_default_trainer'):
            tar.extract(table + '.sql', directory, filter='data')
            tables[table] = list(sql_rows(Path(directory) / (table + '.sql'), table))
    return tables


def skill_step(row):
    """(skill, step) of a spell's SPELL_EFFECT_SKILL, or None."""
    for k in range(3):
        if row[71 + k] == SPELL_EFFECT_SKILL and row[110 + k]:
            bp = row[80 + k] - (1 << 32) if row[80 + k] & 0x80000000 else row[80 + k]
            return row[110 + k], bp + 1
    return None


def rank_spells(spells):
    out = []
    for spell, row in sorted(spells.items()):
        found = skill_step(row)
        if found and (found[0] in PROFESSION_SKILLS or found[0] == SKILL_RIDING) and 1 <= found[1] <= 6:
            out.append((spell, found[0], found[1]))
    return out


def talent_spells(dbc: Path):
    return {v for row in dbc_rows(dbc / 'Talent.dbc').values() for v in row[4:13] if v}


def trainer_rows(tables, spells, skill_lines, talents):
    """ObjectMgr::LoadTrainers + LoadCreatureDefaultTrainers for the
    Tradeskill and (3.39) Class trainers - a class trainer with a class
    requirement (1 .. MAX_CLASSES - 1): (creatures, offers, refused)."""
    trainers = {r['id']: r for r in tables['trainer'] if r['type'] == TRAINER_TYPE_TRADESKILL or
                (r['type'] == TRAINER_TYPE_CLASS and 0 < r['requirement'] < 12)}
    offers, refused = [], 0
    for r in sorted(tables['trainer_spell'], key=lambda r: (r['trainerid'], r['spellid'])):
        if r['trainerid'] not in trainers:
            continue
        abilities = [r['reqability1'], r['reqability2'], r['reqability3']]
        if r['spellid'] not in spells or r['spellid'] in talents or \
                (r['reqskillline'] and r['reqskillline'] not in skill_lines) or any(a and a not in spells for a in abilities):
            refused += 1
            continue
        learn_skill = learn_step = 0
        row = spells[r['spellid']]
        for k in range(3):
            if row[71 + k] == SPELL_EFFECT_LEARN_SPELL and row[116 + k] in spells:
                found = skill_step(spells[row[116 + k]])
                if found:
                    learn_skill, learn_step = found
        offers.append((r['trainerid'], r['spellid'], r['moneycost'], r['reqskillline'], r['reqskillrank'], abilities,
                       r['reqlevel'], learn_skill, learn_step))
    creatures = sorted((r['creatureid'], r['trainerid'], trainers[r['trainerid']]['type'], trainers[r['trainerid']]['requirement'])
                       for r in tables['creature_default_trainer'] if r['trainerid'] in trainers)
    return creatures, offers, refused


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dbc', type=Path)
    parser.add_argument('--output', type=Path, default=HERE.parent.parent / 'include/game')
    parser.add_argument('--report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/TRAINER_TABLES_REPORT.json')
    args = parser.parse_args()
    tables = load_tables()
    spells = dbc_rows(args.dbc / 'Spell.dbc')
    skill_lines = dbc_rows(args.dbc / 'SkillLine.dbc')
    creatures, offers, refused = trainer_rows(tables, spells, skill_lines, talent_spells(args.dbc))
    ranks = rank_spells(spells)
    head = f'// AzerothCore {PIN} '
    lines = [head + 'creature_default_trainer of the Tradeskill and Class trainers: {creature, trainer, type, requirement}; sorted.']
    lines += ['{%du,%du,%du,%du},' % row for row in creatures]
    (args.output / 'local_trainer_creatures_generated.inc').write_text('\n'.join(lines) + '\n')
    lines = [head + 'trainer_spell of the Tradeskill and Class trainers as ObjectMgr::LoadTrainers keeps it: {trainer, spell, '
             'moneyCost, reqSkillLine, reqSkillRank, {reqAbility x 3}, reqLevel, learnSkill, learnStep}; sorted.']
    for trainer, spell, money, skill, rank, abilities, level, learn_skill, learn_step in offers:
        lines.append('{%du,%du,%du,%du,%du,{%du,%du,%du},%du,%du,%du},' % (trainer, spell, money, skill, rank, *abilities, level,
                                                                       learn_skill, learn_step))
    (args.output / 'local_trainer_offers_generated.inc').write_text('\n'.join(lines) + '\n')
    lines = [head + 'Spell.dbc spells whose SPELL_EFFECT_SKILL sets a profession or riding step: {spell, skill, step}; sorted.']
    lines += ['{%du,%du,%du},' % row for row in ranks]
    (args.output / 'local_skill_rank_spells_generated.inc').write_text('\n'.join(lines) + '\n')
    types = {r['id']: r['type'] for r in tables['trainer']}
    report = {'sourceCommit': PIN, 'tradeskillTrainers': len({t for t, *_ in offers if types[t] == TRAINER_TYPE_TRADESKILL}),
              'classTrainers': len({t for t, *_ in offers if types[t] == TRAINER_TYPE_CLASS}), 'trainerCreatures': len(creatures),
              'offers': len(offers), 'offersRefused': refused, 'rankOffers': sum(1 for o in offers if o[7]),
              'skillRankSpells': len(ranks), 'gameplayVerified': 0}
    args.report.write_text(json.dumps(report, indent=1, sort_keys=True) + '\n')
    print(json.dumps(report, sort_keys=True))


if __name__ == '__main__':
    main()
