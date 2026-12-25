#!/usr/bin/env python3
"""3.04: CREATURE_FLAG_EXTRA_DONT_OVERRIDE_ENTRY_SAI (SmartScript::GetScript).

SmartScript::GetScript fills a creature's event list (mEvents) from its guid
script, or from its entry script when the spawn has none; then, when the
creature template carries CREATURE_FLAG_EXTRA_DONT_OVERRIDE_ENTRY_SAI, it
fills the entry script once more:

  - a flagged spawn with a guid script runs the guid rows, then the entry rows;
  - a flagged spawn without one (and a summon: spawn id 0) runs the entry rows
    twice - every event of the entry script is held twice, each copy with its
    own timer.

SmartAIMgr::LoadSmartAIFromDB orders each owner's rows by id, and
SmartScript::FindLinkedEvent follows a link to the first event of the list
with that id. The local tables key a row by owner and id, so the merge gives
every row of the list a local id that keeps the list order (part k of the
list: id + k * PART_OFFSET) and points each link at the local id of the first
event with the linked id. An event-61 row no link reaches this way never runs
(the generator leaves it out), as in the reference. The entry rows' SmartAI
conditions (source type 22, source group id + 1) are copied to their local
owner and ids.
"""
from collections import defaultdict

DONT_OVERRIDE_ENTRY_SAI = 0x08000000
PART_OFFSET = 10000  # above every smart_scripts id (the largest is 1012)


def event_list(parts):
    """The rows of one reference event list with local ids and links.

    parts: the filled scripts in fill order, each a list of rows sorted by id.
    Returns [(row, part index, original id)] with the local id and link set.
    """
    first, out = {}, []
    for k, part in enumerate(parts):
        for r in part:
            assert r['id'] < PART_OFFSET, r
            first.setdefault(r['id'], r['id'] + k * PART_OFFSET)
    for k, part in enumerate(parts):
        for r in part:
            link = first.get(r['link'], r['link']) if r['link'] else 0
            out.append((dict(r, id=r['id'] + k * PART_OFFSET, link=link), k, r['id']))
    return out


def merge(tables, flagged_entries=None):
    """Return (tables with the flagged creatures' event lists, stats)."""
    if flagged_entries is None:
        flagged_entries = {t['entry'] for t in tables['creature_template'] if t['flags_extra'] & DONT_OVERRIDE_ENTRY_SAI}
    spawns = {c['guid']: c['id1'] for c in tables['creature']}
    by_owner = defaultdict(list)
    for r in tables['smart_scripts']:
        if r['source_type'] == 0:
            by_owner[r['entryorguid']].append(r)
    for rows in by_owner.values():
        rows.sort(key=lambda r: r['id'])
    conditions = defaultdict(list)
    for c in tables.get('conditions', []):
        if c['sourcetypeorreferenceid'] == 22 and c['sourceid'] == 0:
            conditions[(c['sourceentry'], c['sourcegroup'])].append(c)
    replaced = set()
    extra, extra_conditions = [], []
    stats = {'guidOwners': 0, 'doubledEntries': 0, 'rows': 0, 'conditions': 0, 'sharedIds': 0}

    def install(owner, parts, sources):
        """Replace `owner`'s rows by the event list of `parts` (source owners)."""
        replaced.add(owner)
        seen = set()
        for r, k, original in event_list(parts):
            extra.append(dict(r, entryorguid=owner))
            if k:
                stats['rows'] += 1
                stats['sharedIds'] += original in seen
            seen.add(original)
            source = sources[k]
            if (source, r['id']) == (owner, original):
                continue  # the owner's own conditions stay as they are
            for c in conditions.get((source, original + 1), []):
                extra_conditions.append(dict(c, sourceentry=owner, sourcegroup=r['id'] + 1))
                stats['conditions'] += 1

    for owner in sorted(by_owner):
        if owner >= 0:
            if owner in flagged_entries:
                # No guid script (or a summon): the entry script twice.
                install(owner, [by_owner[owner], by_owner[owner]], [owner, owner])
                stats['doubledEntries'] += 1
            continue
        entry = spawns.get(-owner)
        if entry is None or entry not in flagged_entries or entry not in by_owner:
            continue
        install(owner, [by_owner[owner], by_owner[entry]], [owner, entry])
        stats['guidOwners'] += 1
    out = dict(tables)
    out['smart_scripts'] = [r for r in tables['smart_scripts'] if not (r['source_type'] == 0 and r['entryorguid'] in replaced)] + extra
    if 'conditions' in tables:
        out['conditions'] = list(tables['conditions']) + extra_conditions
    return out, stats
