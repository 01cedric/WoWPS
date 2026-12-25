#!/usr/bin/env python3
"""4.1795 package 15's world events, measured against AzerothCore 4e80596.

Package 15 is quest chains and world events. Its quest half is measured (QUEST_EXPANSION_REPORT.json:
acCompletableAccepted / acCompletable); the world events had no census of their own. This tool counts every class
of world-event content AzerothCore runs by itself and what the realm carries of it, from the catalog packs, the
reviewed content and the generated tables on one side and the pinned AzerothCore checkout (db_world base dumps,
C++ scripts, characters base dump) on the other. The share is the plain mean of the classes, as phase_census.py
and instance_systems_census.py do.

The live events: every game_event row except the ones AzerothCore never starts on its own (classify_ac_quests.
dead_events: no holiday, no world-state flag and a schedule that ended before the revision; the Scourge Invasion's
internal events) and except
- a holiday row without a stage and without a start time (Fireworks Spectacular, 72: start_time NULL loads as 0, so
  GameEventMgr::CheckOneGameEvent never finds it inside [start, end) and SetHolidayEventTime ignores stage 0),
- the arena seasons but the current one (ArenaSeasonMgr starts game_event_arena_seasons' event of the saved
  active_arena_season row; the characters base dump's row is season 8),
- the internal events (world_event 5) no AzerothCore code starts (WorldState.h's GAME_EVENT_* names the ones it
  does: Sun's Reach, the Sunwell gates, the Scourge Invasion): the Ahn'Qiraj War Effort tiers,
- the Wintergrasp defences (48/49: started by the Wintergrasp battlefield, package 20's battlefield, not ported).

Classes (each: carried / AzerothCore):
- schedules: the live events vs. the ones the realm runs (reviewed content worldEvents / forcedEvents).
- creatureSpawns: the positive game_event_creature rows of the live events whose spawn the spawn rules place (a
  catalog map, normal difficulty, the baseline phase bit, a template with a model, the first member of a pool) vs.
  the (guid, event) rows eventspawns.idx carries.
- creatureAbsences: the negative game_event_creature rows of the live events (GameEventMgr::ApplyNewEvent's
  GameEventUnspawn(-event): the spawn leaves while the event runs) of the spawns the catalog places vs. the ones
  eventspawns.idx carries as absences (event | 0x80000000).
- objectSpawns: the positive game_event_gameobject rows of the live events whose spawn the spawn rules place (an
  open-world catalog map, normal difficulty, the baseline phase bit) vs. the ones placed with that event
  (qobjects.pack's 'event').
- seasonalQuests: the quests of the live events (game_event_seasonal_questrelation, game_event_creature_quest,
  game_event_gameobject_quest) AzerothCore can complete (not in QUEST_AC_BLOCKED_REPORT.json) vs. the ones the
  quest catalog carries.
- holidayScripts: the scripts of scripts/Events/*.cpp and the ScriptNames of the live events' spawned templates vs.
  the ones holiday_script_verdicts.json carries with evidence that holds (4.1800 strict; the old word match is only
  reported as wordMatch).
- eventSmartRows: the smart_scripts rows of SMART_EVENT_GAME_EVENT_START / _END (68/69) naming a live event vs. the
  rows the generated SmartAI tables install.

Usage: world_event_census.py --azerothcore <checkout> [--report tools/tests/fixtures/WORLD_EVENT_CENSUS_REPORT.json]
"""
from __future__ import annotations
import argparse, collections, json, re, struct, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows as _sql_rows  # noqa: E402
from patch_reputation_catalog import read_pack  # noqa: E402
from classify_ac_quests import dead_events  # noqa: E402
from build_updated_source_archives import PinnedWorld  # 4.1900 the AzerothCore side as the pinned database (updates applied)

CATALOG = ROOT / 'assets/local_realm/catalog'
CONTENT = ROOT / 'assets/local_realm/reviewed_original_content.json'
INC = ROOT / 'include/game'
DOCS = ROOT / 'tools/tests/fixtures'
EVENT_ID_BASE = 0x70000000
ABSENCE_BIT = 0x80000000  # patch_event_spawn_catalog: an eventspawns.idx row of a negative membership
QUEST_OBJECT_ID_BIT = 1 << 30
INSTANCE_OBJECT_ID_BIT = 1 << 29  # 4.1817 iobjects.pack ids (patch_instance_catalog.INSTANCE_OBJECT_ID_BIT)
EV_GAME_EVENT_START, EV_GAME_EVENT_END = 68, 69
WINTERGRASP_DEFENCES = {48, 49}


ARCHIVES = (HERE / 'world_source_sql.tar.gz', HERE / 'world_script_source_sql.tar.gz')
_ARCHIVE_CACHE = {}


def sql_rows(path, table):
    """A table from the pinned world archives (the db_world dumps with AzerothCore's updates applied, as the catalog
    tools read them) when one carries it, else from the checkout's base dump."""
    import tarfile, tempfile
    for archive in ARCHIVES:
        if not archive.exists():
            continue
        names = _ARCHIVE_CACHE.setdefault(archive, set(tarfile.open(archive).getnames()))
        if table + '.sql' in names:
            with tempfile.TemporaryDirectory() as directory, tarfile.open(archive) as tar:
                tar.extract(table + '.sql', directory, filter='data')
                return list(_sql_rows(Path(directory) / (table + '.sql'), table))
    return list(_sql_rows(path, table))


def live_events(world: Path, ac: Path):
    events = sql_rows(world / 'game_event.sql', 'game_event')
    dead = dead_events(events)
    seasons = {r['season']: r['evententry'] for r in sql_rows(world / 'game_event_arena_seasons.sql', 'game_event_arena_seasons')}
    text = (ac / 'data/sql/base/db_characters/active_arena_season.sql').read_text()
    current = int(re.search(r'INSERT INTO `active_arena_season` VALUES\s*\((\d+)', text).group(1))
    # internal events (world_event 5, GAMEEVENT_INTERNAL) start only from code: WorldState's GAME_EVENT_* (Sun's Reach,
    # the Sunwell gates, the Scourge Invasion - which dead_events already drops). The Ahn'Qiraj War Effort tiers
    # (131-190) are named nowhere in the C++: only a GM's .event start runs them.
    started = {int(v) for v in re.findall(r'GAME_EVENT_\w+\s*=\s*(\d+)', (ac / 'src/server/game/World/WorldState.h').read_text())}
    # P15 the Sunwell gate phases past the first (GAME_EVENT_SWP_GATES_PHASE_1..3): WorldState starts them only in
    # HandleSunwellGateTransition, which AddSunwellGateProgress reaches from npc_suns_reach_reclamation's reward of the gate
    # quests (WorldStateSunwellGateQuests: Agamath / Rohendor / Archonisus) and the GM's .worldstate command alone. When
    # disables.sql disables every gate quest (DISABLE_TYPE_QUEST, sourceType 1), no reward ever arrives and the gates stay
    # closed: GAME_EVENT_SWP_GATES_PHASE_0 runs for good and the others never start on their own.
    world_state_cpp = (ac / 'src/server/game/World/WorldState.cpp').read_text()
    gate_enum = re.search(r'enum WorldStateSunwellGateQuests\s*\{(.*?)\};', world_state_cpp, re.S)
    gate_quests = {int(v) for v in re.findall(r'QUEST_\w+_GATE\s*=\s*(\d+)', gate_enum.group(1))} if gate_enum else set()
    disabled_quests = {r['entry'] for r in sql_rows(world / 'disables.sql', 'disables') if r['sourcetype'] == 1}
    gate_events = {int(v) for v in re.findall(r'GAME_EVENT_SWP_GATES_PHASE_[123]\s*=\s*(\d+)', (ac / 'src/server/game/World/WorldState.h').read_text())}
    gates_closed = bool(gate_quests) and gate_quests <= disabled_quests
    out, reasons = {}, {}
    for g in events:
        e = g['evententry']
        if e in dead:
            reasons[e] = 'never started by AzerothCore itself'
        elif g['holiday'] and not g['holidaystage'] and not g['start_time']:
            reasons[e] = 'holiday without stage or start time'
        elif (g['description'] or '').startswith('Arena Season') and e != seasons.get(current):
            reasons[e] = 'arena season other than the current one'
        elif g['world_event'] == 5 and e not in started:
            reasons[e] = 'internal event no code starts'
        elif gates_closed and e in gate_events:
            reasons[e] = 'Sunwell gate phase whose gate quests AzerothCore disables'  # P15
        elif e in WINTERGRASP_DEFENCES:
            reasons[e] = 'Wintergrasp battlefield'
        else:
            out[e] = g
    return out, reasons


def realm_events():
    data = json.loads(CONTENT.read_text())
    return {e['id'] - EVENT_ID_BASE for e in data.get('worldEvents', []) if e['id'] > EVENT_ID_BASE} | set(data.get('forcedEvents', []))


def event_spawn_rows():
    data = (CATALOG / 'eventspawns.idx').read_bytes()
    magic, count, width = struct.unpack_from('<8sII', data)
    return {struct.unpack_from('<II', data, 16 + i * width) for i in range(count)}


def generated_rows(name):
    path = INC / name
    out = set()
    if not path.exists():
        return out
    for line in path.read_text().splitlines():
        if not line.startswith('{'):
            continue
        v = [x.strip().rstrip('uf') for x in line[1:line.index('}')].split(',')]
        try:
            out.add((int(v[0]), int(v[1]), int(v[3])))
        except ValueError:
            continue
    return out


# 4.1796 holiday scripts the quest catalog carries as item-use records (patch_quest_catalog.py), which the C++ word scan
# does not see, each checked against its record: script -> where it is carried.
QUEST_CATALOG_SCRIPTS = {
    'spell_catch_the_wild_wolpertinger': 'patch_quest_catalog.SCRIPTED_TARGET_CREATES[41621] (4.1557)',
    'spell_brewfest_toss_mug': 'patch_quest_catalog.SCRIPTED_ITEM_RECORDS[42436] (4.1754; NOT kept there: the line check)',
    # Its only hook casts Remove Torches (46074) at the aura's removal: a DUMMY at the unit no script handles.
    'spell_torch_tossing_training': 'patch_quest_catalog.TORCH_TRAINING_SOURCES (4.1434: the removal casts nothing that acts)',
}


def ported_names():
    """Script names the realm ports: creature_ports.json's ports, area triggers and instances, npc_spell_scripts.py's
    tables, QUEST_CATALOG_SCRIPTS, and every name the runtime's C++ (include/game, src/game) mentions."""
    ports = json.loads((HERE / 'creature_ports.json').read_text())
    names = {p.get('script') for key in ('ports', 'areaTriggers', 'instances') for p in ports.get(key, [])}
    names |= set(QUEST_CATALOG_SCRIPTS)
    import npc_spell_scripts as nss
    for value in vars(nss).values():
        if isinstance(value, dict):
            names |= {k for k in value if isinstance(k, str)}
    text = '\n'.join(p.read_text(errors='replace') for d in (INC, ROOT / 'src/game') for p in d.iterdir()
                     if p.suffix in ('.hpp', '.inc', '.cpp', '.h'))
    return names, set(re.findall(r'\b[a-z][a-z0-9_]{5,}\b', text))


CARRIED_VERDICTS = ('implemented', 'questCatalog', 'inert')

# 4.1810 event objects whose script needs what the realm cannot know - reported as blocked (still missing, not counted).
BLOCKED_OBJECT_SCRIPTS = {}
# 4.1863 event objects whose script reads the object's zone / area: the realm now asks the client's own map data at runtime
# (include/game/local_map_area.hpp). They count as carried once placed, tagged 'runtimeMapData': evaluated at runtime, not
# verified here - without the player's archives the lookup answers unknown and the object stays silent.
AREA_GRID = None  # 4.1872 build_area_grid.AreaGrid when --area-grid is given
RUNTIME_MAP_DATA_SCRIPTS = {
    'go_bells': "GetZoneId / GetAreaId pick the bell sound - the runtime map data (holidayBellTick)",
    'go_brewfest_music': "GetAreaId picks the dwarf or goblin tracks - the runtime map data (brewfestMusicTrack)",
}


_INERT_TRIGGER_CACHE = {}


def inert_trigger(spawn, template, ac: Path, world: Path):
    """4.1810 an invisible trigger creature (flags_extra CREATURE_FLAG_EXTRA_TRIGGER) that does nothing in AzerothCore: no
    AIName or ScriptName, its entry named by no smart_scripts or conditions row and no C++ script, and no aura from
    creature_template_addon / creature_addon - the realm leaving it out changes nothing (the Midsummer Bonfire Faction
    Bunnies, the Sunwell Daily Bunnies x 0.01)."""
    entry = template['entry']
    if template['ainame'] or template['scriptname'] or spawn.get('scriptname'):
        return False
    if entry not in _INERT_TRIGGER_CACHE:
        if 'smart' not in _INERT_TRIGGER_CACHE:
            import subprocess
            words = collections.Counter()
            for r in sql_rows(world / 'smart_scripts.sql', 'smart_scripts'):
                words.update({r['entryorguid'], r['target_param1'], r['target_param2'], r['target_param3'], r['event_param1'],
                              r['event_param2'], r['action_param1'], r['action_param2'], r['action_param3']})
            for r in sql_rows(world / 'conditions.sql', 'conditions'):
                words.update({r['sourceentry'], r['sourcegroup'], r['conditionvalue1'], r['conditionvalue2'], r['conditionvalue3']})
            _INERT_TRIGGER_CACHE['smart'] = words
            _INERT_TRIGGER_CACHE['auras'] = {r['entry'] for r in sql_rows(world / 'creature_template_addon.sql', 'creature_template_addon')
                                             if (r.get('auras') or '').strip()}
            _INERT_TRIGGER_CACHE['spawnAuras'] = {r['guid'] for r in sql_rows(world / 'creature_addon.sql', 'creature_addon')
                                                  if (r.get('auras') or '').strip()}
            _INERT_TRIGGER_CACHE['grep'] = subprocess
        cache = _INERT_TRIGGER_CACHE
        found = cache['grep'].run(['grep', '-rlqw', str(entry), str(ac / 'src/server')], capture_output=True).returncode == 0
        cache[entry] = not found and entry not in cache['smart'] and entry not in cache['auras']
    return _INERT_TRIGGER_CACHE[entry] and spawn['guid'] not in _INERT_TRIGGER_CACHE['spawnAuras']


def catalog_focus_places():
    """4.1810 (map, x, y, z) of every spell focus place the catalog's records carry ('focus' lists)."""
    places = set()

    def walk(value):
        if isinstance(value, dict):
            for k, v in value.items():
                if k == 'focus' and isinstance(v, list):
                    places.update((p['mapId'], p['x'], p['y'], p['z']) for p in v if isinstance(p, dict))
                else:
                    walk(v)
        elif isinstance(value, list):
            for v in value:
                walk(v)
    for name in ('items.pack', 'quests.pack', 'qobjects.pack', 'npcs.pack'):
        if (CATALOG / name).exists():
            walk(list(read_pack(CATALOG / name).values()))
    return places


def admitted_port_scripts():
    """4.1800 script -> its port keys in creature_ports.json, and the keys the generator admitted."""
    ports = json.loads((HERE / 'creature_ports.json').read_text())
    by_script = collections.defaultdict(set)
    for key in ('ports', 'areaTriggers', 'instances'):
        for p in ports.get(key, []):
            by_script[p.get('script')].add((key, p.get('entry') or p.get('trigger') or p.get('map') or p.get('id')))
    report = json.loads((DOCS / 'NPC_SPELL_PROFILE_REPORT.json').read_text()).get('creaturePorts', {})
    admitted = {('ports', e) for e in report.get('admitted', [])} | {('areaTriggers', t) for t in report.get('areaTriggers', [])} | \
               {('instances', i) for i in report.get('instances', [])}
    return by_script, admitted


def evidence_holds(evidence, port_scripts, admitted):
    """4.1800 'port:<script>' needs an admitted port of that script; '<path>::<needle>' needs the file to hold the needle."""
    if evidence.startswith('port:'):
        keys = port_scripts.get(evidence[5:], set())
        return (bool(keys & admitted), 'no admitted port') if keys else (False, 'no port in creature_ports.json')
    path, _, needle = evidence.partition('::')
    f = ROOT / path
    if not path or not needle or not f.exists():
        return False, 'no evidence file'
    return (needle in f.read_text(errors='replace'), 'needle not in ' + path)


def census(ac: Path):
    world = PinnedWorld(ac, prefetch=['conditions', 'creature', 'creature_addon', 'creature_template', 'creature_template_addon', 'creature_template_model', 'disables', 'game_event', 'game_event_arena_seasons', 'game_event_creature', 'game_event_gameobject', 'game_event_seasonal_questrelation', 'gameobject', 'gameobject_template', 'pool_creature', 'pool_gameobject', 'smart_scripts'])  # 4.1900 was the base dumps
    live, dropped = live_events(world, ac)
    realm = realm_events()
    classes = {}

    # schedules
    classes['schedules'] = {'ac': len(live), 'carried': len(set(live) & realm),
                            'missing': {str(e): live[e]['description'] for e in sorted(set(live) - realm)},
                            'notLive': {str(e): reason for e, reason in sorted(dropped.items())}}

    manifest = json.loads((CATALOG / 'manifest.json').read_text())
    maps = {m['id'] for m in manifest['maps']}
    instance_maps = {m['id'] for m in manifest['maps'] if m.get('instanceMap')}

    # creature spawns
    creatures = {r['guid']: r for r in sql_rows(world / 'creature.sql', 'creature')}
    templates = {r['entry']: r for r in sql_rows(world / 'creature_template.sql', 'creature_template')}
    models = {r['creatureid'] for r in sql_rows(world / 'creature_template_model.sql', 'creature_template_model') if r['creaturedisplayid']}
    pool_first, pool = {}, {}
    for r in sorted(sql_rows(world / 'pool_creature.sql', 'pool_creature'), key=lambda r: r['guid']):
        pool_first.setdefault(r['pool_entry'], r['guid'])
        pool[r['guid']] = r['pool_entry']
    gates = event_spawn_rows()
    membership = sql_rows(world / 'game_event_creature.sql', 'game_event_creature')
    total = carried = 0
    missing = collections.Counter()
    absent_total = absent_carried = 0
    absent_missing = collections.Counter()
    spawned_entries = collections.defaultdict(set)
    inert_triggers = collections.Counter()  # 4.1810
    for m in membership:
        event = abs(m['evententry'])
        r = creatures.get(m['guid'])
        if event not in live or not r or r['map'] not in maps or not r['spawnmask'] & 1 or not r['phasemask'] & 1:
            continue
        t = templates.get(r['id1'])
        if not t or r['id1'] not in models:
            continue
        if m['evententry'] < 0:
            absent_total += 1
            if (m['guid'], event | ABSENCE_BIT) in gates:
                absent_carried += 1
            else:
                absent_missing['%d %s' % (event, live[event]['description'][:40])] += 1
            continue
        if r['guid'] in pool and pool_first.get(pool[r['guid']]) != r['guid']:
            continue
        spawned_entries[event].add(r['id1'])
        total += 1
        if (m['guid'], event) in gates:
            carried += 1
        elif t['flags_extra'] & 128 and inert_trigger(r, t, ac, world):
            carried += 1  # 4.1810
            inert_triggers[r['id1']] += 1
        else:
            reason = 'critter' if t['type'] == 8 else 'trigger' if t['flags_extra'] & 128 else 'other'
            missing['%s: %d %s' % (reason, r['id1'], t['name'][:40])] += 1
    classes['creatureSpawns'] = {'ac': total, 'carried': carried, 'missing': dict(missing.most_common(40)),
                                 'inertTriggers': {str(e): n for e, n in sorted(inert_triggers.items())}}
    classes['creatureAbsences'] = {'ac': absent_total, 'carried': absent_carried, 'missing': dict(absent_missing)}

    # gameobject spawns
    objects = {r['guid']: r for r in sql_rows(world / 'gameobject.sql', 'gameobject')}
    gtemplates = {r['entry']: r for r in sql_rows(world / 'gameobject_template.sql', 'gameobject_template')}
    placed = {}
    for record in read_pack(CATALOG / 'qobjects.pack').values():
        if record['id'] & QUEST_OBJECT_ID_BIT:
            placed[record['id'] & ~QUEST_OBJECT_ID_BIT] = {record.get('event', 0), *record.get('events', ())}
    # 4.1817 and the open-world script objects of one event (iobjects.pack 'world' + 'event': patch_instance_catalog's
    # event_gossip_objects - the Midsummer Ice Stones, the Wickerman Ember).
    if (CATALOG / 'iobjects.pack').exists():
        for record in read_pack(CATALOG / 'iobjects.pack').values():
            if record.get('world') and record.get('event'):
                placed.setdefault(record['id'] & ~INSTANCE_OBJECT_ID_BIT, set()).add(record['event'])
    # the fishing holes stand in their own table (generate_fishing_holes.py: guid first, the event last)
    for line in (INC / 'local_fishing_holes_generated.inc').read_text().split('#endif')[0].splitlines():
        if line.startswith('{'):
            v = [x.strip().rstrip('uf') for x in line[1:line.index('}')].split(',')]
            placed.setdefault(int(v[0]), {int(v[-1])})
    total = carried = 0
    missing = collections.Counter()
    # 4.1810 a pooled event object: PoolGroup spawns max_limit members of its pool, chosen at random, so no member guid is
    # certain - a pool counts its kept number (max_limit of its eligible members) against the realm's placed members of it
    # (as phase_census.py, 4.1797). The Noblegarden eggs' pools keep 20 of their 23-25 members.
    from patch_quest_catalog import _object_pool_limits  # lazily: the quest pipeline imports this module's neighbours
    limits = _object_pool_limits()
    pool_of = {r['guid']: r['pool_entry'] for r in sql_rows(world / 'pool_gameobject.sql', 'pool_gameobject')}
    pools = collections.defaultdict(lambda: [0, 0, None])  # pool -> [eligible members, placed members, missing key]
    # 4.1810 an invisible SPELL_FOCUS (no display, AI or script: the Midsummer Bonfire Spell Focus) does nothing but stand for
    # Spell::CheckCast's RequiresSpellFocus - the realm keeps a focus as its places in the catalog's use records ('focus'), so
    # such a spawn counts where its place is one of them.
    focus_places = catalog_focus_places()
    blocked = {}
    runtime_map = {}  # 4.1863
    verified_map = {}  # 4.1872
    script_spawns, script_verified = collections.Counter(), collections.Counter()
    for m in sql_rows(world / 'game_event_gameobject.sql', 'game_event_gameobject'):
        event = m['evententry']
        r = objects.get(m['guid'])
        if event <= 0 or event not in live or not r or r['map'] not in maps or r['map'] in instance_maps or \
                not r['spawnmask'] & 1 or not r['phasemask'] & 1 or r['id'] not in gtemplates:
            continue
        spawned_entries[event].add(-r['id'])
        t = gtemplates[r['id']]
        key = 'type %d: %d %s' % (t['type'], r['id'], t['name'][:40])
        here = event in placed.get(m["guid"], ())
        if not here and t['type'] == 8 and not t['displayid'] and not t['ainame'] and not t['scriptname'] and \
                (r['map'], round(r['position_x'], 3), round(r['position_y'], 3), round(r['position_z'], 3)) in focus_places:
            here = True
        if not here and t['scriptname'] in BLOCKED_OBJECT_SCRIPTS:
            blocked[key] = BLOCKED_OBJECT_SCRIPTS[t['scriptname']]
        if here and t['scriptname'] in RUNTIME_MAP_DATA_SCRIPTS:
            script_spawns[t['scriptname']] += 1
            # 4.1872 with the area grid (--area-grid): the extracted maps answer the spawn's area and zone here - verified
            # (GetAreaId without the vmap WMO override); without it, or where the maps do not cover the spot, runtime only.
            area = AREA_GRID.area(r['map'], r['position_x'], r['position_y']) if AREA_GRID is not None else None
            if area:
                script_verified[t['scriptname']] += 1
                verified_map.setdefault(key, []).append('area %d zone %d' % (area, AREA_GRID.zone(r['map'], r['position_x'], r['position_y'])))
            else:
                runtime_map[key] = RUNTIME_MAP_DATA_SCRIPTS[t['scriptname']]
        if m['guid'] in pool_of:
            entry = pools[pool_of[m['guid']]]
            entry[0] += 1
            entry[1] += here
            entry[2] = key
            continue
        total += 1
        if here:
            carried += 1
        else:
            missing[key] += 1
    for pool, (members, placed_members, key) in pools.items():
        kept = min(members, limits[pool])
        total += kept
        carried += min(placed_members, kept)
        if placed_members < kept:
            missing[key] += kept - placed_members
    classes['objectSpawns'] = {'ac': total, 'carried': carried, 'missing': dict(missing.most_common(40)),
                               'blocked': blocked, 'runtimeMapData': runtime_map}
    # 4.1872 a runtime-map script whose every placed spawn the extracted maps answer
    grid_verified_scripts = {n for n, k in script_spawns.items() if script_verified[n] == k}
    if AREA_GRID is not None:
        classes['objectSpawns']['verifiedMapData'] = {k: sorted(set(v)) for k, v in verified_map.items()}

    # seasonal quests
    blocked = {int(q) for q in json.loads((DOCS / 'QUEST_AC_BLOCKED_REPORT.json').read_text())['acBlocked']}
    quest_events = collections.defaultdict(set)
    for r in sql_rows(world / 'game_event_seasonal_questrelation.sql', 'game_event_seasonal_questrelation'):
        quest_events[r['questid']].add(r['evententry'])
    for table in ('game_event_creature_quest', 'game_event_gameobject_quest'):
        for r in sql_rows(world / (table + '.sql'), table):
            quest_events[r['quest']].add(r['evententry'])
    catalog_quests = set(read_pack(CATALOG / 'quests.pack'))
    live_quests = sorted(q for q, es in quest_events.items() if es & set(live) and q not in blocked)
    missing_quests = [q for q in live_quests if q not in catalog_quests]
    classes['seasonalQuests'] = {'ac': len(live_quests), 'carried': len(live_quests) - len(missing_quests),
                                 'missing': missing_quests}

    # holiday scripts
    names, cpp_words = ported_names()
    scripts = {}
    for path in sorted((ac / 'src/server/scripts/Events').rglob('*.cpp')):
        text = path.read_text(errors='replace')
        for m in re.finditer(r'Register\w*\(\s*([a-z_0-9]+)\s*(?:,\s*"([a-z_0-9]+)")?[^;]*\);|new\s+([a-z_0-9]+)\(\);', text):
            name = m.group(2) or m.group(1) or m.group(3)
            if m.group(0).startswith('RegisterSpellAndAuraScriptPair'):
                name = m.group(1)
            scripts.setdefault(name, path.name)
    for event, entries in spawned_entries.items():
        for e in entries:
            t = templates.get(e) if e > 0 else gtemplates.get(-e)
            name = (t or {}).get('scriptname') or ''
            if name:
                scripts.setdefault(name, 'ScriptName of %s %d (event %d)' % ('creature' if e > 0 else 'gameobject', abs(e), event))
    # 4.1800 strict: a script counts only with a verdict in holiday_script_verdicts.json whose evidence checks out
    # (an implementation, a quest-catalog record, or a justification that AC's script does nothing the realm needs).
    # The old word match is kept as 'wordMatch' for comparison; it is not counted.
    verdicts = json.loads((HERE / 'holiday_script_verdicts.json').read_text())
    port_scripts, admitted = admitted_port_scripts()
    script_rows = []
    for n, src in sorted(scripts.items()):
        v = verdicts.get(n, {})
        verdict = v.get('verdict', 'missing')
        ok, why = evidence_holds(v.get('evidence', ''), port_scripts, admitted) if verdict in CARRIED_VERDICTS else (False, '')
        if verdict in CARRIED_VERDICTS and not ok:
            verdict, why = 'missing', 'evidence does not hold: ' + why
        script_rows.append({'script': n, 'source': src, 'verdict': verdict, 'evidence': v.get('evidence', ''),
                            'note': v.get('note', '') or why, 'wordMatch': n in names or n in cpp_words,
                            'runtimeMapData': bool(v.get('runtimeMapData'))})  # 4.1863 evaluated at runtime
    classes['holidayScripts'] = {'ac': len(script_rows), 'carried': sum(1 for s in script_rows if s['verdict'] in CARRIED_VERDICTS),
                                 'wordMatchCarried': sum(1 for s in script_rows if s['wordMatch']),
                                 'runtimeMapData': [s['script'] for s in script_rows if s['runtimeMapData'] and s['verdict'] in CARRIED_VERDICTS
                                                    and not (AREA_GRID is not None and s['script'] in grid_verified_scripts)],
                                 **({'verifiedMapData': sorted(n for n in grid_verified_scripts)} if AREA_GRID is not None else {}),
                                 'missing': [s['script'] + ' (' + s['source'] + ')' + (': ' + s['note'] if s['note'] else '')
                                             for s in script_rows if s['verdict'] not in CARRIED_VERDICTS],
                                 'verdicts': script_rows}

    # SmartAI GAME_EVENT_START / _END rows
    smart = sql_rows(world / 'smart_scripts.sql', 'smart_scripts')
    installed = set()
    for name in ('local_npc_spell_profiles_generated.inc', 'local_npc_spell_lists_generated.inc', 'local_go_smart_profiles_generated.inc',
                 'local_go_smart_lists_generated.inc', 'local_go_smart_dynamic_profiles_generated.inc', 'local_go_smart_dynamic_lists_generated.inc'):
        installed |= {(o, row) for o, row, ev in generated_rows(name) if ev in (EV_GAME_EVENT_START, EV_GAME_EVENT_END)}
    rows = [r for r in smart if r['event_type'] in (EV_GAME_EVENT_START, EV_GAME_EVENT_END) and r['event_param1'] in live]
    missing = collections.Counter()
    done = 0
    for r in rows:
        if (r['entryorguid'], r['id']) in installed:
            done += 1
        else:
            missing['%d/%d %s' % (r['source_type'], r['entryorguid'], r['comment'][:48])] += 1
    classes['eventSmartRows'] = {'ac': len(rows), 'carried': done, 'missing': dict(missing)}

    for c in classes.values():
        c['share'] = round(100.0 * c['carried'] / c['ac'], 2) if c['ac'] else 100.0
    share = round(sum(c['share'] for c in classes.values()) / len(classes), 2)
    return {'azerothcore': '4e80596', 'liveEvents': len(live), 'classes': classes, 'share': share}


def main():
    global AREA_GRID
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--azerothcore', type=Path, required=True)
    p.add_argument('--report', type=Path, default=DOCS / 'WORLD_EVENT_CENSUS_REPORT.json')
    p.add_argument('--area-grid', type=Path, help='4.1872 area grid from build_area_grid.py (AzerothCore maps/*.map)')
    p.add_argument('--dbc', type=Path, default=Path('Data/dbc'))
    args = p.parse_args()
    if args.area_grid:
        from build_area_grid import AreaGrid
        AREA_GRID = AreaGrid.load(args.area_grid, args.dbc)
    report = census(args.azerothcore)
    args.report.write_text(json.dumps(report, indent=2, sort_keys=True, ensure_ascii=False) + '\n')
    print(json.dumps({k: (v['carried'], v['ac'], v['share']) for k, v in report['classes'].items()}), 'share', report['share'])


if __name__ == '__main__':
    main()
