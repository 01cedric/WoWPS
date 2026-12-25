#!/usr/bin/env python3
"""Reproduce bounded item resilience metadata from the existing pinned SQL.

Does not invent rating coefficients or claim original DBC/gameplay acceptance.
"""
import argparse
import hashlib
import json
from pathlib import Path
from import_azerothcore import sql_rows, PINNED_COMMIT, REPOSITORY

ITEM_SHA256 = '5e6d2f81047958884ffe542236ea8a9e8d444d8836dc22ab54d49257b2bba960'


def generate(source, output, report):
    digest = hashlib.sha256(source.read_bytes()).hexdigest()
    if digest != ITEM_SHA256:
        raise ValueError('item_template.sql does not match the documented pinned original SQL')
    records = []
    seen = set()
    for row in sql_rows(source, 'item_template'):
        if row['class'] not in (2, 4):
            continue
        item = row['entry']
        if item in seen or not 0 < item <= 1000000:
            raise ValueError('invalid/duplicate equipment item ID')
        seen.add(item)
        stats = {}
        for n in range(1, 11):
            kind, value = row['stat_type' + str(n)], row['stat_value' + str(n)]
            if not isinstance(value, int) or abs(value) > 1000000:
                raise ValueError('invalid item stat')
            stats[kind] = stats.get(kind, 0) + value
        # Player.cpp _ApplyItemBonuses: types34/35 feed all three CRs;
        # types25/26/27 feed only their corresponding school.
        common = stats.get(34, 0) + stats.get(35, 0)
        values = [common + stats.get(kind, 0) for kind in (25, 26, 27)]
        if any(abs(value) > 1000000 for value in values):
            raise ValueError('unbounded item resilience')
        scaling = bool(row['scalingstatdistribution'] or row['scalingstatvalue'])
        # A zero static rating is NOT a zero effective rating for scaling gear.
        # Keep a sentinel so the owned-item path refuses unavailable original
        # ScalingStatDistribution/ScalingStatValues instead of silently using 0.
        if any(values) or scaling:
            records.append((item, values, scaling))
    records.sort()
    lines = ['// Generated from AzerothCore ' + PINNED_COMMIT + '; see assets/local_realm/NOTICE.txt.']
    lines += ['{' + str(item) + ',{' + ','.join(map(str, values)) + '},' + ('true' if scaling else 'false') + '},'
              for item, values, scaling in records]
    output.write_text('\n'.join(lines) + '\n')
    report.write_text(json.dumps({'repository': REPOSITORY, 'sqlCommit': PINNED_COMMIT,
        'equipmentItemsExamined': len(seen), 'resilienceItemRecords': len(records),
        'zeroBaseScalingRecords': sum(scaling and not any(values) for _, values, scaling in records),
        'sourceHashes': {source.name: digest},
        'scope': 'Base item metadata only; original combat ratios, enchants/gems/scaling and actual gameplay are separate'},
        indent=2) + '\n')
    print('PASS pinned item source hash; resilience records', len(records), 'equipment examined', len(seen))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('source', 'output', 'report'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    generate(args.source, args.output, args.report)
