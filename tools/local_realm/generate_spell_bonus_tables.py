#!/usr/bin/env python3
"""3.42: the spell bonus data and the equipment spell power of AzerothCore 4e80596.

- include/game/local_spell_bonus_generated.inc: spell_bonus_data as
  SpellMgr::LoadSpellBonuses keeps it - {spell, direct, dot, ap, apDot}
  (the direct_bonus, dot_bonus, ap_bonus and ap_dot_bonus columns); sorted.
  Unit::SpellDamageBonusDone / SpellHealingBonusDone read the row of the
  spell itself.
- include/game/local_item_spell_power_generated.inc: the item_template
  stats Player::_ApplyItemBonuses turns into spell power -
  {item, spellPower (ITEM_MOD_SPELL_POWER 45), spellDamage
  (ITEM_MOD_SPELL_DAMAGE_DONE 42), spellHealing (ITEM_MOD_SPELL_HEALING_DONE
  41)}; items with a ScalingStatDistribution take their stats from it
  instead (an heirloom with a ScalingStatValue) and are left out; sorted.

The two tables are pinned in spell_bonus_source.tar.gz: spell_bonus_data.sql
of the pin, and item_spell_power.csv - the three stats of every
item_template row of the pin that carries one (`--build-archive` rebuilds it
from the pin's item_template.sql and spell_bonus_data.sql).
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import io
import json
import sys
import tarfile
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402

ARCHIVE = HERE / 'spell_bonus_source.tar.gz'
ARCHIVE_SHA256 = 'd1d51c69582c27a3c28e67f295bfef18ed04f027c57b0590509060cf2ec9e3f9'
PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
ITEM_MOD_SPELL_HEALING_DONE, ITEM_MOD_SPELL_DAMAGE_DONE, ITEM_MOD_SPELL_POWER = 41, 42, 45


def item_spell_power(item_template: Path):
    """(entry, power, damage, healing) of every row with one of the stats."""
    out = []
    for row in sql_rows(item_template, 'item_template'):
        # With a ScalingStatValue the ScalingStatDistribution's own stats
        # replace the template's (an heirloom); ObjectMgr::LoadItemTemplates
        # compacts the non-zero stat pairs, so all ten are read.
        if row['scalingstatvalue'] and row['scalingstatdistribution']:
            continue
        sums = {ITEM_MOD_SPELL_POWER: 0, ITEM_MOD_SPELL_DAMAGE_DONE: 0, ITEM_MOD_SPELL_HEALING_DONE: 0}
        for i in range(1, 11):
            kind = row['stat_type%d' % i]
            if kind in sums:
                sums[kind] += row['stat_value%d' % i]
        if any(sums.values()):
            out.append((row['entry'], sums[ITEM_MOD_SPELL_POWER], sums[ITEM_MOD_SPELL_DAMAGE_DONE], sums[ITEM_MOD_SPELL_HEALING_DONE]))
    return sorted(out)


def build_archive(item_template: Path, spell_bonus: Path, archive: Path):
    rows = item_spell_power(item_template)
    text = io.StringIO()
    writer = csv.writer(text, lineterminator='\n')
    writer.writerow(['entry', 'spell_power', 'spell_damage', 'spell_healing'])
    writer.writerows(rows)
    data = text.getvalue().encode()
    with tarfile.open(archive, 'w:gz', format=tarfile.USTAR_FORMAT) as tar:
        for name, payload in (('item_spell_power.csv', data), ('spell_bonus_data.sql', spell_bonus.read_bytes())):
            info = tarfile.TarInfo(name)
            info.size, info.mtime, info.mode, info.uname, info.gname = len(payload), 0, 0o644, '', ''
            tar.addfile(info, io.BytesIO(payload))
    return hashlib.sha256(archive.read_bytes()).hexdigest()


def load_tables():
    data = ARCHIVE.read_bytes()
    if hashlib.sha256(data).hexdigest() != ARCHIVE_SHA256:
        raise ValueError('Unexpected spell bonus source archive')
    with tempfile.TemporaryDirectory() as directory, tarfile.open(ARCHIVE) as tar:
        tar.extractall(directory, filter='data')
        bonus = list(sql_rows(Path(directory) / 'spell_bonus_data.sql', 'spell_bonus_data'))
        with open(Path(directory) / 'item_spell_power.csv') as f:
            items = [tuple(int(v) for v in row) for row in list(csv.reader(f))[1:]]
    return bonus, items


def fmt(value: float) -> str:
    """The float the reference reads (FLOAT column), exactly."""
    return repr(float(value)) + 'f'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=HERE.parent.parent / 'include/game')
    parser.add_argument('--report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/SPELL_BONUS_TABLES_REPORT.json')
    parser.add_argument('--build-archive', nargs=2, type=Path, metavar=('ITEM_TEMPLATE_SQL', 'SPELL_BONUS_DATA_SQL'))
    args = parser.parse_args()
    if args.build_archive:
        print(build_archive(*args.build_archive, ARCHIVE))
        return
    bonus, items = load_tables()
    head = f'// AzerothCore {PIN} '
    rows = sorted((r['entry'], r['direct_bonus'], r['dot_bonus'], r['ap_bonus'], r['ap_dot_bonus']) for r in bonus)
    lines = [head + 'spell_bonus_data: {spell, direct, dot, ap, apDot}; sorted.']
    lines += ['{%du,%s,%s,%s,%s},' % (e, fmt(a), fmt(b), fmt(c), fmt(d)) for e, a, b, c, d in rows]
    (args.output / 'local_spell_bonus_generated.inc').write_text('\n'.join(lines) + '\n')
    lines = [head + 'item_template spell power stats (45, 42, 41) without ScalingStatDistribution: '
             '{item, spellPower, spellDamage, spellHealing}; sorted.']
    lines += ['{%du,%d,%d,%d},' % row for row in items]
    (args.output / 'local_item_spell_power_generated.inc').write_text('\n'.join(lines) + '\n')
    report = {'sourceCommit': PIN, 'spellBonusRows': len(rows),
              'apBonusRows': sum(1 for r in rows if r[3] > 0 or r[4] > 0),
              'items': len(items), 'itemsSpellPower': sum(1 for i in items if i[1]),
              'itemsSpellDamage': sum(1 for i in items if i[2]), 'itemsSpellHealing': sum(1 for i in items if i[3])}
    args.report.write_text(json.dumps(report, indent=1, sort_keys=True) + '\n')
    print(json.dumps(report, sort_keys=True))


if __name__ == '__main__':
    main()
