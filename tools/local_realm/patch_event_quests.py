#!/usr/bin/env python3
"""Add the event quests SmartAI credits to a compiled catalog (2.62).

import_world_catalog.py and patch_reputation_catalog.py leave out every quest
with QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT (2). In the reference such a quest
completes when `Player::AreaExploredOrEventHappens(questId)` sets its Explored
state (`CanCompleteQuest` requires it besides the ordinary objectives). The
SmartAI actions CALL_AREAEXPLOREDOREVENTHAPPENS (15) and CALL_GROUPEVENTHAPPENS
(26) are the callers the local realm reproduces, so this tool adds the event
quests one of their rows names (source types 0 and 9), with the same safety
rules as the reputation patch:

- a catalog starter and ender;
- no timer, PvP kill, spell, start item or title;
- no special flag but EXPLORATION_OR_EVENT (2) and the auto-accept bit (4);
- no exclusive group, source spell, skill or mail;
- kill targets are hostile catalog creatures;
- collected items drop from catalog loot;
- at most three ordinary objectives, since the event takes the fourth slot;
- rewards among the catalog items;
- the prerequisite is in the catalog.

Only the candidates an installed SmartAI row credits (the generator report's
`eventQuests`) are added, so every event quest in the catalog can complete
locally; the generator admits a crediting row against `candidates()`. The
event is a fourth objective {'type': 'event', 'count': 1} labelled with the
quest's AreaDescription (or its title). The starter and ender become
quest givers and gain the quest in contacts.pack; the manifest fingerprint is
refreshed. Quests already in the catalog are left untouched, so a second run
changes nothing.
"""
from __future__ import annotations
import argparse, json, tarfile, tempfile
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows, clean  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402

QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT = 2
QUEST_SPECIAL_FLAGS_NO_REP_SPILLOVER = 64  # 3.35: its reputation spills nowhere
ALLOWED_SPECIAL_FLAGS = QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT | 4 | QUEST_SPECIAL_FLAGS_NO_REP_SPILLOVER | 32  # 3.40: QUEST_SPECIAL_FLAGS_CAST
QUEST_ACTIONS = (15, 26)  # SMART_ACTION_CALL_AREAEXPLOREDOREVENTHAPPENS, SMART_ACTION_CALL_GROUPEVENTHAPPENS
WORLD_TABLES = ('quest_template', 'quest_template_addon', 'creature_queststarter', 'creature_questender')


def load_tables(world: Path, scripts: Path):
    tables = {}
    with tempfile.TemporaryDirectory() as directory:
        with tarfile.open(world) as tar:
            for table in WORLD_TABLES:
                tar.extract(table + '.sql', directory, filter='data')
                tables[table] = list(sql_rows(Path(directory) / (table + '.sql'), table))
        with tarfile.open(scripts) as tar:
            tar.extract('smart_scripts.sql', directory, filter='data')
            tables['smart_scripts'] = list(sql_rows(Path(directory) / 'smart_scripts.sql', 'smart_scripts'))
    return tables


def credited_quests(smart_scripts):
    """Quest ids a SmartAI creature or timed-list row credits by event."""
    return {r['action_param1'] for r in smart_scripts
            if r['source_type'] in (0, 9) and r['action_type'] in QUEST_ACTIONS and r['action_param1'] > 0}


def candidates(catalog: Path, tables):
    """(records, refused): the event quests a SmartAI row credits that the
    catalog could carry, as quest records; an event quest already in the
    catalog is a candidate as it stands."""
    quests = read_pack(catalog / 'quests.pack')
    npcs = {k: v for k, v in read_pack(catalog / 'npcs.pack').items() if not v.get('summonOnly')}
    items = read_pack(catalog / 'items.pack')
    addons = {r['id']: r for r in tables['quest_template_addon']}
    quest_rows = {r['id']: r for r in tables['quest_template']}
    starters, enders = {}, {}
    for r in tables['creature_queststarter']:
        if r['id'] in npcs:
            starters.setdefault(r['quest'], r['id'])
    for r in tables['creature_questender']:
        if r['id'] in npcs:
            enders.setdefault(r['quest'], r['id'])
    available_items = {stack['itemId'] for npc in npcs.values() for stack in npc.get('loot', [])}
    credited = credited_quests(tables['smart_scripts'])

    def item_rewards(q):
        def entries(id_pattern, count_pattern, limit):
            out = []
            for i in range(1, limit + 1):
                item, count = q.get(id_pattern.format(i), 0), q.get(count_pattern.format(i), 0)
                if not item and not count:
                    continue
                if item not in items or not 0 < count <= 65535:
                    raise ValueError('invalid reward item/count')
                out.append({'itemId': item, 'count': count})
            return out
        fixed = entries('rewarditem{}', 'rewardamount{}', 4)
        choices = entries('rewardchoiceitemid{}', 'rewardchoiceitemquantity{}', 6)
        first = fixed[0] if fixed else {'itemId': 0, 'count': 0}
        return first, fixed[1:], choices

    def rep_rewards(q):
        reps = []
        for i in range(1, 6):
            faction = q.get(f'rewardfactionid{i}', 0)
            if not faction:
                continue
            value = q.get(f'rewardfactionvalue{i}', 0)
            if not -9 <= value <= 9:
                raise ValueError('reward faction value id out of range')
            reps.append({'factionId': faction, 'valueId': value, 'overrideValue': q.get(f'rewardfactionoverride{i}', 0)})
        return reps

    added, refused = {}, {}
    for qid in sorted(credited):
        if qid in quests:
            if any(o['type'] == 'event' for o in quests[qid]['objectives']):
                added[qid] = quests[qid]
            continue
        q, a = quest_rows.get(qid), addons.get(qid, {})
        why = None
        if q is None:
            why = 'no quest_template row'
        elif not a.get('specialflags', 0) & QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT:
            why = 'not an event quest'
        elif qid not in starters or qid not in enders:
            why = 'no catalog starter/ender'
        elif q['timeallowed'] or q['requiredplayerkills'] or q['rewardspell'] or q['startitem'] or q['rewardtitle']:
            why = 'timed/PvP/spell/start-item/title'
        elif a.get('specialflags', 0) & ~ALLOWED_SPECIAL_FLAGS or a.get('exclusivegroup', 0) or a.get('prevquestid', 0) < 0:
            why = 'special flag or exclusive group'
        elif any(a.get(k, 0) for k in ('sourcespellid', 'requiredskillid', 'rewardmailtemplateid')):
            why = 'skill/spell/mail condition'
        elif q.get('requireditemid5', 0) or q.get('requireditemid6', 0) or q['rewardmoney'] < 0:
            why = 'unsupported extra objective or payment'
        objectives = []
        if why is None:
            for i in range(1, 5):
                entry, count = q[f'requirednpcorgo{i}'], q[f'requirednpcorgocount{i}']
                if entry < 0:
                    why = 'gameobject objective'
                    break
                if entry and count:
                    if entry not in npcs or not npcs[entry].get('hostile', False) or npcs[entry].get('summonOnly'):
                        why = 'unsupported kill target'
                        break
                    objectives.append({'type': 'kill', 'entry': entry, 'count': count})
                item, count = q[f'requireditemid{i}'], q[f'requireditemcount{i}']
                if item and count:
                    if item not in available_items:
                        why = 'item lacks catalog drop'
                        break
                    objectives.append({'type': 'collect', 'entry': item, 'count': count})
        if why is None and len(objectives) > 3:
            why = 'more than three ordinary objectives'
        if why is None:
            try:
                first, extra, choices = item_rewards(q)
                reps = rep_rewards(q)
            except ValueError:
                why = 'invalid reward'
        if why is not None:
            refused[qid] = why
            continue
        title = clean(q['logtitle']) or f'Quest {qid}'
        label = (clean(q.get('areadescription') or '') or title)[:128]
        objectives.append({'type': 'event', 'entry': 0, 'count': 1, 'text': label})
        reqs = [{'factionId': q[f'requiredfactionid{i}'], 'value': q[f'requiredfactionvalue{i}']}
                for i in (1, 2) if q.get(f'requiredfactionid{i}', 0)]
        added[qid] = {'id': qid, 'title': title,
                      'description': clean(q['logdescription'] or q['questdescription'], 1024),
                      'giverEntry': starters[qid], 'turnInEntry': enders[qid], 'minLevel': max(1, min(80, q['minlevel'])),
                      'allowableRaces': max(0, q['allowableraces']), 'allowableClasses': max(0, a.get('allowableclasses', 0)),
                      'requiredSkill': 0, 'prerequisite': max(0, a.get('prevquestid', 0)),
                      'requiredMinRepFaction': max(0, a.get('requiredminrepfaction', 0)),
                      'requiredMinRepValue': a.get('requiredminrepvalue', 0),
                      'requiredMaxRepFaction': max(0, a.get('requiredmaxrepfaction', 0)),
                      'requiredMaxRepValue': a.get('requiredmaxrepvalue', 0), 'reputationRequirements': reqs,
                      'xp': max(50, q['questlevel'] * 80), 'money': max(0, q['rewardmoney']),
                      'rewardItem': first['itemId'], 'rewardCount': first['count'], 'additionalRewards': extra,
                      'rewardChoices': choices, 'reputationRewards': reps, 'objectives': objectives}
        if a.get('specialflags', 0) & QUEST_SPECIAL_FLAGS_NO_REP_SPILLOVER:
            added[qid]['noRepSpillover'] = True
    # A quest whose prerequisite is outside the catalog is not exposed.
    while True:
        remove = [qid for qid, q in added.items() if q['prerequisite'] and q['prerequisite'] not in quests and q['prerequisite'] not in added]
        if not remove:
            break
        for qid in remove:
            del added[qid]
            refused[qid] = 'prerequisite outside the catalog'
    return added, refused


def patch(catalog: Path, tables, credited_by_scripts):
    """Add the candidates an installed SmartAI row credits (the generator
    report's `eventQuests`), closed under their prerequisites."""
    records, refused = candidates(catalog, tables)
    quests = read_pack(catalog / 'quests.pack')
    npcs = read_pack(catalog / 'npcs.pack')
    contacts = read_pack(catalog / 'contacts.pack')
    added = {qid: q for qid, q in records.items() if qid in credited_by_scripts and qid not in quests}
    while True:
        remove = [qid for qid, q in added.items() if q['prerequisite'] and q['prerequisite'] not in quests and q['prerequisite'] not in added]
        if not remove:
            break
        for qid in remove:
            del added[qid]
            refused[qid] = 'prerequisite not credited by an installed script'
    for qid, q in added.items():
        quests[qid] = q
        for entry in {q['giverEntry'], q['turnInEntry']}:
            rows = contacts.setdefault(entry, [])
            if qid not in rows:
                rows.append(qid)
                rows.sort()
            npcs[entry]['questGiver'] = True
    if added:
        write_pack(catalog / 'quests.pack', quests)
        write_pack(catalog / 'contacts.pack', contacts)
        write_pack(catalog / 'npcs.pack', npcs)
    fingerprint = refresh_manifest(catalog)
    event_quests = sorted(qid for qid, q in quests.items() if any(o['type'] == 'event' for o in q['objectives']))
    return {'candidates': len(records), 'added': sorted(added), 'eventQuests': event_quests,
            'refused': dict(sorted((str(k), v) for k, v in refused.items())), 'quests': len(quests), 'fingerprint': fingerprint}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--script-archive', type=Path, default=HERE / 'world_script_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json',
                        help='the generator report; its eventQuests are the quests installed rows credit')
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/EVENT_QUEST_CATALOG_REPORT.json')
    args = parser.parse_args()
    credited = set(json.loads(args.report.read_text()).get('eventQuests', []))
    report = patch(args.catalog, load_tables(args.world_archive, args.script_archive), credited)
    args.output_report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    print(json.dumps({k: (len(v) if isinstance(v, (list, dict)) else v) for k, v in report.items()}))


if __name__ == '__main__':
    main()
