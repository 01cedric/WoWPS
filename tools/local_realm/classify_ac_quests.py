#!/usr/bin/env python3
"""4.1679 Which quests can AzerothCore 4e80596 itself offer and complete? (the package 15 measuring rule)

Package 15's bar is accepted quests / the quests AzerothCore can really run. This classifier decides the second
number mechanically from AzerothCore's own data and source, independent of the local catalog:

- a quest AzerothCore disables (`disables` source type 1) is blocked;
- a quest needs a starter that exists: a creature / object starter row whose entry is spawned or summoned by
  something (SmartAI, summon groups, event/waypoint/spell scripts, a summon spell effect, a vehicle accessory, or
  any C++ reference), a starting item with a source, or a script that offers it (SMART_ACTION_OFFER_QUEST, a
  SPELL_EFFECT_QUEST_START, or a C++ reference to the quest id);
- likewise an ender (or QUEST_FLAGS_AUTOCOMPLETE);
- every kill / credit objective needs a creature or object that exists, or a credit source (killcredit1/2, a
  KILL_CREDIT spell effect, SMART_ACTION_CALL_KILLEDMONSTER, SCRIPT_COMMAND_KILL_CREDIT, a C++ reference);
- every required item needs a source (a loot table whose owner exists, a vendor, a quest's reward or start item, a
  create-item spell effect, SMART_ACTION_ADD_ITEM, SCRIPT_COMMAND_CREATE_ITEM, an achievement reward, a C++
  reference);
- a QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT quest needs something that completes it (an area trigger relation,
  SMART_ACTION_CALL_AREAEXPLOREDOREVENTHAPPENS / CALL_GROUPEVENTHAPPENS, SCRIPT_COMMAND_QUEST_EXPLORED,
  SPELL_EFFECT_QUEST_COMPLETE, a C++ reference);
- a spawn or an event quest relation that only a world event AzerothCore never starts by itself places does not
  count (dead_events);
- a quest whose previous quest is blocked is blocked;
- a heroic / 25-man variant exists where its normal creature does; quests whose kill target only a raid's variant
  is are listed apart ("difficultyOnly"): AzerothCore completes them, the local realm runs 10-man raids.

Every check is conservative, so the blocked set is a lower bound. 4.1709: a C++ id counts only where AzerothCore's code
creates, credits or completes it (cpp_integers: a literal or named constant in a SummonCreature / KilledMonsterCredit /
AreaExploredOrEventHappens / AddItem ... call); 4.1679 had counted any literal on a line naming its kind. What no mechanical check can see is listed in quest_ac_blocked_manual.json with its reason.

Usage: classify_ac_quests.py <client dbc directory> --azerothcore <checkout> [--output tools/tests/fixtures/QUEST_AC_BLOCKED_REPORT.json]
"""
import argparse
import json
import re
import sys
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from patch_quest_catalog import load_tables, dbc_rows  # noqa: E402

REVISION = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
REVISION_DATE = '2026-09-04'  # the revision's last database update (data/sql/updates/db_world/2026_09_04_02.sql)
# Spell.dbc (3.3.5a) columns: Effect[3], EffectItemType[3], EffectMiscValue[3].
S_EFFECT, S_ITEM, S_MISC = 71, 107, 110
S_TRIGGER = 116  # 4.1720 EffectTriggerSpell[3]
SUMMON_CREATURE_EFFECTS = {28, 56, 41, 42, 112}  # SUMMON, SUMMON_PET, (old guardian/totem slots), SUMMON_DEAD_PET
SUMMON_OBJECT_EFFECTS = {50, 76, 104, 105, 106, 107}  # TRANS_DOOR, SUMMON_OBJECT_WILD, SUMMON_OBJECT_SLOT1-4
CREATE_ITEM_EFFECTS = {24, 34, 59, 66, 157}  # CREATE_ITEM, CHANGE_ITEM, CREATE_RANDOM_ITEM, CREATE_MANA_GEM, CREATE_ITEM_2
KILL_CREDIT_EFFECTS = {90, 134}  # KILL_CREDIT, KILL_CREDIT2
SEND_EVENT_EFFECT = 61  # 4.1749
# 4.1749 the game object data fields that hold an event id, by type: CHEST data6, GOOBER data2, CAMERA data1, TRANSPORT
# data2-? and the event-driven types (capture points, destructibles) in full.
GO_EVENT_FIELDS = {3: (6,), 10: (2,), 13: (1,), 11: (2, 4, 6, 8), 15: (5, 6), 29: 'all', 33: 'all', 30: 'all'}
QUEST_COMPLETE_EFFECT, QUEST_START_EFFECT = 16, 150
QUEST_FLAGS_AUTOCOMPLETE = 0x00010000
SPECIAL_FLAGS_EXPLORATION_OR_EVENT = 0x2
EXTRA_LOOT = ('pickpocketing_loot_template', 'skinning_loot_template', 'fishing_loot_template', 'disenchant_loot_template',
              'prospecting_loot_template', 'milling_loot_template', 'spell_loot_template', 'mail_loot_template',
              'item_loot_template', 'player_loot_template')
CHECKOUT_TABLES = EXTRA_LOOT + ('areatrigger_involvedrelation', 'vehicle_accessory', 'vehicle_template_accessory',
                                'achievement_reward', 'spell_scripts', 'waypoint_scripts', 'npc_vendor', 'disables',
                                'creature_summon_groups')


# 4.1709 the C++ calls that make an id real: a creature / object comes into the world, a credit or a quest status is
# given, an item is created (kind -> function names). A literal in a switch case, a FindNearestCreature, a
# GetQuestStatus check or a plain comparison does not create anything and no longer counts (the 4.1679 scan counted
# any literal on a line that named its kind, which made e.g. the AV wing commanders and Vaelan "spawned").
CPP_CALLS = {
    'creature': ('SummonCreature', 'DoSummon', 'DoSummonFlyer', 'DoSpawnCreature', 'SpawnCreature', 'AddCreature',
                 'KilledMonsterCredit', 'KilledMonster', 'CastedCreatureOrGO', 'RewardPlayerAndGroupAtEvent',
                 'TalkedToCreature', 'UpdateEntry', 'SummonCreatureToPosition', 'AddSpiritGuide', 'SummonTrigger',
                 'SendObjectiveComplete'),  # OPvPCapturePoint / BfCapturePoint::SendObjectiveComplete -> KilledMonsterCredit
    'object': ('SummonGameObject', 'AddObject', 'AddGameObject', 'CastedCreatureOrGO', 'SpawnGameObject'),
    'quest': ('AreaExploredOrEventHappens', 'GroupEventHappens', 'CompleteQuest', 'AddQuest', 'AddQuestAndCheckCompletion',
              'RewardQuest', 'GetQuestTemplate', 'SetQuestStatus', 'SendQuestGiverQuestDetails'),
    'item': ('AddItem', 'StoreNewItemInBestSlots', 'StoreNewItem', 'CanStoreNewItem', 'CreateItem', 'AddItemToSlot'),
    # 4.1720 the calls that cast or apply a spell: a kill-credit spell counts only when something casts it
    'spell': ('CastSpell', 'CastCustomSpell', 'AddAura', 'DoCast', 'DoCastSelf', 'DoCastVictim', 'DoCastAOE',
              'DoCastToAllHostilePlayers', 'DoCastRandomTarget', 'DoCastOnFarAwayPlayers', 'SetAuraStack', 'CastSpellOnTarget'),
    # 4.1749 the calls that send an event (event_scripts): Map::ScriptsStart(sEventScripts, id, ...), ProcessEvent
    'event': ('ScriptsStart', 'ProcessEvent', 'SendEvent', 'EventInform'),
}


def _cpp_strip(text):
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text)


def _call_args(text, at):
    """the argument text of the call whose '(' is at index at (balanced parentheses)."""
    depth = 0
    for i in range(at, len(text)):
        c = text[i]
        if c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
            if depth == 0:
                return text[at + 1:i]
    return text[at + 1:]


def _initializers(text, name):
    """the brace bodies of `name ... = {`, `name[...] = {` and `name {` initializers in text."""
    out = []
    # a declaration only (an array `name[...] = {` / `name[] {`, or `name = {`): a bare `name {` is a block
    for m in re.finditer(r'\b%s\b\s*(?:(?:\[[^\]]*\]\s*)+(?:=\s*)?|=\s*)\{' % re.escape(name), text):
        depth, i = 0, m.end() - 1
        while i < len(text):
            if text[i] == '{':
                depth += 1
            elif text[i] == '}':
                depth -= 1
                if depth == 0:
                    break
            i += 1
        out.append(text[m.end():i])
    return out


def cpp_integers(source: Path):
    """4.1709 kind -> the ids AzerothCore's C++ really creates, credits or completes: an integer literal (three or more
    digits) or a named constant (enum member, constexpr, #define) used as an argument of a CPP_CALLS call. An array /
    initializer named in such a call (BG_AV_CreatureInfo[i].entry), or iterated by a range-for whose variable is
    ("for (auto const& s : Summons) SummonCreature(s.entry, ...)"), gives all of its ids. Functions that pass a
    parameter on are not followed: the common parameter names (player, id, entry) made almost every function a
    "wrapper" and every gossip menu id a quest."""
    found = {kind: set() for kind in CPP_CALLS}
    files = {}
    for base in ('src/server/scripts', 'src/server/game'):
        for path in (source / base).rglob('*'):
            if path.suffix in ('.cpp', '.h') and path.is_file():
                files[path] = _cpp_strip(path.read_text(errors='replace'))
    # named constants only (UPPER_CASE enum members, constexpr, #define): a local `uint32 entry = 615;` must not make
    # every `entry` argument elsewhere mean 615
    define = re.compile(r'\b([A-Z][A-Z0-9_]{2,})\s*=\s*(\d{3,7})\b|#define\s+([A-Z][A-Z0-9_]{2,})\s+(\d{3,7})\b')
    dir_defs = defaultdict(lambda: defaultdict(set))
    global_defs = defaultdict(set)
    dir_text = defaultdict(str)
    dir_macros = defaultdict(lambda: defaultdict(str))
    for path, text in files.items():
        dir_text[path.parent] += '\n' + text
        for m in re.finditer(r'#define\s+([A-Za-z_]\w*)[ \t]+([^\n]+)', text):  # 4.1709 a macro's body
            dir_macros[path.parent][m.group(1)] += ' ' + m.group(2)
        for m in define.finditer(text):
            name, value = (m.group(1), m.group(2)) if m.group(1) else (m.group(3), m.group(4))
            dir_defs[path.parent][name].add(int(value))
            global_defs[name].add(int(value))
    number = re.compile(r'(?<![\w.])(\d{3,7})(?![\w.])')
    ident = re.compile(r'\b([A-Za-z_]\w*)\b')
    cache = {}

    assigned_cache = {}

    def assigned(text_key, name):
        """4.1709 the right-hand sides a variable or member is given in its own file (`credit = NPC_CREDIT_EARTH;`,
        `questId = QUEST_X;`): a call that names the variable uses them (zone_shadowmoon_valley's KilledMonsterCredit(
        credit), childrens_week's CompleteQuest(questId))."""
        key = (text_key, name)
        if key not in assigned_cache:
            text = files[text_key]
            rhs = [m.group(1) for m in  # `name = X;`, or an if-init `if (uint32 name = (...))` ending its line
                   re.finditer(r'(?<![\w.>])%s\s*=(?!=)\s*([^;{}]*?)(?:;|\)\s*\n)' % re.escape(name), text)]
            # the case labels of a switch on the variable (zone_icecrown's switch (currentQuest) case QUEST_BFV_...:)
            for m in re.finditer(r'\bswitch\s*\(\s*%s\s*\)\s*\{' % re.escape(name), text):
                depth, i = 0, m.end() - 1
                while i < len(text):
                    if text[i] == '{':
                        depth += 1
                    elif text[i] == '}':
                        depth -= 1
                        if depth == 0:
                            break
                    i += 1
                rhs += re.findall(r'\bcase\s+([A-Z][A-Z0-9_]{2,}|\d{3,7})\s*:', text[m.end():i])
            assigned_cache[key] = ' '.join(rhs)
        return assigned_cache[key]

    def resolve(args, path, depth=0):
        key = (args, path, depth)
        if key in cache:
            return cache[key]
        folder = path.parent
        ids = {int(n) for n in number.findall(args)}
        scope, local = dir_text[folder], dir_defs[folder]
        for name in set(ident.findall(args)):
            if name in local:
                ids |= local[name]
            elif len(global_defs.get(name, ())) == 1:
                ids |= global_defs[name]
            if depth < 2:
                bodies = _initializers(scope, name)
                if dir_macros[folder].get(name):
                    bodies.append(dir_macros[folder][name])
                if not bodies:  # a range-for variable: for (... name : ARRAY)
                    for fm in re.finditer(r'for\s*\([^:;()]*\b%s\s*:\s*([A-Za-z_][\w:]*)' % re.escape(name), scope):
                        bodies += _initializers(scope, fm.group(1).split('::')[-1])
                if not name.isupper():  # a variable: what its own file assigns it
                    rhs = assigned(path, name)
                    if rhs:
                        bodies.append(rhs)
                for body in bodies:
                    ids |= resolve(body, path, depth + 1)
        cache[key] = ids
        return ids

    heads = re.compile(r'\b([A-Za-z_]\w*)\s*\(([^()]*)\)\s*(?:const\s*)?(?:override\s*)?\{')
    keywords = {'if', 'for', 'while', 'switch', 'return', 'sizeof', 'catch'}
    for path, text in files.items():
        # 4.1709 a helper in the same file that hands one of its own parameters to such a call (zone_silithus'
        # SummonNPC(me, player, NPC_TEMPLAR_FIRE, ...)) counts as that call within this file only: across files the
        # common parameter names (player, id, entry) would make nearly every function such a helper.
        starts = [(h.start(), h.group(1), set(ident.findall(h.group(2)))) for h in heads.finditer(text)
                  if h.group(1) not in keywords]
        local_calls = {kind: set(names) for kind, names in CPP_CALLS.items()}
        for _round in range(2):
            helpers = {kind: set() for kind in CPP_CALLS}
            for kind, names in local_calls.items():
                pattern = re.compile(r'\b(%s)\s*\(' % '|'.join(sorted(map(re.escape, names))))
                for m in pattern.finditer(text):
                    args = _call_args(text, m.end() - 1)
                    found[kind] |= resolve(args, path)
                    head = None
                    for at, fname, params in starts:
                        if at >= m.start():
                            break
                        head = (fname, params)
                    if head and head[0] not in names and head[1] & set(ident.findall(args)) - {'me', 'player', 'this'}:
                        helpers[kind].add(head[0])
            grown = False
            for kind in local_calls:
                if helpers[kind] - local_calls[kind]:
                    local_calls[kind] |= helpers[kind]
                    grown = True
            if not grown:
                break
    return found


def dead_events(events):
    """The world events AzerothCore 4e80596 never starts by itself (GameEventMgr::CheckOneGameEvent): no holiday, no
    world-state conditions (world_event 0) and a schedule that ended before the revision (or has no length); arena
    seasons are left out (ArenaSeasonMgr starts the configured one). Elemental Invasions, the AQ War Effort, the Arena
    Tournament and the BlizzCon / Zalazane's Fall dates run only on a GM's .event start."""
    # 4.1750 the Scourge Invasion's internal events (world_event 5, GAMEEVENT_INTERNAL: GameEventMgr never starts them
    # from the schedule) start only in WorldState::StartScourgeInvasion, which runs only when m_siData.m_state leaves
    # STATE_0_DISABLED - the saved state's default - through a GM's .worldstate scourgeinvasion (cs_worldstate.cpp
    # SetScourgeInvasionState). Unlike Sun's Reach and the Sunwell gates (WorldState::Load starts those by itself) and the
    # Wintergrasp / Venture Bay defences (their battlefield and outdoor PvP code), nothing starts them on its own.
    scourge_invasion = {g['evententry'] for g in events if g['world_event'] == 5 and
                        (g['description'] or '').startswith('Scourge Invasion')}
    return {g['evententry'] for g in events if not g['holiday'] and not g['world_event'] and
            ((g['end_time'] or '9999') < REVISION_DATE or not g['length'] or not g['occurence']) and
            not (g['description'] or '').startswith('Arena Season')} | scourge_invasion


def classify(tables, spells, cpp, manual, cast_spells=None):
    quests = {q['id']: q for q in tables['quest_template']}
    addon = {a['id']: a for a in tables['quest_template_addon']}
    templates = {t['entry']: t for t in tables['creature_template']}
    gtemplates = {t['entry']: t for t in tables['gameobject_template']}
    items = {i['entry']: i for i in tables['item_template']}
    if cast_spells is None:
        cast_spells = {spell_id for spell_id, _e, _i, _m in spells}

    # Spell effects.
    spell_summons, spell_objects, spell_items, spell_credits = set(), set(), set(), set()
    spell_completes, spell_starts = set(), set()
    for spell_id, effect, item, misc in spells:
        # 4.1749 a creature or object a spell summons exists only when something casts that spell (no SmartAI, script,
        # C++, item, object, trainer, skill line or trigger: the summon never happens), as 4.1720 already required for
        # kill credits. Created items and quest starts / completions keep counting any spell: AzerothCore's C++ casts
        # those through computed ids the scan cannot follow (the Arathi Basin / Alterac Valley credits, the death
        # knights' Runeblade 38631), so requiring a cast there wrongly blocked about 40 quests.
        if True:
            if effect in SUMMON_CREATURE_EFFECTS and misc and spell_id in cast_spells:
                spell_summons.add(misc)
            elif effect in SUMMON_OBJECT_EFFECTS and misc and spell_id in cast_spells:
                spell_objects.add(misc)
            elif effect in CREATE_ITEM_EFFECTS and item:
                spell_items.add(item)
            elif effect in KILL_CREDIT_EFFECTS and misc and spell_id in cast_spells:  # 4.1720 only a spell something casts
                spell_credits.add(misc)
            elif effect == QUEST_COMPLETE_EFFECT and misc:
                spell_completes.add(misc)
            elif effect == QUEST_START_EFFECT and misc:
                spell_starts.add(misc)

    # SmartAI and the script tables.
    smart = defaultdict(set)
    for r in tables['smart_scripts']:
        smart[r['action_type']].add(r['action_param1'])
        if r['action_type'] == 53 and r['action_param4']:  # SMART_ACTION_WP_START's quest: completed at the path's end
            smart['escort'].add(r['action_param4'])
    # 4.1749 an event_scripts row runs only when something sends its event (a cast spell's SEND_EVENT, a game object's
    # event field, a C++ ScriptsStart / ProcessEvent), and a spell_scripts row only when its spell is cast. Before, any
    # row counted: 9718 (event 11225), 12028 (event 17609) and 11969 (event 17499) looked completable though nothing in
    # AzerothCore sends those events.
    sent_events = set(cpp.get('event', ()))
    sent_events |= {misc for spell_id, effect, _item, misc in spells if effect == SEND_EVENT_EFFECT and misc and spell_id in cast_spells}
    for g in tables['gameobject_template']:
        fields = GO_EVENT_FIELDS.get(g['type'])
        if fields == 'all':
            fields = range(24)
        for f in fields or ():
            if g.get('data%d' % f):
                sent_events.add(g['data%d' % f])
    scripts = defaultdict(set)
    for name in ('event_scripts', 'waypoint_scripts', 'spell_scripts'):
        for r in tables[name]:
            if name == 'event_scripts' and r['id'] not in sent_events:
                continue
            if name == 'spell_scripts' and r['id'] not in cast_spells:
                continue
            scripts[r['command']].add(r['datalong'])
    group_summons = {r['entry'] for r in tables['creature_summon_groups']}
    group_objects = {r['entry'] for r in tables['gameobject_summon_groups']}
    accessories = {r['accessory_entry'] for r in tables['vehicle_accessory'] + tables['vehicle_template_accessory']}

    # A spawn that only a world event AzerothCore never starts places (game_event_creature / _gameobject) does not count.
    dead = dead_events(tables['game_event'])
    creature_events, object_events = defaultdict(set), defaultdict(set)
    for r in tables['game_event_creature']:
        if r['evententry'] > 0:
            creature_events[r['guid']].add(r['evententry'])
    for r in tables['game_event_gameobject']:
        if r['evententry'] > 0:
            object_events[r['guid']].add(r['evententry'])
    spawned = {r[k] for r in tables['creature'] for k in ('id1', 'id2', 'id3')
               if r[k] and not (creature_events.get(r['guid']) and creature_events[r['guid']] <= dead)}
    go_spawned = {r['id'] for r in tables['gameobject'] if not (object_events.get(r['guid']) and object_events[r['guid']] <= dead)}
    # SMART_ACTION_UPDATE_TEMPLATE (36) turns an existing creature into its entry.
    summoned = (smart[12] | smart[36] | group_summons | scripts[10] | spell_summons | accessories)
    # A heroic / 25-man variant (difficulty_entry_1-3) exists where its normal creature does.
    variant_of = {t[k]: t['entry'] for t in templates.values() for k in ('difficulty_entry_1', 'difficulty_entry_2',
                                                                          'difficulty_entry_3') if t[k]}

    def creature_exists(entry, variant=True):
        if entry in spawned or entry in summoned or entry in cpp['creature']:
            return True
        return variant and entry in variant_of and creature_exists(variant_of[entry], False)
    spawn_maps = defaultdict(set)
    for r in tables['creature']:
        spawn_maps[r['id1']].add(r['map'])

    def object_exists(entry):
        return entry in go_spawned or entry in smart[50] or entry in group_objects or entry in spell_objects or entry in cpp['object']

    # 4.1749 a SmartAI row acts only when its owner exists in AzerothCore: a creature entry that is spawned, summoned or
    # reached by C++, a spawn guid that is placed, an object likewise, or a timed action list (source type 9) that such an
    # owner calls (CALL_TIMED_ACTIONLIST 80, CALL_RANDOM_TIMED_ACTIONLIST 87, CALL_RANDOM_RANGE_TIMED_ACTIONLIST 88).
    # Before, any row counted, so a credit, summon or quest completion of an owner nothing creates made a quest look
    # completable (Wyrmcult Provocateur 21729's credit 21731 for 10584; 31395's credit 32797 for 13361 / 13400).
    creature_guids = {r['guid'] for r in tables['creature']
                      if not (creature_events.get(r['guid']) and creature_events[r['guid']] <= dead)}
    object_guids = {r['guid'] for r in tables['gameobject']
                    if not (object_events.get(r['guid']) and object_events[r['guid']] <= dead)}

    def owner_exists(r, lists):
        kind, e = r['source_type'], r['entryorguid']
        if kind == 0:
            return creature_exists(e) if e > 0 else -e in creature_guids
        if kind == 1:
            return object_exists(e) if e > 0 else -e in object_guids
        if kind == 9:
            return e in lists
        return True  # area triggers, scenes and the rest
    for _ in range(8):
        lists = set()
        for r in tables['smart_scripts']:
            if r['source_type'] != 9 and owner_exists(r, ()):
                if r['action_type'] == 80:
                    lists.add(r['action_param1'])
                elif r['action_type'] == 87:
                    lists |= {r['action_param%d' % k] for k in range(1, 7)} - {0}
                elif r['action_type'] == 88:
                    lists |= set(range(r['action_param1'], r['action_param2'] + 1))
        acting = defaultdict(set)
        for r in tables['smart_scripts']:
            if owner_exists(r, lists):
                acting[r['action_type']].add(r['action_param1'])
                if r['action_type'] == 53 and r['action_param4']:
                    acting['escort'].add(r['action_param4'])
        if acting == smart:
            break
        smart = acting
        summoned = (smart[12] | smart[36] | group_summons | scripts[10] | spell_summons | accessories)

    # Item sources: a loot table counts when an existing owner uses it.
    creature_loot_ids = set()
    for t in templates.values():
        if creature_exists(t['entry']):
            creature_loot_ids |= {t['lootid'], t['pickpocketloot'], t['skinloot']} - {0}
    go_loot_ids = {t['data1'] for t in gtemplates.values() if t['type'] in (3, 25) and object_exists(t['entry'])}
    references = defaultdict(list)
    for r in tables['reference_loot_template']:
        references[r['entry']].append(r)

    sourced = set()
    # 4.1859 a creature / reference loot row whose conditions (LootItem::AllowedForPlayer) need an item (CONDITION_ITEM 2 /
    # ITEM_EQUIPPED 3) waits until the item conditions can be checked against the other sources (below).
    import loot_conditions
    loot_conds = loot_conditions.load((1, 10))
    item_gated = []

    def gated(source, entry, item):
        conds = loot_conds.get((source, entry, item))
        # 4.1966 every else group needs an aura nothing applies (UNAPPLIED_AURAS): the row never drops.
        if conds:
            groups = defaultdict(list)
            for c in conds:
                groups[c['elseGroup']].append(c)
            dead = [next((c['value1'] for c in g if c['type'] == 1 and not c['negative'] and c['value1'] in UNAPPLIED_AURAS), None)
                    for g in groups.values()]
            if all(dead):
                UNAPPLIED_ITEMS.setdefault(item, UNAPPLIED_AURAS[dead[0]])
                return True
        if conds and any(c['type'] in (2, 3) and not c['negative'] for c in conds):
            item_gated.append((conds, item))
            return True
        return False

    def take(rows, wanted=None, source=0):
        stack = []
        for r in rows:
            if wanted is not None and r['entry'] not in wanted:
                continue
            if r['reference']:
                stack.append(abs(r['reference']))
            elif r['item'] > 0 and not (source == 1 and gated(1, r['entry'], r['item'])):
                sourced.add(r['item'])
        seen = set()
        while stack:
            ref = stack.pop()
            if ref in seen:
                continue
            seen.add(ref)
            for r in references.get(ref, ()):
                if r['reference']:
                    stack.append(abs(r['reference']))
                elif r['item'] > 0 and not (source == 1 and gated(10, r['entry'], r['item'])):
                    sourced.add(r['item'])
    take(tables['creature_loot_template'], creature_loot_ids, 1)
    take(tables['pickpocketing_loot_template'], creature_loot_ids)
    take(tables['skinning_loot_template'], creature_loot_ids)
    take(tables['gameobject_loot_template'], go_loot_ids)
    for name in ('fishing_loot_template', 'disenchant_loot_template', 'prospecting_loot_template', 'milling_loot_template',
                 'spell_loot_template', 'mail_loot_template', 'item_loot_template', 'player_loot_template'):
        take(tables[name])
    sourced |= {r['item'] for r in tables['npc_vendor'] if r['item'] > 0}
    # A quest's start and reward items are a source only while that quest itself can run (the fixpoint below).
    quest_items = {qid: {q[k] for k in ('startitem', 'rewarditem1', 'rewarditem2', 'rewarditem3', 'rewarditem4',
                                        'rewardchoiceitemid1', 'rewardchoiceitemid2', 'rewardchoiceitemid3',
                                        'rewardchoiceitemid4', 'rewardchoiceitemid5', 'rewardchoiceitemid6') if q[k]}
                   for qid, q in quests.items()}
    sourced |= spell_items | smart[56] | scripts[17] | {r['itemid'] for r in tables['achievement_reward'] if r['itemid']}
    sourced |= cpp['item']
    # 4.1859 the item-gated drops: kept when an else group's items have a source (quest start / reward items counted too)
    with_quest_items = sourced | {i for v in quest_items.values() for i in v}
    for conds, item in item_gated:
        groups = defaultdict(list)
        for c in conds:
            groups[c['elseGroup']].append(c)
        if any(all(c['type'] not in (2, 3) or c['negative'] or c['value1'] in with_quest_items for c in g) for g in groups.values()):
            sourced.add(item)

    starters, enders = defaultdict(list), defaultdict(list)
    for r in tables['creature_queststarter']:
        starters[r['quest']].append(('creature', r['id']))
    for r in tables['gameobject_queststarter']:
        starters[r['quest']].append(('object', r['id']))
    for r in tables['game_event_creature_quest']:  # a world event's starters (GameEventMgr), while the event can run
        if r['evententry'] not in dead:
            starters[r['quest']].append(('creature', r['id']))
    for r in tables['game_event_gameobject_quest']:
        if r['evententry'] not in dead:
            starters[r['quest']].append(('object', r['id']))
    for r in tables['creature_questender']:
        enders[r['quest']].append(('creature', r['id']))
    for r in tables['gameobject_questender']:
        enders[r['quest']].append(('object', r['id']))
    item_starts = defaultdict(list)
    for i in items.values():
        if i['startquest']:
            item_starts[i['startquest']].append(i['entry'])
    trigger_completes = {r['quest'] for r in tables['areatrigger_involvedrelation']}
    disabled = {r['entry'] for r in tables['disables'] if r['sourcetype'] == 1}
    script_offers = smart[7] | spell_starts
    event_completes = trigger_completes | smart[15] | smart[26] | smart['escort'] | scripts[7] | spell_completes

    def contact_exists(kind, entry):
        return creature_exists(entry) if kind == 'creature' else object_exists(entry)

    base_sourced = set(sourced)

    def evaluate(sourced, quest_sourced):
        own = {}  # quest -> (reason, kind) from its own data
        difficulty = {}  # quest -> why AzerothCore runs it only in a raid difficulty above 10-man normal
        for qid, q in quests.items():
            a = addon.get(qid, {})
            reason = None
            if qid in disabled:
                reason = ('disabled in AzerothCore (disables)', 'blocked')
            elif qid in manual:
                reason = (manual[qid], 'blocked')
            else:
                # 4.1780 a starting item only the quest's own start / reward items give cannot start it (11400's "Honorary Brewer"
                # Hand Stamp, Brew of the Month Club's form, Sayge's Fortunes: Player::GiveQuestSourceItem runs at the acceptance).
                offered = any(contact_exists(k, e) for k, e in starters[qid]) or \
                    any(i in base_sourced or quest_sourced.get(i, set()) - {qid} for i in item_starts[qid]) or \
                    qid in script_offers or qid in cpp['quest']
                ended = any(contact_exists(k, e) for k, e in enders[qid]) or q['flags'] & QUEST_FLAGS_AUTOCOMPLETE or qid in cpp['quest']
                if not offered:
                    if starters[qid] or item_starts[qid]:
                        reason = ('no starter AzerothCore spawns, summons or sources (%s)' % ', '.join(
                            '%s %d' % (k, e) for k, e in starters[qid] + [('item', i) for i in item_starts[qid]]), 'blocked')
                    else:
                        reason = ('no starter in AzerothCore (no relation, item, script or spell offers it)', 'blocked')
                elif not ended:
                    reason = ('no ender in AzerothCore (%s)' % (', '.join('%s %d' % c for c in enders[qid]) or 'no relation or script'),
                              'blocked')
                if reason is None:
                    for n in range(1, 5):
                        entry = q['requirednpcorgo%d' % n]
                        if not entry:
                            continue
                        if entry < 0:
                            if not object_exists(-entry):
                                reason = ('objective object %d never placed or summoned in AzerothCore' % -entry, 'blocked')
                                break
                            continue
                        credited = entry in spell_credits or entry in cpp['creature'] or entry in smart[33] or entry in scripts[8] or \
                            any(creature_exists(t['entry']) for t in credit_owners.get(entry, ()))
                        if not creature_exists(entry) and not credited:
                            reason = ('kill target %d never spawned, summoned or credited in AzerothCore' % entry, 'blocked')
                            break
                        if not credited and not creature_exists(entry, False) and \
                                spawn_maps.get(variant_of.get(entry, 0), set()) & raid_maps:
                            difficulty[qid] = 'kill target %d exists only in a 25-man or heroic raid difficulty' % entry
                if reason is None:
                    for n in range(1, 7):
                        item = q['requireditemid%d' % n]
                        if item and item not in sourced and item not in quest_items[qid]:
                            reason = ('required item %d has no source in AzerothCore' % item + (
                                ' (its loot needs a CONDITION_AURA: %s)' % UNAPPLIED_ITEMS[item] if item in UNAPPLIED_ITEMS else ''), 'blocked')
                            break
                if reason is None and a.get('specialflags', 0) & SPECIAL_FLAGS_EXPLORATION_OR_EVENT and qid not in event_completes \
                        and qid not in cpp['quest']:
                    reason = ('event/exploration quest nothing in AzerothCore completes', 'blocked')
            if reason:
                own[qid] = reason

        # Chains: a quest whose previous quest is blocked is blocked.
        result = dict(own)
        changed = True
        while changed:
            changed = False
            for qid in quests:
                if qid in result:
                    continue
                prev = abs(addon.get(qid, {}).get('prevquestid', 0) or 0)
                if prev and prev in result:
                    result[qid] = ('previous quest %d: %s' % (prev, result[prev][0].split(': ', 1)[-1]
                                                              if result[prev][0].startswith('previous quest') else result[prev][0]),
                                   result[prev][1])
                    changed = True
                elif prev and prev not in quests:
                    result[qid] = ('previous quest %d not in AzerothCore' % prev, 'blocked')
                    changed = True
        return result, difficulty

    result = {}
    while True:  # 4.1679 fixpoint: drop the item sources of quests found blocked, until nothing changes
        sourced = base_sourced | {i for qid, held in quest_items.items() if qid not in result for i in held}
        quest_sourced = defaultdict(set)  # 4.1780 item -> the runnable quests whose start / reward items give it
        for qid, held in quest_items.items():
            if qid not in result:
                for i in held:
                    quest_sourced[i].add(qid)
        again, difficulty = evaluate(sourced, quest_sourced)
        if again == result:
            break
        result = again
    return result, {q: r for q, r in difficulty.items() if q not in result}


def spells_cast(tables, base, cpp, dbc_spells, server_spells, skill_spells=frozenset()):
    """4.1720 the spells something in AzerothCore casts or applies: a SmartAI cast / aura action, a script table's
    CAST_SPELL, a C++ cast call (cpp['spell']), an item's spell, a game object's spell (spellcaster, trap, goober,
    ritual), a creature's spell list, spellclick or addon aura, a spell_area aura, a quest's reward spell, a linked
    spell, or a spell another spell's effect triggers. A kill-credit spell nothing casts gives no credit (Emissary
    credit 45088 for 11537 / 11538)."""
    cast = set(cpp.get('spell', ()))
    for r in tables['smart_scripts']:
        if r['action_type'] in (11, 75, 85, 86, 134):  # CAST, ADD_AURA, SELF_CAST, CROSS_CAST, INVOKER_CAST
            cast.add(r['action_param1'])
    for name in ('event_scripts', 'waypoint_scripts', 'spell_scripts'):
        cast |= {r['datalong'] for r in tables[name] if r['command'] == 15}  # SCRIPT_COMMAND_CAST_SPELL
    for i in tables['item_template']:
        cast |= {i['spellid_%d' % k] for k in range(1, 6)}
    for g in tables['gameobject_template']:
        if g['type'] == 22:  # SPELLCASTER
            cast.add(g['data0'])
        elif g['type'] == 6:  # TRAP
            cast.add(g['data3'])
        elif g['type'] == 10:  # GOOBER
            cast.add(g['data10'])
        elif g['type'] == 18:  # SUMMONING_RITUAL
            cast |= {g['data1'], g['data2']}
    for q in tables['quest_template']:
        cast |= {q['rewardspell'], q['rewarddisplayspell']}
    template = []
    for name, column in (('creature_template_spell', 'spell'), ('npc_spellclick_spells', 'spell_id'),
                         ('spell_area', 'spell'), ('spell_linked_spell', 'spell_effect'),
                         ('playercreateinfo_cast_spell', 'spell')):
        rows = tables.get(name)
        if rows is None:
            rows = list(sql_rows(base / (name + '.sql'), name))
        if name == 'creature_template_spell':
            template = rows  # 4.1966 counted at the end, apart (TEMPLATE_SPELL_OWNERS)
            continue
        cast |= {abs(r.get(column) or 0) for r in rows}
    for name in ('creature_addon', 'creature_template_addon'):
        rows = tables.get(name)
        if rows is None:
            rows = list(sql_rows(base / (name + '.sql'), name))
        for r in rows:
            cast |= {int(a) for a in str(r.get('auras') or '').split() if a.isdigit()}
    # 4.1749 the spells a character learns and casts: trainer spells, every skill line ability (professions, recipes,
    # class spells; SkillLineAbility.dbc) and the starting spells.
    for name in ('npc_trainer', 'trainer_spell', 'playercreateinfo_spell_custom'):
        rows = tables.get(name)
        if rows is None and (base / (name + '.sql')).exists():
            rows = list(sql_rows(base / (name + '.sql'), name))
        cast |= {abs(r.get('spellid') or r.get('spell') or r.get('Spell') or 0) for r in rows or ()}
    cast |= skill_spells
    for row in dbc_spells.values():
        cast |= {row[S_TRIGGER + e] for e in range(3)}
    for r in server_spells:
        cast |= {r.get('effecttriggerspell_%d' % e, 0) for e in (1, 2, 3)}
    # 4.1966 a creature's spell list (creature_template_spell) is a source too; which spells only it names is kept for
    # unapplied_template_auras (CAST_WITHOUT_TEMPLATE, TEMPLATE_SPELL_OWNERS).
    CAST_WITHOUT_TEMPLATE.clear()
    CAST_WITHOUT_TEMPLATE.update(cast)
    TEMPLATE_SPELL_OWNERS.clear()
    for r in template:
        spell = abs(r.get('spell') or 0)
        if spell:
            TEMPLATE_SPELL_OWNERS.setdefault(spell, set()).add(r.get('creatureid') or r.get('creatureID') or r.get('entry'))
    cast |= set(TEMPLATE_SPELL_OWNERS)
    cast.discard(0)
    return cast


CAST_WITHOUT_TEMPLATE, TEMPLATE_SPELL_OWNERS = set(), {}
# 4.1966 aura spell -> its evidence: a CONDITION_AURA (1) of a loot row names an aura nothing in AzerothCore applies
# (unapplied_template_auras); such a row gives nothing (LootItem::AllowedForPlayer fails for every looter).
UNAPPLIED_AURAS = {}
UNAPPLIED_ITEMS = {}  # item -> evidence, for the quest reason


def unapplied_template_auras(tables, dbc: Path, azerothcore: Path):
    """4.1966 the spells that only creature spell lists name (creature_template_spell), every one of whose creatures never runs
    its list. AzerothCore casts a creature's spell list from an AI (TotemAI, PetAI / CombatAI, VehicleAI, a SmartAI or C++
    script) or as a trigger's spell (TempSummon::InitStats' IsTrigger() && m_spells[0]). A creature that holds none of
    these: no spawn, no AIName / ScriptName, no vehicle, not CREATURE_FLAG_EXTRA_TRIGGER, no SmartAI / script / summon group /
    C++ summon - only summon spells whose SummonProperties make a plain TempSummon (Map::SummonCreature's
    `uint32 mask = UNIT_MASK_SUMMON;` for category WILD / ALLY of type NONE / WILD2 / WILD3, no guardian flag 512), so no
    TotemAI (TotemAI::Permissible: `if (creature->IsTotem())`). Both source lines are checked in the checkout each run (the
    evidence names their file:line); a checkout without them classifies nothing here.
    -> {aura spell: evidence}."""
    object_cpp = azerothcore / 'src/server/game/Entities/Object/Object.cpp'
    totem_cpp = azerothcore / 'src/server/game/AI/CoreAI/TotemAI.cpp'
    lines = {}
    for path, needle in ((object_cpp, 'uint32 mask = UNIT_MASK_SUMMON;'), (totem_cpp, 'if (creature->IsTotem())')):
        if not path.exists():
            return {}
        found = [n for n, line in enumerate(path.read_text(errors='replace').splitlines(), 1) if needle in line]
        if not found:
            return {}
        lines[path.name] = found[0]
    templates = {t['entry']: t for t in tables['creature_template']}
    spawned = {r.get('id1', r.get('id')) for r in tables['creature']}
    smart_summoned = {r['action_param1'] for r in tables['smart_scripts'] if r['action_type'] == 12}
    script_summoned = {r['datalong'] for name in ('event_scripts', 'waypoint_scripts', 'spell_scripts') for r in tables.get(name, ())
                       if r['command'] == 10}
    group_summoned = {r['entry'] for r in tables.get('creature_summon_groups', ())}
    props = dbc_rows(dbc / 'SummonProperties.dbc')  # id, category, faction, type, slot, flags
    summoners = defaultdict(list)
    for sid, row in dbc_rows(dbc / 'Spell.dbc').items():
        for e in range(3):
            if row[S_EFFECT + e] in SUMMON_CREATURE_EFFECTS and row[S_MISC + e]:
                summoners[row[S_MISC + e]].append((sid, row[S_EFFECT + e], row[S_MISC + 3 + e]))

    def inert(entry):
        t = templates.get(entry)
        if t is None or entry in spawned or entry in smart_summoned or entry in script_summoned or entry in group_summoned:
            return None
        if t['ainame'] or t['scriptname'] or t['vehicleid'] or t['flags_extra'] & 0x80:
            return None
        ways = summoners.get(entry, ())
        plain = []
        for sid, effect, prop in ways:
            p = props.get(prop)
            if effect != 28 or p is None or p[1] not in (0, 1) or p[3] not in (0, 7, 8) or p[5] & 512:
                return None
            plain.append('spell %d (SummonProperties %d: category %d type %d)' % (sid, prop, p[1], p[3]))
        return plain

    out = {}
    for spell, owners in TEMPLATE_SPELL_OWNERS.items():
        if spell in CAST_WITHOUT_TEMPLATE:
            continue
        ways = {e: inert(e) for e in owners}
        if all(w is not None for w in ways.values()):
            out[spell] = ('aura %d is applied by nothing in AzerothCore: only the spell list of creature %s, summoned only as a '
                          'plain TempSummon by %s (Object.cpp:%d UNIT_MASK_SUMMON; TotemAI.cpp:%d IsTotem), which never casts it'
                          % (spell, ', '.join(str(e) for e in sorted(owners)),
                             '; '.join(w for e in sorted(owners) for w in ways[e]) or 'no spell',
                             lines['Object.cpp'], lines['TotemAI.cpp']))
    return out


credit_owners = {}
raid_maps = set()
# 4.1969 every checkout table the classifier reads (CHECKOUT_TABLES, the script tables, spells_cast's lists, spell_dbc).
PINNED_TABLES = CHECKOUT_TABLES + ('waypoint_scripts', 'gameobject_summon_groups', 'event_scripts', 'creature_template_spell',
                                   'npc_spellclick_spells', 'spell_area', 'spell_linked_spell', 'playercreateinfo_cast_spell',
                                   'creature_addon', 'creature_template_addon', 'npc_trainer', 'trainer_spell',
                                   'playercreateinfo_spell_custom', 'spell_dbc')


class PinnedBase:
    """4.1969 `PinnedBase(ac) / 'table.sql'`: a db_world table as the pinned database holds it - the base dump with the
    pending data/sql/updates applied (build_updated_source_archives.PinnedWorld) - for a table the base dumps carry; another
    name stays the base path (absent, as before). The base dumps alone missed every update after AzerothCore's squash:
    the Waterlogged Recipe 48679's item loot of 2026_08_15_05 (14203 was blocked), Apothecary Hanes' and Bonker Togglevolt's
    quest credits of 2026_07_29_00 / 2026_08_08_00 were read from the pinned archives already (11241 / 11673)."""

    def __init__(self, ac: Path):
        from build_updated_source_archives import PinnedWorld
        self.raw = Path(ac) / 'data/sql/base/db_world'
        self.pinned = PinnedWorld(ac, prefetch=[n for n in PINNED_TABLES if (self.raw / (n + '.sql')).exists()])

    def __truediv__(self, filename: str) -> Path:
        return self.pinned / filename if (self.raw / filename).exists() else self.raw / filename


def reputation_contacts(dbc: Path, tables):
    """4.1852 a function: the classification so far -> {quest: reason} of the runnable quests whose creature contacts
    of a reputation faction no race / class AzerothCore allows the quest can reach above REP_UNFRIENDLY."""
    from reputation_reach import Reputation, reach_all
    templates = dbc_rows(dbc / 'FactionTemplate.dbc')
    race_templates = {race: row[2] for race, row in dbc_rows(dbc / 'ChrRaces.dbc').items() if 1 <= race <= 11}
    rep = Reputation(dbc, templates, race_templates)
    faction_of = {t['entry']: t['faction'] for t in tables['creature_template']}
    names = {t['entry']: t['name'] for t in tables['creature_template']}
    addon = {a['id']: a for a in tables['quest_template_addon']}
    roles = {'starter': defaultdict(list), 'ender': defaultdict(list)}
    for name, role in (('creature_queststarter', 'starter'), ('creature_questender', 'ender')):
        for r in tables[name]:
            if r['id'] in faction_of:
                roles[role][r['quest']].append(r['id'])
    other_starters = {r['quest'] for r in tables['gameobject_queststarter']} | \
        {i['startquest'] for i in tables['item_template'] if i.get('startquest')}
    other_enders = {r['quest'] for r in tables['gameobject_questender']}
    spawned = {r['id1'] if 'id1' in r else r['id'] for r in tables['creature']}
    records = []
    for q in tables['quest_template']:
        a = addon.get(q['id'], {})
        reps = [{'factionId': q[f'rewardfactionid{i}'], 'valueId': q[f'rewardfactionvalue{i}'],
                 'overrideValue': q[f'rewardfactionoverride{i}']} for i in range(1, 6) if q.get(f'rewardfactionid{i}')]
        record = {'id': q['id'], 'allowableRaces': max(0, q['allowableraces']), 'allowableClasses': max(0, a.get('allowableclasses', 0)),
                  'flags': q['flags'], 'specialFlags': a.get('specialflags', 0), 'reputationRewards': reps}
        starters = [faction_of[e] for e in roles['starter'].get(q['id'], ())] + \
            ([None] if q['id'] in other_starters or not roles['starter'].get(q['id']) else [])
        enders = [faction_of[e] for e in roles['ender'].get(q['id'], ())] + \
            ([None] if q['id'] in other_enders or not roles['ender'].get(q['id']) else [])
        records.append((record, starters, enders))

    def blocked(result):
        entries = [(r, s, e) if r['id'] not in result else (r, [], []) for r, s, e in records]
        reached = reach_all(rep, entries, lambda race: [c for c in spawned if c in rep.onkill])
        out = {}
        for i, (r, s, e) in enumerate(entries):
            if r['id'] in result:
                continue
            if any(i in reached[c][1] for c in rep.allowed(r['allowableRaces'], r['allowableClasses']) if c in reached):
                continue
            contacts = sorted({x for x in roles['starter'].get(r['id'], []) + roles['ender'].get(r['id'], [])
                               if rep.reputation_template(faction_of[x])})
            out[r['id']] = 'quest contact %s of a reputation faction stays unfriendly or worse with the reputation AzerothCore ' \
                'gives (Player::GetNPCIfCanInteractWith)' % ', '.join('%s %d' % (names.get(x, '?'), x) for x in contacts)
        return out
    return blocked


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('dbc', type=Path)
    parser.add_argument('--azerothcore', type=Path, required=True)
    parser.add_argument('--output', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/QUEST_AC_BLOCKED_REPORT.json')
    parser.add_argument('--manual', type=Path, default=HERE / 'quest_ac_blocked_manual.json')
    args = parser.parse_args()
    tables = load_tables(HERE / 'world_source_sql.tar.gz', HERE / 'world_script_source_sql.tar.gz')
    base = PinnedBase(args.azerothcore)  # 4.1969 the pinned database's tables, not the base dumps alone
    for name in CHECKOUT_TABLES:
        if name not in tables or name in ('npc_vendor', 'creature_summon_groups'):
            tables[name] = list(sql_rows(base / (name + '.sql'), name))
    for name in ('waypoint_scripts', 'gameobject_summon_groups', 'event_scripts'):
        if name not in tables:
            tables[name] = list(sql_rows(base / (name + '.sql'), name))
    # killcredit1/2 of an existing creature credit the entry they name.
    for t in tables['creature_template']:
        for k in ('killcredit1', 'killcredit2'):
            if t[k]:
                credit_owners.setdefault(t[k], []).append(t)
    manual_data = json.loads(args.manual.read_text()) if args.manual.exists() else {}
    manual = {int(k): v for k, v in manual_data.items() if not k.startswith('_')}
    # The client's Spell.dbc and AzerothCore's serverside spells (spell_dbc): (effect, item type, misc value).
    dbc_spells = dbc_rows(args.dbc / 'Spell.dbc')
    effects = [(sid, row[S_EFFECT + e], row[S_ITEM + e], row[S_MISC + e]) for sid, row in dbc_spells.items()
               for e in range(3)]
    server_spells = list(sql_rows(base / 'spell_dbc.sql', 'spell_dbc'))
    effects += [(r['id'], r['effect_%d' % e], r['effectitemtype_%d' % e], r['effectmiscvalue_%d' % e])
                for r in server_spells for e in (1, 2, 3)]
    raid_maps.update(m for m, row in dbc_rows(args.dbc / 'Map.dbc').items() if row[2] == 2)  # Map.dbc InstanceType MAP_RAID
    cpp = cpp_integers(args.azerothcore)
    for kind, held in manual_data.get('_cppReferences', {}).items():  # ids the C++ reaches by arithmetic (BASE + node)
        cpp[kind].update(int(e) for e in held.get('ids', ()))
    skill_spells = {row[2] for row in dbc_rows(args.dbc / 'SkillLineAbility.dbc').values()}  # 4.1749 SkillLineAbility.dbc Spell
    cast_spells = spells_cast(tables, base, cpp, dbc_spells, server_spells, skill_spells)
    UNAPPLIED_AURAS.clear()
    UNAPPLIED_AURAS.update(unapplied_template_auras(tables, args.dbc, args.azerothcore))  # 4.1966
    result, difficulty = classify(tables, effects, cpp, manual, cast_spells)
    # 4.1852 Player::GetNPCIfCanInteractWith: a quest contact of a faction with reputation talks only above REP_UNFRIENDLY
    # (Unit::GetFactionReactionTo); a quest whose every creature starter or ender stays unfriendly or worse for each race /
    # class it allows, with the reputation AzerothCore's own runnable quests and kills give (reputation_reach.py), is
    # blocked. Fixpoint with classify: a newly blocked quest takes its chain and its reputation with it.
    reputation_blocked = reputation_contacts(args.dbc, tables)
    while True:
        extra = reputation_blocked(result)
        if not extra:
            break
        manual.update(extra)
        result, difficulty = classify(tables, effects, cpp, manual, cast_spells)
    blocked = {q: r for q, (r, kind) in result.items()}
    report = {'revision': REVISION, 'quests': len(tables['quest_template']),
              'acBlockedCount': len(blocked), 'difficultyOnlyCount': len(difficulty),
              'acBlocked': {str(q): blocked[q] for q in sorted(blocked)},
              'difficultyOnly': {str(q): difficulty[q] for q in sorted(difficulty)},
              'note': 'lower bound: a C++ id counts where a summon / spawn / credit / quest / item call uses it (4.1709); generated by '
                      'tools/local_realm/classify_ac_quests.py'}
    args.output.write_text(json.dumps(report, indent=1, sort_keys=True) + '\n')
    print(json.dumps({k: v for k, v in report.items() if not isinstance(v, dict)}))


if __name__ == '__main__':
    main()
