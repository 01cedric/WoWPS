#!/usr/bin/env python3
"""4.1791 package 14's phasing share, measured against AzerothCore 4e80596.

The completion plan weighs package 14 as 0.8 x SmartAI owners + 0.2 x phasing/vehicles. Until 4.1791 the
phasing half was a hand estimate ("≈ 96 %"). This tool counts every class of phase source AzerothCore has and
what the realm carries of it, from the generated tables and catalog packs on one side and the pinned AzerothCore
checkout (db_world base dumps, C++ scripts, client Spell.dbc) on the other. The share is the plain mean of the
classes, as instance_systems_census.py does for package 16.

Classes (each: carried / AzerothCore):
- spellAreaRows: the spell_area rows of the spells with a SPELL_AURA_PHASE (261) effect (the character's phase
  by zone, area, quest status, race, gender, aura) vs. the rows phaseareas.idx carries.
- creatureSpawns: the creature spawns without the baseline phase bit that the spawn rules place (a catalog map,
  normal difficulty, no positive game event, the first max_limit members of a pool) vs. the ones the catalog
  places (PHASE_CATALOG_REPORT.json's measure, written by patch_phase_catalog.py).
- objectSpawns: the gameobject spawns without the baseline phase bit (same spawn rules) of the templates the
  realm places anywhere (qobjects / iobjects) vs. the ones placed with their own phase mask.
- smartPhaseRows: smart_scripts rows of SMART_ACTION_SET_INGAME_PHASE_MASK (44) of every source (creature,
  gameobject, timed action list) vs. the rows the generated SmartAI tables install. 4.1793: an object's own
  GameObject::SetPhaseMask is carried in its shared state (LocalInstanceObjectState::phaseMask), so the object rows
  count once their script is installed; `bySource` splits the class by smart_scripts.source_type.
  P15 a row a hand port carries instead of the generated tables (PORT_CARRIED_PHASE_ROWS: the port file must hold the
  needle and the row's mask must be the one the port sets) counts as carried, listed under `portCarried`; a row no
  sender reaches at the pin (UNREACHABLE_PHASE_ROWS) stays in the class uncarried, listed under `unreachable` with
  its reason, and `reachableShare` leaves those out.
- phaseSpellUses: the data references to a phase spell outside spell_area (a quest's reward or start spell, an
  item's spell, a SmartAI cast) vs. those whose spell the realm decodes as a character phase aura
  (patch_phase_catalog.player_phase_aura) and whose quest, item or row the realm carries. P15 a use nothing reaches at
  the pin (UNREACHABLE_PHASE_USES) stays uncarried with its reason (`unreachable`); `reachableShare` leaves it out.
- scriptPhaseCalls: the open-world C++ scripts (zone_*.cpp) that call SetPhaseMask vs. the ones ported
  (creature_ports.json).

Usage: phase_census.py <client dbc directory> --azerothcore <checkout> [--report tools/tests/fixtures/PHASE_CENSUS_REPORT.json]
"""
from __future__ import annotations
import argparse, collections, json, re, struct, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows as _sql_rows  # noqa: E402
from patch_phase_catalog import player_phase_aura  # noqa: E402
from patch_reputation_catalog import read_pack  # noqa: E402
from build_updated_source_archives import PinnedWorld  # 4.1900 the AzerothCore side as the pinned database (updates applied)

CATALOG = ROOT / 'assets/local_realm/catalog'
INC = ROOT / 'include/game'
DOCS = ROOT / 'tools/tests/fixtures'
EFFECT_APPLY_AURA, AURA_PHASE = 6, 261
AC_SET_INGAME_PHASE_MASK = 44
CAST_ACTIONS = (11, 85, 86, 134)
QUEST_OBJECT_ID_BIT = 1 << 30  # patch_quest_catalog: a placed spawn's object id

# P15 the SET_INGAME_PHASE_MASK rows a hand port carries: (source_type, owner) -> (file, needle, mask the port sets).
PORT_CARRIED_PHASE_ROWS = {
    # the Ruby Sanctum's Twilight Portals: summoned by the PortHalion / PortHalionController ports, rsh::portalPhase sets the
    # phase their OnUpdate row would (1 the material entries, 32 the twilight exit)
    (1, 202794): ('include/game/local_boss_ports_p16k.inc', 'o->phaseMask=o->entry==kPortalExit?kPhaseTwilight:kPhaseMaterial;', 1),
    (1, 202795): ('include/game/local_boss_ports_p16k.inc', 'o->phaseMask=o->entry==kPortalExit?kPhaseTwilight:kPhaseMaterial;', 1),
    (1, 202796): ('include/game/local_boss_ports_p16k.inc', 'o->phaseMask=o->entry==kPortalExit?kPhaseTwilight:kPhaseMaterial;', 32),
}
# P15 the phase spell uses nothing reaches at the pin: source -> reason.
UNREACHABLE_PHASE_USES = {
    'smart 9/2690200/4': "Essence of Warlord Jin'arrak's timed list 2690200 (On The Other Side 61611): no SmartAI row, C++ script "
                         "or spell starts the list (its own five rows are the only mention of 2690200)",
}
# P15 the SET_INGAME_PHASE_MASK rows nothing reaches at the pin (no SmartAI row, C++ script or spell sends their event).
UNREACHABLE_PHASE_ROWS = {
    (1, 184798): 'Bundle of Bloodthistle: summoned by spell 37062 only, no SmartAI row or C++ script sets its data 3 3',
    (1, 191124): 'Convocation Summoning Circle: no SmartAI row or C++ script sets its data (the Prophet of Akali reaches 191123)',
}


def sql_rows(path, table):
    return list(_sql_rows(path, table))


def spell_rows(dbc: Path):
    data = (dbc / 'Spell.dbc').read_bytes()
    magic, count, fields, size, _strings = struct.unpack_from('<4s4I', data)
    assert magic == b'WDBC'
    return {r[0]: r for r in (struct.unpack_from('<%dI' % fields, data, 20 + i * size) for i in range(count))}


def generated_rows(name):
    """(owner, row, action) of the rows of a generated SmartAI table (owner,row,entry,event,p1..p6,chance,flags,
    phaseMask,link,action,...)."""
    path = INC / name
    out = set()
    if not path.exists():
        return out
    for line in path.read_text().splitlines():
        if not line.startswith('{'):
            continue
        v = [x.strip().rstrip('uf') for x in line[1:line.index('}')].split(',')]
        try:
            out.add((int(v[0]), int(v[1]), int(v[14])))
        except ValueError:
            continue
    return out


def pool_spawns(pool_rows, event_guids, limits):
    """The guids beyond a pool's max_limit (PoolMgr keeps only that many spawned; the first members by guid)."""
    members = collections.defaultdict(list)
    for r in sorted(pool_rows, key=lambda r: r['guid']):
        if r['guid'] not in event_guids:
            members[r['pool_entry']].append(r['guid'])
    return {guid for pool, guids in members.items() for guid in guids[limits[pool]:]}


def census(dbc: Path, ac: Path):
    world = PinnedWorld(ac, prefetch=['game_event_gameobject', 'gameobject', 'gameobject_template', 'item_template', 'pool_gameobject', 'quest_template', 'quest_template_addon', 'smart_scripts', 'spell_area'])  # 4.1900 was the base dumps
    spells = spell_rows(dbc)
    phase = {s: r for s, r in spells.items() if any(r[71 + k] == EFFECT_APPLY_AURA and r[95 + k] == AURA_PHASE for k in range(3))}
    classes = {}

    # spell_area
    area = sql_rows(world / 'spell_area.sql', 'spell_area')
    data = (CATALOG / 'phaseareas.idx').read_bytes()
    carried_areas = struct.unpack_from('<8sII', data)[1]
    classes['spellAreaRows'] = {'ac': sum(1 for r in area if r['spell'] in phase), 'carried': carried_areas}

    # creature spawns (patch_phase_catalog's measure)
    report = json.loads((DOCS / 'PHASE_CATALOG_REPORT.json').read_text())['measure']
    classes['creatureSpawns'] = {'ac': report['acPhasedSpawns'], 'carried': report['acPhasedSpawnsPlaced']}

    # gameobject spawns
    manifest = json.loads((CATALOG / 'manifest.json').read_text())
    maps = {m['id'] for m in manifest['maps']}
    placed, by_guid, entries = {}, {}, set()
    for name in ('qobjects.pack', 'iobjects.pack'):
        for record in read_pack(CATALOG / name).values():
            if name == 'qobjects.pack' and record['id'] & QUEST_OBJECT_ID_BIT:
                by_guid[record['id'] & ~QUEST_OBJECT_ID_BIT] = record  # a quest object's id is the spawn guid
            else:
                placed.setdefault((record['entry'], record['mapId'], round(record['x']), round(record['y'])), record)
            entries.add(record['entry'])
    events = {r['guid'] for r in sql_rows(world / 'game_event_gameobject.sql', 'game_event_gameobject') if r['evententry'] > 0}
    from patch_quest_catalog import _object_pool_limits  # lazily: the quest pipeline imports the phase patcher
    beyond = pool_spawns(sql_rows(world / 'pool_gameobject.sql', 'pool_gameobject'), events, _object_pool_limits())
    templates = {r['entry']: r for r in sql_rows(world / 'gameobject_template.sql', 'gameobject_template')}
    # 4.1797 the Runeforges (spell focus 1552) are carried as the runtime's focus table (local_runeforging.hpp's
    # kLocalRuneforgeSpawns: map, position, phaseMask), not as placed records.
    runeforges = [(int(m), float(x), float(y), int(eval(mask))) for m, x, y, mask in re.findall(
        r'\{(\d+), (-?[\d.]+)f, (-?[\d.]+)f, -?[\d.]+f, [\d.]+f, ([\d |]+)\}', (INC / 'local_runeforging.hpp').read_text())]
    pool_of = {r['guid']: r['pool_entry'] for r in sql_rows(world / 'pool_gameobject.sql', 'pool_gameobject') if r['guid'] not in events}
    total = carried = 0
    missing = collections.Counter()
    pools = collections.defaultdict(lambda: [0, 0, None])  # pool -> [eligible members, placed members, a name]
    for r in sql_rows(world / 'gameobject.sql', 'gameobject'):
        if not r['phasemask'] or r['phasemask'] & 1 or not r['spawnmask'] & 1 or r['map'] not in maps or \
                r['guid'] in events or r['id'] not in entries:
            continue
        record = by_guid.get(r['guid']) or placed.get((r['id'], r['map'], round(r['position_x']), round(r['position_y'])))
        ok = record is not None and record.get('phaseMask', 1) & r['phasemask']
        if not ok and (templates.get(r['id']) or {}).get('type') == 8 and (templates.get(r['id']) or {}).get('data0') == 1552:
            ok = any(m == r['map'] and abs(x - r['position_x']) < 2 and abs(y - r['position_y']) < 2 and mask & r['phasemask']
                     for m, x, y, mask in runeforges)
        if r['guid'] in pool_of:
            # 4.1797 PoolGroup spawns max_limit members of a pool, chosen at random: no member guid is certain, so a
            # pool counts its kept number (max_limit of its members) against the realm's placed members of it.
            entry = pools[pool_of[r['guid']]]
            entry[0] += 1
            entry[1] += 1 if ok else 0
            entry[2] = '%d %s' % (r['id'], (templates.get(r['id']) or {}).get('name', ''))
            continue
        if r['guid'] in beyond:
            continue
        total += 1
        if ok:
            carried += 1
        else:
            missing['%d %s' % (r['id'], (templates.get(r['id']) or {}).get('name', ''))] += 1
    limits = _object_pool_limits()
    for pool, (members, placed_members, name) in pools.items():
        kept = min(members, limits[pool])
        total += kept
        carried += min(kept, placed_members)
        if placed_members < kept:
            missing[name] += kept - placed_members
    classes['objectSpawns'] = {'ac': total, 'carried': carried, 'missing': dict(missing.most_common(20))}

    # SmartAI SET_INGAME_PHASE_MASK rows
    smart = sql_rows(world / 'smart_scripts.sql', 'smart_scripts')
    installed = set()
    for name in ('local_npc_spell_profiles_generated.inc', 'local_npc_spell_lists_generated.inc', 'local_go_smart_profiles_generated.inc',
                 'local_go_smart_lists_generated.inc', 'local_go_smart_dynamic_profiles_generated.inc', 'local_go_smart_dynamic_lists_generated.inc'):
        installed |= {(o, row) for o, row, action in generated_rows(name) if action == AC_SET_INGAME_PHASE_MASK}
    rows44 = [r for r in smart if r['action_type'] == AC_SET_INGAME_PHASE_MASK]
    done, missing = 0, collections.Counter()
    port_carried, unreachable = [], []
    by_source = collections.defaultdict(lambda: {'ac': 0, 'carried': 0})
    source_names = {0: 'creature', 1: 'gameobject', 9: 'timedList'}
    for r in rows44:
        owner = r['entryorguid']  # a creature or object entry (a guid script: -guid), a timed list's id - the tables' owner key
        source = by_source[source_names.get(r['source_type'], str(r['source_type']))]
        source['ac'] += 1
        port = PORT_CARRIED_PHASE_ROWS.get((r['source_type'], owner))
        if (owner, r['id']) in installed:
            done += 1
            source['carried'] += 1
        elif port and port[1] in (ROOT / port[0]).read_text(errors='replace') and port[2] == r['action_param1']:
            done += 1
            source['carried'] += 1
            port_carried.append('%d/%d/%d %s' % (r['source_type'], owner, r['id'], port[0]))
        else:
            missing['%d/%d %s' % (r['source_type'], owner, r['comment'][:48])] += 1
            if (r['source_type'], owner) in UNREACHABLE_PHASE_ROWS:
                unreachable.append('%d/%d/%d %s' % (r['source_type'], owner, r['id'], UNREACHABLE_PHASE_ROWS[(r['source_type'], owner)]))
    reachable = len(rows44) - len(unreachable)
    classes['smartPhaseRows'] = {'ac': len(rows44), 'carried': done, 'missing': dict(missing), 'bySource': dict(by_source),
                                 'portCarried': port_carried, 'unreachable': unreachable,
                                 'reachableShare': round(100.0 * done / reachable, 2) if reachable else 100.0}

    # phase spell uses outside spell_area
    quests = set(read_pack(CATALOG / 'quests.pack'))
    items = set(read_pack(CATALOG / 'items.pack'))
    cast_rows = set()
    for name in ('local_npc_spell_profiles_generated.inc', 'local_npc_spell_lists_generated.inc', 'local_go_smart_profiles_generated.inc',
                 'local_go_smart_lists_generated.inc'):
        cast_rows |= {(o, row) for o, row, action in generated_rows(name) if action in CAST_ACTIONS}
    uses = []
    for q in sql_rows(world / 'quest_template.sql', 'quest_template'):
        for column in ('rewardspell', 'rewarddisplayspell'):
            if q[column] in phase:
                uses.append(('quest %d %s' % (q['id'], column), q[column], q['id'] in quests))
    for q in sql_rows(world / 'quest_template_addon.sql', 'quest_template_addon'):
        if q['sourcespellid'] in phase:
            uses.append(('quest %d sourcespellid' % q['id'], q['sourcespellid'], q['id'] in quests))
    for i in sql_rows(world / 'item_template.sql', 'item_template'):
        for k in range(1, 6):
            if i['spellid_%d' % k] in phase:
                uses.append(('item %d' % i['entry'], i['spellid_%d' % k], i['entry'] in items))
    for r in smart:
        if r['action_type'] in CAST_ACTIONS and r['action_param1'] in phase:
            uses.append(('smart %d/%d/%d' % (r['source_type'], r['entryorguid'], r['id']), r['action_param1'],
                         (r['entryorguid'], r['id']) in cast_rows))
    use_rows = [{'source': s, 'spell': spell, 'sourceCarried': ok, 'decoded': bool(player_phase_aura(phase[spell]))}
                for s, spell, ok in uses]
    for u in use_rows:
        if u['source'] in UNREACHABLE_PHASE_USES and not (u['sourceCarried'] and u['decoded']):
            u['unreachable'] = UNREACHABLE_PHASE_USES[u['source']]
    use_carried = sum(1 for u in use_rows if u['sourceCarried'] and u['decoded'])
    use_reachable = sum(1 for u in use_rows if 'unreachable' not in u)
    classes['phaseSpellUses'] = {'ac': len(use_rows), 'carried': use_carried, 'uses': use_rows,
                                 'unreachable': [u['source'] for u in use_rows if 'unreachable' in u],
                                 'reachableShare': round(100.0 * use_carried / use_reachable, 2) if use_reachable else 100.0}

    # open-world C++ SetPhaseMask
    ports = json.loads((HERE / 'creature_ports.json').read_text())
    # 4.1897 plus the ported aura/spell scripts the runtime carries outside a creature port ("auraScripts": each names the
    # handler that carries it, which must contain the script's name).
    aura_ported = {a['script'] for a in ports.get('auraScripts', []) if a['script'] in (ROOT / a['handler']).read_text(errors='replace')}
    ported = {p.get('script') for p in ports['ports']} | {p.get('script') for p in ports.get('areaTriggers', [])} | aura_ported
    scripts = []
    for path in sorted((ac / 'src/server/scripts').rglob('zone_*.cpp')):
        text = path.read_text(errors='replace')
        if 'SetPhaseMask' not in text:
            continue
        for match in re.finditer(r'SetPhaseMask', text):
            before = text[:match.start()]
            names = re.findall(r'(?:CreatureScript|GameObjectScript|SpellScriptLoader|AuraScript|SpellScript)\s*\(\s*"([a-z0-9_]+)"', before)
            classes_before = re.findall(r'class\s+([a-z0-9_]+)\s*:', before)
            name = (classes_before[-1] if classes_before else names[-1] if names else path.stem)
            # a class named <script>AI / <script>_aura: the registered script it belongs to
            name = re.sub(r'(AI|_aura|_AuraScript|_SpellScript)$', '', name)
            if (path.name, name) not in [(s['file'], s['script']) for s in scripts]:
                scripts.append({'file': path.name, 'script': name, 'ported': name in ported})
    classes['scriptPhaseCalls'] = {'ac': len(scripts), 'carried': sum(1 for s in scripts if s['ported']), 'scripts': scripts}

    for c in classes.values():
        c['share'] = round(100.0 * c['carried'] / c['ac'], 2) if c['ac'] else 100.0
    share = round(sum(c['share'] for c in classes.values()) / len(classes), 2)
    # 4.1863 the runtime map data (include/game/local_map_area.hpp) answers zone / area lookups at runtime; a phase source
    # gated on it would count as carried under this tag (evaluated at runtime, not verified). None of the six classes
    # depends on a zone / area lookup today, so the list is empty.
    return {'azerothcore': '4e80596', 'classes': classes, 'share': share, 'runtimeMapData': []}


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('dbc', type=Path)
    p.add_argument('--azerothcore', type=Path, required=True)
    p.add_argument('--report', type=Path, default=DOCS / 'PHASE_CENSUS_REPORT.json')
    args = p.parse_args()
    report = census(args.dbc, args.azerothcore)
    args.report.write_text(json.dumps(report, indent=2, sort_keys=True, ensure_ascii=False) + '\n')
    print(json.dumps({k: (v['carried'], v['ac'], v['share']) for k, v in report['classes'].items()}), 'share', report['share'])


if __name__ == '__main__':
    main()
