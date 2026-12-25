"""2.75: the smart_scripts rows AzerothCore actually loads.

SmartAIMgr::LoadSmartAIFromDB (SmartScriptMgr.cpp at the pin) skips every row
that fails IsTargetValid or IsEventValid - a data error in one row (a spell id
Spell.dbc and spell_dbc lack, a creature entry that does not exist, a parameter
a struct does not use, a text group the owner never says) drops that row only,
and the rest of the owner's script runs. The generator used to treat such a row
as part of the script and, being unable to reproduce it, left the whole owner
uninstalled. This module mirrors the loader instead, check for check, so the
generator sees the script the reference runs.

The tables that decide which parameters a type uses (CheckUnused*Params), which
event types a creature script may use (SmartAIEventMask, read by position as
the C++ does), which types are handled at all and which events carry an
invoker are parsed from the pinned SmartScriptMgr.h / .cpp in
smart_load_source.tar.gz, not retyped. The quirks stay: a case that returns
IsSAIBoolValid(...) early skips the unused-parameter check and, in the event
switch, every action check after it.
"""

import hashlib
import math
import re
import struct
import tarfile
import tempfile
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
ARCHIVE = HERE / 'smart_load_source.tar.gz'
ARCHIVE_SHA256 = '3ab6ca1492fe10c576938337d12e30af1dfa5515a0f30e0959a0991105a67b03'

MAP_HALFSIZE = 533.33333 * 64 / 2       # GridDefines.h (SIZE_OF_GRIDS * MAX_NUMBER_OF_GRIDS / 2)
SMART_EVENT_PHASE_MAX = 13
SMART_EVENT_PHASE_ALL = 4095
SMART_EVENT_FLAGS_ALL = 0x3FF            # NOT_REPEATABLE | DIFFICULTY_ALL | RESERVED_5/6 | DEBUG_ONLY | DONT_RESET | WHILE_CHARMED
NULL_MOTION_TYPE = 19                    # MotionMaster.h
EVENT_CHARGE = 1003                      # SharedDefines.h
TEMPSUMMON_TIMED_OR_DEAD_DESPAWN, TEMPSUMMON_MANUAL_DESPAWN = 1, 8
MAX_SHEATH_STATE = 3
REACT_AGGRESSIVE = 2
SMARTAI_TEMPLATE_END = 6
FORCED_MOVEMENT_MAX = 4
MAX_POWERS = 7
MAX_MOVE_TYPE = 9
ANIM_TIER_MAX = 5
TO_BE_DECIDED = 5
LOS_HOSTILITY_END = 3
RESPAWN_CONDITION_MAP, RESPAWN_CONDITION_AREA = 1, 2
QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT = 2
SCRIPT_COMMAND_QUEST_EXPLORED = 7
DEFAULT_VISIBILITY_DISTANCE, INTERACTION_DISTANCE = 100.0, 5.5
TYPE_MASK_CREATURE, TYPE_MASK_TIMED_ACTIONLIST = 1, 512
SOURCE_CREATURE, SOURCE_TIMED_ACTIONLIST = 0, 9


def _archive_members():
    data = ARCHIVE.read_bytes()
    assert hashlib.sha256(data).hexdigest() == ARCHIVE_SHA256, 'Unexpected smart_load_source archive'
    out = {}
    with tarfile.open(ARCHIVE) as tar:
        for member in tar.getmembers():
            out[member.name] = tar.extractfile(member).read().decode('utf-8-sig')
    return out


def _struct_fields(lines, start, end):
    """{struct name: [field, ...]} of one union, in declaration order."""
    out, current = {}, []
    for line in lines[start:end]:
        t = line.strip()
        if t.startswith('//'):
            continue
        m = re.match(r'\}\s*(\w+);', t)
        if m:
            out[m.group(1)], current = current, []
            continue
        m = re.match(r'std::array<uint32,\s*(\w+)>\s*(\w+);', t)
        if m:
            n = {'SMART_ACTION_PARAM_COUNT': 6, 'MAX_EQUIPMENT_ITEMS': 3}[m.group(1)]
            current += ['%s[%d]' % (m.group(2), k) for k in range(n)]
            continue
        m = re.match(r'(uint32|SAIBool|PathSource|int32)\s+([\w, ]+);', t)
        if m:
            current += [x.strip() for x in m.group(2).split(',')]
    return out


def parse_reference(header, source):
    """The loader's tables from the pinned SmartScriptMgr.h / .cpp."""
    lines = header.split('\n')

    def union_of(struct_name):
        begin = next(i for i, l in enumerate(lines) if l.startswith('struct ' + struct_name))
        start = next(i for i in range(begin, len(lines)) if lines[i].strip() == 'union')
        depth, i = 0, start + 1
        while True:
            depth += lines[i].count('{') - lines[i].count('}')
            if depth == 0 and lines[i].strip().startswith('};'):
                return start, i
            i += 1
    fields = {}
    for kind, name in (('event', 'SmartEvent'), ('action', 'SmartAction'), ('target', 'SmartTarget')):
        fields[kind] = _struct_fields(lines, *union_of(name))
    enums = {m.group(1): int(m.group(2)) for m in re.finditer(r'\n\s+(SMART_(?:EVENT|ACTION|TARGET)_\w+)\s*=\s*(\d+)', header)}

    def counts(function, cls, kind):
        i = source.index('bool SmartAIMgr::' + function)
        body = source[i:source.index('static std::size_t rawCount', i)]
        result, pending = {}, []
        for line in body.split('\n'):
            t = line.strip()
            if t.startswith('//'):
                continue
            pending += re.findall(r'case (SMART_\w+):', t)
            m = re.search(r'return (NO_PARAMS|sizeof\(%s::(\w+)\))' % cls, t)
            if m and pending:
                n = 0 if m.group(1) == 'NO_PARAMS' else len(fields[kind][m.group(2)])
                for p in pending:
                    result[enums[p]] = n
                pending = []
        return result

    def labels(start, end, after):
        i = source.index(start, after)
        return {enums[x] for x in re.findall(r'case (SMART_\w+):', source[i:source.index(end, i)])}
    event_valid = source.index('bool SmartAIMgr::IsEventValid')
    target_valid = source.index('bool SmartAIMgr::IsTargetValid')
    has_invoker = source.index('bool SmartAIMgr::EventHasInvoker')
    i = header.index('const uint32 SmartAIEventMask')
    type_masks = {'SMART_SCRIPT_TYPE_MASK_' + k: int(v) for k, v in re.findall(r'SMART_SCRIPT_TYPE_MASK_(\w+)\s*=\s*(\d+)', header)}
    positional = []
    for row in re.findall(r'\{\s*([^{}]*?)\s*\}', header[i:header.index('};', i)]):
        mask = row.split(',', 1)[1].strip()
        positional.append(0 if mask == '0' else sum(type_masks[t.strip()] for t in mask.split('+')))
    return {
        'fields': fields, 'enums': enums,
        'eventParams': counts('CheckUnusedEventParams', 'SmartEvent', 'event'),
        'actionParams': counts('CheckUnusedActionParams', 'SmartAction', 'action'),
        'targetParams': counts('CheckUnusedTargetParams', 'SmartTarget', 'target'),
        'handledEvents': labels('uint32 type = e.event.type;', 'if (!CheckUnusedEventParams(e))', event_valid),
        'handledActions': labels('switch (e.GetActionType())', 'if (!CheckUnusedActionParams(e))', event_valid),
        'handledTargets': labels('switch (e.GetTargetType())', 'if (!CheckUnusedTargetParams(e))', target_valid),
        'invokerEvents': labels('switch (event)', 'default:', has_invoker),
        'eventTypeMask': positional,
    }


def _sql(members, name):
    from import_azerothcore import sql_rows
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / name
        path.write_text(members[name])
        return list(sql_rows(path, name[:-4]))


def _dbc_ids(path):
    data = path.read_bytes()
    magic, count, fields, size, strings = struct.unpack_from('<4s4I', data)
    assert magic == b'WDBC'
    return {struct.unpack_from('<I', data, 20 + i * size)[0] for i in range(count)}


class SmartLoad:
    """The reference's load-time admission of smart_scripts rows."""

    def __init__(self, tables, dbc_dir, spells, extra):
        members = _archive_members()
        ref = parse_reference(members['SmartScriptMgr.h'], members['SmartScriptMgr.cpp'])
        self.ref = ref
        E = ref['enums']
        self.E = E
        self.F = ref['fields']
        self.spells = spells
        self.creatures = {r['entry'] for r in tables['creature_template']}
        self.objects = {r['entry'] for r in extra['gameobject_template']}
        self.creature_spawns = {r['guid']: r['id1'] for r in tables['creature']}
        self.object_spawns = {r['guid'] for r in extra['gameobject']}
        self.texts = defaultdict(set)
        for r in tables['creature_text']:
            self.texts[r['creatureid']].add(r['groupid'])
        self.paths = {r['entry'] for r in tables['waypoints']}
        self.area_triggers = {r['entry'] for r in _sql(members, 'areatrigger.sql')}
        self.spawn_groups = {r['groupid'] for r in _sql(members, 'spawn_group_template.sql')}
        self.equipment = defaultdict(set)
        for r in _sql(members, 'creature_equip_template.sql'):
            self.equipment[r['creatureid']].add(r['id'])
        # GameEventMgr: _gameEvent sized MAX(eventEntry)+1; isValid() is
        # Length > 0 || State > GAMEEVENT_NORMAL (the world_event column).
        events = extra['game_event']
        self.event_count = (max(r['evententry'] for r in events) + 1) if events else 0
        self.valid_events = {r['evententry'] for r in events if r['evententry'] and (r['length'] > 0 or r['world_event'] > 0)}
        # Quests, with the EXPLORATION_OR_EVENT flag LoadQuestAreaTriggers and
        # LoadScripts (SCRIPT_COMMAND_QUEST_EXPLORED) add before SmartAI loads.
        self.quests = {r['id'] for r in extra['quest_template']}
        self.quest_flags = {r['id']: r['specialflags'] for r in extra['quest_template_addon']}
        for r in _sql(members, 'areatrigger_involvedrelation.sql'):
            if r['id'] in self.area_triggers and r['quest'] in self.quests:
                self.quest_flags[r['quest']] = self.quest_flags.get(r['quest'], 0) | QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT
        for table in ('event_scripts', 'spell_scripts', 'waypoint_scripts'):
            for r in extra.get(table, []):
                if r['command'] != SCRIPT_COMMAND_QUEST_EXPLORED or r['datalong'] not in self.quests:
                    continue
                distance = float(r['datalong2'])
                if distance > DEFAULT_VISIBILITY_DISTANCE or (distance and distance < INTERACTION_DISTANCE):
                    continue
                self.quest_flags[r['datalong']] = self.quest_flags.get(r['datalong'], 0) | QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT
        self.items = _dbc_ids(dbc_dir / 'Item.dbc')
        self.sounds = _dbc_ids(dbc_dir / 'SoundEntries.dbc')
        self.emotes = _dbc_ids(dbc_dir / 'Emotes.dbc')
        self.text_emotes = _dbc_ids(dbc_dir / 'EmotesText.dbc')
        self.displays = _dbc_ids(dbc_dir / 'CreatureDisplayInfo.dbc')
        self.factions = _dbc_ids(dbc_dir / 'FactionTemplate.dbc')
        self.taxi_paths = _dbc_ids(dbc_dir / 'TaxiPath.dbc')
        self.areas = _dbc_ids(dbc_dir / 'AreaTable.dbc')
        self.maps = _dbc_ids(dbc_dir / 'Map.dbc')
        self.memo = {}

    # -- helpers -------------------------------------------------------------
    def p(self, r, kind, struct_name, field):
        """A union member of the row, as SmartScriptHolder reads it."""
        index = self.F[kind][struct_name].index(field)
        prefix = {'event': 'event_param', 'action': 'action_param', 'target': 'target_param'}[kind]
        return r['%s%d' % (prefix, index + 1)]

    def ev(self, r, s, f):
        return self.p(r, 'event', s, f)

    def ac(self, r, s, f):
        return self.p(r, 'action', s, f)

    def tg(self, r, s, f):
        return self.p(r, 'target', s, f)

    @staticmethod
    def minmax(lo, hi):
        return hi >= lo

    @staticmethod
    def sai_bool(value):
        return value in (0, 1)

    def spell(self, spell):
        return spell in self.spells

    def event_has_invoker(self, event):
        return event in self.ref['invokerEvents']

    def text_valid(self, r, group):
        """IsTextValid: creature scripts only; the owner's entry (a guid
        script's spawn entry), or event TEXT_OVER's creature."""
        E = self.E
        if r['source_type'] != SOURCE_CREATURE:
            return True
        if r['event_type'] == E['SMART_EVENT_TEXT_OVER']:
            entry = self.ev(r, 'textOver', 'creatureEntry')
        elif r['target_type'] in (E['SMART_TARGET_CREATURE_DISTANCE'], E['SMART_TARGET_CREATURE_RANGE'], E['SMART_TARGET_CLOSEST_CREATURE']):
            return True
        elif r['entryorguid'] < 0:
            entry = self.creature_spawns.get(-r['entryorguid'])
            if entry is None:
                return False
        else:
            entry = r['entryorguid']
        return bool(entry) and (group & 0xFF) in self.texts.get(entry, ())

    def unused(self, r, kind):
        prefix, table, raw = {'event': ('event_param', 'eventParams', 6), 'action': ('action_param', 'actionParams', 6),
                              'target': ('target_param', 'targetParams', 4)}[kind]
        type_key = {'event': 'event_type', 'action': 'action_type', 'target': 'target_type'}[kind]
        used = self.ref[table].get(r[type_key], raw)
        return all(not r['%s%d' % (prefix, i + 1)] for i in range(used, raw))

    # -- IsTargetValid -------------------------------------------------------
    def target_reason(self, r):
        E, t = self.E, r['target_type']
        if r['action_type'] == E['SMART_ACTION_INSTALL_AI_TEMPLATE']:
            return None
        if t in (E['SMART_TARGET_CREATURE_DISTANCE'], E['SMART_TARGET_CREATURE_RANGE']):
            c = self.tg(r, 'unitDistance', 'creature')
            if c and c not in self.creatures:
                return 'target creature entry'
        elif t in (E['SMART_TARGET_GAMEOBJECT_DISTANCE'], E['SMART_TARGET_GAMEOBJECT_RANGE']):
            g = self.tg(r, 'goDistance', 'entry')
            if g and g not in self.objects:
                return 'target gameobject entry'
        elif t == E['SMART_TARGET_CREATURE_GUID']:
            c = self.tg(r, 'unitGUID', 'entry')
            if c and c not in self.creatures:
                return 'target creature entry'
        elif t == E['SMART_TARGET_GAMEOBJECT_GUID']:
            g = self.tg(r, 'goGUID', 'entry')
            if g and g not in self.objects:
                return 'target gameobject entry'
        elif t in (E['SMART_TARGET_PLAYER_DISTANCE'], E['SMART_TARGET_CLOSEST_PLAYER']):
            if self.tg(r, 'playerDistance', 'dist') == 0:
                return 'target distance 0'
        elif t in (E['SMART_TARGET_ACTION_INVOKER'], E['SMART_TARGET_ACTION_INVOKER_VEHICLE'], E['SMART_TARGET_INVOKER_PARTY']):
            if r['source_type'] != SOURCE_TIMED_ACTIONLIST and r['event_type'] != E['SMART_EVENT_LINK'] and not self.event_has_invoker(r['event_type']):
                return 'invoker target without invoker'
        elif t == E['SMART_TARGET_SUMMONED_CREATURES']:
            c = self.tg(r, 'summonedCreatures', 'entry')
            if c and c not in self.creatures:
                return 'target creature entry'
        elif t == E['SMART_TARGET_INSTANCE_STORAGE']:
            if self.tg(r, 'instanceStorage', 'type') not in (1, 2):
                return 'target storage type'
        elif t == E['SMART_TARGET_FORMATION']:
            if self.tg(r, 'formation', 'type') > 2:
                return 'target formation type'
            c = self.tg(r, 'formation', 'entry')
            if c and c not in self.creatures:
                return 'target creature entry'
            return None if self.sai_bool(self.tg(r, 'formation', 'excludeSelf')) else 'boolean parameter'
        elif t == E['SMART_TARGET_SHARED_OWNER_ENTITIES']:
            kind = self.tg(r, 'sharedOwnerEntities', 'type')
            if kind not in (1, 2):
                return 'target shared owner type'
            entry = self.tg(r, 'sharedOwnerEntities', 'entry')
            if entry and ((kind == 1 and entry not in self.creatures) or (kind == 2 and entry not in self.objects)):
                return 'target entry'
        elif t in (E['SMART_TARGET_HOSTILE_SECOND_AGGRO'], E['SMART_TARGET_HOSTILE_LAST_AGGRO'], E['SMART_TARGET_HOSTILE_RANDOM'],
                   E['SMART_TARGET_HOSTILE_RANDOM_NOT_TOP']):
            return None if self.sai_bool(self.tg(r, 'hostileRandom', 'playerOnly')) else 'boolean parameter'
        elif t == E['SMART_TARGET_FARTHEST']:
            return None if self.sai_bool(self.tg(r, 'farthest', 'playerOnly')) and self.sai_bool(self.tg(r, 'farthest', 'isInLos')) else 'boolean parameter'
        elif t == E['SMART_TARGET_CLOSEST_CREATURE']:
            return None if self.sai_bool(self.tg(r, 'unitClosest', 'dead')) else 'boolean parameter'
        elif t == E['SMART_TARGET_CLOSEST_ENEMY']:
            return None if self.sai_bool(self.tg(r, 'closestAttackable', 'playerOnly')) else 'boolean parameter'
        elif t == E['SMART_TARGET_CLOSEST_FRIENDLY']:
            return None if self.sai_bool(self.tg(r, 'closestFriendly', 'playerOnly')) else 'boolean parameter'
        elif t == E['SMART_TARGET_OWNER_OR_SUMMONER']:
            return None if self.sai_bool(self.tg(r, 'owner', 'useCharmerOrOwner')) else 'boolean parameter'
        elif t not in self.ref['handledTargets']:
            return 'unhandled target type'
        if not self.unused(r, 'target'):
            return 'unused target parameter'
        return None

    # -- IsEventValid: event part ----------------------------------------------
    def event_reason(self, r):
        """(reason, done): done when the C++ returns before the action checks."""
        E, ev = self.E, r['event_type']
        mm = self.minmax
        if ev == E['SMART_EVENT_UPDATE'] or ev in (E['SMART_EVENT_UPDATE_IC'], E['SMART_EVENT_UPDATE_OOC'], E['SMART_EVENT_HEALTH_PCT'],
                                                    E['SMART_EVENT_MANA_PCT'], E['SMART_EVENT_TARGET_HEALTH_PCT'], E['SMART_EVENT_TARGET_MANA_PCT'],
                                                    E['SMART_EVENT_DAMAGED_TARGET'], E['SMART_EVENT_RECEIVE_HEAL']):
            ok = mm(self.ev(r, 'minMaxRepeat', 'min'), self.ev(r, 'minMaxRepeat', 'max')) and \
                mm(self.ev(r, 'minMaxRepeat', 'repeatMin'), self.ev(r, 'minMaxRepeat', 'repeatMax'))
            return (None if ok else 'event min/max'), False
        if ev == E['SMART_EVENT_DAMAGED']:
            if self.ev(r, 'minMaxRepeat', 'rangeMin'):
                return ('event health pct' if self.ev(r, 'minMaxRepeat', 'rangeMin') > 100 else None), False
            ok = mm(self.ev(r, 'minMaxRepeat', 'min'), self.ev(r, 'minMaxRepeat', 'max')) and \
                mm(self.ev(r, 'minMaxRepeat', 'repeatMin'), self.ev(r, 'minMaxRepeat', 'repeatMax'))
            return (None if ok else 'event min/max'), False
        if ev in (E['SMART_EVENT_AREA_RANGE'], E['SMART_EVENT_AREA_CASTING'], E['SMART_EVENT_IS_BEHIND_TARGET'], E['SMART_EVENT_RANGE'],
                  E['SMART_EVENT_IS_IN_MELEE_RANGE']):
            ok = all(mm(self.ev(r, 'minMaxRepeat', a), self.ev(r, 'minMaxRepeat', b))
                     for a, b in (('min', 'max'), ('repeatMin', 'repeatMax'), ('rangeMin', 'rangeMax')))
            return (None if ok else 'event min/max'), False
        if ev in (E['SMART_EVENT_SPELLHIT'], E['SMART_EVENT_SPELLHIT_TARGET']):
            spell = self.ev(r, 'spellHit', 'spell')
            if spell:
                if not self.spell(spell):
                    return 'event spell missing', False
                school = self.ev(r, 'spellHit', 'school')
                mask = self.spells[spell][225]  # SchoolMask
                if school and (school & mask) != mask:
                    return 'event spell school', False
            return (None if mm(self.ev(r, 'spellHit', 'cooldownMin'), self.ev(r, 'spellHit', 'cooldownMax')) else 'event min/max'), False
        if ev in (E['SMART_EVENT_OOC_LOS'], E['SMART_EVENT_IC_LOS']):
            if not mm(self.ev(r, 'los', 'cooldownMin'), self.ev(r, 'los', 'cooldownMax')):
                return 'event min/max', True
            if self.ev(r, 'los', 'hostilityMode') >= LOS_HOSTILITY_END:
                return 'event hostility mode', True
            return (None if self.sai_bool(self.ev(r, 'los', 'playerOnly')) else 'boolean parameter'), True
        if ev == E['SMART_EVENT_RESPAWN']:
            kind = self.ev(r, 'respawn', 'type')
            if kind == RESPAWN_CONDITION_MAP and self.ev(r, 'respawn', 'map') not in self.maps:
                return 'event map', False
            if kind == RESPAWN_CONDITION_AREA and self.ev(r, 'respawn', 'area') not in self.areas:
                return 'event area', False
            return None, False
        if ev == E['SMART_EVENT_FRIENDLY_HEALTH']:
            if not self.ev(r, 'friendlyHealth', 'radius'):
                return 'event zero parameter', False
            return (None if mm(self.ev(r, 'friendlyHealth', 'repeatMin'), self.ev(r, 'friendlyHealth', 'repeatMax')) else 'event min/max'), False
        if ev == E['SMART_EVENT_FRIENDLY_IS_CC']:
            return (None if mm(self.ev(r, 'friendlyCC', 'repeatMin'), self.ev(r, 'friendlyCC', 'repeatMax')) else 'event min/max'), False
        if ev == E['SMART_EVENT_FRIENDLY_MISSING_BUFF']:
            if not self.spell(self.ev(r, 'missingBuff', 'spell')):
                return 'event spell missing', False
            if not self.ev(r, 'missingBuff', 'radius'):
                return 'event zero parameter', False
            return (None if mm(self.ev(r, 'missingBuff', 'repeatMin'), self.ev(r, 'missingBuff', 'repeatMax')) else 'event min/max'), False
        if ev == E['SMART_EVENT_KILL']:
            if not mm(self.ev(r, 'kill', 'cooldownMin'), self.ev(r, 'kill', 'cooldownMax')):
                return 'event min/max', True
            c = self.ev(r, 'kill', 'creature')
            if c and c not in self.creatures:
                return 'event creature entry', True
            return (None if self.sai_bool(self.ev(r, 'kill', 'playerOnly')) else 'boolean parameter'), True
        if ev == E['SMART_EVENT_VICTIM_CASTING']:
            spell = self.ev(r, 'targetCasting', 'spellId')
            if spell > 0 and not self.spell(spell):
                return 'event spell missing', False
            return (None if mm(self.ev(r, 'targetCasting', 'repeatMin'), self.ev(r, 'targetCasting', 'repeatMax')) else 'event min/max'), False
        if ev in (E['SMART_EVENT_PASSENGER_BOARDED'], E['SMART_EVENT_PASSENGER_REMOVED']):
            return (None if mm(self.ev(r, 'minMax', 'repeatMin'), self.ev(r, 'minMax', 'repeatMax')) else 'event min/max'), False
        if ev in (E['SMART_EVENT_SUMMON_DESPAWNED'], E['SMART_EVENT_SUMMONED_UNIT'], E['SMART_EVENT_SUMMONED_UNIT_DIES'],
                  E['SMART_EVENT_SUMMONED_UNIT_EVADE']):
            c = self.ev(r, 'summoned', 'creature')
            if c and c not in self.creatures:
                return 'event creature entry', False
            return (None if mm(self.ev(r, 'summoned', 'cooldownMin'), self.ev(r, 'summoned', 'cooldownMax')) else 'event min/max'), False
        if ev in (E['SMART_EVENT_ACCEPTED_QUEST'], E['SMART_EVENT_REWARD_QUEST']):
            q = self.ev(r, 'quest', 'quest')
            if q and q not in self.quests:
                return 'event quest', False
            return (None if mm(self.ev(r, 'quest', 'cooldownMin'), self.ev(r, 'quest', 'cooldownMax')) else 'event min/max'), False
        if ev == E['SMART_EVENT_RECEIVE_EMOTE']:
            emote = self.ev(r, 'emote', 'emote')
            if emote and emote not in self.text_emotes:
                return 'event text emote', False
            return (None if mm(self.ev(r, 'emote', 'cooldownMin'), self.ev(r, 'emote', 'cooldownMax')) else 'event min/max'), False
        if ev in (E['SMART_EVENT_HAS_AURA'], E['SMART_EVENT_TARGET_BUFFED']):
            if not self.spell(self.ev(r, 'aura', 'spell')):
                return 'event spell missing', False
            return (None if mm(self.ev(r, 'aura', 'repeatMin'), self.ev(r, 'aura', 'repeatMax')) else 'event min/max'), False
        if ev == E['SMART_EVENT_TRANSPORT_ADDCREATURE']:
            c = self.ev(r, 'transportAddCreature', 'creature')
            return ('event creature entry' if c and c not in self.creatures else None), False
        if ev == E['SMART_EVENT_MOVEMENTINFORM']:
            return ('event motion type' if self.ev(r, 'movementInform', 'type') > NULL_MOTION_TYPE else None), False
        if ev == E['SMART_EVENT_DATA_SET']:
            return (None if mm(self.ev(r, 'dataSet', 'cooldownMin'), self.ev(r, 'dataSet', 'cooldownMax')) else 'event min/max'), False
        if ev == E['SMART_EVENT_AREATRIGGER_ONTRIGGER']:
            a = self.ev(r, 'areatrigger', 'id')
            return ('event areatrigger' if a and a not in self.area_triggers else None), False
        if ev == E['SMART_EVENT_TEXT_OVER']:
            return None, False
        if ev == E['SMART_EVENT_LINK']:
            return ('link to itself' if r['link'] and r['link'] == r['id'] else None), False
        if ev == E['SMART_EVENT_EVENT_PHASE_CHANGE']:
            mask = self.ev(r, 'eventPhaseChange', 'phasemask')
            if not mask or mask > SMART_EVENT_PHASE_ALL:
                return 'event phase mask', False
            if r['event_phase_mask'] and not r['event_phase_mask'] & mask:
                return 'event phase mask', False
            return None, False
        if ev in (E['SMART_EVENT_GAME_EVENT_START'], E['SMART_EVENT_GAME_EVENT_END']):
            g = self.ev(r, 'gameEvent', 'gameEventId')
            return ('event game event' if g >= self.event_count or g not in self.valid_events else None), False
        if ev == E['SMART_EVENT_ACTION_DONE']:
            return ('event action id' if self.ev(r, 'doAction', 'eventId') > EVENT_CHARGE else None), False
        if ev == E['SMART_EVENT_FRIENDLY_HEALTH_PCT']:
            if not mm(self.ev(r, 'friendlyHealthPct', 'min'), self.ev(r, 'friendlyHealthPct', 'max')) or \
                    not mm(self.ev(r, 'friendlyHealthPct', 'repeatMin'), self.ev(r, 'friendlyHealthPct', 'repeatMax')):
                return 'event min/max', False
            if self.ev(r, 'friendlyHealthPct', 'hpPct') > 100:
                return 'event health pct', False
            t = r['target_type']
            if t in (E['SMART_TARGET_CREATURE_RANGE'], E['SMART_TARGET_CREATURE_GUID'], E['SMART_TARGET_CREATURE_DISTANCE'],
                     E['SMART_TARGET_CLOSEST_CREATURE'], E['SMART_TARGET_CLOSEST_PLAYER'], E['SMART_TARGET_PLAYER_RANGE'],
                     E['SMART_TARGET_PLAYER_DISTANCE']):
                return None, False
            if t in (E['SMART_TARGET_SELF'], E['SMART_TARGET_ACTION_INVOKER']):
                return ('event zero parameter' if not self.ev(r, 'friendlyHealthPct', 'radius') else None), False
            return 'event target type', False
        if ev in (E['SMART_EVENT_DISTANCE_CREATURE'], E['SMART_EVENT_DISTANCE_GAMEOBJECT']):
            guid, entry = self.ev(r, 'distance', 'guid'), self.ev(r, 'distance', 'entry')
            creature = ev == E['SMART_EVENT_DISTANCE_CREATURE']
            if (guid == 0) == (entry == 0):
                return 'event distance source', False
            if guid and guid not in (self.creature_spawns if creature else self.object_spawns):
                return 'event guid', False
            if entry and entry not in (self.creatures if creature else self.objects):
                return 'event entry', False
            return None, False
        if ev == E['SMART_EVENT_COUNTER_SET']:
            if not mm(self.ev(r, 'counter', 'cooldownMin'), self.ev(r, 'counter', 'cooldownMax')):
                return 'event min/max', False
            if not self.ev(r, 'counter', 'id') or not self.ev(r, 'counter', 'value'):
                return 'event counter', False
            return None, False
        if ev == E['SMART_EVENT_NEAR_PLAYERS']:
            return (None if mm(self.ev(r, 'nearPlayer', 'repeatMin'), self.ev(r, 'nearPlayer', 'repeatMax')) else 'event min/max'), False
        if ev == E['SMART_EVENT_NEAR_PLAYERS_NEGATION']:
            return (None if mm(self.ev(r, 'nearPlayerNegation', 'repeatMin'), self.ev(r, 'nearPlayerNegation', 'repeatMax')) else 'event min/max'), False
        if ev in self.ref['handledEvents']:
            return None, False
        return 'unhandled event type', False

    # -- IsEventValid: action part ----------------------------------------------
    def action_reason(self, r):
        """(reason, done): done when the C++ returns before CheckUnusedActionParams."""
        E, a = self.E, r['action_type']
        mm = self.minmax

        def boolean(*values):
            return (None if all(self.sai_bool(v) for v in values) else 'boolean parameter'), True
        if a == E['SMART_ACTION_SET_FACTION']:
            f = self.ac(r, 'faction', 'factionID')
            return ('action faction' if f and f not in self.factions else None), False
        if a in (E['SMART_ACTION_MORPH_TO_ENTRY_OR_MODEL'], E['SMART_ACTION_MOUNT_TO_ENTRY_OR_MODEL']):
            c, m = self.ac(r, 'morphOrMount', 'creature'), self.ac(r, 'morphOrMount', 'model')
            if c and c not in self.creatures:
                return 'action creature entry', False
            if m and (c or m not in self.displays):
                return 'action model', False
            return None, False
        if a == E['SMART_ACTION_SOUND']:
            if self.ac(r, 'sound', 'sound') not in self.sounds:
                return 'action sound', True
            return boolean(self.ac(r, 'sound', 'onlySelf'))
        if a == E['SMART_ACTION_RANDOM_SOUND']:
            if any(s and s not in self.sounds for s in (self.ac(r, 'randomSound', 'sound%d' % k) for k in range(1, 5))):
                return 'action sound', False
            return None, False
        if a == E['SMART_ACTION_MUSIC']:
            return ('action sound' if self.ac(r, 'music', 'sound') not in self.sounds else None), False
        if a == E['SMART_ACTION_RANDOM_MUSIC']:
            if any(s and s not in self.sounds for s in (self.ac(r, 'randomMusic', 'sound%d' % k) for k in range(1, 5))):
                return 'action sound', False
            return None, False
        if a in (E['SMART_ACTION_SET_EMOTE_STATE'], E['SMART_ACTION_PLAY_EMOTE']):
            return ('action emote' if self.ac(r, 'emote', 'emote') not in self.emotes else None), False
        if a == E['SMART_ACTION_OFFER_QUEST']:
            if self.ac(r, 'questOffer', 'questID') not in self.quests:
                return 'action quest', True
            return boolean(self.ac(r, 'questOffer', 'directAdd'))
        if a == E['SMART_ACTION_FAIL_QUEST']:
            return ('action quest' if self.ac(r, 'quest', 'quest') not in self.quests else None), False
        if a == E['SMART_ACTION_ACTIVATE_TAXI']:
            return ('action taxi path' if self.ac(r, 'taxi', 'id') not in self.taxi_paths else None), False
        if a == E['SMART_ACTION_RANDOM_EMOTE']:
            emotes = [self.ac(r, 'randomEmote', 'emotes[%d]' % k) for k in range(6)]
            if not any(emotes) or any(x and x not in self.emotes for x in emotes):
                return 'action emote', False
            return None, False
        if a == E['SMART_ACTION_CALL_RANDOM_TIMED_ACTIONLIST']:
            if not any(self.ac(r, 'randTimedActionList', 'actionLists[%d]' % k) for k in range(6)):
                return 'action list ids', False
            return None, False
        if a == E['SMART_ACTION_START_CLOSEST_WAYPOINT']:
            p1, p2 = self.ac(r, 'startClosestWaypoint', 'pathId1'), self.ac(r, 'startClosestWaypoint', 'pathId2')
            if not p1 or not p2 or p2 < p1:
                return 'action path ids', False
            if self.ac(r, 'startClosestWaypoint', 'repeat') > 1 or self.ac(r, 'startClosestWaypoint', 'forcedMovement') >= FORCED_MOVEMENT_MAX:
                return 'action path parameters', False
            return None, False
        if a == E['SMART_ACTION_INVOKER_CAST']:
            if r['source_type'] != SOURCE_TIMED_ACTIONLIST and r['event_type'] != E['SMART_EVENT_LINK'] and not self.event_has_invoker(r['event_type']):
                return 'invoker cast without invoker', False
            return None, False
        if a in (E['SMART_ACTION_CAST'], E['SMART_ACTION_CROSS_CAST']):
            return ('action spell missing' if not self.spell(self.ac(r, 'crossCast', 'spell')) else None), False
        if a == E['SMART_ACTION_CUSTOM_CAST']:
            return ('action spell missing' if not self.spell(self.ac(r, 'castCustom', 'spell')) else None), False
        if a == E['SMART_ACTION_ADD_AURA']:
            return ('action spell missing' if not self.spell(self.ac(r, 'addAura', 'spell')) else None), False
        if a in (E['SMART_ACTION_CALL_AREAEXPLOREDOREVENTHAPPENS'], E['SMART_ACTION_CALL_GROUPEVENTHAPPENS']):
            q = self.ac(r, 'quest', 'quest')
            if q not in self.quests:
                return 'action quest', False
            if not self.quest_flags.get(q, 0) & QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT:
                return 'action quest flags', False
            return None, False
        if a == E['SMART_ACTION_SET_EVENT_PHASE']:
            return ('action phase' if self.ac(r, 'setEventPhase', 'phase') >= SMART_EVENT_PHASE_MAX else None), False
        if a == E['SMART_ACTION_INC_EVENT_PHASE']:
            inc, dec = self.ac(r, 'incEventPhase', 'inc'), self.ac(r, 'incEventPhase', 'dec')
            if (not inc and not dec) or inc > SMART_EVENT_PHASE_MAX or dec > SMART_EVENT_PHASE_MAX:
                return 'action phase', False
            return None, False
        if a == E['SMART_ACTION_REMOVEAURASFROMSPELL']:
            s = self.ac(r, 'removeAura', 'spell')
            return ('action spell missing' if s and not self.spell(s) else None), False
        if a == E['SMART_ACTION_RANDOM_PHASE']:
            phases = [self.ac(r, 'randomPhase', 'phases[%d]' % k) for k in range(6)]
            if not any(phases) or any(x >= SMART_EVENT_PHASE_MAX for x in phases):
                return 'action phase', False
            return None, False
        if a == E['SMART_ACTION_RANDOM_PHASE_RANGE']:
            lo, hi = self.ac(r, 'randomPhaseRange', 'phaseMin'), self.ac(r, 'randomPhaseRange', 'phaseMax')
            if lo >= SMART_EVENT_PHASE_MAX or hi >= SMART_EVENT_PHASE_MAX or not mm(lo, hi):
                return 'action phase', False
            return None, False
        if a == E['SMART_ACTION_SUMMON_CREATURE']:
            if self.ac(r, 'summonCreature', 'creature') not in self.creatures:
                return 'action creature entry', True
            if not TEMPSUMMON_TIMED_OR_DEAD_DESPAWN <= self.ac(r, 'summonCreature', 'type') <= TEMPSUMMON_MANUAL_DESPAWN:
                return 'action summon type', True
            return boolean(self.ac(r, 'summonCreature', 'attackInvoker'))
        if a == E['SMART_ACTION_CALL_KILLEDMONSTER']:
            return ('action creature entry' if self.ac(r, 'killedMonster', 'creature') not in self.creatures else None), False
        if a == E['SMART_ACTION_UPDATE_TEMPLATE']:
            if self.ac(r, 'updateTemplate', 'creature') not in self.creatures:
                return 'action creature entry', True
            return boolean(self.ac(r, 'updateTemplate', 'updateLevel'))
        if a == E['SMART_ACTION_SET_SHEATH']:
            s = self.ac(r, 'setSheath', 'sheath')
            return ('action sheath' if s and s >= MAX_SHEATH_STATE else None), False
        if a == E['SMART_ACTION_SET_REACT_STATE']:
            return ('action react state' if self.ac(r, 'react', 'state') > REACT_AGGRESSIVE else None), False
        if a == E['SMART_ACTION_SUMMON_GO']:
            return ('action gameobject entry' if self.ac(r, 'summonGO', 'entry') not in self.objects else None), False
        if a in (E['SMART_ACTION_ADD_ITEM'], E['SMART_ACTION_REMOVE_ITEM']):
            if self.ac(r, 'item', 'entry') not in self.items or not self.ac(r, 'item', 'count'):
                return 'action item', False
            return None, False
        if a == E['SMART_ACTION_TELEPORT']:
            return ('action map' if self.ac(r, 'teleport', 'mapID') not in self.maps else None), False
        if a == E['SMART_ACTION_INSTALL_AI_TEMPLATE']:
            return ('action ai template' if self.ac(r, 'installTtemplate', 'id') >= SMARTAI_TEMPLATE_END else None), False
        if a == E['SMART_ACTION_ESCORT_STOP']:
            q = self.ac(r, 'wpStop', 'quest')
            if q and q not in self.quests:
                return 'action quest', True
            return boolean(self.ac(r, 'wpStop', 'fail'))
        if a == E['SMART_ACTION_ESCORT_START']:
            if self.ac(r, 'wpStart', 'pathID') not in self.paths:
                return 'action path', True
            q = self.ac(r, 'wpStart', 'quest')
            if q and q not in self.quests:
                return 'action quest', True
            if self.ac(r, 'wpStart', 'reactState') > REACT_AGGRESSIVE + 1 or self.ac(r, 'wpStart', 'forcedMovement') >= FORCED_MOVEMENT_MAX:
                return 'action escort parameters', True
            return boolean(self.ac(r, 'wpStart', 'repeat'))
        if a == E['SMART_ACTION_CREATE_TIMED_EVENT']:
            ok = mm(self.ac(r, 'timeEvent', 'min'), self.ac(r, 'timeEvent', 'max')) and mm(self.ac(r, 'timeEvent', 'repeatMin'), self.ac(r, 'timeEvent', 'repeatMax'))
            return (None if ok else 'action min/max'), False
        if a == E['SMART_ACTION_CALL_RANDOM_RANGE_TIMED_ACTIONLIST']:
            ok = mm(self.ac(r, 'randTimedActionList', 'actionLists[0]'), self.ac(r, 'randTimedActionList', 'actionLists[1]'))
            return (None if ok else 'action min/max'), False
        if a in (E['SMART_ACTION_SET_POWER'], E['SMART_ACTION_ADD_POWER'], E['SMART_ACTION_REMOVE_POWER']):
            return ('action power' if self.ac(r, 'power', 'powerType') > MAX_POWERS else None), False
        if a in (E['SMART_ACTION_GAME_EVENT_STOP'], E['SMART_ACTION_GAME_EVENT_START']):
            g = self.ac(r, 'gameEventStop' if a == E['SMART_ACTION_GAME_EVENT_STOP'] else 'gameEventStart', 'id')
            return ('action game event' if g < 1 or g >= self.event_count or g not in self.valid_events else None), False
        if a == E['SMART_ACTION_EQUIP']:
            if r['source_type'] == SOURCE_CREATURE:
                raw = self.ac(r, 'equip', 'entry') & 0xFF
                equip = raw - 256 if raw > 127 else raw
                if equip:
                    # GetEquipmentInfo(e.entryOrGuid, id): -1 picks any of the entry's sets.
                    owner = r['entryorguid'] & 0xFFFFFFFF
                    sets = self.equipment.get(owner, set())
                    if not (sets if equip == -1 else equip in sets):
                        return 'action equipment', False
            return None, False
        if a == E['SMART_ACTION_LOAD_GRID']:
            x, y = float(r['target_x']), float(r['target_y'])
            ok = all(math.isfinite(c) and abs(c) <= MAP_HALFSIZE - 0.5 for c in (x, y))
            return (None if ok else 'action coordinates'), False
        if a == E['SMART_ACTION_SET_IN_COMBAT_WITH_ZONE']:
            return None, False  # gameobject scripts only
        if a == E['SMART_ACTION_SET_INST_DATA']:
            kind = self.ac(r, 'setInstanceData', 'type')
            if (kind == 1 and self.ac(r, 'setInstanceData', 'data') >= TO_BE_DECIDED) or kind > 1:
                return 'action instance data', False
            return None, False
        if a == E['SMART_ACTION_SET_HEALTH_PCT']:
            pct = self.ac(r, 'setHealthPct', 'percent')
            return ('action health pct' if pct > 100 or not pct else None), False
        if a == E['SMART_ACTION_SET_MOVEMENT_SPEED']:
            if self.ac(r, 'movementSpeed', 'movementType') >= MAX_MOVE_TYPE:
                return 'action movement type', False
            if not self.ac(r, 'movementSpeed', 'speedInteger') and not self.ac(r, 'movementSpeed', 'speedFraction'):
                return 'action speed', False
            return None, False
        if a == E['SMART_ACTION_SET_ANIM_TIER']:
            return ('action anim tier' if self.ac(r, 'animTier', 'animTier') >= ANIM_TIER_MAX else None), False
        bool_actions = {
            'SMART_ACTION_AUTO_ATTACK': (('autoAttack', 'attack'),), 'SMART_ACTION_ALLOW_COMBAT_MOVEMENT': (('combatMove', 'move'),),
            'SMART_ACTION_CALL_FOR_HELP': (('callHelp', 'withEmote'),), 'SMART_ACTION_SET_VISIBILITY': (('visibility', 'state'),),
            'SMART_ACTION_SET_RUN': (('setRun', 'run'),), 'SMART_ACTION_SET_CAN_FLY': (('setFly', 'fly'),),
            'SMART_ACTION_SET_SWIM': (('setSwim', 'swim'),), 'SMART_ACTION_SET_COUNTER': (('setCounter', 'reset'),),
            'SMART_ACTION_INTERRUPT_SPELL': (('interruptSpellCasting', 'withDelayed'), ('interruptSpellCasting', 'withInstant')),
            'SMART_ACTION_SET_ROOT': (('setRoot', 'root'),), 'SMART_ACTION_DISABLE_EVADE': (('disableEvade', 'disable'),),
            'SMART_ACTION_LOAD_EQUIPMENT': (('loadEquipment', 'force'),), 'SMART_ACTION_SET_HEALTH_REGEN': (('setHealthRegen', 'regenHealth'),),
            'SMART_ACTION_CALL_TIMED_ACTIONLIST': (('timedActionList', 'allowOverride'),),
            'SMART_ACTION_DISABLE_REWARD': (('reward', 'reputation'), ('reward', 'loot')),
        }
        for name, parts in bool_actions.items():
            if a == E[name]:
                return boolean(*(self.ac(r, s, f) for s, f in parts))
        if a == E['SMART_ACTION_TALK']:
            if not self.text_valid(r, self.ac(r, 'talk', 'textGroupID')):
                return 'action text group', True
            return boolean(self.ac(r, 'talk', 'useTalkTarget'))
        if a == E['SMART_ACTION_SIMPLE_TALK']:
            return ('action text group' if not self.text_valid(r, self.ac(r, 'simpleTalk', 'textGroupID')) else None), False
        if a in self.ref['handledActions']:
            return None, False
        return 'unhandled action type', False

    # -- the whole row ------------------------------------------------------------
    def reason(self, r):
        """None when LoadSmartAIFromDB keeps the row, else why it skips it."""
        key = (r['source_type'], r['entryorguid'], r['id'], r['link'])
        if key in self.memo:
            return self.memo[key]
        self.memo[key] = result = self._reason(r)
        return result

    def _reason(self, r):
        E = self.E
        source, owner = r['source_type'], r['entryorguid']
        if not owner:
            return 'entry 0'
        if source == SOURCE_CREATURE:
            if owner > 0 and owner not in self.creatures:
                return 'owner entry missing'
            if owner < 0 and -owner not in self.creature_spawns:
                return 'owner guid missing'
        elif source != SOURCE_TIMED_ACTIONLIST:
            return 'other source type'
        reason = self.target_reason(r)
        if reason:
            return reason
        # IsEventValid
        ev, a, t = r['event_type'], r['action_type'], r['target_type']
        if (E['SMART_EVENT_TC_END'] <= ev <= E['SMART_EVENT_AC_START']) or ev >= E['SMART_EVENT_AC_END']:
            return 'invalid event type'
        if source != SOURCE_TIMED_ACTIONLIST:
            masks = self.ref['eventTypeMask']
            if not (ev < len(masks) and masks[ev] & TYPE_MASK_CREATURE):
                return 'event type not for creatures'
        if a <= 0 or (E['SMART_ACTION_TC_END'] <= a <= E['SMART_ACTION_AC_START']) or a >= E['SMART_ACTION_AC_END']:
            return 'invalid action type'
        if a in (E['SMART_ACTION_RESERVED_16'], E['SMART_ACTION_PLAY_ANIMKIT'], E['SMART_ACTION_SCENE_PLAY'], E['SMART_ACTION_SCENE_CANCEL'],
                 E['SMART_ACTION_SET_CAN_FLY'], E['SMART_ACTION_REMOVE_AURAS_BY_TYPE'], E['SMART_ACTION_REMOVE_MOVEMENT'],
                 E['SMART_ACTION_RESPAWN_BY_SPAWNID']):
            return 'action not supported by the reference'
        if a in (E['SMART_ACTION_SPAWN_SPAWNGROUP'], E['SMART_ACTION_DESPAWN_SPAWNGROUP']) and \
                self.ac(r, 'groupSpawn', 'groupId') not in self.spawn_groups:
            return 'action spawn group'
        if t < 0 or (E['SMART_TARGET_TC_END'] <= t < E['SMART_TARGET_AC_START']) or t >= E['SMART_TARGET_AC_END']:
            return 'invalid target type'
        if t == E['SMART_TARGET_LOOT_RECIPIENTS']:
            return 'target not supported by the reference'
        if r['event_phase_mask'] > SMART_EVENT_PHASE_ALL:
            return 'invalid phase mask'
        if r['event_flags'] > SMART_EVENT_FLAGS_ALL:
            return 'invalid event flags'
        if source == SOURCE_TIMED_ACTIONLIST:
            # the event is forced to UPDATE_OOC; its min/max pairs are still checked
            if not self.minmax(r['event_param1'], r['event_param2']) or not self.minmax(r['event_param3'], r['event_param4']):
                return 'event min/max'
            # CheckUnusedEventParams sees the forced UPDATE_OOC type
            used = self.ref['eventParams'].get(E['SMART_EVENT_UPDATE_OOC'], 6)
            if any(r['event_param%d' % (i + 1)] for i in range(used, 6)):
                return 'unused event parameter'
        else:
            reason, done = self.event_reason(r)
            if reason or done:
                return reason
            if not self.unused(r, 'event'):
                return 'unused event parameter'
        reason, done = self.action_reason(r)
        if reason or done:
            return reason
        if not self.unused(r, 'action'):
            return 'unused action parameter'
        return None


def load_extra_tables():
    """The pinned tables the loader reads beyond the generator's own."""
    from import_azerothcore import sql_rows
    wanted = {'gameobject_template': 'world_script_source_sql.tar.gz', 'gameobject': 'world_script_source_sql.tar.gz',
              'game_event': 'world_script_source_sql.tar.gz', 'event_scripts': 'world_script_source_sql.tar.gz',
              'waypoint_scripts': 'world_script_source_sql.tar.gz', 'quest_template': 'world_source_sql.tar.gz',
              'quest_template_addon': 'world_source_sql.tar.gz', 'spell_scripts': 'spell_script_source_sql.tar.gz'}
    out = {}
    with tempfile.TemporaryDirectory() as directory:
        for table, archive in wanted.items():
            with tarfile.open(HERE / archive) as tar:
                tar.extract(table + '.sql', directory, filter='data')
            out[table] = list(sql_rows(Path(directory) / (table + '.sql'), table))
    return out
