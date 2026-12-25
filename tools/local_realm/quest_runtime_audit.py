#!/usr/bin/env python3
"""4.1826 quest runtime audit: each catalog quest's credit path checked against what the shipped runtime really carries.

The package 15 measure counts a quest once patch_quest_catalog.py accepts it. The acceptance gate reads AzerothCore's
SQL and trusts its sources (a summon of an object the realm never places, a credit spell no runtime path casts). This tool
does not reuse that gate: it rebuilds the world from the shipped catalog and the runtime tables alone and checks, per
accepted quest,

- its giver and its ender: a creature that is spawned or summoned, or an object that is placed;
- kill / talk objectives: the creature is spawned or summoned, or a present creature's KillCredit names it, or the runtime
  (C++ ports, generated SmartAI / script tables) names the entry;
- object objectives: the object is placed, or the runtime names it;
- event objectives: an explore trigger, an object or item record, or the runtime names the quest;
- collect objectives: by the gate's collect route - creature loot of a present creature, a placed chest's loot, an item use the
  runtime table carries;

and classifies the quest as verified (every path present in catalog data), scripted (some path only named by runtime code or
tables - a textual reference, weaker), suspect (a path with no carrier at all, with the reasons) or unknown (a route this tool
cannot follow). tools/tests/fixtures/QUEST_RUNTIME_AUDIT_REPORT.json holds the counts and every suspect quest.

4.1829 the item routes it could not follow are followed now (obtainable_items): an item a character can really get from
a present creature's loot (creature_loot_template with references, heroic templates), its pockets, a placed object's
loot, a present vendor, a catalog quest's reward / mail / source item, an active SmartAI ADD_ITEM, an obtainable box's
contents and an obtainable item's use (useCreate with its reagents, useTarget / useEvent createItem and a target aura's
periodic create, the target in the world); skinning, salvage (with references), spell loot and the vehicle kits' items
are runtime tables only (scripted). Credits a spell gives are followed too (spell_credit_index): a KILL_CREDIT /
QUEST_COMPLETE / CREATE_ITEM spell (Spell.dbc and the serverside spells, two trigger levels) cast by an active SmartAI
row, an obtainable item's use or recipe (verified) or named by the runtime / taught by a trainer (scripted); an item's
use credits, entry updates, timed expiry entries and area-branch summons and quests count as the catalog records they
are. The runtime reference test no longer matches per-entry data tables (creature melee / speeds / xp, item tables,
auction lists), which listed every entry and made every creature 'scripted'.

4.1833 the scripted class is broken down per quest (the report's 'scripted': every weak path with its kind) and the paths
that can be proven in the shipped world are promoted to verified: an admitted creature port's questEvents / credits with its
creature held; the Wintergrasp battlefield's script-spawned creatures; crafting (a recipe a present trainer or an obtainable
recipe teaches, reagents and tools obtainable), disenchanting / prospecting / milling of obtainable items, area fishing,
placed fishing holes and summoned chests that are placed or summoned by a held carrier's spell; a vehicle kit's quest
ability credit with a vehicle of that kit held; a hand-written go_* / npc_* script credit with an entry of that ScriptName
held; an event's summons and credits reached through a SEND_EVENT spell a held carrier casts; creatures a held carrier's
SUMMON spell brings."""
from __future__ import annotations
import argparse, json, re, sys
from collections import Counter, defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
from patch_reputation_catalog import read_pack  # noqa: E402
from patch_trigger_catalog import read_spawns  # noqa: E402

CATALOG = ROOT / 'assets/local_realm/catalog'
INCLUDE = ROOT / 'include/game'
SRC = ROOT / 'src/game'
# Runtime files whose numbers are not credit carriers (whole-world data tables the textual reference test would match by
# accident: spell profile and spell definition tables list every id).
CORPUS_SKIP = re.compile(r'(spell_profiles_generated|spell_defs|(?<!vehicle_)item_.*_generated|salvage|loot|talents|trainer|vendor|'
                         r'_names|_texts|glyph|enchant|creature_ai_generated|melee_npcs|mount_models|_models|display|_levels|heroic_creatures|'
                         # 4.1829 per-creature / per-item data tables that list every entry (no credit carriers)
                         r'creature_(melee|speeds|xp|detection|movement|equipment|addons|addon_auras|gold|immun|resist|flags)|'
                         r'_items_generated|auction|achievement|respawns|quest_pois|quest_xp|spell_ranks|gems|waypoints|'
                         r'pet_food|spell_corrections|equipment_bonus|_stats_generated|faction)', re.I)


def runtime_tokens():
    """Every integer the hand-written runtime and its script tables name (C++ ports, SmartAI rows, script tables)."""
    tokens = set()
    files = [p for p in INCLUDE.glob('*') if p.suffix in ('.inc', '.hpp', '.h')] + [p for p in SRC.glob('*') if p.suffix in ('.cpp', '.inc')]
    for p in files:
        if CORPUS_SKIP.search(p.name):
            continue
        tokens |= {int(m) for m in re.findall(r'(?<![\w.])(\d{2,7})u?(?![\w.])', p.read_text(errors='replace'))}
    return tokens


ROW_TABLES = {'local_npc_spell_profiles_generated.inc': 'npc', 'local_creature_ports_generated.inc': 'npc',
              'local_npc_spell_lists_generated.inc': 'list', 'local_go_smart_profiles_generated.inc': 'go',
              'local_go_smart_lists_generated.inc': 'golist'}
A_SUMMON, A_QUEST_EVENT, A_GROUP_EVENT, A_KILLED_MONSTER, A_SUMMON_GO = 12, 15, 26, 33, 50
A_CALL_LIST, A_RANDOM_LIST, A_RANDOM_RANGE_LIST = 80, 87, 88
A_UPDATE_TEMPLATE = 36  # 4.1838 the creature becomes that entry (SmartScript: UpdateEntry)


def smart_rows():
    """(kind, owner, entry, action, a1..a6) of every installed SmartAI / port row."""
    rows, events = [], []
    for name, kind in ROW_TABLES.items():
        path = INCLUDE / name
        if not path.exists():
            continue
        for line in path.read_text().splitlines():
            if not line.startswith('{'):
                continue
            v = [x.strip().rstrip('uf') for x in line.split('}')[0].lstrip('{').split(',')]
            try:
                owner, entry, action = int(v[0]), int(v[2]), int(v[14])
                args = [int(float(x)) for x in v[15:21]]
                # 4.1837 (row id, event, event param1, link) beside it: smart_rows.events, index for index
                ev = (int(v[1]), int(v[3]), int(v[4]), int(v[13]))
            except (ValueError, IndexError):
                continue
            rows.append((kind, owner, entry, action, args))
            events.append(ev)
    smart_rows.events = events
    return rows


def script_closure(rows, creatures, objects):
    """The rows whose owner the world really holds (a present creature, a placed object, or a timed list such a row
    calls), grown to a fixpoint with the creatures and objects those rows summon."""
    creatures, objects = set(creatures), set(objects)
    callers = defaultdict(set)  # list id -> rows calling it
    for i, (kind, owner, entry, action, a) in enumerate(rows):
        if action == A_CALL_LIST:
            callers[a[0]].add(i)
        elif action == A_RANDOM_LIST:
            for x in a:
                if x:
                    callers[x].add(i)
        elif action == A_RANDOM_RANGE_LIST and a[0] and a[1] >= a[0] and a[1] - a[0] < 64:
            for x in range(a[0], a[1] + 1):
                callers[x].add(i)
    active = set()
    while True:
        before = (len(active), len(creatures), len(objects))
        for i, (kind, owner, entry, action, a) in enumerate(rows):
            if i in active:
                continue
            if kind == 'npc' and entry in creatures or kind == 'go' and (entry in objects or not entry) or \
                    kind in ('list', 'golist') and (any(c in active for c in callers.get(owner, ())) or
                                                    # AzerothCore's convention: list entry*100+n belongs to that entry, which
                                                    # calls it from gossip, ports and its own C++ too
                                                    (owner // 100 in creatures if kind == 'list' else owner // 100 in objects)):
                active.add(i)
                if action in (A_SUMMON, A_UPDATE_TEMPLATE) and a[0]:  # 4.1838 or the entry a held creature turns into
                    creatures.add(a[0])
                elif action == A_SUMMON_GO and a[0]:
                    objects.add(a[0])
        if (len(active), len(creatures), len(objects)) == before:
            return active, creatures, objects


def presence():
    npcs = read_pack(CATALOG / 'npcs.pack')
    spawned = {row[1] for rows in read_spawns(CATALOG).values() for row in rows}
    alternates = INCLUDE / 'local_spawn_alternates_generated.inc'
    if alternates.exists():
        for line in alternates.read_text().splitlines():
            if line.startswith('{'):
                spawned |= {int(v.rstrip('u')) for v in line.strip('{},').split(',')[1:]} - {0}
    # the spawns only a heroic / 25-player mode has (the runtime places them in that mode, 4.1054)
    from patch_instance_catalog import harder_mode_spawn_entries
    spawned |= harder_mode_spawn_entries(INCLUDE)
    report = json.loads((ROOT / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json').read_text())
    import patch_quest_catalog as pq
    summoned = set(pq.WIND_STONE_SUMMONS) | set(pq.GO_SCRIPT_SUMMONS) | set(pq.TRIGGER_SCRIPT_SUMMONS) | set(pq.VEHICLE_ABILITY_SUMMONS) | set(pq.SKIN_SCRIPT_SUMMONS) | set(pq.INSTANCE_PORT_SUMMONS)
    # the creatures a placed object's or a catalog item's use summons (its record carries them: the summoner exists)
    qobjects = read_pack(CATALOG / 'qobjects.pack')
    iobjects = read_pack(CATALOG / 'iobjects.pack')
    items = read_pack(CATALOG / 'items.pack')
    for v in list(qobjects.values()) + list(iobjects.values()) + list(items.values()):
        for f in ('useEvent', 'useSpell', 'trapSummon', 'useTarget'):
            r = v.get(f)
            if isinstance(r, dict):
                summoned |= {r[k] for k in ('creatureEntry', 'entry') if r.get(k) and f != 'useTarget'}
                summoned |= {c['entry'] if isinstance(c, dict) else c for c in r.get('creatureChoices', ())}
                # 4.1829 the use's other creature records: the creature a timed use turns its target into (expireEntry),
                # an area branch's summon, the entry a use on a creature updates it to (entryUpdates newEntry)
                if r.get('expireEntry'):
                    summoned.add(r['expireEntry'])
                summoned |= {b['summon'] for b in r.get('branches', ()) if isinstance(b, dict) and b.get('summon')}
                summoned |= {u['newEntry'] for u in r.get('entryUpdates', ()) if isinstance(u, dict) and u.get('newEntry')}
    # the accessories the placed vehicles carry (local_vehicle_accessories_generated.inc) and the scripted vehicle bar's
    # summons (local_vehicle_scenes.inc kLocalVehicleSummons), as the quest gate reads them
    acc = INCLUDE / 'local_vehicle_accessories_generated.inc'
    if acc.exists():
        for line in acc.read_text().splitlines():
            if line.startswith('{'):
                summoned.add(int(line.strip('{},').split(',')[1].rstrip('u')))
    scenes = INCLUDE / 'local_vehicle_scenes.inc'
    if scenes.exists():
        table = re.search(r'kLocalVehicleSummons\[\]\s*=\s*\{(.*?)\n\};', scenes.read_text(), re.S)
        if table:
            summoned |= {int(m.group(1)) for m in re.finditer(r'\{\d+u,\s*\d+u,\s*(\d+)u,', table.group(1))}
    # the summons of the admitted creature ports and object scripts (creature_ports.json "summons")
    ports = json.loads((HERE / 'creature_ports.json').read_text())
    admitted = set(report.get('creaturePorts', {}).get('admitted', ()))
    for port in (ports if isinstance(ports, list) else ports.get('ports', [])):
        if isinstance(port, dict) and port.get('entry') in admitted:
            summoned |= {x if isinstance(x, int) else x.get('entry', 0) for x in port.get('summons', ())}
    # 4.1835 and the summons of the admitted instance script ports (creature_ports.json "instances", admitted by map in the
    # report's creaturePorts instances: InstanceScript SummonCreature, local_instance_ports.inc) - the Pit of Saron's and
    # Icecrown Citadel's quest givers (Martin Victus, Jaina, Muradin, Uther, Sylvanas), Kirtonos the Herald, Cyanigosa
    admitted_maps = set(report.get('creaturePorts', {}).get('instances', ()))
    for inst in (ports.get('instances', []) if isinstance(ports, dict) else []):
        if isinstance(inst, dict) and inst.get('map') in admitted_maps:
            summoned |= {x for x in inst.get('summons', ()) if isinstance(x, int)}
    # the events (event_scripts the realm carries, generate_event_scripts.py) a catalog item's or a placed object's use runs:
    # their summons are in the world, their kill credits and quest events reach the user.
    events = pq.event_report()
    held_events = set()
    item_credits = set()
    for v in list(qobjects.values()) + list(iobjects.values()) + list(items.values()):
        r = v.get('useEvent')
        if isinstance(r, int) and r:
            held_events.add(r)
        elif isinstance(r, dict):
            if r.get('eventId'):
                held_events.add(r['eventId'])
            item_credits |= set(r.get('credits', ()))
        # 4.1830 a placed SPELLCASTER's / goober's use spell credits its user (the record's useSpell credits: the Summoning
        # Stone 193939's 60578 -> KILL_CREDIT 32314, patch_quest_catalog SPELLCASTER_QUEST_USES), as the quest gate reads them.
        s = v.get('useSpell')
        if isinstance(s, dict) and (v.get('usable', True)):
            item_credits |= {c if isinstance(c, int) else c.get('entry', 0) for c in s.get('credits', ())} - {0}
    event_credits, event_quests = set(), set()
    for e in held_events:
        if e in events:
            summons, credits, quests_ = events[e]
            summoned |= summons
            event_credits |= credits
            event_quests |= quests_
    quests_all = read_pack(CATALOG / 'quests.pack')
    for q in quests_all.values():
        s = q.get('sourceSummon')
        for r in (s if isinstance(s, list) else [s] if s else []):
            if isinstance(r, dict) and r.get('entry'):
                summoned.add(r['entry'])
    # 4.1833 the Wintergrasp battlefield's script-spawned creatures (local_wintergrasp_creatures_generated.inc, spawned by
    # LocalGameplay::tickWintergrasp as BattlefieldWG::SpawnCreature does): the keep's and the camps' pairs, the tower guards
    wg = INCLUDE / 'local_wintergrasp_creatures_generated.inc'
    if wg.exists():
        for m in re.finditer(r'(\d+)u,\s*(\d+)u\}', wg.read_text()):
            summoned |= {int(m.group(1)), int(m.group(2))}
    base_creatures = {e for e in spawned | summoned if e in npcs}
    # 4.1835 the vehicles a spell click on a held creature summons and boards (local_vehicle_summon_clicks_generated.inc,
    # the runtime's summon-click path): Geargrinder's / Thunderbomb's Jumpbot (King of the Mountain 13280 / 13283)
    sc = INCLUDE / 'local_vehicle_summon_clicks_generated.inc'
    if sc.exists():
        clicks = [(int(m.group(1)), int(m.group(2))) for m in re.finditer(r'^\{(\d+)u,\d+u,(\d+)u,', sc.read_text(), re.M)]
        while True:
            grown = {v for c, v in clicks if c in base_creatures and v in npcs} - base_creatures
            if not grown:
                break
            base_creatures |= grown
    reviewed = json.loads((ROOT / 'assets/local_realm/reviewed_original_content.json').read_text())['gameObjects']
    base_objects = {o['entry'] for o in qobjects.values()} | {o['entry'] for o in iobjects.values()} | {o['entry'] for o in reviewed}
    base_objects |= {v['useEvent']['objectEntry'] for v in items.values() if v.get('useEvent', {}).get('objectEntry')}
    rows = smart_rows()
    # area-trigger rows (owner 0x40000000 + trigger, no object entry) count as held: the trigger is in the world.
    active, creatures, objects = script_closure(rows, base_creatures, base_objects)
    # the weak world: plus the generator's summonEntries / objects that no row explains (spell summons, summon groups,
    # event scripts, ports) - credited as scripted, not verified.
    weak_seed = {e for e in report.get('summonEntries', ()) if e in npcs}
    weak_obj_seed = set(report.get('objects', ()))
    row_summons = defaultdict(set)
    for i, (kind, owner, entry, action, a) in enumerate(rows):
        if action == A_SUMMON and a[0]:
            row_summons[a[0]].add(i)
    # a summonEntries member that rows summon counts only through those rows (their owner must be held)
    weak_seed = {e for e in weak_seed if not row_summons.get(e)}
    weak_active, weak_creatures, weak_objects_all = script_closure(rows, creatures | weak_seed, objects | weak_obj_seed)
    weak = weak_creatures - creatures
    dead_summons = {e for e in report.get('summonEntries', ()) if e in npcs and e not in weak_creatures}
    credits_live, credits_dead, events_live, events_dead, credits_weak, events_weak = set(), set(), set(), set(), set(), set()
    port_quest_why = {}
    credit_rows, event_rows = defaultdict(list), defaultdict(list)  # 4.1837 the active rows that give a credit / event
    for i, (kind, owner, entry, action, a) in enumerate(rows):
        if action == A_KILLED_MONSTER and a[0]:
            (credits_live if i in active else credits_weak if i in weak_active else credits_dead).add(a[0])
            if i in active:
                credit_rows[a[0]].append(i)
        elif action in (A_QUEST_EVENT, A_GROUP_EVENT) and a[0]:
            (events_live if i in active else events_weak if i in weak_active else events_dead).add(a[0])
            if i in active:
                event_rows[a[0]].append(i)
    smart_items, smart_items_weak = set(), set()  # 4.1829 SMART_ACTION_ADD_ITEM (56)
    casts_live, casts_weak = set(), set()  # 4.1829 SMART_ACTION_CAST (11), INVOKER_CAST (85), SELF_CAST (86), CROSS_CAST (134)
    for i, (kind, owner, entry, action, a) in enumerate(rows):
        if action == 56 and a[0]:
            (smart_items if i in active else smart_items_weak if i in weak_active else set()).add(a[0])
        elif action in (11, 85, 86, 134) and a[0]:
            (casts_live if i in active else casts_weak if i in weak_active else set()).add(a[0])
    credits_live |= item_credits | event_credits
    nonrow_credits, nonrow_events = set(item_credits) | set(event_credits), set(event_quests)  # 4.1837
    # 4.1833 an admitted creature port's quest events and credits (creature_ports.json questEvents / credits: the generator
    # admits a port only when its whole script is reproduced) reach the character when the port's creature is held -
    # verified; a weakly held port creature - scripted.
    for port in (ports if isinstance(ports, list) else ports.get('ports', [])):
        if not isinstance(port, dict) or port.get('entry') not in admitted:
            continue
        held = port['entry'] in creatures
        weakly = port['entry'] in weak_creatures
        if not (held or weakly):
            continue
        for qe in port.get('questEvents') or ():
            (events_live if held else events_weak).add(qe)
            nonrow_events.add(qe)
            (port_quest_why if held else {}).setdefault(qe, port['entry'])
        for cr in port.get('credits') or ():
            cr = cr if isinstance(cr, int) else cr.get('entry', 0)
            if cr:
                (credits_live if held else credits_weak).add(cr)
                nonrow_credits.add(cr)
    # 4.1830 a catalog quest's reward spell credits (rewardSpellEffects kind 3, KILL_CREDIT of Player::RewardQuest's cast):
    # the credit reaches whoever turns that quest in (Jokkum's task 12967's 55960 -> 30126 for Forging an Alliance 12924).
    for q in quests_all.values():
        for eff in q.get('rewardSpellEffects') or ():
            if isinstance(eff, list) and len(eff) >= 2 and eff[0] == 3 and eff[1]:
                credits_live.add(eff[1])
                nonrow_credits.add(eff[1])
    events_live |= event_quests
    credit_of = defaultdict(set)  # KillCredit entry -> present creatures that give it
    for e in creatures:
        kc = npcs[e].get('killCredit')
        for k in (kc if isinstance(kc, list) else [kc]):
            if k:
                credit_of[k].add(e)
    weak_objects = weak_objects_all - objects
    # loot that a present creature drops / a placed object holds
    oloot = read_pack(CATALOG / 'oloot.pack')
    creature_loot = set()
    # 4.1859 the catalog definition's loot / lootTable is rolled only for a creature without a creature_loot_template table
    # (LocalGameplay::kill: localCreatureLoot first, def->lootTable / def->loot otherwise); a tabled creature's drops are its
    # table's (obtainable_items reads it, conditions included).
    tabled = creature_loot_owners()
    loot_ids = {r[0]: r[1] for s_ in _table_rows(INCLUDE / 'local_creature_loot_ids_generated.inc') for r in s_ if len(r) >= 2}
    for e in creatures:
        if loot_ids.get(e, e) in tabled:
            continue
        v = npcs[e]
        creature_loot |= {r['itemId'] for r in v.get('loot', ()) if r.get('itemId')}
        creature_loot |= {r['itemId'] for r in v.get('lootTable', ()) if r.get('itemId')}
    scripted_loot = set()
    tokens = runtime_tokens()
    for e, v in npcs.items():
        if e not in creatures and e in tokens:
            scripted_loot |= {r['itemId'] for r in list(v.get('loot', [])) + list(v.get('lootTable', [])) if r.get('itemId')}
    object_loot = set()
    for o in list(qobjects.values()) + list(iobjects.values()) + reviewed:
        object_loot |= {r['itemId'] for r in o.get('lootTable', ()) if 'itemId' in r}
        if 'lootId' in o:
            object_loot |= {r['itemId'] for r in oloot.get(o['lootId'], {}).get('lootTable', ()) if 'itemId' in r}
        if o.get('createItem'):
            ci = o['createItem']
            object_loot.add(ci['itemId'] if isinstance(ci, dict) else ci)
    quest_refs = set()  # quest ids an object / item record carries (use event, quest credit)
    for o in list(qobjects.values()) + list(iobjects.values()):
        for k in ('questId', 'keyQuest'):
            if o.get(k):
                quest_refs.add(o[k])
        for k in ('useEvent', 'useSpell'):
            v = o.get(k)
            if isinstance(v, dict):
                quest_refs |= set(v.get('questComplete', ())) | ({v['quest']} if v.get('quest') else set())
    for v in items.values():
        for k, val in v.items():
            if isinstance(val, dict):
                quest_refs |= {b['quest'] for b in val.get('branches', ()) if isinstance(b, dict) and b.get('quest')}  # 4.1829
                quest_refs |= set(val.get('questComplete', ())) | ({val['tameQuest']} if val.get('tameQuest') else set())
                if val.get('questId'):
                    quest_refs.add(val['questId'])
    return dict(npcs=npcs, creatures=creatures, weak=weak, dead_summons=dead_summons, credits_live=credits_live,
                credits_weak=credits_weak - credits_live, credits_dead=credits_dead - credits_live - credits_weak,
                events_live=events_live, events_weak=events_weak - events_live, events_dead=events_dead - events_live - events_weak,
                weak_objects=weak_objects, credit_of=credit_of, objects=objects, creature_loot=creature_loot,
                object_loot=object_loot, scripted_loot=scripted_loot, quest_refs=quest_refs, items=items,
                smart_items=smart_items, smart_items_weak=smart_items_weak - smart_items,
                casts_live=casts_live, casts_weak=casts_weak - casts_live,
                credit_rows=credit_rows, event_rows=event_rows, nonrow_credits=nonrow_credits, nonrow_events=nonrow_events,
                rows=rows, row_events=smart_rows.events)


DBC_DEFAULT = Path(__import__('os').environ.get('WOWPS_DBC_DIR', 'Data/dbc'))
E_TRIGGER = (64, 142)          # SPELL_EFFECT_TRIGGER_SPELL, TRIGGER_SPELL_WITH_VALUE
E_KILL_CREDIT = (90, 134)      # SPELL_EFFECT_KILL_CREDIT, KILL_CREDIT2 (misc: the credited creature)
E_QUEST_COMPLETE = 16          # misc: the quest
E_SEND_EVENT = 61              # misc: the event (4.1833)
A_TRIGGERS = (4, 23, 42, 226)  # auras whose trigger column the runtime fires (dummy: scripts; periodic trigger; proc)


def spell_credit_index(dbc: Path = DBC_DEFAULT):
    """4.1829 (credited creature -> spells, quest -> spells): every Spell.dbc and serverside (spell_dbc,
    local_npc_serverside_spells_generated.inc) spell whose KILL_CREDIT / KILL_CREDIT2 effect names a creature, or whose
    QUEST_COMPLETE names a quest, plus the spells that trigger such a spell (two levels: the effect / aura trigger column)."""
    import struct
    rows = {}
    spell_dbc = dbc / 'Spell.dbc'
    if spell_dbc.exists():
        data = spell_dbc.read_bytes()
        _, records, fields, size, _ = struct.unpack_from('<4s4I', data, 0)
        for i in range(records):
            r = struct.unpack_from('<%dI' % min(fields, 120), data, 20 + i * size)
            rows[r[0]] = r
    ss = INCLUDE / 'local_npc_serverside_spells_generated.inc'
    if ss.exists():
        for line in ss.read_text().splitlines():
            if not line[:1].isdigit():
                continue
            v = [int(x.strip().rstrip('u'), 0) for x in line.split('//')[0].strip().rstrip(',').split(',') if x.strip()]
            r = [0] * 120
            r[0] = v[0]
            for k in range(2, len(v) - 1, 2):
                if v[k] < 120:
                    r[v[k]] = v[k + 1]
            rows.setdefault(v[0], tuple(r))
    credit, quest, create = defaultdict(set), defaultdict(set), defaultdict(set)
    triggered_by = defaultdict(set)
    import patch_quest_catalog as pq
    events_run = pq.event_report()
    event_summon = defaultdict(set)
    for sid, r in rows.items():
        for k in range(3):
            eff, misc, trig = r[71 + k], r[110 + k], r[116 + k]
            if eff in (24, 157) and r[107 + k]:  # SPELL_EFFECT_CREATE_ITEM, CREATE_ITEM_2 (EffectItemType)
                create[r[107 + k]].add(sid)
            if eff in E_KILL_CREDIT and misc:
                credit[misc].add(sid)
            elif eff == E_QUEST_COMPLETE and misc:
                quest[misc].add(sid)
            if trig and (eff in E_TRIGGER or eff == 6 and r[95 + k] in A_TRIGGERS):
                triggered_by[trig].add(sid)
            if eff == E_SEND_EVENT and misc in events_run:  # 4.1833 SEND_EVENT of an event the realm runs (event_scripts)
                _summons, ev_credits, ev_quests = events_run[misc]
                for c_ in _summons:  # the creature the event summons: present when the spell is cast
                    event_summon[c_].add(sid)
                for c_ in ev_credits:
                    credit[c_].add(sid)
                for q_ in ev_quests:
                    quest[q_].add(sid)
    for table in (credit, quest, create, event_summon):
        for key in list(table):
            for _ in range(2):
                table[key] |= {p for s in list(table[key]) for p in triggered_by.get(s, ())}
    spell_credit_index.rows = rows
    spell_credit_index.event_summon = event_summon
    return credit, quest, create


_ARCHIVE_CACHE = {}


def archive_table(archive: str, table: str):
    """4.1833 a table of the pinned AzerothCore SQL archives the quest gate reads (tools/local_realm/*.tar.gz)."""
    key = (archive, table)
    if key not in _ARCHIVE_CACHE:
        import tarfile, tempfile
        from import_azerothcore import sql_rows
        rows = []
        path = HERE / archive
        if path.exists():
            with tempfile.TemporaryDirectory() as d, tarfile.open(path) as tar:
                try:
                    tar.extract(table + '.sql', d, filter='data')
                    rows = list(sql_rows(Path(d) / (table + '.sql'), table))
                except KeyError:
                    rows = []
        _ARCHIVE_CACHE[key] = rows
    return _ARCHIVE_CACHE[key]


def profession_items(w, got, cast_objects=frozenset()):
    """4.1833 the items a character can make or salvage in the shipped world, grown to a fixpoint with what they yield:
    a recipe (an effect CREATE_ITEM spell) a present tradeskill trainer teaches (local_trainer_creatures / _offers, a learn
    spell's taught spell too) or an obtainable recipe item teaches, its reagents and tools obtainable (the craft path,
    LocalGameplay CraftItem with localRecipeHasTools); disenchanting an obtainable item (its DisenchantID's
    disenchant_loot_template, LocalGameplay salvage), prospecting / milling an obtainable ore / herb, with their reference
    rows. Returns {item: reason}."""
    rows = getattr(spell_credit_index, 'rows', {})
    trainer_of = defaultdict(set)
    for s_ in _table_rows(INCLUDE / 'local_trainer_creatures_generated.inc'):
        for r in s_:
            if len(r) >= 2 and r[0] in w['creatures']:
                trainer_of[r[1]].add(r[0])
    taught = {}
    for s_ in _table_rows(INCLUDE / 'local_trainer_offers_generated.inc'):
        for r in s_:
            if len(r) >= 2 and r[0] in trainer_of:
                taught.setdefault(r[1], f'trainer {min(trainer_of[r[0]])}')
    for iid, v in w['items'].items():
        tr = v.get('teachRecipe')
        if isinstance(tr, dict) and tr.get('spellId') and iid in got:
            taught.setdefault(tr['spellId'], f'recipe item {iid}')
    for sid in list(taught):  # a learn spell (SPELL_EFFECT_LEARN_SPELL 36) teaches its trigger spell
        r = rows.get(sid)
        for k in range(3):
            if r and r[71 + k] == 36 and r[116 + k]:
                taught.setdefault(r[116 + k], taught[sid])
    made = {}
    have = set(got)
    salv = [r for s_ in _table_rows(INCLUDE / 'local_salvage_loot_generated.inc') for r in s_ if len(r) > 3]
    by_table = defaultdict(list)
    for r in salv:
        by_table[(r[0], r[1])].append(r)

    def loot(table, entry, depth=0):
        out = set()
        for r in by_table.get((table, entry), ()) if depth < 8 else ():
            if r[2]:
                out.add(r[2])
            if r[3]:
                out |= loot(3, abs(r[3]), depth + 1)
        return out
    salvage_items = {r[0]: r for s_ in _table_rows(INCLUDE / 'local_salvage_items_generated.inc') for r in s_ if len(r) >= 4}
    # a held chest's summoned-chest loot (GameObject::Use of a CHEST: gameobject_loot_template of data1, kLocalSalvageSummonedChest),
    # a placed fishing hole's loot (kLocalFishingHoles lootId) and area fishing (kLocalSalvageFishing by the area or zone the
    # client reports: every area the table lists is a real catch) - LocalGameplay's fishing and chest paths.
    for t in archive_table('world_script_source_sql.tar.gz', 'gameobject_template'):
        if t.get('type') == 3 and (t.get('data1') or 0) > 0 and (t['entry'] in w['objects'] or t['entry'] in cast_objects):
            for x in loot(6, t['data1']):
                made.setdefault(x, f'summoned chest {t["entry"]}')
    holes = INCLUDE / 'local_fishing_holes.hpp'
    hole_ids = set()
    for f_ in INCLUDE.glob('local_fishing_holes*'):
        for m in re.finditer(r'\{(\d+)u,\s*(\d+)u,\s*\d+u,\s*\d+u,(?:[^,]*,){5}\s*(\d+)u', f_.read_text()):
            hole_ids.add(int(m.group(3)))
    for lid in hole_ids:
        for x in loot(5, lid):
            made.setdefault(x, f'fishing hole loot {lid}')
    for (t, entry) in list(by_table):
        if t == 4:
            for x in loot(4, entry):
                made.setdefault(x, f'fishing in area {entry}')
    have |= set(made)
    while True:
        before = len(made)
        for sid, why in taught.items():
            r = rows.get(sid)
            if not r:
                continue
            reag = {r[52 + k] for k in range(8) if r[52 + k]}
            tools = {r[50], r[51]} - {0}
            if not reag or not reag <= have or not tools <= have:
                continue
            for k in range(3):
                if r[71 + k] in (24, 157) and r[107 + k] and r[107 + k] not in have:
                    made[r[107 + k]] = f'crafted by {sid} ({why})'
                    have.add(r[107 + k])
        for iid in list(have):
            si = salvage_items.get(iid)
            if not si:
                continue
            for t, entry, label in ((0, si[1], 'disenchanting'), (1 if si[3] == 1 else 2, iid, 'prospecting' if si[3] == 1 else 'milling')):
                if not entry or (t != 0 and si[3] not in (1, 2)):
                    continue
                for x in loot(t, entry):
                    if x not in have:
                        made[x] = f'{label} {iid}'
                        have.add(x)
        if len(made) == before:
            return made


def _table_rows(path: Path):
    """4.1829 the brace rows of a generated table, split into its comment-headed sections (lists of int / float lists)."""
    sections, cur = [], None
    if not path.exists():
        return sections
    for line in path.read_text().splitlines():
        s = line.strip()
        if s.startswith('//'):
            if cur:
                sections.append(cur)
            cur = []
        elif s.startswith('{'):
            if cur is None:
                cur = []
            vals = []
            for x in s.split('}')[0].lstrip('{').split(','):
                x = x.strip().rstrip('uf')
                try:
                    vals.append(int(float(x)) if x else 0)
                except ValueError:
                    vals.append(0)
            cur.append(vals)
    if cur:
        sections.append(cur)
    return sections


def creature_loot_owners():
    """4.1859 the loot ids local_creature_loot_generated.inc holds a table for (owners below bit 31)."""
    return {r[0] for s_ in _table_rows(INCLUDE / 'local_creature_loot_generated.inc') for r in s_ if r and r[0] < 0x80000000}


def loot_condition_sets():
    """4.1859 local_loot_conditions_generated.inc: set -> [{elseGroup, type, negative, value1..3}]."""
    out = defaultdict(list)
    for s_ in _table_rows(INCLUDE / 'local_loot_conditions_generated.inc'):
        for r in s_:
            if len(r) >= 7:
                out[r[0]].append({'elseGroup': r[1], 'type': r[2], 'negative': r[3], 'value1': r[4], 'value2': r[5], 'value3': r[6]})
    return out


def _loot_resolver(rows, item_col=1, ref_col=7):
    """loot id -> its items, through reference rows (a reference's id with bit 31)."""
    table = defaultdict(list)
    for r in rows:
        if len(r) > max(item_col, ref_col):
            table[r[0] & 0xFFFFFFFF].append(r)
    memo = {}

    def items_of(lid, depth=0):
        if lid in memo:
            return memo[lid]
        out = set()
        memo[lid] = out
        if depth > 8:
            return out
        for r in table.get(lid, ()):
            if r[item_col]:
                out.add(r[item_col])
            if r[ref_col]:
                out |= items_of(r[ref_col] | 0x80000000, depth + 1)
        return out
    return items_of


def cond_item_for_quest(w, item, q, quests):
    """4.1859 one of the item's conditioned rows can reach a character of this quest (its allowable races)."""
    import loot_conditions
    ctx = w.get('loot_condition_ctx', {})
    races = q.get('allowableRaces', 0) or 0
    for cset in w.get('cond_items', {}).get(item, ()):
        conds = w.get('loot_condition_sets', {}).get(cset, [{'elseGroup': 0, 'type': 255, 'negative': 0}])
        if loot_conditions.satisfiable(conds, races & 0x7FF, quests=ctx.get('quests', set()) | {q.get('id', 0)},
                                       items=ctx.get('items', set()), auras=ctx.get('auras', set()), events=ctx.get('events', set()),
                                       objects=ctx.get('objects', set())):
            return True
    return False


def obtainable_items(w, quests):
    """4.1829 the items a character can really get in the shipped world (verified) and the ones only a runtime table that
    is not tied to a placed source holds (weak), grown to a fixpoint through openable containers and item uses:
    verified - the loot of a present creature (creature_loot_template with its references, npcs.pack loot), the pockets of
    a present creature, a placed object's loot or created item, a present vendor's stock, a catalog quest's reward /
    choice / mail / source item, the item an active SmartAI row adds (SMART_ACTION_ADD_ITEM), what an obtainable openable
    item holds and what an obtainable item's use creates (items.pack useCreate, its reagents obtainable too);
    weak - skinning, fishing, disenchanting / prospecting / milling, a spell's loot (crafting), the loot of a creature
    only runtime code names."""
    creatures, items = w['creatures'], w['items']
    verified = set(w['creature_loot']) | set(w['object_loot'])
    # creature_loot_template (every mode, with references) of the present creatures
    secs = _table_rows(INCLUDE / 'local_creature_loot_generated.inc')
    # 4.1859 a conditioned row (column 9: its loot condition set) reaches a looter meeting the set (LootItem::AllowedForPlayer):
    # obtainable when the set can hold for some character (loot_conditions.satisfiable); the per-quest race check is the
    # collect verdict's (cond_items).
    import loot_conditions
    sets = loot_condition_sets()
    ctx = w.setdefault('loot_condition_ctx', {'quests': set(quests), 'items': set(), 'auras': loot_conditions.carried_auras(),
                                               'events': loot_conditions.calendar_events(),
                                               'objects': loot_conditions.summoned_objects()})
    rows_all = [r for s in secs for r in s]
    item_quests = defaultdict(set)
    for qid, q in quests.items():
        for o in q.get('objectives') or ():
            if isinstance(o, dict) and o.get('type') == 'collect':
                item_quests[o.get('entry')].add(qid)
    cl = _loot_resolver([r for r in rows_all if not (len(r) > 9 and r[9])], 1, 7)
    cond_rows = defaultdict(list)  # owner (loot id / reference | bit 31) -> [(item, set)]
    for r in rows_all:
        if len(r) > 9 and r[9] and r[1]:
            cond_rows[r[0] & 0xFFFFFFFF].append((r[1], r[9]))
    refs_of = defaultdict(set)
    for r in rows_all:
        if r[7]:
            refs_of[r[0] & 0xFFFFFFFF].add(r[7] | 0x80000000)

    def cond_items_of(lid, depth=0, seen=None):
        seen = seen if seen is not None else set()
        if lid in seen or depth > 8:
            return []
        seen.add(lid)
        out = list(cond_rows.get(lid, ()))
        for ref in refs_of.get(lid, ()):
            out += cond_items_of(ref, depth + 1, seen)
        return out
    cond_items = w['cond_items'] = defaultdict(list)
    loot_ids = {r[0]: r[1] for s in _table_rows(INCLUDE / 'local_creature_loot_ids_generated.inc') for r in s if len(r) >= 2}
    for e in creatures:
        verified |= cl(loot_ids.get(e, e))
        for item, cset in cond_items_of(loot_ids.get(e, e)):
            cond_items[item].append(cset)
        for ref_rows in (w['npcs'][e].get('lootRefs') or {}).values():
            verified |= {r['itemId'] for r in ref_rows if r.get('itemId')}
    # the heroic / 25-player templates of a present creature (Creature::InitEntry picks the difficulty entry in that mode;
    # the runtime rolls that template's loot, local_heroic_creatures_generated.inc)
    heroic = defaultdict(set)
    for s in _table_rows(INCLUDE / 'local_heroic_creatures_generated.inc'):
        for r in s:
            if len(r) >= 3 and r[2]:
                heroic[r[0]].add(r[2])
    for e in creatures:
        for h in heroic.get(e, ()):
            verified |= cl(loot_ids.get(h, h))
            for item, cset in cond_items_of(loot_ids.get(h, h)):
                cond_items[item].append(cset)
    weak = set()
    why = {}

    def tag(items_, label):
        for i_ in items_:
            why.setdefault(i_, label)
    for e in w['weak']:
        tag(cl(loot_ids.get(e, e)), f'loot of weakly present creature {e}')
        weak |= cl(loot_ids.get(e, e))
        for h in heroic.get(e, ()):
            tag(cl(loot_ids.get(h, h)), f'heroic loot of weakly present creature {e}')
            weak |= cl(loot_ids.get(h, h))
    # pickpocketing
    secs = _table_rows(INCLUDE / 'local_pickpocket_loot_generated.inc')
    if len(secs) >= 2:
        pp = _loot_resolver(secs[1], 1, 7)
        for r in secs[0]:
            if r[0] in creatures:
                verified |= pp(r[1])
    # skinning (any skinnable present creature): weak, it needs the skill
    secs = _table_rows(INCLUDE / 'local_skinning_loot_generated.inc')
    if len(secs) >= 2:
        sk = _loot_resolver(secs[1], 1, 7)
        for r in secs[0]:
            if r[0] in creatures:
                tag(sk(r[1]), 'skinning')
                weak |= sk(r[1])
    # 4.1830 the items a spell click on a present creature creates at the clicker (local_vehicle_item_clicks_generated.inc
    # {npc, spell, item, ...}: the Ice Giant's Ice Shard, the Dead Mage Hunter's Personal Effects)
    clicks = INCLUDE / 'local_vehicle_item_clicks_generated.inc'
    if clicks.exists():
        for m in re.finditer(r'^\{(\d+)u,\d+u,(\d+)u,', clicks.read_text(), re.M):
            if int(m.group(1)) in creatures:
                verified.add(int(m.group(2)))
    # vendors
    for s in _table_rows(INCLUDE / 'local_vendor_stock_generated.inc'):
        for r in s:
            if len(r) >= 2 and r[0] in creatures:
                verified.add(r[1])
    # quest rewards of catalog quests
    for q in quests.values():
        if q.get('rewardItem'):
            verified.add(q['rewardItem'])
        for k in ('rewardChoices', 'additionalRewards'):
            verified |= {r['itemId'] for r in q.get(k) or () if r.get('itemId')}
        for m in (q.get('rewardMail') or ()) if isinstance(q.get('rewardMail'), list) else [q.get('rewardMail')] if q.get('rewardMail') else ():
            verified |= {r['itemId'] for r in m.get('items', ()) if r.get('itemId')}
        si = q.get('startItem')
        if si and si.get('itemId'):
            verified.add(si['itemId'])
        for r in q.get('sourceItems') or ():
            verified |= {x['itemId'] for x in (r if isinstance(r, list) else [r]) if isinstance(x, dict) and x.get('itemId')}
    # SMART_ACTION_ADD_ITEM of active / weak rows
    verified |= w['smart_items']
    tag(w['smart_items_weak'], 'ADD_ITEM of a weak script row')
    weak |= w['smart_items_weak']
    # weak runtime tables: fishing, salvage, spell loot (crafting and other spell-made loot)
    # disenchant / prospecting / milling {table, entry, item, reference, ...}: table 0 rows are reference_loot_template
    salv = [r for s in _table_rows(INCLUDE / 'local_salvage_loot_generated.inc') for r in s if len(r) > 3]
    refs = defaultdict(list)
    for r in salv:
        if r[0] == 0:
            refs[r[1]].append(r)

    def ref_items(ref, depth=0):
        out = set()
        for r in refs.get(ref, ()) if depth < 8 else ():
            if r[2]:
                out.add(r[2])
            if r[3]:
                out |= ref_items(r[3], depth + 1)
        return out
    salv_label = {0: 'disenchanting', 1: 'prospecting', 2: 'milling', 3: 'reference loot', 4: 'area fishing',
                  5: 'fishing hole', 6: 'summoned chest not held'}
    for r in salv:
        if r[2]:
            tag([r[2]], salv_label.get(r[0], 'salvage'))
            weak.add(r[2])
        if r[3]:
            tag(ref_items(r[3]), salv_label.get(r[0], 'salvage'))
            weak |= ref_items(r[3])
    for s in _table_rows(INCLUDE / 'local_spell_loot_generated.inc'):
        tag({r[1] for r in s if len(r) > 1 and r[1]}, 'spell loot (crafting)')
        weak |= {r[1] for r in s if len(r) > 1 and r[1]}
    tag(w['scripted_loot'], 'loot of a scripted / port creature')
    weak |= w['scripted_loot']
    # 4.1859 the conditioned drops: verified when one of the item's sets can hold (items: the world's unconditioned sources - loot, vendors, quest
    # rewards and start / source items, script rows; the fixpoint below then opens what they give)
    ctx['items'] |= verified | w.get('extra_cond_items', set())
    for item, csets in (() if w.get('skip_conditioned') else cond_items.items()):
        if any(loot_conditions.satisfiable(sets.get(c, [{'elseGroup': 0, 'type': 255, 'negative': 0}]),
                                           quests=ctx['quests'] | item_quests.get(item, set()), items=ctx['items'],
                                           auras=ctx['auras'], events=ctx['events'], objects=ctx.get('objects', set())) for c in csets):
            verified.add(item)
    w['loot_condition_sets'] = sets
    # openable containers and item use creates, to a fixpoint
    secs = _table_rows(INCLUDE / 'local_item_loot_generated.inc')
    il = _loot_resolver(secs[1], 1, 7) if len(secs) >= 2 else (lambda lid: set())
    opens = {r[0] for r in secs[0]} if secs else set()
    while True:
        before = (len(verified), len(weak))
        for iid, v in items.items():
            inside = {r['itemId'] for r in v.get('contents') or () if r.get('itemId')}
            if iid in opens:
                inside |= il(iid)
            uc = v.get('useCreate')
            # a use on a creature / object that creates an item (useTarget / useEvent createItem): the target must be in
            # the world for the verified class
            for k in ('useTarget', 'useEvent'):
                ut = v.get(k)
                ta = ut.get('targetAura') if isinstance(ut, dict) else None
                if isinstance(ta, dict) and ta.get('periodicCreateItem') and (iid in verified or iid in weak):
                    ut = dict(ut, createItem=ta['periodicCreateItem'])  # 4.1829 the target aura's periodic create
                if isinstance(ut, dict) and ut.get('createItem') and (iid in verified or iid in weak):
                    ents = {r.get('entry') for r in ut.get('rules', ()) if isinstance(r, dict) and r.get('entry')}
                    ents |= set(ut.get('hitEntries', ()))
                    live = not ents or ents & creatures or ents & w['objects']
                    if not (iid in verified and live):
                        tag([ut['createItem']], f'use of item {iid} on {sorted(ents)[:3]} ' + ('(item weak)' if iid not in verified else '(target absent)'))
                    (verified if iid in verified and live else weak).add(ut['createItem'])
            if iid in verified:
                verified |= inside
                if isinstance(uc, dict) and uc.get('itemId'):
                    reag = {r['itemId'] for r in uc.get('reagents', ()) if r.get('itemId')}
                    if not reag <= verified:
                        tag([uc['itemId']], f'useCreate of {iid}, reagents {sorted(reag - verified)[:3]} not obtainable')
                    (verified if reag <= verified else weak).add(uc['itemId'])
            elif iid in weak:
                tag(inside, f'inside weak item {iid}')
                weak |= inside
                if isinstance(uc, dict) and uc.get('itemId'):
                    tag([uc['itemId']], f'useCreate of weak item {iid}')
                    weak.add(uc['itemId'])
        if (len(verified), len(weak)) == before:
            break
    obtainable_items.why = why
    return verified, weak - verified


def runtime_given_items(w, got=frozenset()):
    """4.1835 items whose giver the shipped world holds through a runtime table the audit can read:
    - the summoned goobers whose own spell creates an item at their user (local_summoned_goober_creates_generated.inc, the
      runtime's LocalGameplay goober use, patch_quest_catalog.summoned_goober_creates) - the goober held (placed, or summoned
      by an active row: Felwood's Cleansed Night Dragon / Whipper Root -> Night Dragon's Breath / Whipper Root Tuber);
    - the items an admitted creature port hands out (creature_ports.json "items": the port's C++ gives them - the Argent
      Tournament valiants' Mark of the Valiant / Champion, the Lake Frog maiden's Ashwood Brand) - the port's creature held."""
    out = {}
    p = INCLUDE / 'local_summoned_goober_creates_generated.inc'
    if p.exists():
        for m in re.finditer(r'^\{(\d+)u,(\d+)u,(\d+)u\}', p.read_text(), re.M):
            if int(m.group(1)) in w['objects']:
                out.setdefault(int(m.group(2)), f'summoned goober {m.group(1)} use')
    report = json.loads((ROOT / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json').read_text())
    admitted = set(report.get('creaturePorts', {}).get('admitted', ()))
    ports = json.loads((HERE / 'creature_ports.json').read_text())
    for port in (ports if isinstance(ports, list) else ports.get('ports', [])):
        if isinstance(port, dict) and port.get('entry') in admitted and port.get('entry') in w['creatures']:
            for i in port.get('items', ()):
                if isinstance(i, int):
                    out.setdefault(i, f'creature port {port["entry"]}')
    # an admitted area trigger port's items (creature_ports.json areaTriggers, admitted in the report's creaturePorts
    # areaTriggers: at_stormwright_shelf -> True Power of the Tempest) - the trigger is in the world
    triggers = set(report.get('creaturePorts', {}).get('areaTriggers', ()))
    for t in (ports.get('areaTriggers', []) if isinstance(ports, dict) else []):
        if isinstance(t, dict) and t.get('id') in triggers:
            for i in t.get('items', ()):
                if isinstance(i, int):
                    out.setdefault(i, f'area trigger port {t["id"]}')
    # the items a possessed creature's bar creates for its master (local_possess.inc possessCreateForMaster under a
    # `case <spell>u:` of the bar's spell handler): the possessed creature held and its possession kit (vehiclekits.idx id
    # kLocalPossessVehicleBit | entry) carrying that spell - Fill Moonwell Water (Robotron 3000), Scavenge (Rock Falcon).
    import struct as _st
    pp, kp = INCLUDE / 'local_possess.inc', CATALOG / 'vehiclekits.idx'
    if pp.exists() and kp.exists():
        made_by = {}
        spell = None
        for line in pp.read_text().splitlines():
            m = re.search(r'case (\d+)u:', line)
            if m:
                spell = int(m.group(1))
            m = re.search(r'possessCreateForMaster\(p,(\d+)u\)', line)
            if m and spell:
                made_by[spell] = int(m.group(1))
        d = kp.read_bytes()
        magic, count, width = _st.unpack_from('<8sII', d, 0)
        if magic == b'WPVKIT2\0':
            for i in range(count):
                kid = _st.unpack_from('<I', d, 16 + i * width)[0]
                if not kid & 0x40000000 or (kid & ~0x40000000) not in w['creatures']:
                    continue
                for slot in range(6):
                    sp = _st.unpack_from('<I', d, 16 + i * width + 24 + slot * 56)[0]
                    if sp in made_by:
                        out.setdefault(made_by[sp], f'possessed {kid & ~0x40000000} bar spell {sp}')
    # the items a carried item's kill proc creates (local_holiday.hpp kLocalKillProcItems: the Lovely Charm Collector's Kit
    # -> Lovely Charm), the holder item obtainable
    hp = INCLUDE / 'local_holiday.hpp'
    if hp.exists():
        t = re.search(r'kLocalKillProcItems\[\]\s*=\s*\{(.*?)\};', hp.read_text(), re.S)
        for m in re.finditer(r'\{(\d+)u,\s*(\d+)u,', t.group(1) if t else ''):
            if int(m.group(1)) in got:
                out.setdefault(int(m.group(2)), f'kill proc of carried item {m.group(1)}')
    # then the uses those items take part in: an obtainable item's useCreate whose reagents are all obtainable
    while True:
        have = set(got) | set(out)
        grown = False
        for iid, v in w['items'].items():
            r = v.get('useCreate')
            if not isinstance(r, dict) or not r.get('itemId') or r['itemId'] in have or iid not in have:
                continue
            if all(x.get('itemId') in have for x in r.get('reagents', ())):
                out[r['itemId']] = f'use of {iid} (useCreate)'
                grown = True
        if not grown:
            return out


def audit():
    w = presence()
    tokens = runtime_tokens()
    quests = read_pack(CATALOG / 'quests.pack')
    exp = json.loads((ROOT / 'tools/tests/fixtures/QUEST_EXPANSION_REPORT.json').read_text())
    routes = {int(k): v for k, v in exp.get('collectRoutes', {}).items()}
    other_kind = {int(k): v for k, v in exp.get('otherSourceItems', {}).items()}
    # 4.1859 the items only a conditioned creature-loot row gives (a second pass without them): their quests are checked per
    # quest against the rows' condition sets (the quest's allowable races meet a team / race condition).
    # the items a live SmartAI cast creates at its invoker (create spells cast by installed rows): a loot condition's item
    # can rest on them (Alchemist Arbington's Vitreous Focuser 13370, spell 17529)
    _cs = spell_credit_index()[2]
    w['extra_cond_items'] = {i for i, sp in _cs.items() if set(sp) & set(w['casts_live'])}
    # 4.1861 and the items the runtime's own givers hand out (admitted creature ports, summoned goobers, area trigger ports):
    # npcs_riverbreeze_and_silversky's Cenarion Beacon 11511, the condition of the Felwood salve drops
    w['extra_cond_items'] |= set(runtime_given_items(w))
    w['skip_conditioned'] = True
    got0, _ = obtainable_items(w, quests)
    w['skip_conditioned'] = False
    got, got_weak = obtainable_items(w, quests)
    cond_only = got - got0
    got_weak_why = getattr(obtainable_items, 'why', {})
    # 4.1829 spell credits: a creature or quest credited by a spell's KILL_CREDIT / QUEST_COMPLETE (or a spell that triggers
    # one) counts when a held carrier casts that spell (an active SmartAI cast, an obtainable item's use) - verified -, or
    # when the runtime only names the spell (a port, a script table, a gossip cast) - scripted.
    credit_spells, quest_spells, create_spells = spell_credit_index()
    event_summon = getattr(spell_credit_index, 'event_summon', {})
    cast_live, cast_ref = set(w['casts_live']), set(tokens) | set(w['casts_weak'])
    for s_ in _table_rows(INCLUDE / 'local_item_use_spells_generated.inc'):
        for r in s_:
            if len(r) >= 2:
                (cast_live if r[0] in got else cast_ref).add(r[1])
    for iid, v in w['items'].items():
        for k in ('useTarget', 'useEvent', 'useCreate', 'useSpell'):
            r = v.get(k)
            if isinstance(r, dict) and r.get('spellId'):
                (cast_live if iid in got else cast_ref).add(r['spellId'])
    # recipes a character casts: the trainer-taught spells (local_trainer_spells_generated.inc) and an obtainable recipe
    # item's teachRecipe (verified), the crafting path applies their KILL_CREDIT at the crafter (4.1222)
    tp = INCLUDE / 'local_trainer_spells_generated.inc'
    if tp.exists():
        cast_ref |= {int(l.strip().rstrip(',').rstrip('u')) for l in tp.read_text().splitlines() if l.strip()[:1].isdigit()}
    for iid, v in w['items'].items():
        tr = v.get('teachRecipe')
        if isinstance(tr, dict) and tr.get('spellId'):
            (cast_live if iid in got else cast_ref).add(tr['spellId'])
    # 4.1835 the spells an admitted creature port casts (creature_ports.json "spells": the port's C++ casts them - the
    # Shadowmoon Tuber node's chest, Freya's elder chests), the port's creature held
    _report = json.loads((ROOT / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json').read_text())
    _admitted = set(_report.get('creaturePorts', {}).get('admitted', ()))
    _ports = json.loads((HERE / 'creature_ports.json').read_text())
    for port in (_ports if isinstance(_ports, list) else _ports.get('ports', [])):
        if isinstance(port, dict) and port.get('entry') in _admitted:
            (cast_live if port['entry'] in w['creatures'] else cast_ref).update(
                x for x in port.get('spells', ()) if isinstance(x, int))
    cast_ref |= cast_live
    # 4.1837 a credit / quest event that only SMART_EVENT_SPELLHIT rows give (event 8 with its spell, or a LINK row chained
    # to one) needs that spell to reach the row's owner: a held carrier casts it (cast_live) - as before -, only the
    # runtime names it (cast_ref) - scripted -, or nothing in the realm casts it - suspect (the dead quest-item uses of
    # item_use_census.py: Winna's Kitten Carrier and its kind). Credits from any other source keep their verdict.
    gated_live, gated_weak, gated_dead = spellhit_gates(w, cast_live, cast_ref)
    # 4.1833 the objects a held carrier's spell summons (SUMMON_OBJECT_WILD 76, SUMMON_OBJECT_SLOT1-4 104-107, TRANS_DOOR 50)
    # - a summoned chest's loot is real then - and the crafted / salvaged / fished items (profession_items)
    rows_ = getattr(spell_credit_index, 'rows', {})
    cast_objects = {r[110 + k] for sid, r in rows_.items() if sid in cast_live for k in range(3)
                    if r[71 + k] in (50, 76, 104, 105, 106, 107) and r[110 + k] > 0}
    made = profession_items(w, got, cast_objects)
    for i_, why_ in runtime_given_items(w, got).items():
        made.setdefault(i_, why_)
    # 4.1833 the creatures a held carrier's spell summons (SPELL_EFFECT_SUMMON 28, its misc the creature): present then
    cast_creatures = {r[110 + k] for sid, r in rows_.items() if sid in cast_live for k in range(3)
                      if r[71 + k] == 28 and r[110 + k] > 0}
    # 4.1835 the quest credits (CALL_AREAEXPLOREDOREVENTHAPPENS 15 / CALL_GROUPEVENTHAPPENS 26) of the installed rows whose
    # owner a held carrier's spell summons (cast_creatures) or that such an owner's timed list runs: the Common Kitten
    # (Winna's Kitten Carrier -> Corrupted Sabers 4506), the Lunaclaw Spirit (Lunaclaw's death -> Body and Heart 6001/6002).
    cast_quest_refs = set()
    for kind_, owner_, entry_, action_, a_ in smart_rows():
        if action_ in (15, 26) and a_ and a_[0] and \
                ((kind_ == 'npc' and entry_ in cast_creatures) or (kind_ == 'list' and owner_ // 100 in cast_creatures)):
            cast_quest_refs.add(a_[0])
    # 4.1835 quests the hand-written runtime completes from a held carrier, read from its own tables:
    # - spell_area quest completes (local_area_quest_completes_generated.inc {spell, quest}: LocalGameplay's area auras apply
    #   SPELL_EFFECT_QUEST_COMPLETE as the character stands in the area) - the area is in the world;
    # - the Runeforging runes' spell_scripts (local_runeforging.hpp kLocalRuneScriptCredits: a Death Knight's own rune spells
    #   at a Runeforge, kLocalRuneforgeSpawns) - Runeforging: Preparation For Battle 12842;
    # - spell_braziers_hit (local_npc_smart.inc braziersHit on Braziers Hit! 45724, the Torch Tossing Target Bunny's installed
    #   row) when that spell is a live cast - Torch Tossing 11731 / 11921 / 11922 / 11926.
    runtime_quest_events = set()
    aq = INCLUDE / 'local_area_quest_completes_generated.inc'
    if aq.exists():
        runtime_quest_events |= {int(m.group(2)) for m in re.finditer(r'^\{(\d+)u,(\d+)u\}', aq.read_text(), re.M)}
    rf = INCLUDE / 'local_runeforging.hpp'
    if rf.exists():
        t_ = re.search(r'kLocalRuneScriptCredits\[\]\s*=\s*\{(.*?)\};', rf.read_text(), re.S)
        if t_ and 'kLocalRuneforgeSpawns' in rf.read_text():
            runtime_quest_events |= {int(m.group(2)) for m in re.finditer(r'\{(\d+),\s*(\d+)\}', t_.group(1))}
    if 45724 in cast_live and 'braziersHit' in (INCLUDE / 'local_npc_smart.inc').read_text():
        runtime_quest_events |= {11731, 11921, 11922, 11926}
    # 4.1835 the spell clicks that create an item at the clicker (local_vehicle_item_clicks_generated.inc, the runtime's
    # spell-click path): the clicked creature held (present, or summoned by a held carrier's spell) - the Gorged Lurking
    # Basilisk's Basilisk Crystals, the Dead Mage Hunter's Personal Effects.
    vc = INCLUDE / 'local_vehicle_item_clicks_generated.inc'
    if vc.exists():
        for m in re.finditer(r'^\{(\d+)u,(\d+)u,(\d+)u,', vc.read_text(), re.M):
            if int(m.group(1)) in w['creatures'] or int(m.group(1)) in cast_creatures:
                made.setdefault(int(m.group(3)), f'spell click {m.group(2)} on {m.group(1)}')
    # the vehicle kits' quest-ability credits and created items (catalog vehiclekits.idx, read as the gate reads them) and
    # the credits the hand-written runtime gives (patch_quest_catalog.RUNTIME_KILL_CREDITS): scripted carriers
    import patch_quest_catalog as pq
    pq.load_summoned_vehicles(CATALOG)
    runtime_credits = set(pq.VEHICLE_CREDITS) | set(pq.RUNTIME_KILL_CREDITS)
    # 4.1833 the carriers of those credits, proven in the shipped world: a vehicle kit's quest-ability credit when a vehicle
    # of that kit (vehicles.idx entry -> Vehicle.dbc id = vehiclekits.idx id) is held; a hand-written object / creature
    # script's credit (RUNTIME_KILL_CREDITS named go_* / npc_*) when an entry with that ScriptName is held.
    import struct as _st
    runtime_credit_live = {}
    kit_of = defaultdict(set)
    vp, kp = CATALOG / 'vehicles.idx', CATALOG / 'vehiclekits.idx'
    if vp.exists() and kp.exists():
        d = vp.read_bytes()
        magic, count, width = _st.unpack_from('<8sII', d, 0)
        for i in range(count):
            e, vid = _st.unpack_from('<II', d, 16 + i * width)
            kit_of[vid].add(e)
        d = kp.read_bytes()
        magic, count, width = _st.unpack_from('<8sII', d, 0)
        if magic == b'WPVKIT2\0':
            from patch_vehicle_catalog import SCRIPTED_ABILITY_CREDITS
            for i in range(count):
                kid = _st.unpack_from('<I', d, 16 + i * width)[0]
                held = sorted(kit_of.get(kid, set()) & w['creatures'])
                if not held:
                    continue
                for slot in range(6):
                    hit, credit = _st.unpack_from('<II', d, 16 + i * width + 24 + slot * 56 + 48)
                    creds = set()
                    if credit and hit not in (0xFFFFFFFF, 0xFFFFFFFD, 0xFFFFFFFC):
                        creds.add(credit & 0x7FFFFFFF)
                    if hit == 0xFFFFFFFD:
                        creds |= set(SCRIPTED_ABILITY_CREDITS.get(credit, ()))
                    for c_ in creds:
                        runtime_credit_live.setdefault(c_, f'vehicle {held[0]} quest ability')
    scripted_entries = defaultdict(set)
    for t in archive_table('world_script_source_sql.tar.gz', 'gameobject_template'):
        if t.get('scriptname'):
            scripted_entries[t['scriptname']].add(('go', t['entry']))
    for t in archive_table('world_source_sql.tar.gz', 'creature_template'):
        if t.get('scriptname'):
            scripted_entries[t['scriptname']].add(('npc', t['entry']))
    for c_, label in pq.RUNTIME_KILL_CREDITS.items():
        name = label.split(' ')[0]
        for kind, e in scripted_entries.get(name, ()):
            if (kind == 'go' and e in w['objects']) or (kind == 'npc' and e in w['creatures']):
                runtime_credit_live.setdefault(c_, f'{name} on held {kind} {e}')
    for i_ in set(pq.VEHICLE_ITEMS) - set(got):
        got_weak_why.setdefault(i_, 'vehicle kit item')
    got_weak = set(got_weak) | (set(pq.VEHICLE_ITEMS) - set(got))
    # an item used on a creature that credits it (items.pack useTarget / useSpell credits): the item obtainable and its
    # target creature in the world - verified; otherwise scripted
    use_credit_live, use_credit_ref = set(), set()
    for iid, v in w['items'].items():
        for k in ('useTarget', 'useSpell', 'useEvent'):
            r = v.get(k)
            if not isinstance(r, dict):
                continue
            creds = {c if isinstance(c, int) else c.get('entry', 0) for c in r.get('credits', ())} - {0}
            if not creds:
                continue
            ents = {x.get('entry') for x in r.get('rules', ()) if isinstance(x, dict) and x.get('entry')}
            live = iid in got and (not ents or ents & w['creatures'])
            (use_credit_live if live else use_credit_ref).update(creds)

    # 4.1835 the credits a carried item's aura gives (patch_quest_catalog.HAVE_ITEM_CREDITS, the runtime's
    # kLocalHaveItemCredits: spell_gen_have_item_auras' KilledMonsterCredit as the item is carried) - the item obtainable
    have_item_live = {c_ for i_, c_ in pq.HAVE_ITEM_CREDITS.items() if i_ in got or i_ in made}

    def spell_verdict(spells):
        if spells & cast_live:
            return 'verified'
        if spells & cast_ref:
            return 'scripted'
        return None
    # 4.1854 Player::GetNPCIfCanInteractWith: a giver / ender must react above REP_UNFRIENDLY to some allowed race / class
    # (quest_contact_reaction.py: template relations or reputation rank, with the forced reactions the realm carries).
    from quest_contact_reaction import contact_blocked
    from patch_quest_catalog import Factions
    contact_refused = contact_blocked(quests, read_pack(CATALOG / 'npcs.pack'), set(got) | set(made), Factions(DBC_DEFAULT))
    out, reasons_count = {}, Counter()
    for qid, q in sorted(quests.items()):
        verdicts, reasons, weak = [], [], []
        if qid in contact_refused:
            reasons.append(contact_refused[qid])
            verdicts.append('suspect')

        def creature_path(entry, what):
            gated = ('credit', entry) in gated_weak or ('credit', entry) in gated_dead
            if entry in w['creatures'] or w['credit_of'].get(entry) or (entry in w['credits_live'] and not gated) or \
                    entry in cast_creatures:
                return 'verified'
            if entry in w['dead_summons'] or entry in w['credits_dead']:
                reasons.append(f'{what} {entry}: only rows of an owner the world does not hold summon or credit it')
                return 'suspect'
            if entry in use_credit_live or entry in runtime_credit_live or entry in have_item_live:
                return 'verified'
            sv = spell_verdict(credit_spells.get(entry, set()) | event_summon.get(entry, set()))
            if sv:
                if sv == 'scripted':
                    weak.append(f'{what} {entry}: credit spell only named by the runtime')
                return sv
            if ('credit', entry) in gated_weak:  # 4.1837
                weak.append(f'{what} {entry}: SPELLHIT credit, spell {sorted(gated_weak[("credit", entry)])[:2]} only named by the runtime')
                return 'scripted'
            if entry in use_credit_ref:
                weak.append(f'{what} {entry}: item-use credit, item or target not live')
                return 'scripted'
            if entry in runtime_credits:
                weak.append(f'{what} {entry}: hand-written runtime / vehicle credit')
                return 'scripted'
            if entry in w['weak']:
                weak.append(f'{what} {entry}: weak presence (summon / port)')
                return 'scripted'
            if entry in w['credits_weak']:
                weak.append(f'{what} {entry}: weak credit (port / script row)')
                return 'scripted'
            if ('credit', entry) in gated_dead:  # 4.1837
                reasons.append(f'{what} {entry}: only SPELLHIT rows of spell {sorted(gated_dead[("credit", entry)])[:2]} give it, '
                               f'and nothing in the realm casts that spell')
                return 'suspect'
            if entry in tokens:
                weak.append(f'{what} {entry}: runtime token only')
                return 'scripted'
            reasons.append(f'{what} {entry}: not spawned, not summoned, no present KillCredit or credit spell cast, '
                           f'not named by the runtime')
            return 'suspect'

        def object_path(entry, what):
            if entry in w['objects']:
                return 'verified'
            if entry in w['weak_objects']:
                weak.append(f'{what} {entry}: weak object (summoned / scripted placement)')
                return 'scripted'
            if entry in tokens:
                weak.append(f'{what} {entry}: object runtime token only')
                return 'scripted'
            reasons.append(f'{what} {entry}: not placed, not summoned, not named by the runtime')
            return 'suspect'

        if q.get('giverEntry'):
            verdicts.append(creature_path(q['giverEntry'], 'giver'))
        elif q.get('giverObject'):
            verdicts.append(object_path(q['giverObject'], 'giver object'))
        if q.get('turnInEntry'):
            verdicts.append(creature_path(q['turnInEntry'], 'ender'))
        elif q.get('turnInObject'):
            verdicts.append(object_path(q['turnInObject'], 'ender object'))
        for o in q['objectives']:
            t, e = o['type'], o['entry']
            if t in ('kill', 'talk'):
                verdicts.append(creature_path(e, t))
            elif t == 'object':
                verdicts.append(object_path(e, 'object'))
            elif t == 'pvp':
                # P15 RequiredPlayerKills: LocalGameplay::pvpKillQuestCredit (KillRewarder -> Player::KilledPlayerCredit) in the zone.
                verdicts.append('verified')
            elif t == 'event':
                if q.get('exploreTriggers'):
                    verdicts.append('verified')
                elif qid in w['quest_refs'] or (qid in w['events_live'] and ('event', qid) not in gated_weak and
                                                 ('event', qid) not in gated_dead) or qid in cast_quest_refs or qid in runtime_quest_events:
                    verdicts.append('verified')
                elif ('event', qid) in gated_weak:  # 4.1837
                    weak.append(f'event: SPELLHIT row, spell {sorted(gated_weak[("event", qid)])[:2]} only named by the runtime')
                    verdicts.append('scripted')
                elif ('event', qid) in gated_dead and not spell_verdict(quest_spells.get(qid, set())):
                    reasons.append(f'event: only SPELLHIT rows of spell {sorted(gated_dead[("event", qid)])[:2]} give it, and '
                                   f'nothing in the realm casts that spell')
                    verdicts.append('suspect')
                elif spell_verdict(quest_spells.get(qid, set())):
                    sv = spell_verdict(quest_spells.get(qid, set()))
                    if sv == 'scripted':
                        weak.append('event: quest-complete spell only named by the runtime')
                    verdicts.append(sv)
                elif qid in w['events_weak']:
                    weak.append('event: weak event carrier (port / script row)')
                    verdicts.append('scripted')
                elif qid in w['events_dead'] and qid not in tokens:
                    reasons.append('event: only rows of an owner the world does not hold credit the quest')
                    verdicts.append('suspect')
                elif qid in tokens:
                    weak.append('event: quest id runtime token only')
                    verdicts.append('scripted')
                else:
                    reasons.append('event: no explore trigger, object or item record or runtime reference names the quest')
                    verdicts.append('suspect')
            elif t == 'collect':
                if q.get('startItem', {}).get('itemId') == e:
                    verdicts.append('verified')  # given at acceptance
                    continue
                route = routes.get(e)
                if route == 'loot' and e in cond_only and e not in w['creature_loot'] and e not in w['object_loot'] and \
                        e not in made and not cond_item_for_quest(w, e, q, quests):
                    reasons.append(f'collect {e}: only conditioned loot rows give it, and no condition set can hold for '
                                   f'this quest\'s characters')
                    verdicts.append('suspect')
                elif route == 'loot':
                    if e in w['creature_loot'] or e in w['object_loot'] or e in got or e in made:
                        verdicts.append('verified')
                    elif e in w['scripted_loot'] or e in got_weak:
                        weak.append(f'collect {e}: loot route via ' + ('scripted loot table' if e in w['scripted_loot'] else 'weak source ' + str(got_weak_why.get(e, '?'))))
                        verdicts.append('scripted')
                    else:
                        reasons.append(f'collect {e}: loot route, no present creature or placed object holds it')
                        verdicts.append('suspect')
                elif route == 'chest':
                    if e in w['object_loot'] or e in w['creature_loot'] or e in got or e in made:
                        verdicts.append('verified')
                    elif e in tokens or e in got_weak:
                        weak.append(f'collect {e}: chest route via ' + ('weak source ' + str(got_weak_why.get(e, '?')) if e in got_weak else 'runtime token'))
                        verdicts.append('scripted')
                    else:
                        reasons.append(f'collect {e}: chest route, no placed object holds it')
                        verdicts.append('suspect')
                elif route in ('use', 'plain', None):
                    # 4.1829 followed through obtainable_items: a placed or present source, or a runtime table only
                    if e in got or e in made or spell_verdict(create_spells.get(e, set())) == 'verified':
                        verdicts.append('verified')
                    elif e in got_weak or other_kind.get(e) in ('craft', 'recipe', 'fishing', 'disenchant') or e in tokens or \
                            spell_verdict(create_spells.get(e, set())):
                        why = ('weak source ' + str(got_weak_why.get(e, '?'))) if e in got_weak else \
                            (other_kind[e] if other_kind.get(e) in ('craft', 'recipe', 'fishing', 'disenchant') else
                             ('create spell only named' if spell_verdict(create_spells.get(e, set())) else 'runtime token'))
                        weak.append(f'collect {e}: {route} route via {why}')
                        verdicts.append('scripted')
                    else:
                        reasons.append(f'collect {e}: {route} route, no present source, item use or runtime table gives it')
                        verdicts.append('suspect')
                elif route in ('reward', 'recipe', 'accept'):
                    verdicts.append('verified')
                else:
                    verdicts.append('unknown')
        if 'suspect' in verdicts:
            cls = 'suspect'
        elif 'unknown' in verdicts:
            cls = 'unknown'
        elif 'scripted' in verdicts:
            cls = 'scripted'
        else:
            cls = 'verified'
        out[qid] = (cls, reasons if cls != 'scripted' else weak)
        for r in (reasons if cls != 'scripted' else ()):
            reasons_count[r.split(' ')[0].rstrip(':')] += 1
    return out, reasons_count


def spellhit_gates(w, cast_live, cast_ref):
    """4.1837 ({credit or quest -> spells}, ..., ...) for the live credits / quest events whose every active row is gated
    by a SMART_EVENT_SPELLHIT (directly, or through SMART_EVENT_LINK rows), split by whether the gating spell is cast by a
    held carrier (live), only named by the runtime (weak) or cast by nothing in the realm (dead). Keys are ('credit', c)
    and ('event', q)."""
    rows, evs = w['rows'], w['row_events']
    # a cast spell's triggered spells (the effect / aura trigger column, two levels) hit as well: The Inventor's Disk's
    # 55161 periodically triggers the Databank's 59728
    srows = getattr(spell_credit_index, 'rows', {})

    def closure(spells):
        out = set(spells)
        frontier = set(spells)
        for _ in range(2):
            nxt = set()
            for sid in frontier:
                r = srows.get(sid)
                if r:
                    nxt |= {r[116 + k] for k in range(3) if r[116 + k] and
                            (r[71 + k] in E_TRIGGER or r[71 + k] == 6 and r[95 + k] in A_TRIGGERS)}
            frontier = nxt - out
            out |= nxt
        return out
    cast_live, cast_ref = closure(cast_live), closure(cast_ref)
    by_owner = defaultdict(dict)
    for i, (kind, owner, entry, action, a) in enumerate(rows):
        by_owner[(kind, owner)][evs[i][0]] = i
    pred = {}
    for i, (kind, owner, entry, action, a) in enumerate(rows):
        link = evs[i][3]
        if link and link in by_owner[(kind, owner)]:
            pred.setdefault(by_owner[(kind, owner)][link], i)

    def gate(i, depth=0):
        _row, event, p1, _link = evs[i]
        if event == 8:
            return p1 or None
        if event == 61 and i in pred and depth < 8:
            return gate(pred[i], depth + 1)
        return None
    live, weak, dead = {}, {}, {}
    for kind_, table, nonrow, current in (('credit', w['credit_rows'], w['nonrow_credits'], w['credits_live']),
                                          ('event', w['event_rows'], w['nonrow_events'], w['events_live'])):
        for key, idx in table.items():
            if key in nonrow or key not in current or not idx:
                continue
            spells = [gate(i) for i in idx]
            if any(s_ is None for s_ in spells):
                continue
            spells = set(spells)
            (live if spells & cast_live else weak if spells & cast_ref else dead)[(kind_, key)] = spells
    return live, weak, dead


def write_report(path: Path = ROOT / 'tools/tests/fixtures/QUEST_RUNTIME_AUDIT_REPORT.json'):
    out, reasons = audit()
    counts = Counter(c for c, _ in out.values())
    rep = {'quests': len(out), 'classes': dict(sorted(counts.items())), 'suspectReasons': dict(reasons.most_common()),
           'suspect': {str(q): r for q, (c, r) in out.items() if c == 'suspect'},
           'scripted': {str(q): r for q, (c, r) in out.items() if c == 'scripted'},
           'unknown': sorted(q for q, (c, _) in out.items() if c == 'unknown')}
    path.write_text(json.dumps(rep, indent=1) + '\n')
    return out, rep


def runtime_suspects():
    """The catalog quests the audit finds a credit path of that the runtime does not carry (patch_quest_catalog.py's
    measure leaves them out); writes tools/tests/fixtures/QUEST_RUNTIME_AUDIT_REPORT.json as it goes, so every quest pass refreshes it."""
    out, _ = write_report()
    return {q for q, (c, _) in out.items() if c == 'suspect'}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--report', type=Path, default=ROOT / 'tools/tests/fixtures/QUEST_RUNTIME_AUDIT_REPORT.json')
    a = p.parse_args()
    _, rep = write_report(a.report)
    print(json.dumps({k: rep[k] for k in ('quests', 'classes', 'suspectReasons')}))


if __name__ == '__main__':
    main()
