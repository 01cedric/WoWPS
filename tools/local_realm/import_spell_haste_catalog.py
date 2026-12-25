#!/usr/bin/env python3
"""3.85 CR_HASTE_SPELL of a character's equipment (AzerothCore 4e80596).

Player::_ApplyItemBonuses adds ITEM_MOD_HASTE_SPELL_RATING (30) and
ITEM_MOD_HASTE_RATING (36) to CR_HASTE_SPELL (19); Player::ApplyRatingMod turns
the rating into a percentage with GetRatingMultiplier,
gtOCTClassCombatRatingScalar[(class - 1) * 32 + 19 + 1] / gtCombatRatings[19 * 100
+ level - 1], and applies it through ApplyCastTimePercentMod.

    include/game/local_spell_haste_ratios_generated.inc  {class, level, ratingToPercent}
    include/game/local_spell_haste_items_generated.inc   {item, rating}
"""
import argparse, hashlib, json, math, struct
from pathlib import Path
from import_azerothcore import sql_rows

CR_HASTE_SPELL = 19
STAT_TYPES = (30, 36)
PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'


def table(path, fields, fmt):
    b = path.read_bytes()
    magic, n, k, size, strings = struct.unpack_from('<4s4I', b)
    if magic != b'WDBC' or k != fields or size != 4 * k or len(b) != 20 + n * size + strings:
        raise ValueError('Invalid DBC: ' + str(path))
    return [struct.unpack_from('<' + fmt, b, 20 + i * size) for i in range(n)]


def ff(x):
    if not math.isfinite(x) or x <= 0:
        raise ValueError('Invalid haste ratio')
    s = format(x, '.10g')
    return s + ('f' if any(c in s for c in '.eE') else '.0f')


def generate(dbc, sql, output, report):
    ratings = table(dbc / 'gtCombatRatings.dbc', 1, 'f')
    scalars = dict(table(dbc / 'gtOCTClassCombatRatingScalar.dbc', 2, 'If'))
    prefix = '// Generated from AzerothCore ' + PIN + ' and the build-12340 gt tables (import_spell_haste_catalog.py).\n'
    ratios = []
    for cls in (1, 2, 3, 4, 5, 6, 7, 8, 9, 11):
        for level in range(1, 81):
            value = scalars[(cls - 1) * 32 + CR_HASTE_SPELL + 1] / ratings[CR_HASTE_SPELL * 100 + level - 1][0]
            ratios.append('{%d,%d,%s},' % (cls, level, ff(value)))
    (output / 'local_spell_haste_ratios_generated.inc').write_text(prefix + '\n'.join(ratios) + '\n')
    items = []
    for r in sql_rows(sql, 'item_template'):
        if r['class'] not in (2, 4):
            continue
        rating = sum(r['stat_value' + str(i)] for i in range(1, 11) if r['stat_type' + str(i)] in STAT_TYPES)
        if abs(rating) > 1000000:
            raise ValueError('Invalid item haste rating')
        if rating:
            items.append((r['entry'], rating))
    items.sort()
    (output / 'local_spell_haste_items_generated.inc').write_text(prefix + '\n'.join('{%d,%d},' % r for r in items) + '\n')
    info = {'schemaVersion': 1, 'azerothcore': PIN, 'combatRating': CR_HASTE_SPELL, 'itemStatTypes': list(STAT_TYPES),
            'classLevelRows': len(ratios), 'itemRows': len(items),
            'formula': 'rating x gtOCTClassCombatRatingScalar[(class-1)*32+20] / gtCombatRatings[1900+level-1]',
            'sourceHashes': {p.name: hashlib.sha256(p.read_bytes()).hexdigest()
                             for p in (dbc / 'gtCombatRatings.dbc', dbc / 'gtOCTClassCombatRatingScalar.dbc', sql)}}
    report.write_text(json.dumps(info, indent=2) + '\n')
    print(json.dumps({k: info[k] for k in ('classLevelRows', 'itemRows')}))


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('dbc', type=Path)
    p.add_argument('sql', type=Path, help='item_template.sql of the pinned commit')
    p.add_argument('--output', type=Path, default=Path(__file__).resolve().parents[2] / 'include/game')
    p.add_argument('--report', type=Path, default=Path(__file__).resolve().parent / 'spell_haste_provenance.json')
    a = p.parse_args()
    generate(a.dbc, a.sql, a.output, a.report)
