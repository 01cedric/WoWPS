#!/usr/bin/env python3
"""4.1837 census of the quest items whose on-use spell the runtime does not carry.

Player::CastItemUseSpell casts an item's ITEM_SPELLTRIGGER_ON_USE (0) spells whatever its class. The realm carries an
item's use through its own tables only: the consumables' local_item_use_spells_generated.inc, the quest catalog's item
records (items.pack useCreate / useTarget / useEvent / startQuest / teachRecipe / contents), the random casts
(local_item_random_casts.hpp), the vehicle items (patch_quest_catalog.VEHICLE_ITEMS) and a few hand-written handlers in
LocalGameplay's UseItem (named by id). This tool lists every item a catalog quest needs - its start item (quest_template
StartItem / the item that starts it), a required item (RequiredItemId1-6) or a required source item (ItemDrop1-4) - that
a character can obtain in the shipped world (quest_runtime_audit.obtainable_items, verified or weak), that has an
on-use spell, and whose use none of those carries. It groups them by the spell's first effect and target shape and
writes tools/tests/fixtures/ITEM_USE_CENSUS_REPORT.json:

    {"dead": {item: {"spell", "group", "quests"}}, "groups": {group: count}, "handled": n, "considered": n}

A quest that depends on such a use shows in quest_runtime_audit.py through its SPELLHIT gate: a credit or quest event
that only SMART_EVENT_SPELLHIT rows give counts only when something the realm carries casts that spell (spellhit_gates).
"""
from __future__ import annotations
import json, re, sys
from collections import Counter, defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
ROOT = HERE.parent.parent
INCLUDE = ROOT / 'include/game'
LEARNING = {483, 55884}
EFFECT_NAMES = {3: 'dummy', 6: 'aura', 16: 'quest complete', 24: 'create item', 28: 'summon', 33: 'open lock',
                36: 'learn spell', 41: 'summon', 50: 'trans door', 61: 'send event', 64: 'trigger spell',
                76: 'summon object', 77: 'script effect', 86: 'activate object', 90: 'kill credit', 95: 'skinning',
                101: 'feed pet', 104: 'summon object slot', 113: 'resurrect new', 123: 'send taxi', 134: 'kill credit2',
                140: 'force cast', 155: 'titan grip', 157: 'create item2'}


def _ids(path: Path, pattern=r'^\{(\d+)u'):
    return {int(m.group(1)) for m in re.finditer(pattern, path.read_text(), re.M)} if path.exists() else set()


def handled_items(items):
    """The items whose use the runtime carries (see the module docstring)."""
    import patch_quest_catalog as pq
    out = _ids(INCLUDE / 'local_item_use_spells_generated.inc')
    for iid, v in items.items():
        if isinstance(v, dict) and any(v.get(k) for k in ('useCreate', 'useTarget', 'useEvent', 'startQuest', 'teachRecipe', 'contents')):
            out.add(iid)
    rc = INCLUDE / 'local_item_random_casts.hpp'
    if rc.exists():
        out |= {int(m.group(1)) for m in re.finditer(r'\{\s*(\d{3,6})u?\s*,', rc.read_text())}
    out |= set(getattr(pq, 'VEHICLE_ITEMS', ()))
    # a LOCK_KEY_ITEM lock: the realm opens the object while its key is in the bags (LocalGameplay's object use, 3.07 /
    # 4.1096 keyItemId) - the key's own OPEN_LOCK use is carried by the object it opens (qobjects / iobjects keyItem)
    from patch_quest_catalog import read_pack
    for name in ('qobjects.pack', 'iobjects.pack'):
        p = ROOT / 'assets/local_realm/catalog' / name
        if p.exists():
            for v in read_pack(p).values():
                for r in (v if isinstance(v, list) else [v]):
                    if isinstance(r, dict) and r.get('keyItem'):
                        out.add(r['keyItem'])
    gp = (ROOT / 'src/game/local_gameplay.cpp').read_text()
    use = gp[gp.find('if(cmd.action==LocalAction::UseItem) {'):]
    use = use[:use.find('\n    if(cmd.action==', 10)] if '\n    if(cmd.action==' in use[10:] else use[:200000]
    out |= {int(x) for x in re.findall(r'cmd\.id==(\d{3,6})', use)}
    return out


def spell_rows():
    import quest_runtime_audit as a
    a.spell_credit_index()
    return a.spell_credit_index.rows


def group_of(r):
    if not r:
        return 'spell not in Spell.dbc'
    effects = [r[71 + k] for k in range(3) if r[71 + k]]
    if not effects:
        return 'no effect'
    e = effects[0]
    name = EFFECT_NAMES.get(e, f'effect {e}')
    if e == 6:
        name += f' {r[95]}'
    return f'{name} @ target {r[86]}/{r[89]}'


def census():
    import quest_runtime_audit as a
    from patch_quest_catalog import read_pack
    w = a.presence()
    quests = read_pack(a.CATALOG / 'quests.pack')
    items = w['items']
    got, got_weak = a.obtainable_items(w, quests)
    held = set(got) | set(got_weak)
    need = defaultdict(set)
    qt = {r['id']: r for r in a.archive_table('world_source_sql.tar.gz', 'quest_template')}
    for qid in quests:
        t = qt.get(qid)
        if not t:
            continue
        for k in ['startitem'] + [f'requireditemid{i}' for i in range(1, 7)] + [f'itemdrop{i}' for i in range(1, 5)]:
            if t.get(k):
                need[t[k]].add(qid)
    for iid, v in items.items():
        if isinstance(v, dict) and v.get('startQuest') in quests:
            need[iid].add(v['startQuest'])
    templates = {r['entry']: r for r in a.archive_table('world_source_sql.tar.gz', 'item_template')}
    handled = handled_items(items)
    rows = spell_rows()
    dead, groups, considered, ok = {}, Counter(), 0, 0
    for iid in sorted(need):
        t = templates.get(iid)
        if not t or iid not in held:
            continue
        spells = [t[f'spellid_{k}'] for k in range(1, 6) if t[f'spellid_{k}'] > 0 and t[f'spelltrigger_{k}'] == 0
                  and t[f'spellid_{k}'] not in LEARNING]
        if not spells:
            continue
        considered += 1
        if iid in handled:
            ok += 1
            continue
        g = group_of(rows.get(spells[0]))
        groups[g] += 1
        dead[iid] = {'spell': spells[0], 'group': g, 'quests': sorted(need[iid]), 'verified': iid in got}
    return {'considered': considered, 'handled': ok, 'groups': dict(groups.most_common()), 'dead': dead}


def dead_item_uses(path: Path = ROOT / 'tools/tests/fixtures/ITEM_USE_CENSUS_REPORT.json'):
    """{item: spell} of the quest items whose on-use spell the runtime does not carry (the written report)."""
    if not path.exists():
        return {}
    return {int(k): v['spell'] for k, v in json.loads(path.read_text()).get('dead', {}).items()}


def main():
    report = census()
    path = ROOT / 'tools/tests/fixtures/ITEM_USE_CENSUS_REPORT.json'
    path.write_text(json.dumps(report, indent=1, sort_keys=True) + '\n')
    print(f"{report['considered']} quest items with an on-use spell, {report['handled']} carried, {len(report['dead'])} dead")
    for g, n in list(report['groups'].items())[:25]:
        print(f'  {n:4d} {g}')


if __name__ == '__main__':
    main()
