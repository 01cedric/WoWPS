#!/usr/bin/env python3
"""What AzerothCore 4e80596's database updates move for the realm (build_updated_source_archives.py's companion).

Compares the checkout's db_world base dumps with the archives' updated members and lists: the creature ports whose
ScriptName the updates renamed (the generator refuses a port whose "script" is not the template's ScriptName), the ported
entries whose spawn count changed (a port that expected spawns the updates turned into summon groups, or spawns a port
summoned itself), the creature / gameobject spawns by map, the gameobject ScriptName changes, the quests whose template
rows changed and the SmartAI owners whose rows changed. With --before / --after (two scratch regen trees) it adds their
census shares side by side.

Usage: source_updates_impact.py <azerothcore checkout> [--before DIR --after DIR] [--report tools/tests/fixtures/SOURCE_UPDATES_IMPACT.json]
"""
from __future__ import annotations

import argparse
import collections
import json
import tarfile
import tempfile
from pathlib import Path

from import_azerothcore import sql_rows

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent.parent
CENSUSES = ['INSTANCE_SYSTEMS_REPORT.json', 'AREA_CENSUS_REPORT.json', 'COMBAT_RULES_CENSUS_REPORT.json',
            'ECONOMY_SOCIAL_CENSUS_REPORT.json', 'MOVEMENT_TRAVEL_CENSUS_REPORT.json', 'PROTOCOL_CENSUS_REPORT.json',
            'PVP_CENSUS_REPORT.json', 'WORLD_EVENT_CENSUS_REPORT.json', 'PHASE_CENSUS_REPORT.json']


def member_of(table: str) -> Path:
    for path in sorted(HERE.glob('*source*.tar.gz')):
        with tarfile.open(path) as t:
            names = t.getnames()
            if f'{table}.sql' in names:
                return path
    raise SystemExit(f'{table}.sql is in no archive')


def tables(base: Path, table: str, tmp: Path):
    old = list(sql_rows(base / f'{table}.sql', table))
    with tarfile.open(member_of(table)) as t:
        (tmp / f'{table}.sql').write_bytes(t.extractfile(f'{table}.sql').read())
    return old, list(sql_rows(tmp / f'{table}.sql', table))


def census(tree: Path) -> dict:
    out = {}
    for name in CENSUSES:
        p = tree / 'tools/tests/fixtures' / name
        if not p.exists():
            continue
        r = json.loads(p.read_text())
        share = r.get('share')
        cats = r.get('categories') or {}
        out[name] = {'share': share, **{k: v for k, v in cats.items() if isinstance(v, list)}}
    npc = tree / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    if npc.exists():
        r = json.loads(npc.read_text())
        cp = r.get('creaturePorts', {})
        out['NPC_SPELL_PROFILE_REPORT.json'] = {'portsAdmitted': len(cp.get('admitted', [])), 'portsRefused': cp.get('refused'),
                                                'counts': r.get('counts'), 'blockedOwners': r.get('blockedOwners')}
    for name, keys in (('QUEST_EXPANSION_REPORT.json', ('quests', 'refusedReasons')),
                       ('CREATURE_TALK_REPORT.json', ('counts',)),
                       ('GOSSIP_CATALOG_REPORT.json', ('menus', 'options', 'texts')),
                       ('MOTION_CATALOG_REPORT.json', ('pathsCarried', 'nodes')),
                       ('INSTANCE_CATALOG_REPORT.json', ('instanceObjects', 'instanceChests'))):
        p = tree / 'tools/tests/fixtures' / name
        if p.exists():
            r = json.loads(p.read_text())
            out[name] = {k: r.get(k) for k in keys}
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('azerothcore', type=Path)
    ap.add_argument('--before', type=Path)
    ap.add_argument('--after', type=Path)
    ap.add_argument('--report', type=Path, default=PROJECT / 'tools/tests/fixtures/SOURCE_UPDATES_IMPACT.json')
    a = ap.parse_args()
    base = a.azerothcore / 'data/sql/base/db_world'
    tmp = Path(tempfile.mkdtemp(prefix='source-updates-'))
    ports = json.loads((HERE / 'creature_ports.json').read_text())['ports']
    port_entries = {p['entry'] for p in ports}
    out = {}
    old, new = tables(base, 'creature_template', tmp)
    o = {r['entry']: r for r in old}
    n = {r['entry']: r for r in new}
    out['creatureScriptNameChanged'] = {str(e): [o[e]['scriptname'], n[e]['scriptname']] for e in sorted(n)
                                        if e in o and o[e]['scriptname'] != n[e]['scriptname']}
    out['creatureAINameChanged'] = {str(e): [o[e]['ainame'], n[e]['ainame']] for e in sorted(n)
                                    if e in o and o[e]['ainame'] != n[e]['ainame']}
    out['portsRenamedByUpdates'] = [{'entry': p['entry'], 'port': p['script'], 'base': o[p['entry']]['scriptname'],
                                     'updated': n[p['entry']]['scriptname']}
                                    for p in ports if p['entry'] in n and p['entry'] in o
                                    and o[p['entry']]['scriptname'] != n[p['entry']]['scriptname']]
    old, new = tables(base, 'creature', tmp)
    oc = collections.Counter(r['id1'] for r in old)
    nc = collections.Counter(r['id1'] for r in new)
    out['portedEntrySpawnCounts'] = {str(e): [oc[e], nc[e]] for e in sorted(port_entries) if oc[e] != nc[e]}
    og = {r['guid']: r for r in old}
    ng = {r['guid']: r for r in new}
    maps = collections.Counter()
    for g in set(og) - set(ng):
        maps[f'deleted map {og[g]["map"]}'] += 1
    for g in set(ng) - set(og):
        maps[f'added map {ng[g]["map"]}'] += 1
    for g in set(og) & set(ng):
        if og[g] != ng[g]:
            maps[f'changed map {ng[g]["map"]}'] += 1
    out['creatureSpawnsByMap'] = dict(sorted(maps.items()))
    old, new = tables(base, 'gameobject', tmp)
    og = {r['guid']: r for r in old}
    ng = {r['guid']: r for r in new}
    out['gameobjectSpawnsAdded'] = sorted([ng[g]['id'], ng[g]['map']] for g in set(ng) - set(og))
    out['gameobjectSpawnsDeleted'] = sorted([og[g]['id'], og[g]['map']] for g in set(og) - set(ng))
    old, new = tables(base, 'gameobject_template', tmp)
    o = {r['entry']: r for r in old}
    n = {r['entry']: r for r in new}
    out['gameobjectScriptNameChanged'] = {str(e): [o[e]['scriptname'], n[e]['scriptname']] for e in sorted(n)
                                          if e in o and o[e]['scriptname'] != n[e]['scriptname']}
    quests = set()
    for t in ('quest_template', 'quest_template_addon', 'quest_offer_reward'):
        old, new = tables(base, t, tmp)
        o = {r['id']: r for r in old}
        n = {r['id']: r for r in new}
        quests |= {q for q in n if o.get(q) != n[q]} | (set(o) - set(n))
    out['questsChanged'] = sorted(quests)
    old, new = tables(base, 'smart_scripts', tmp)
    oo, nn = collections.defaultdict(list), collections.defaultdict(list)
    for r in old:
        oo[(r['entryorguid'], r['source_type'])].append(r)
    for r in new:
        nn[(r['entryorguid'], r['source_type'])].append(r)
    changed = [k for k in set(oo) | set(nn) if oo.get(k) != nn.get(k)]
    out['smartScriptOwnersChanged'] = len(changed)
    out['smartScriptOwnersChangedByType'] = dict(collections.Counter(str(k[1]) for k in changed))
    if a.before and a.after:
        out['censusBefore'], out['censusAfter'] = census(a.before), census(a.after)
        refused = []
        for tree in (a.before, a.after):
            p = tree / 'tools/tests/fixtures/QUEST_EXPANSION_REPORT.json'
            r = json.loads(p.read_text()).get('refusedQuests', {}) if p.exists() else {}
            refused.append({int(q): why for q, why in r.items()} if isinstance(r, dict) else {})
        out['questsNewlyRefused'] = {str(q): refused[1][q] for q in sorted(refused[1]) if q not in refused[0]}
        out['questsNoLongerRefused'] = {str(q): refused[0][q] for q in sorted(refused[0]) if q not in refused[1]}
    a.report.write_text(json.dumps(out, indent=1, sort_keys=True) + '\n')
    print(f"{len(out['portsRenamedByUpdates'])} ports renamed, {len(out['portedEntrySpawnCounts'])} ported entries' spawns moved, "
          f"{len(out['questsChanged'])} quests changed, {out['smartScriptOwnersChanged']} SmartAI owners changed")


if __name__ == '__main__':
    main()
