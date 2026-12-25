#!/usr/bin/env python3
"""4.1956 Package 15: the quests AzerothCore 4e80596 can run that the catalog still refuses, measured and clustered.

The package measure is acCompletableAccepted / acCompletable (tools/tests/fixtures/QUEST_EXPANSION_REPORT.json, patch_quest_catalog.py's
ac_blocked_summary). Its remainder is every refused quest that classify_ac_quests.py does not list as one AzerothCore itself
cannot run. This tool reads the two reports as they stand (it runs no generator) and

- counts that remainder by the gate's refusal reason;
- follows each "previous quest N outside the catalog" refusal to the quest that starts the chain (its root), so a chain is
  counted once against the reason that really blocks it, with the number of quests that wait on it;
- names the blocking item of each item refusal (the report's refusedItems).

usage: quest_refusal_census.py [--report tools/tests/fixtures/QUEST_EXPANSION_REPORT.json] [--blocked tools/tests/fixtures/QUEST_AC_BLOCKED_REPORT.json]
                               [--list] [--json FILE]
"""
import argparse
import json
import re
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PREVIOUS = re.compile(r'previous quest (\d+) outside the catalog')


def census(report: dict, blocked: dict):
    refused = report['refusedQuests']
    remainder = {q: why for q, why in refused.items() if q not in blocked}

    def root(q, seen=()):
        m = PREVIOUS.match(remainder.get(q) or refused.get(q) or '')
        return root(m.group(1), seen + (q,)) if m and m.group(1) not in seen else q

    chains = defaultdict(list)
    for q in remainder:
        chains[root(q)].append(q)
    by_reason = Counter(remainder.values())
    by_root_reason = Counter()
    for r, members in chains.items():
        by_root_reason[remainder.get(r) or refused.get(r) or 'unknown'] += len(members)
    return {
        'acCompletable': report.get('acCompletable'), 'acCompletableAccepted': report.get('acCompletableAccepted'),
        'refusedCompletable': len(remainder),
        'byReason': dict(by_reason.most_common()),
        'byRootReason': dict(by_root_reason.most_common()),
        'roots': [{'quest': int(r), 'reason': remainder.get(r) or refused.get(r), 'waiting': len(m),
                   'item': report.get('refusedItems', {}).get(r)}
                  for r, m in sorted(chains.items(), key=lambda kv: (-len(kv[1]), int(kv[0])))],
    }


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument('--report', type=Path, default=ROOT / 'tools/tests/fixtures/QUEST_EXPANSION_REPORT.json')
    ap.add_argument('--blocked', type=Path, default=ROOT / 'tools/tests/fixtures/QUEST_AC_BLOCKED_REPORT.json')
    ap.add_argument('--list', action='store_true')
    ap.add_argument('--json', type=Path)
    a = ap.parse_args()
    out = census(json.loads(a.report.read_text()), json.loads(a.blocked.read_text())['acBlocked'])
    print(f"accepted {out['acCompletableAccepted']}/{out['acCompletable']}; refused but AzerothCore-completable "
          f"{out['refusedCompletable']} in {len(out['roots'])} chains")
    print('by the reason that blocks each chain:')
    for why, n in out['byRootReason'].items():
        print(f'  {n:4d}  {why}')
    if a.list:
        for r in out['roots']:
            print(f"  {r['quest']:6d} waiting {r['waiting']:2d}  {r['reason']}" + (f" (item {r['item']})" if r['item'] else ''))
    if a.json:
        a.json.write_text(json.dumps(out, indent=1))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
