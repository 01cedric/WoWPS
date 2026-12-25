#!/usr/bin/env python3
"""Loot condition census (4.1859).

AzerothCore 4e80596 conditions rows on loot sources (ConditionMgr: CONDITION_SOURCE_TYPE_CREATURE_LOOT_TEMPLATE 1 ...
SPELL_LOOT_TEMPLATE 12; LootTemplate::LootStoreItem::conditions, LootItem::AllowedForPlayer -> sConditionMgr->IsObjectMeetToConditions
on the looter) grouped by source type and condition type, with the quest items they gate and the catalog quests those items
serve. Input: the pinned vendor_source_sql.tar.gz (conditions), assets/local_realm/catalog/quests.pack. Output:
tools/tests/fixtures/LOOT_CONDITION_CENSUS_REPORT.json. A rerun writes the same file.
"""
from __future__ import annotations
import json, sys, tarfile, tempfile
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from patch_reputation_catalog import read_pack  # noqa: E402

SOURCE_NAMES = {1: 'creature_loot', 2: 'disenchant_loot', 3: 'fishing_loot', 4: 'gameobject_loot', 5: 'item_loot', 6: 'mail_loot',
                7: 'milling_loot', 8: 'pickpocketing_loot', 9: 'prospecting_loot', 10: 'reference_loot', 11: 'skinning_loot',
                12: 'spell_loot'}
CONDITION_NAMES = {1: 'aura', 2: 'item', 3: 'item_equipped', 4: 'zoneid', 5: 'reputation_rank', 6: 'team', 7: 'skill',
                   8: 'quest_rewarded', 9: 'quest_taken', 10: 'drunkenstate', 11: 'worldstate', 12: 'active_event',
                   13: 'instance_info', 14: 'quest_none', 15: 'class', 16: 'race', 17: 'achievement', 18: 'title',
                   19: 'spawnmask', 20: 'gender', 21: 'unit_state', 22: 'mapid', 23: 'areaid', 24: 'creature_type',
                   25: 'spell', 26: 'phasemask', 27: 'level', 28: 'quest_complete', 29: 'near_creature',
                   30: 'near_gameobject', 31: 'object_entry_guid', 32: 'type_mask', 33: 'relation_to',
                   34: 'reaction_to', 35: 'distance_to', 36: 'alive', 37: 'hp_val', 38: 'hp_pct',
                   39: 'realm_achievement', 40: 'in_water', 42: 'stand_state', 43: 'daily_quest_done',
                   44: 'charmed', 45: 'pet_type', 46: 'taxi', 47: 'quest_state', 48: 'quest_objective_progress',
                   49: 'difficulty_id'}


def load_conditions():
    with tempfile.TemporaryDirectory() as tmp, tarfile.open(HERE / 'vendor_source_sql.tar.gz') as tar:
        tar.extract('conditions.sql', tmp, filter='data')
        return list(sql_rows(Path(tmp) / 'conditions.sql', 'conditions'))


def quest_items(quests):
    """item -> catalog quests that collect it or hand it out as a source item."""
    out = defaultdict(set)
    for qid, q in quests.items():
        for o in q.get('objectives') or ():
            if isinstance(o, dict) and o.get('type') == 'collect' and o.get('entry'):
                out[o['entry']].add(qid)
        for r in q.get('sourceItems') or ():
            for x in (r if isinstance(r, list) else [r]):
                if isinstance(x, dict) and x.get('itemId'):
                    out[x['itemId']].add(qid)
    return out


def census(conditions=None, quests=None):
    conditions = conditions if conditions is not None else load_conditions()
    quests = quests if quests is not None else read_pack(ROOT / 'assets/local_realm/catalog/quests.pack')
    qitems = quest_items(quests)
    groups = defaultdict(lambda: {'rows': 0, 'items': set(), 'questItems': set(), 'quests': set()})
    per_type = defaultdict(lambda: {'rows': 0, 'items': set(), 'questItems': set(), 'quests': set()})
    for c in conditions:
        st = c['sourcetypeorreferenceid']
        if st not in SOURCE_NAMES:
            continue
        ct = c['conditiontypeorreference']
        name = CONDITION_NAMES.get(ct, f'reference_{-ct}' if ct < 0 else f'type_{ct}')
        item = c['sourceentry']
        for g in (groups[(SOURCE_NAMES[st], name)], per_type[name]):
            g['rows'] += 1
            g['items'].add(item)
            if item in qitems:
                g['questItems'].add(item)
                g['quests'] |= qitems[item]

    def flat(d):
        return {'rows': d['rows'], 'items': len(d['items']), 'questItems': sorted(d['questItems']),
                'quests': len(d['quests'])}
    return {
        'bySourceAndCondition': {f'{s}/{n}': flat(v) for (s, n), v in sorted(groups.items(), key=lambda kv: -kv[1]['rows'])},
        'byCondition': {n: flat(v) for n, v in sorted(per_type.items(), key=lambda kv: (-len(kv[1]['quests']), -kv[1]['rows']))},
    }


def main():
    report = census()
    (ROOT / 'tools/tests/fixtures/LOOT_CONDITION_CENSUS_REPORT.json').write_text(json.dumps(report, indent=1, sort_keys=False) + '\n')
    for n, v in list(report['byCondition'].items())[:20]:
        print(f"{n:28s} rows {v['rows']:5d} items {v['items']:5d} questItems {len(v['questItems']):4d} quests {v['quests']:4d}")


if __name__ == '__main__':
    main()
