#!/usr/bin/env python3
"""P13: the item spells the client spell audit refuses that the quest catalog carries at runtime.

The client spell audit (run_client_spell_audit.sh) decodes every item spell from Spell.dbc alone. An item whose use
patch_quest_catalog.py routes through items.pack - useTarget (2.86 item_use_targets: the spell at the creature its
CONDITION_SOURCE_TYPE_SPELL_IMPLICIT_TARGET conditions name, 4.1837 the nearest one for TARGET_UNIT_NEARBY_ENTRY, the
hit creature's SmartAI SPELLHIT), useEvent (4.1172 the nearby-entry dummy's hitEntries, objects, summons, events) or
useCreate - works in the realm although its spell stays refused in the audit. This tool lists those spells and the P13
item share with them counted as held:

    item share = (imported + catalog-carried refused + chance-on-hit held) / (imported + refused + chance-on-hit spells)

P13 is measured with it (4.1909): mean(this item share, the usable recipes, the reputation rules).

Usage: item_spell_catalog_census.py <spell audit json> [--report tools/tests/fixtures/P13_ITEM_SPELL_REPORT.json] [--list]
"""
from __future__ import annotations

import argparse
import collections
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_quest_chains import read_pack  # noqa: E402


# Item spells whose Spell.dbc record is missing and which AzerothCore 4e80596's spell_dbc.sql does not add (checked against
# data/sql/base/db_world/spell_dbc.sql at that commit): 128, 17729, 17730, 28170.
AC_MISSING_SPELLS = (128, 17729, 17730, 28170)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('audit', type=Path)
    parser.add_argument('--catalog', type=Path, default=HERE.parents[1] / 'assets/local_realm/catalog')
    parser.add_argument('--recipes', help='usable/total trade recipes; default: read from the audit diagnostic')
    parser.add_argument('--reputation', default='2070/2070', help='reputation rules held/total (the P13 third term)')
    parser.add_argument('--list', action='store_true')
    parser.add_argument('--report', type=Path, help='write the P13 report (figures and the carried list) as JSON')
    args = parser.parse_args()
    audit = json.loads(args.audit.read_text())
    items = read_pack(args.catalog / 'items.pack')
    routes = collections.defaultdict(set)
    for record in items.values():
        if isinstance(record, dict):
            for key, value in record.items():
                if isinstance(value, dict) and value.get('spellId'):
                    routes[value['spellId']].add(key)
    refused = {row['spellId']: row['reason'] for row in audit['itemAudit']}
    # The audit's chance-on-hit rows ("An item's chance-on-hit spell ...") are counted by chanceOnHit, not by
    # itemSpellsRefused: only the on-use / equip refusals are candidates.
    carried = sorted(s for s in refused if s in routes and not refused[s].startswith("An item's chance-on-hit"))
    imported, refusedCount = audit['itemSpellsImported'], audit['itemSpellsRefused']
    # P13 (4.1948) an item spell with no Spell.dbc record is outside the denominator: AzerothCore 4e80596 has no such spell
    # either - none of these ids is in its spell_dbc.sql, so ObjectMgr drops the item's spell and nothing can be cast.
    # The list is pinned so a new missing record is reported rather than silently excluded.
    missing = sorted(row['spellId'] for row in audit['itemAudit'] if row['reason'] == 'Spell record missing')
    unexpected = [s for s in missing if s not in AC_MISSING_SPELLS]
    if unexpected:
        print(f'WARNING: item spells without a Spell.dbc record not checked against AzerothCore: {unexpected}')
    excluded = [s for s in missing if s in AC_MISSING_SPELLS]
    refusedCount -= len(excluded)
    chance = audit['chanceOnHit']
    before = (imported + chance['spellsHeld']) / (imported + refusedCount + chance['spells']) * 100
    after = (imported + len(carried) + chance['spellsHeld']) / (imported + refusedCount + chance['spells']) * 100
    if args.recipes:
        usable, total = (int(x) for x in args.recipes.split('/'))
    else:  # "N trade recipes read" less "Retained unavailable recipes: K"
        found = re.search(r'(\d+) trade recipes', audit['diagnostic'])
        blocked = re.search(r'Retained unavailable recipes: (\d+)', audit['diagnostic'])
        total = int(found.group(1)) if found else 0
        usable = total - (int(blocked.group(1)) if blocked else 0)
    held, rules = (int(x) for x in args.reputation.split('/'))
    reputation = held / rules * 100 if rules else 100.0
    recipes = usable / total * 100 if total else 100.0
    p13 = lambda share: (share + recipes + reputation) / 3
    print(f'refused item spells {len(refused)}, carried by the catalog {len(carried)}')
    for reason, n in collections.Counter(refused[s] for s in carried).most_common():
        print(f'  {n:3} {reason}')
    by_route = collections.Counter(r for s in carried for r in routes[s])
    print('  by route: ' + ', '.join(f'{k} {v}' for k, v in sorted(by_route.items())))
    print(f'item share {before:.2f} % -> {after:.2f} % with them; P13 {p13(before):.2f} % -> {p13(after):.2f} % '
          f'(recipes {usable} / {total}, reputation {held} / {rules})')
    if args.report:
        args.report.write_text(json.dumps({
            'rule': 'P13 = mean(item share, usable recipes, reputation rules); item share = (imported + catalog-carried '
                    'refused + chance-on-hit held) / (imported + refused + chance-on-hit spells); refused excludes item spells '
                    'that exist neither in Spell.dbc nor in AzerothCore spell_dbc',
            'itemSpellsImported': imported, 'itemSpellsRefused': refusedCount, 'catalogCarried': len(carried),
            'excludedNoSpellInAzerothCore': excluded,
            'chanceOnHit': chance, 'itemShare': round(after, 2), 'itemShareWithoutCatalog': round(before, 2),
            'recipes': [usable, total], 'reputation': [held, rules], 'p13': round(p13(after), 2),
            'carriedByReason': dict(collections.Counter(refused[s] for s in carried).most_common()),
            'carriedByRoute': dict(sorted(by_route.items())),
            'carried': [{'spellId': s, 'routes': sorted(routes[s]), 'auditReason': refused[s]} for s in carried],
        }, indent=1, sort_keys=False) + '\n')
    if args.list:
        for s in carried:
            print(s, ','.join(sorted(routes[s])), refused[s])
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
