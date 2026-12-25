#!/usr/bin/env python3
"""4.1697 package 16 census: the boss_* scripts of AzerothCore 4e80596 (names registered in a boss_*/instance_* source with
a creature_template row) and how many have a real port.

A script counts as ported only when the port machinery names it: its ScriptName is a port's or instance port's "script" in
creature_ports.json, or a creature_template entry carrying it has a port entry, a translated SmartAI
(boss_script_translations.json) or a dispatch case in the port includes. Names that only appear in comments (the source-path
headers, "not ported" notes) no longer count - the 4.1599 census matched any text in the port files.

P16 reachability: a ported script counts only when the realm can put one of its entries into the world - the entry has a
definition in the catalog's npcs.pack (LocalGameplay's npcSummonAt / npcUpdateTemplate refuse an entry without one) and it
is either placed (spawns.pack, which also holds the event- and phase-gated spawns, or a harder mode's own spawn) or summoned by a source the realm runs
(patch_summon_catalog.summon_sources: SmartAI / spell-profile summons, event scripts, item uses, goobers, traps, quest source
spells, the ported scripts' summons and UpdateEntry targets, vehicle accessories). A port whose boss never appears is listed
under "unreachable" and does not count. Bosses that AzerothCore itself never spawns at the pin are listed under
NOT_APPLICABLE with the evidence and leave the denominator; each is re-checked (no reachable entry in the realm, and every
`creature` row of its entries in the pinned database is a positive game_event_creature row of an internal event - world_event 5,
GAMEEVENT_INTERNAL "never handled in update" - which only an operator's world-state command starts) - a failed check counts
it as usual.

Usage: boss_census.py --azerothcore <checkout> [--markdown <file>]
"""
import argparse
import collections
import glob
import json
import os
import re
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_updated_source_archives import PinnedWorld  # 4.1900 the AzerothCore side as the pinned database (updates applied)
from patch_reputation_catalog import read_pack  # noqa: E402
from patch_summon_catalog import summon_sources  # noqa: E402
from patch_trigger_catalog import read_spawns  # noqa: E402
from pathlib import Path  # noqa: E402

# P16 boss scripts whose creature AzerothCore 4e80596 never spawns (no `creature` row, and no script or SQL summons it):
# out of the denominator, re-checked on every run. {script: evidence}
NOT_APPLICABLE = {
    'boss_tenris_mirkblood': 'Prince Tenris Mirkblood 28194: his one creature row (452, Karazhan) belongs to game_event 17, the '
                             'Scourge Invasion (world_event 5 = GAMEEVENT_INTERNAL, GameEventMgr.h:36), which only '
                             'WorldState::StartScourgeInvasion starts (WorldState.cpp:1298) - from an enabled saved state or the '
                             '`.worldstate scourgeinvasion` command (cs_worldstate.cpp:146); world_event_census.py drops the event '
                             'as never started by AzerothCore itself',
}

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
REGISTER = re.compile(r'(?:RegisterCreatureAI|RegisterInstanceScript|RegisterCreatureAIWithFactory|Register\w+CreatureAI)\s*\(\s*(\w+)'
                      r'|new\s+(\w+)\s*\(\s*\)|CreatureScript\s*\(\s*"(\w+)"|InstanceMapScript\s*\(\s*"(\w+)"')
ROW = re.compile(r"^\((.*)\),?;?$", re.M)
TOKEN = re.compile(r"'((?:[^'\\]|\\.)*)'|NULL|-?[\d.e+-]+")


def strip_comments(text):
    """C++ source without // and /* */ comments (string literals are not involved in the port includes' case labels)."""
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text)


def census(ac):
    scripts = os.path.join(ac, 'src', 'server', 'scripts')
    template = collections.defaultdict(list)
    names = {}
    sql = open(PinnedWorld(ac) / 'creature_template.sql', errors='ignore').read()
    for row in ROW.finditer(sql):
        vals = [m.group(1) if m.group(1) is not None else m.group(0) for m in TOKEN.finditer(row.group(1))]
        if len(vals) < 54:
            continue
        entry, script = int(vals[0]), vals[53]
        names[entry] = vals[6]
        if script:
            template[script].append(entry)
    ports = json.load(open(os.path.join(HERE, 'creature_ports.json')))
    port_entries = {p['entry'] for p in ports['ports']}
    port_entries |= {int(e) for e in json.load(open(os.path.join(HERE, 'boss_script_translations.json')))}
    port_scripts = {p['script'] for p in ports['ports']} | {i['script'] for i in ports['instances']}
    code = ''.join(strip_comments(open(f).read()) for f in sorted(
        glob.glob(os.path.join(ROOT, 'include', 'game', 'local_boss_ports*.inc')) +
        glob.glob(os.path.join(ROOT, 'include', 'game', 'local_creature_ports*.inc')) +
        glob.glob(os.path.join(ROOT, 'include', 'game', 'local_instance*.inc'))))
    cases = {int(x) for x in re.findall(r'case\s+(\d+)u?\s*:', code)}
    catalog = Path(ROOT) / 'assets/local_realm/catalog'
    defined = set(read_pack(catalog / 'npcs.pack'))
    placed = {s[1] for rows in read_spawns(catalog).values() for s in rows}
    # the spawns only harder modes have (generate_spawn_difficulty.py, inCatalog 0: LocalGameplay's spawn grid adds them in
    # the instance's spawn mode - Porung, Amanitar, Stoutbeard / Kolurg).
    for line in open(os.path.join(ROOT, 'include/game/local_spawn_difficulty_generated.inc')):
        if line.startswith('{'):
            row = [v.strip().rstrip('uf') for v in line.strip('{},\n').split(',')]
            if row[10] == '0':
                placed.add(int(row[2]))
    summoned = summon_sources(catalog)[1]
    reachable_entries = defined & (placed | summoned)
    # entry -> the pinned creature rows' guids (id1 / id2 / id3), and the guids an internal event (world_event 5) alone spawns.
    ac_spawns = collections.defaultdict(set)
    for row in ROW.finditer(open(PinnedWorld(ac) / 'creature.sql', errors='ignore').read()):
        m = re.match(r'\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)', row.group(1))
        if m:
            for e in (int(m.group(2)), int(m.group(3)), int(m.group(4))):
                if e:
                    ac_spawns[e].add(int(m.group(1)))
    internal = {int(r.group(1)) for r in re.finditer(r"^\((\d+),'[^']*','[^']*',\d+,\d+,\d+,\d+,'(?:[^'\\]|\\.)*',5,\d+\)",
                                                   open(PinnedWorld(ac) / 'game_event.sql', errors='ignore').read(), re.M)}
    internal_guids = {int(g) for e, g in re.findall(r'^\((-?\d+),(\d+)\)', open(PinnedWorld(ac) / 'game_event_creature.sql',
                                                                                   errors='ignore').read(), re.M) if int(e) in internal}
    total = ported = 0
    missing, unreachable, not_applicable, rejected = [], [], [], []
    for region in ('EasternKingdoms', 'Kalimdor', 'Outland', 'Northrend'):
        for path in sorted(glob.glob(os.path.join(scripts, region, '**', '*.cpp'), recursive=True)):
            base = os.path.basename(path)
            if not (base.startswith('boss_') or base.startswith('instance_')):
                continue
            source = open(path, errors='ignore').read()
            found = {next(g for g in m.groups() if g) for m in REGISTER.finditer(source)}
            for name in sorted(x for x in found if x.startswith('boss_')):
                entries = template.get(name, [])
                if not entries:
                    continue
                ok = name in port_scripts or any(e in port_entries or e in cases for e in entries)
                where = os.path.relpath(os.path.dirname(path), scripts)
                listed = [(e, names.get(e)) for e in entries]
                reach = any(e in reachable_entries for e in entries)
                if name in NOT_APPLICABLE:
                    if not reach and all(ac_spawns[e] <= internal_guids for e in entries):
                        not_applicable.append((where, name, NOT_APPLICABLE[name]))
                        continue
                    rejected.append((where, name, listed))
                total += 1
                ported += ok and reach
                if not ok:
                    missing.append((where, name, listed))
                elif not reach:
                    unreachable.append((where, name, listed))
    return total, ported, missing, unreachable, not_applicable, rejected


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--azerothcore', required=True)
    parser.add_argument('--markdown')
    args = parser.parse_args()
    total, ported, missing, unreachable, not_applicable, rejected = census(args.azerothcore)
    lines = ['Bosses (boss_* names with a creature_template row, AzerothCore-spawnable): %d, ported and reachable %d, '
             'missing %d, ported but never spawned in the realm %d, not applicable %d' %
             (total, ported, len(missing), len(unreachable), len(not_applicable)), '']
    lines += ['- missing %s: %s %s' % m for m in missing]
    lines += ['- unreachable %s: %s %s' % m for m in unreachable]
    lines += ['- not applicable %s: %s (%s)' % m for m in not_applicable]
    lines += ['- not-applicable check failed %s: %s %s' % m for m in rejected]
    print('\n'.join(lines))
    if args.markdown:
        open(args.markdown, 'w').write('# Package 16 boss census\n\n' + '\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
