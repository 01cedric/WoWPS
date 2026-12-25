#!/usr/bin/env python3
"""3.35: the reputation rules of AzerothCore 4e80596 as generated tables.

- include/game/local_reputation_spillover_generated.inc: reputation_spillover_template
  as ObjectMgr::LoadReputationSpilloverTemplate keeps it (the faction in
  Faction.dbc with a parent team, the first four named factions present):
  {faction, {{faction, rate, rank} x 6}}.
- include/game/local_reputation_reward_rates_generated.inc: reputation_reward_rate
  as ObjectMgr::LoadReputationRewardRate keeps it (a Faction.dbc faction, no
  negative rate): {faction, {quest, daily, weekly, monthly, repeatable,
  creature, spell}}.
- include/game/local_reputation_racial_generated.inc: the racial traits a race
  learns with its racial skill line (SkillLine category 9, SkillLineAbility
  AcquireMethod 1 or 2) whose effect is SPELL_AURA_MOD_REPUTATION_GAIN (156) on
  the caster - Player::CalculateReputationGain's GetTotalAuraModifier:
  {spell, raceMask, classMask, amount} (BasePoints + DieSides, the aura's
  SpellEffectInfo::CalcValue with one-sided dice).

- include/game/local_reputation_onkill_generated.inc (3.36): creature_onkill_reputation
  as ObjectMgr::LoadReputationOnKill keeps it (a creature_template entry, its
  factions in Faction.dbc): {creature, faction1, faction2, maxStanding1,
  maxStanding2, value1, value2, teamDependent}.

The tables are pinned in reputation_source_sql.tar.gz (data/sql/base/db_world
at the pin); the DBC tables are the player's own client files.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
import tarfile
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from patch_quest_catalog import dbc_rows  # noqa: E402

ARCHIVE = HERE / 'reputation_source_sql.tar.gz'
ARCHIVE_SHA256 = '4ab0b5cbfdf01453ec555836c3aea6389a4231a6f4e18e2da29e7c45dfc9d9e8'
PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
MAX_REPUTATION_RANK = 8
SPELL_AURA_MOD_REPUTATION_GAIN = 156
SKILL_CATEGORY_RACIAL = 9


def f32(bits):
    return struct.unpack('<f', struct.pack('<I', bits))[0]


def load_tables():
    data = ARCHIVE.read_bytes()
    if hashlib.sha256(data).hexdigest() != ARCHIVE_SHA256:
        raise ValueError('Unexpected reputation source archive')
    tables = {}
    with tempfile.TemporaryDirectory() as directory, tarfile.open(ARCHIVE) as tar:
        for table in ('reputation_spillover_template', 'reputation_reward_rate', 'creature_onkill_reputation'):
            tar.extract(table + '.sql', directory, filter='data')
            tables[table] = list(sql_rows(Path(directory) / (table + '.sql'), table))
    return tables


def spillover_rows(tables, factions):
    """ObjectMgr::LoadReputationSpilloverTemplate: skipped when the faction is
    not in Faction.dbc, has no team, or one of the first four named factions
    is missing."""
    out = []
    for r in sorted(tables['reputation_spillover_template'], key=lambda r: r['faction']):
        entry = factions.get(r['faction'])
        if entry is None or entry[18] == 0:
            continue
        spill = [(r[f'faction{i}'], float(r[f'rate_{i}']), r[f'rank_{i}']) for i in range(1, 7)]
        if any(f and f not in factions for f, _, _ in spill[:4]):
            continue
        out.append((r['faction'], spill))
    return out


def reward_rate_rows(tables, factions):
    """ObjectMgr::LoadReputationRewardRate: a Faction.dbc faction, no negative rate."""
    keys = ('quest_rate', 'quest_daily_rate', 'quest_weekly_rate', 'quest_monthly_rate', 'quest_repeatable_rate',
            'creature_rate', 'spell_rate')
    out = []
    for r in sorted(tables['reputation_reward_rate'], key=lambda r: r['faction']):
        rates = [float(r[k]) for k in keys]
        if r['faction'] not in factions or any(v < 0 for v in rates):
            continue
        out.append((r['faction'], rates))
    return out


def onkill_rows(tables, factions, creatures):
    """ObjectMgr::LoadReputationOnKill: skipped without a creature_template row or
    when a named faction is not in Faction.dbc."""
    out = []
    for r in sorted(tables['creature_onkill_reputation'], key=lambda r: r['creature_id']):
        f1, f2 = r['rewonkillrepfaction1'], r['rewonkillrepfaction2']
        if r['creature_id'] not in creatures or (f1 and f1 not in factions) or (f2 and f2 not in factions):
            continue
        out.append((r['creature_id'], f1, f2, r['maxstanding1'], r['maxstanding2'], float(r['rewonkillrepvalue1']),
                    float(r['rewonkillrepvalue2']), r['teamdependent']))
    return out


def creature_entries():
    with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'world_source_sql.tar.gz') as tar:
        tar.extract('creature_template.sql', directory, filter='data')
        return {r['entry'] for r in sql_rows(Path(directory) / 'creature_template.sql', 'creature_template')}


def racial_rows(dbc: Path):
    skill_lines = dbc_rows(dbc / 'SkillLine.dbc')
    abilities = dbc_rows(dbc / 'SkillLineAbility.dbc')
    spells = dbc_rows(dbc / 'Spell.dbc')
    out = []
    for a in sorted(abilities.values(), key=lambda r: r[0]):
        line = skill_lines.get(a[1])
        spell = spells.get(a[2])
        if not line or line[1] != SKILL_CATEGORY_RACIAL or a[9] not in (1, 2) or not spell:
            continue
        for k in range(3):
            if spell[71 + k] == 6 and spell[95 + k] == SPELL_AURA_MOD_REPUTATION_GAIN and spell[86 + k] == 1:
                amount = struct.unpack('<i', struct.pack('<I', spell[80 + k]))[0] + spell[74 + k]
                out.append((a[2], a[3], a[4], amount))
    return sorted(set(out))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dbc', type=Path)
    parser.add_argument('--output', type=Path, default=HERE.parent.parent / 'include/game')
    parser.add_argument('--report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/REPUTATION_RULES_REPORT.json')
    args = parser.parse_args()
    tables = load_tables()
    factions = dbc_rows(args.dbc / 'Faction.dbc')
    spill = spillover_rows(tables, factions)
    rates = reward_rate_rows(tables, factions)
    racial = racial_rows(args.dbc)
    onkill = onkill_rows(tables, factions, creature_entries())
    head = f'// AzerothCore {PIN} '
    lines = [head + 'reputation_spillover_template as ObjectMgr keeps it: {faction, {{faction, rate, rank} x 6}}; sorted.']
    for faction, rows in spill:
        lines.append('{%du,{%s}},' % (faction, ','.join('{%du,%sf,%du}' % (f, repr(rate), rank) for f, rate, rank in rows)))
    (args.output / 'local_reputation_spillover_generated.inc').write_text('\n'.join(lines) + '\n')
    lines = [head + 'reputation_reward_rate as ObjectMgr keeps it: {faction, {quest, daily, weekly, monthly, repeatable, creature, spell}}; sorted.']
    for faction, values in rates:
        lines.append('{%du,{%s}},' % (faction, ','.join('%sf' % repr(v) for v in values)))
    (args.output / 'local_reputation_reward_rates_generated.inc').write_text('\n'.join(lines) + '\n')
    lines = [head + 'racial traits with SPELL_AURA_MOD_REPUTATION_GAIN: {spell, raceMask, classMask, amount}; sorted.']
    for spell, races, classes, amount in racial:
        lines.append('{%du,%du,%du,%d},' % (spell, races, classes, amount))
    (args.output / 'local_reputation_racial_generated.inc').write_text('\n'.join(lines) + '\n')
    lines = [head + 'creature_onkill_reputation as ObjectMgr keeps it: {creature, faction1, faction2, maxStanding1, maxStanding2, value1, value2, teamDependent}; sorted.']
    for row in onkill:
        lines.append('{%du,%du,%du,%du,%du,%sf,%sf,%du},' % (row[0], row[1], row[2], row[3], row[4], repr(row[5]), repr(row[6]), row[7]))
    (args.output / 'local_reputation_onkill_generated.inc').write_text('\n'.join(lines) + '\n')
    report = {'sourceCommit': PIN, 'onKill': len(onkill), 'onKillRefused': len(tables['creature_onkill_reputation']) - len(onkill), 'spilloverTemplates': len(spill), 'spilloverTemplatesRefused': len(tables['reputation_spillover_template']) - len(spill),
              'rewardRates': len(rates), 'rewardRatesRefused': len(tables['reputation_reward_rate']) - len(rates),
              'racialReputationGain': [list(r) for r in racial], 'gameplayVerified': 0}
    args.report.write_text(json.dumps(report, indent=1, sort_keys=True) + '\n')
    print(json.dumps({k: v for k, v in report.items() if not isinstance(v, list)}, sort_keys=True))


if __name__ == '__main__':
    main()
