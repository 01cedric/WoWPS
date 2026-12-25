#!/usr/bin/env python3
"""Overlay a test-only GO SmartAI fixture on the generated rows.

The runtime lookups (localGoSmartRows / localGoSmartList / localNpcSmartConditions)
binary-search one sorted array. A fixture owner replaces every generated row of
the same owner; all other generated owners stay reachable, so the SQL-pinned
cases (Gong 148917, Tainted Keg 1729, Eternal Flame 148418, portrait 164819)
keep reading the generated AzerothCore rows.
Usage: merge_go_smart_fixture.py [--conditions] GENERATED.inc FIXTURE.inc OUT.inc
Profiles and lists are keyed and sorted by owner; --conditions rows by
(source, owner) and sorted by (source, owner, row); only the generated GO entry
rows (source 1, what the dynamic GO closure used to carry) are taken, so the
creature conditions stay out of the synthetic cases exactly as before.
"""
import re
import sys

FIELD = r'\s*(-?\d+)u?\s*,'


def rows(path, fields):
    pattern = re.compile(r'^\{' + FIELD * fields)
    out = []
    with open(path, encoding='utf-8') as f:
        for line in f:
            m = pattern.match(line)
            if m:
                out.append((tuple(int(v) for v in m.groups()), line.rstrip('\n')))
    return out


def main():
    args = sys.argv[1:]
    conditions = args[:1] == ['--conditions']
    if conditions:
        args = args[1:]
    generated, fixture, target = args
    fields, owner_fields = (3, 2) if conditions else (1, 1)
    fixed = rows(fixture, fields)
    owners = {key[:owner_fields] for key, _ in fixed}
    merged = [r for r in rows(generated, fields)
              if r[0][:owner_fields] not in owners and (not conditions or r[0][0] == 1)] + fixed
    merged.sort(key=lambda r: r[0])  # stable: keeps each owner's row order
    with open(target, 'w', encoding='utf-8') as f:
        f.write('// Test-only merge of %s over %s.\n' % (fixture, generated))
        f.write('\n'.join(line for _, line in merged) + '\n')


if __name__ == '__main__':
    main()
