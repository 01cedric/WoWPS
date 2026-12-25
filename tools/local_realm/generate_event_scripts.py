#!/usr/bin/env python3
"""4.1162 the event_scripts the realm runs (Map::ScriptsStart of sEventScripts).

An event starts from Spell::EffectSendEvent (the caster the source, the unit or
object hit the target), from GameObject::Use of a goober (its eventId) and from
a chest's looted event. Its rows run after their delay in seconds
(Map::ScriptsProcess). An event is carried when every row is one of:

    10 SCRIPT_COMMAND_TEMP_SUMMON_CREATURE  datalong entry, datalong2 despawn ms,
       dataint CheckIfExists (a creature of the entry within 60 yd of the point
       stops it), x y z o: SummonCreature(TEMPSUMMON_TIMED_OR_DEAD_DESPAWN) by
       the source - an entry the realm summons (generate_npc_spell_profiles'
       summonable_entries);
     8 SCRIPT_COMMAND_KILL_CREDIT            datalong entry, datalong2 flags
       (SF_KILLCREDIT_REWARD_GROUP 1): the source or target player's credit;
     7 SCRIPT_COMMAND_QUEST_EXPLORED         datalong quest, datalong2 distance:
       the player's GroupEventHappens when the other object (a living creature)
       is within the distance, else FailQuest;
    16 SCRIPT_COMMAND_PLAY_SOUND             nothing the realm shows;
    14 SCRIPT_COMMAND_REMOVE_AURA            datalong spell, datalong2 flags (SF_REMOVEAURA_REVERSE 1:
       the source, else the target) - Unit::RemoveAurasDueToSpell (4.1963);
     9 SCRIPT_COMMAND_RESPAWN_GAMEOBJECT     datalong spawn guid, datalong2 despawn s
       (4.1165): a spawn not spawned by default (a negative spawntimesecs) of a
       type the realm places appears for max(5, datalong2) s in the source's map;
       a spawned-by-default spawn (isSpawned) and a door, button, trap or
       fishing node (refused by ScriptsProcess) do nothing - the row is dropped.
       Written as datalong guid, datalong2 seconds, dataint entry, the spawn's
       position and map.

Writes include/game/local_event_scripts_generated.inc
({event, delayS, command, datalong, datalong2, dataint, x, y, z, o, map}, by
event and row order) and tools/tests/fixtures/EVENT_SCRIPT_REPORT.json (the events, their
summon entries, kill credits, quests and respawned object templates). A rerun writes the same files.

Usage: generate_event_scripts.py <client DBFilesClient>
"""
from __future__ import annotations
import argparse
import json
import tarfile
import tempfile
from collections import Counter, defaultdict
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
import generate_npc_spell_profiles as npc  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
SUMMON, KILL_CREDIT, QUEST_EXPLORED, PLAY_SOUND, RESPAWN_GAMEOBJECT = 10, 8, 7, 16, 9
REMOVE_AURA = 14  # 4.1963
CAST_SPELL = 15  # 4.1385
INERT_CASTS = set()  # 4.1385 the CAST_SPELL rows' spells that do nothing (main fills it; inert_cast)


def inert_cast(spell, dbc):
    """4.1385 SCRIPT_COMMAND_CAST_SPELL of a spell whose every effect is a DUMMY at its caster with no SpellScript or
    spell_scripts row (Soo-rahm's Incense's 39983): Spell::EffectDummy reaches no handler - the row does nothing."""
    row = dbc.spells.get(spell)
    if row is None or spell in npc.spell_script_names() or spell in npc.SPELL_SCRIPT_ROWS:
        return False
    effects = [k for k in range(3) if row[71 + k]]
    return bool(effects) and all(row[71 + k] == 3 and (row[86 + k], row[89 + k]) in ((1, 0), (0, 0)) and not row[116 + k] for k in effects)
# 4.1165 GAMEOBJECT_TYPE_DOOR, BUTTON, TRAP, FISHINGNODE: ScriptsProcess refuses them; the types the runtime places.
RESPAWN_REFUSED_TYPES = {0, 1, 6, 25}
PLACED_TYPES = {2, 3, 5, 8, 9, 10}
MAX_DELAY_S = 3600


def event_rows(archive: Path):
    with tempfile.TemporaryDirectory() as directory, tarfile.open(archive) as tar:
        tar.extract('event_scripts.sql', directory, filter='data')
        return list(sql_rows(Path(directory) / 'event_scripts.sql', 'event_scripts'))


def respawn_target(r, spawns, templates):
    """4.1165 a RESPAWN_GAMEOBJECT row: ('drop', None) for a row that does nothing, ('place', (entry, spawn)),
    or ('refuse', reason)."""
    spawn = spawns.get(r['datalong'])
    if spawn is None:
        return 'drop', None  # _FindGameObject finds nothing
    t = templates.get(spawn['id'])
    if t is None or t['type'] in RESPAWN_REFUSED_TYPES or spawn['spawntimesecs'] >= 0:
        return 'drop', None
    if t['type'] not in PLACED_TYPES or not t['displayid'] or not 0.1 <= t['size'] <= 10:
        return 'refuse', 'respawn type %d' % t['type']
    return 'place', (spawn['id'], spawn)


def carried_events(rows, summonable, quests, spawns=None, templates=None):
    """(event -> rows in order, {event: reason})."""
    by_event = defaultdict(list)
    for index, r in enumerate(rows):
        by_event[r['id']].append((r['delay'], index, r))
    out, refused = {}, {}
    for event, steps in sorted(by_event.items()):
        reason = None
        for delay, _, r in steps:
            command = r['command']
            if not 0 <= delay <= MAX_DELAY_S:
                reason = 'delay %d' % delay
            elif command == SUMMON:
                if r['datalong'] not in summonable:
                    reason = 'summon %d not reproduced' % r['datalong']
                elif not 0 <= r['datalong2'] <= 86400000 or r['dataint'] not in (0, 1):
                    reason = 'summon parameters'
            elif command == KILL_CREDIT:
                # 4.1657 datalong2 is the flag set; MapScripts.cpp reads only SF_KILLCREDIT_REWARD_GROUP (0x1) - the other
                # bits change nothing (the Ceremonial Incense's event 12650 carries 30: a personal credit).
                if not r['datalong']:
                    reason = 'kill credit parameters'
            elif command == QUEST_EXPLORED:
                if not r['datalong'] or r['datalong'] not in quests or not 0 <= r['datalong2'] <= 1000:
                    reason = 'quest %d' % r['datalong']
            elif command == PLAY_SOUND:
                pass
            elif command == REMOVE_AURA:
                # 4.1963 MapScripts.cpp reads only SF_REMOVEAURA_REVERSE (0x1) of the flags.
                if not r['datalong'] or r['datalong2'] & ~1:
                    reason = 'remove aura parameters'
            elif command == CAST_SPELL and r['datalong'] in INERT_CASTS:
                pass  # 4.1385 an inert cast (left out of the generated rows)
            elif command == RESPAWN_GAMEOBJECT and spawns is not None:
                kind, value = respawn_target(r, spawns, templates)
                if kind == 'refuse':
                    reason = value
            else:
                reason = 'command %d' % command
            if reason:
                break
        if reason:
            refused[event] = reason
        else:
            out[event] = [r for _, _, r in sorted(steps, key=lambda s: (s[0], s[1]))]
    return out, refused


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dbc', type=Path)
    parser.add_argument('--script-archive', type=Path, default=HERE / 'world_script_source_sql.tar.gz')
    parser.add_argument('--include', type=Path, default=HERE.parent.parent / 'include/game')
    parser.add_argument('--report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/EVENT_SCRIPT_REPORT.json')
    args = parser.parse_args()
    tables = npc.load_tables()
    summonable = npc.summonable_entries(tables, npc.Dbc(args.dbc))
    quests = {q['id'] for q in tables.get('quest_template', [])} or None
    if quests is None:
        import patch_quest_catalog as qc
        quests = {q['id'] for q in qc.load_tables(HERE / 'world_source_sql.tar.gz', args.script_archive)['quest_template']}
    spawns = {g['guid']: g for g in tables['gameobject']}
    templates = {t['entry']: t for t in tables['gameobject_template']}
    dbc = npc.Dbc(args.dbc)
    if not npc.SPELL_SCRIPT_ROWS:
        with tempfile.TemporaryDirectory() as directory, tarfile.open(npc.HERE / 'spell_script_source_sql.tar.gz') as tar:
            tar.extract('spell_scripts.sql', directory, filter='data')
            npc.SPELL_SCRIPT_ROWS.update(r['id'] & 0xffffff for r in npc.sql_rows(Path(directory) / 'spell_scripts.sql', 'spell_scripts'))
    rows = event_rows(args.script_archive)
    INERT_CASTS.update(r['datalong'] for r in rows if r['command'] == CAST_SPELL and inert_cast(r['datalong'], dbc))
    events, refused = carried_events(rows, summonable, quests, spawns, templates)
    out = ['// AzerothCore ' + PIN + ' event_scripts {event, delayS, command, datalong, datalong2, dataint, x, y, z, o, map}; '
           'generated by tools/local_realm/generate_event_scripts.py.']
    summons, credits, quest_events, respawned = set(), set(), set(), set()
    for event, steps in events.items():
        for r in steps:
            if r['command'] in (PLAY_SOUND, CAST_SPELL):
                continue
            values = (r['datalong'], r['datalong2'], r['dataint'], r['x'], r['y'], r['z'], r['o'], 0)
            if r['command'] == KILL_CREDIT:  # 4.1657 only SF_KILLCREDIT_REWARD_GROUP of the flags
                values = (r['datalong'], r['datalong2'] & 1) + values[2:]
            if r['command'] == RESPAWN_GAMEOBJECT:
                kind, value = respawn_target(r, spawns, templates)
                if kind == 'drop':
                    continue
                entry, spawn = value
                respawned.add(entry)
                values = (r['datalong'], max(5, r['datalong2']), entry, spawn['position_x'], spawn['position_y'], spawn['position_z'],
                          spawn['orientation'], spawn['map'])
            out.append('{%du,%du,%du,%du,%du,%du,%sf,%sf,%sf,%sf,%du},' % ((event, r['delay'], r['command']) + values[:3] +
                                                                         tuple(repr(float(v)) for v in values[3:7]) + (values[7],)))
            if r['command'] == SUMMON:
                summons.add(r['datalong'])
            elif r['command'] == KILL_CREDIT:
                credits.add(r['datalong'])
            elif r['command'] == QUEST_EXPLORED:
                quest_events.add(r['datalong'])
    (args.include / 'local_event_scripts_generated.inc').write_text('\n'.join(out) + '\n', encoding='utf-8')
    report = {'schemaVersion': 1, 'sourceCommit': PIN, 'events': sorted(events), 'summonEntries': sorted(summons),
              'killCredits': sorted(credits), 'questEvents': sorted(quest_events), 'respawnObjects': sorted(respawned),
              'refused': {str(k): v for k, v in sorted(refused.items())},
              'refusedBy': dict(Counter(v.split(' ')[0] for v in refused.values()).most_common())}
    args.report.write_text(json.dumps(report, indent=1) + '\n')
    print(json.dumps({'events': len(events), 'refused': len(refused), 'summons': len(summons), 'credits': len(credits), 'quests': len(quest_events), 'respawnObjects': len(respawned)}))


if __name__ == '__main__':
    main()
