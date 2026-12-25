#!/usr/bin/env python3
"""C++ boss scripts as SmartAI rows, where every statement is understood (2.99).

The pinned AzerothCore C++ creature AIs of the encounter bosses (the sources
of patch_instance_scripts.py, instance_script_source.tar.gz) are read
statement by statement. A script is translated only when each of its methods
and statements has an exact SmartAI equivalent; anything else refuses the
whole creature with the first statement not understood (the report keeps it).
A partial translation would leave a boss that runs only part of its fight.

Understood (ScriptedAI / BossAI, UnitAI helpers):

- the three timer styles: EventMap (events.ScheduleEvent / Repeat /
  RescheduleEvent of the same event, executed in UpdateAI or ExecuteEvent,
  delayed while casting), TaskScheduler (scheduler.Schedule with a lambda and
  context.Repeat, ScheduleTimedEvent), and manual timers (set in Reset,
  `if (t <= diff) { ...; t = N; } else t -= diff;`), each as a SMART_EVENT
  UPDATE_IC row (initial min/max, repeat min/max; no repeat: once);
- ScheduleHealthCheckEvent (SMART_EVENT_HEALTH_PCT, once), ScheduleEnrageTimer;
- Talk in JustEngagedWith (AGGRO), JustDied (DEATH), KilledUnit (KILL, the
  player-only guard included);
- DoCastVictim, DoCastSelf, DoCast(me, ..), DoCastAOE, DoCastRandomTarget and
  `if (Unit* t = SelectTarget(Random|MinThreat|MaxThreat, pos, dist, playerOnly)) DoCast(t, ..)`
  (SMART_ACTION_CAST, triggered -> SMARTCAST_TRIGGERED; targets VICTIM, SELF,
  HOSTILE_RANDOM, HOSTILE_RANDOM_NOT_TOP, HOSTILE_SECOND_AGGRO, HOSTILE_LAST_AGGRO);
- the base calls (BossAI's boss state is kept by patch_instance_scripts.py).

Several actions of one event run as LINK rows behind the timed row, so they
share its roll. The rows are then admitted by the SmartAI generator like any
other (a spell it cannot reproduce still leaves the creature uninstalled).

Outputs: tools/local_realm/boss_script_translations.json (rows by entry) and
tools/tests/fixtures/BOSS_SCRIPT_TRANSLATION_REPORT.json.
"""
from __future__ import annotations
import argparse, json, re, sys
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
import patch_instance_scripts as pis  # noqa: E402

OUTPUT = HERE / 'boss_script_translations.json'
EV_UPDATE_IC, EV_HEALTH_PCT, EV_AGGRO, EV_KILL, EV_DEATH, EV_RESET, EV_LINK = 0, 2, 4, 5, 6, 25, 61
AC_SET_INST_DATA = 34
INSTANCE_MEMBERS = ('pInstance', 'instance', 'm_pInstance', '_instance', 'm_instance')
FLAG_NOT_REPEATABLE = 1
AC_TALK, AC_CAST = 1, 11
TG_SELF, TG_VICTIM, TG_SECOND_AGGRO, TG_LAST_AGGRO, TG_RANDOM, TG_RANDOM_NOT_TOP = 1, 2, 3, 4, 5, 6
CAST_TRIGGERED = 0x02
ALLOWED_METHODS = {'Reset', 'JustEngagedWith', 'EnterCombat', 'JustDied', 'KilledUnit', 'UpdateAI', 'ExecuteEvent',
                   'ScheduleTasks', 'JustReachedHome', 'EnterEvadeMode', 'JustSummoned'}
BASE_CALLS = {'_Reset()', 'BossAI::Reset()', 'ScriptedAI::Reset()', 'events.Reset()', 'scheduler.CancelAll()', 'summons.DespawnAll()',
              '_JustEngagedWith()', 'BossAI::JustEngagedWith(who)', '_JustDied()', 'BossAI::JustDied(killer)', 'BossAI::JustDied(nullptr)',
              '_JustReachedHome()', 'BossAI::JustReachedHome()', '_EnterEvadeMode()', '_EnterEvadeMode(why)', 'BossAI::EnterEvadeMode(why)',
              'ScriptedAI::EnterEvadeMode(why)', 'CreatureAI::EnterEvadeMode(why)', 'events.Update(diff)', 'scheduler.Update(diff)',
              'DoMeleeAttackIfReady()', 'me->SetCombatPulseDelay(0)', 'instance->SaveToDB()'}


class Refused(Exception):
    pass


# ---------------------------------------------------------------- parsing
def scan_to(text, i, stop):
    """Index of `stop` at depth 0 from i (strings, (), [], {} nested)."""
    depth, n = 0, len(text)
    while i < n:
        c = text[i]
        if c in '"\'':
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == '\\' else 1
            i = j + 1
            continue
        if depth == 0 and c in stop:
            return i
        if c in '([{':
            depth += 1
        elif c in ')]}':
            depth -= 1
            if depth < 0:
                return i
        i += 1
    return n


def parse_block(text):
    """Statements of a brace body: ('expr', s) | ('if', cond, then, else) |
    ('block', [..]) | ('switch', expr, [(labels, [..])]) | ('while', cond, body)."""
    out, i, n = [], 0, len(text)
    while True:
        while i < n and text[i] in ' \t\r\n;':
            i += 1
        if i >= n:
            return out
        node, i = parse_statement(text, i)
        out.append(node)


def parse_statement(text, i):
    n = len(text)
    while i < n and text[i] in ' \t\r\n':
        i += 1
    rest = text[i:]
    if rest.startswith('{'):
        end = scan_to(text, i + 1, '}')
        return ('block', parse_block(text[i + 1:end])), end + 1
    m = re.match(r'(if|while|for|switch)\s*\(', rest)
    if m:
        open_at = i + m.end() - 1
        close = scan_to(text, open_at + 1, ')')
        head = text[open_at + 1:close].strip()
        if m.group(1) == 'switch':
            brace = text.index('{', close)
            end = scan_to(text, brace + 1, '}')
            return ('switch', head, parse_cases(text[brace + 1:end])), end + 1
        body, j = parse_statement(text, close + 1)
        if m.group(1) == 'if':
            k = j
            while k < n and text[k] in ' \t\r\n':
                k += 1
            if text.startswith('else', k) and (k + 4 >= n or not (text[k + 4].isalnum() or text[k + 4] == '_')):
                other, j = parse_statement(text, k + 4)
                return ('if', head, body, other), j
            return ('if', head, body, None), j
        return (m.group(1), head, body), j
    end = scan_to(text, i, ';')
    return ('expr', re.sub(r'\s+', ' ', text[i:end]).strip()), end + 1


def parse_cases(text):
    """switch body -> [(labels, statements)]."""
    cases, labels, body, i, n = [], [], None, 0, len(text)
    while i < n:
        m = re.match(r'\s*(case\s+([^:]+?)\s*:(?!:)|default\s*:)', text[i:])
        if m:
            if body is not None and body:
                cases.append((labels, parse_block(''.join(body))))
                labels, body = [], None
            labels.append(m.group(2).strip() if m.group(2) else 'default')
            i += m.end()
            body = []
            continue
        # up to the next label at depth 0
        j = i
        while j < n:
            k = scan_to(text, j, ';{')
            if k >= n:
                j = n
                break
            if text[k] == '{':
                j = scan_to(text, k + 1, '}') + 1
            else:
                j = k + 1
            if re.match(r'\s*(case\s+[^:]+?\s*:(?!:)|default\s*:)', text[j:]):
                break
        if body is None:
            body = []
        body.append(text[i:j])
        i = j
    if body:
        cases.append((labels, parse_block(''.join(body))))
    return cases


def flatten(nodes):
    """Blocks inlined."""
    out = []
    for node in nodes:
        if node[0] == 'block':
            out.extend(flatten(node[1]))
        else:
            out.append(node)
    return out


# ---------------------------------------------------------------- values
def duration(expr, consts):
    """A duration in ms: 12s, 8500ms, 2min, 1.5s, 20000, 20 * IN_MILLISECONDS, a constant."""
    e = expr.strip()
    m = re.fullmatch(r'(\d+(?:\.\d+)?)\s*(ms|s|min)', e)
    if m:
        return int(round(float(m.group(1)) * {'ms': 1, 's': 1000, 'min': 60000}[m.group(2)]))
    m = re.fullmatch(r'(\d+)\s*\*\s*IN_MILLISECONDS', e) or re.fullmatch(r'IN_MILLISECONDS\s*\*\s*(\d+)', e)
    if m:
        return int(m.group(1)) * 1000
    m = re.fullmatch(r'(\d+)\s*\*\s*MINUTE\s*\*\s*IN_MILLISECONDS', e)
    if m:
        return int(m.group(1)) * 60000
    if re.fullmatch(r'\d+', e):
        return int(e)
    if e in consts:
        return consts[e]
    raise Refused('duration ' + e)


def args_of(call):
    """Top-level comma-separated arguments of `name(args)`."""
    inner = call[call.index('(') + 1:call.rindex(')')]
    out, i = [], 0
    while i < len(inner):
        j = scan_to(inner, i, ',')
        out.append(inner[i:j].strip())
        i = j + 1
    return [a for a in out if a]


def spell_id(expr, consts):
    v = pis.evaluate(expr, consts)
    if not v:
        raise Refused('spell ' + expr)
    return v


def triggered(arg):
    if arg in ('true', 'TRIGGERED_FULL_MASK'):
        return CAST_TRIGGERED
    if arg in ('false', ''):
        return 0
    raise Refused('cast flag ' + arg)


SELECT_METHODS = {('Random', 0): TG_RANDOM, ('Random', 1): TG_RANDOM_NOT_TOP, ('MaxThreat', 1): TG_SECOND_AGGRO, ('MinThreat', 0): TG_LAST_AGGRO}


def select_target(call, consts):
    """SelectTarget(SelectTargetMethod::M, pos[, dist[, playerOnly]]) -> (target type, dist, playerOnly)."""
    a = args_of(call)
    m = re.fullmatch(r'SelectTargetMethod::(\w+)', a[0]) if a else None
    if not m or len(a) < 2 or len(a) > 4:
        raise Refused('target ' + call)
    pos = pis.evaluate(a[1], consts)
    kind = SELECT_METHODS.get((m.group(1), pos))
    if kind is None:
        raise Refused('target ' + call)
    dist = 0
    if len(a) > 2:
        d = re.sub(r'f$', '', a[2].replace('.0f', '').replace('.0', ''))
        dist = pis.evaluate(d, consts)
        if dist is None or dist < 0 or dist > 300:
            raise Refused('target distance ' + a[2])
    player = 0
    if len(a) > 3:
        if a[3] not in ('true', 'false'):
            raise Refused('target ' + call)
        player = 1 if a[3] == 'true' else 0
    return kind, dist, player


def cast_action(expr, consts, target=None):
    """A cast statement -> action dict, or None when it is not a cast."""
    m = re.fullmatch(r'(DoCastVictim|DoCastSelf|DoCastAOE)\((.*)\)', expr)
    if m:
        a = args_of(expr)
        if not 1 <= len(a) <= 2:
            raise Refused(expr)
        tgt = TG_VICTIM if m.group(1) == 'DoCastVictim' else TG_SELF
        return {'action': AC_CAST, 'a': [spell_id(a[0], consts), triggered(a[1] if len(a) > 1 else '')], 'target': tgt, 't': [0, 0]}
    m = re.fullmatch(r'(?:me->CastSpell|DoCast)\((.*)\)', expr)
    if m:
        a = args_of(expr)
        if len(a) < 2 or len(a) > 3:
            raise Refused(expr)
        if a[0] == 'me':
            tgt, t = TG_SELF, [0, 0]
        elif a[0] in ('me->GetVictim()',):
            tgt, t = TG_VICTIM, [0, 0]
        elif target is not None and a[0] == target[0]:
            tgt, t = target[1], target[2]
        else:
            raise Refused(expr)
        return {'action': AC_CAST, 'a': [spell_id(a[1], consts), triggered(a[2] if len(a) > 2 else '')], 'target': tgt, 't': t}
    m = re.fullmatch(r'DoCastRandomTarget\((.*)\)', expr)
    if m:
        a = args_of(expr)
        if not 1 <= len(a) <= 5:
            raise Refused(expr)
        pos = pis.evaluate(a[1], consts) if len(a) > 1 else 0
        dist = pis.evaluate(a[2].rstrip('f').replace('.0', ''), consts) if len(a) > 2 else 0
        player = {'true': 1, 'false': 0}.get(a[3]) if len(a) > 3 else 1
        kind = SELECT_METHODS.get(('Random', pos))
        if kind is None or dist is None or player is None:
            raise Refused(expr)
        return {'action': AC_CAST, 'a': [spell_id(a[0], consts), triggered(a[4] if len(a) > 4 else '')], 'target': kind, 't': [dist, player]}
    return None


def instance_action(expr, consts):
    """`<instance>->SetData(type, data)` (SMART_ACTION_SET_INST_DATA, SetData)
    and `<instance>->SetBossState(id, state)` (its type 1, SetBossState)."""
    m = re.fullmatch(r'(%s)->(SetData|SetBossState)\((.*)\)' % '|'.join(INSTANCE_MEMBERS), expr)
    if not m:
        return None
    a = args_of('f(%s)' % m.group(3))
    if len(a) != 2:
        raise Refused(expr)
    field, data = pis.evaluate(a[0], consts), pis.evaluate(a[1], consts)
    if field is None or data is None or field > 0xffff or data > 0xffffffff:
        raise Refused(expr)
    return {'action': AC_SET_INST_DATA, 'a': [field, data, 1 if m.group(2) == 'SetBossState' else 0], 'target': TG_SELF, 't': [0, 0]}


def talk_action(expr, consts):
    m = re.fullmatch(r'Talk\(([^,()]+)\)', expr)
    if not m:
        return None
    group = pis.evaluate(m.group(1), consts)
    if group is None or group > 255:
        raise Refused(expr)
    return {'action': AC_TALK, 'a': [group, 0], 'target': TG_SELF, 't': [0, 0]}


def actions_of(nodes, consts, allow=()):
    """Plain action statements -> actions; `allow` are statements the caller
    handles (returned separately)."""
    acts, extra = [], []
    for node in flatten(nodes):
        # `if (instance) instance->SetData(...)`: the instance always exists in a dungeon.
        if node[0] == 'if' and node[1] in INSTANCE_MEMBERS and node[3] is None:
            inner = flatten([node[2]])
            if len(inner) == 1 and inner[0][0] == 'expr' and instance_action(inner[0][1], consts):
                acts.append(instance_action(inner[0][1], consts))
                continue
        if node[0] == 'if':
            m = re.fullmatch(r'Unit\s*\*\s*(\w+)\s*=\s*(SelectTarget\(.*\))', node[1])
            if m and node[3] is None:
                sel = select_target(m.group(2), consts)
                body = flatten([node[2]])
                if len(body) != 1 or body[0][0] != 'expr':
                    raise Refused('if ' + node[1])
                act = cast_action(body[0][1], consts, (m.group(1), sel[0], [sel[1], sel[2]]))
                if not act:
                    raise Refused(body[0][1])
                acts.append(act)
                continue
            raise Refused('if ' + node[1])
        if node[0] != 'expr':
            raise Refused(node[0] + ' ' + str(node[1])[:60])
        s = node[1]
        if s in BASE_CALLS or s in ('break', 'return'):
            continue
        if any(re.fullmatch(p, s) for p in allow):
            extra.append(s)
            continue
        act = talk_action(s, consts) or cast_action(s, consts) or instance_action(s, consts)
        if not act:
            raise Refused(s)
        acts.append(act)
    return acts, extra


# ---------------------------------------------------------------- scripts
def methods(body):
    """The AI struct's methods (name -> (params, body)) and its other members."""
    out, rest, i = {}, [], 0
    while True:
        m = re.search(r'(?:(?:void|bool|uint32|float|int32)\s+)?(~?\w+)\s*\(([^()]*(?:\([^()]*\)[^()]*)*)\)\s*(?:const\s*)?(?:override\s*)?(?:final\s*)?(?::\s*[^{;]*)?\{', body[i:])
        if not m:
            rest.append(body[i:])
            break
        rest.append(body[i:i + m.start()])
        start = i + m.end() - 1
        end = scan_to(body, start + 1, '}')
        out.setdefault(m.group(1), (m.group(2), body[start + 1:end]))
        i = end + 1
    return out, ''.join(rest)


def translate(struct, body, consts):
    """The AI struct -> ability list, or Refused."""
    meths, rest = methods(body)
    # Members: timer variables and labels only.
    members = re.sub(r'\b(public|private|protected)\s*:', ' ', rest)
    timers = set()
    for decl in [re.sub(r'\s+', ' ', d).strip() for d in members.split(';')]:
        decl = re.sub(r'^(?:explicit\s*)+', '', decl).strip()
        if not decl or decl in ('EventMap events', 'TaskScheduler scheduler', 'SummonList summons'):
            continue
        if re.fullmatch(r'InstanceScript\s*\*\s*(%s)(?:\s*=\s*\w+)?' % '|'.join(INSTANCE_MEMBERS), decl):
            continue
        m = re.fullmatch(r'(?:uint32|int32|int)\s+(\w+(?:\s*,\s*\w+)*)(?:\s*=\s*\d+)?', decl)
        if not m:
            raise Refused('member ' + decl[:60])
        timers.update(v.strip() for v in m.group(1).split(','))
    for name in meths:
        if name not in ALLOWED_METHODS and name != struct and not name.startswith('~'):
            raise Refused('method ' + name)
    # Constructor bodies are currently not translated. Checking only the
    # method name used to silently discard initialization behavior (for
    # example Talk(SAY_SPAWN) or event scheduling). Keep this fail-closed
    # until constructor semantics have an explicit SmartAI representation.
    if struct in meths:
        params, constructor = meths[struct]
        ctor_nodes = flatten(parse_block(constructor))
        # This pointer cache is not needed by translated SmartAI rows; the
        # instance actions below encode their type/state directly. Accept
        # only the canonical GetInstanceScript() assignment and no other
        # constructor statement.
        pm = re.fullmatch(r'\s*Creature\s*\*\s*(\w+)\s*', params)
        harmless = {'%s = %s->GetInstanceScript()' % (member, pm.group(1))
                    for member in INSTANCE_MEMBERS} if pm else set()
        if any(node[0] != 'expr' or node[1] not in harmless for node in ctor_nodes):
            raise Refused('constructor body')
    abilities, initial, events = [], {}, {}
    # Reset: base calls and the manual timers' initial values.
    reset_acts = []
    if 'Reset' in meths:
        for node in flatten(parse_block(meths['Reset'][1])):
            if node[0] == 'if' and node[1] in INSTANCE_MEMBERS and node[3] is None:
                inner = flatten([node[2]])
                if len(inner) == 1 and inner[0][0] == 'expr' and instance_action(inner[0][1], consts):
                    reset_acts.append(instance_action(inner[0][1], consts))
                    continue
            if node[0] == 'expr' and instance_action(node[1], consts):
                reset_acts.append(instance_action(node[1], consts))
                continue
            if node[0] == 'expr':
                m = re.fullmatch(r'(\w+)\s*=\s*(.+)', node[1])
                if m and m.group(1) in timers:
                    initial[m.group(1)] = range_of(m.group(2), consts)
                    continue
                if node[1] in BASE_CALLS:
                    continue
                if node[1].startswith('ScheduleHealthCheckEvent('):
                    abilities.extend(health_abilities(node[1], consts))
                    continue
            raise Refused('Reset: ' + (node[1] if node[0] == 'expr' else node[0]))
    if reset_acts:
        # ScriptedAI::Reset runs at the AI's start and after every evade:
        # SMART_EVENT_RESET (SmartAI::InitializeAI / JustReachedHome -> OnReset).
        abilities.append({'event': EV_RESET, 'p': [0, 0, 0, 0], 'actions': reset_acts})
    # Engage: talk, the first schedules.
    scheduled = {}
    for name in ('JustEngagedWith', 'EnterCombat', 'ScheduleTasks'):
        if name not in meths:
            continue
        acts, extra = actions_of(parse_block(meths[name][1]), consts, allow=(r'events\.ScheduleEvent\(.*\)', r'scheduler\.Schedule\(.*\)',
                                                                             r'ScheduleTimedEvent\(.*\)', r'ScheduleHealthCheckEvent\(.*\)',
                                                                             r'ScheduleEnrageTimer\(.*\)'))
        if acts:
            abilities.append({'event': EV_AGGRO, 'p': [0, 0, 0, 0], 'actions': acts})
        for s in extra:
            a = args_of(s)
            if s.startswith('events.ScheduleEvent'):
                if not 2 <= len(a) <= 3:
                    raise Refused(s)
                ev = pis.evaluate(a[0], consts)
                if ev is None or ev in scheduled:
                    raise Refused(s)
                scheduled[ev] = (duration(a[1], consts), duration(a[2], consts) if len(a) > 2 else duration(a[1], consts))
            elif s.startswith('scheduler.Schedule'):
                abilities.extend(scheduler_ability(part, consts) for part in chained(s, 'scheduler'))
            elif s.startswith('ScheduleTimedEvent'):
                abilities.append(timed_event_ability(s, consts))
            elif s.startswith('ScheduleHealthCheckEvent'):
                abilities.extend(health_abilities(s, consts))
            else:
                a = args_of(s)
                if not 2 <= len(a) <= 3:
                    raise Refused(s)
                acts = [{'action': AC_CAST, 'a': [spell_id(a[0], consts), 0], 'target': TG_SELF, 't': [0, 0]}]
                if len(a) > 2:
                    acts.insert(0, talk_action('Talk(%s)' % a[2], consts))
                ms = duration(a[1], consts)
                abilities.append({'event': EV_UPDATE_IC, 'p': [ms, ms, 0, 0], 'actions': acts})
    # Death and kill talk.
    if 'JustDied' in meths:
        acts, _ = actions_of(parse_block(meths['JustDied'][1]), consts)
        if any(a['action'] not in (AC_TALK, AC_SET_INST_DATA) for a in acts):
            raise Refused('JustDied cast')
        if acts:
            abilities.append({'event': EV_DEATH, 'p': [0, 0, 0, 0], 'actions': acts})
    if 'KilledUnit' in meths:
        nodes = flatten(parse_block(meths['KilledUnit'][1]))
        player = 0
        if len(nodes) == 1 and nodes[0][0] == 'if' and nodes[0][3] is None and \
                re.fullmatch(r'(?:\w+)->(?:IsPlayer\(\)|GetTypeId\(\) == TYPEID_PLAYER)', nodes[0][1]):
            nodes, player = flatten([nodes[0][2]]), 1
        acts, _ = actions_of(nodes, consts)
        if any(a['action'] != AC_TALK for a in acts):
            raise Refused('KilledUnit cast')
        if acts:
            abilities.append({'event': EV_KILL, 'p': [0, 0, player, 0], 'actions': acts})
    # 3.02 JustSummoned: summons.Summon / BossAI::JustSummoned and zoning the
    # summon only - the runtime's BossAI base does both, as the script's flags
    # (patch_instance_scripts.py) say.
    if 'JustSummoned' in meths:
        params, text = meths['JustSummoned']
        pm = re.fullmatch(r'\s*Creature\s*\*\s*(\w+)\s*', params)
        if not pm:
            raise Refused('JustSummoned parameters')
        allowed = {'summons.Summon(%s)' % pm.group(1), 'BossAI::JustSummoned(%s)' % pm.group(1), 'DoZoneInCombat(%s)' % pm.group(1),
                   '%s->SetInCombatWithZone()' % pm.group(1)}
        for node in flatten(parse_block(text)):
            if node[0] != 'expr' or node[1] not in allowed:
                raise Refused('JustSummoned: ' + (node[1] if node[0] == 'expr' else node[0]))
    for name in ('JustReachedHome', 'EnterEvadeMode'):
        if name in meths:
            acts, _ = actions_of(parse_block(meths[name][1]), consts)
            if acts:
                raise Refused(name + ' actions')
    # The event bodies: ExecuteEvent's switch, or UpdateAI's.
    cases = []
    update = flatten(parse_block(meths['UpdateAI'][1])) if 'UpdateAI' in meths else []
    manual = {}
    for node in update:
        if node[0] == 'if' and node[1] == '!UpdateVictim()' and node[3] is None and flatten([node[2]]) == [('expr', 'return')]:
            continue
        if node[0] == 'if' and node[1] == 'me->HasUnitState(UNIT_STATE_CASTING)' and node[3] is None and flatten([node[2]]) == [('expr', 'return')]:
            continue
        if node[0] == 'expr' and (node[1] in BASE_CALLS or re.fullmatch(r'scheduler\.Update\(diff, \[this\]\s*\(\)?\s*\{ DoMeleeAttackIfReady\(\); \}\)', node[1])):
            continue
        if node[0] == 'while' and node[1] == 'uint32 eventId = events.ExecuteEvent()':
            inner = flatten([node[2]])
            for sub in inner:
                if sub[0] == 'switch' and sub[1] == 'eventId':
                    cases.extend(sub[2])
                elif sub[0] == 'expr' and sub[1] == 'ExecuteEvent(eventId)':
                    pass
                elif sub[0] == 'if' and sub[1] == 'me->HasUnitState(UNIT_STATE_CASTING)' and flatten([sub[2]]) == [('expr', 'return')]:
                    pass
                else:
                    raise Refused('UpdateAI event loop: ' + str(sub)[:60])
            continue
        if node[0] == 'if':
            m = re.fullmatch(r'(\w+) <=? diff', node[1])
            if m and m.group(1) in timers and node[3] is not None and flatten([node[3]]) == [('expr', m.group(1) + ' -= diff')]:
                manual[m.group(1)] = flatten([node[2]])
                continue
        raise Refused('UpdateAI: ' + (node[1] if node[0] in ('expr', 'if', 'while') else node[0]))
    if 'ExecuteEvent' in meths:
        nodes = flatten(parse_block(meths['ExecuteEvent'][1]))
        if len(nodes) != 1 or nodes[0][0] != 'switch' or nodes[0][1] != 'eventId':
            raise Refused('ExecuteEvent shape')
        cases.extend(nodes[0][2])
    for labels, stmts in cases:
        if labels == ['default']:
            if any(n != ('expr', 'break') for n in flatten(stmts)):
                raise Refused('default case')
            continue
        if len(labels) != 1:
            raise Refused('case ' + ','.join(labels))
        ev = pis.evaluate(labels[0], consts)
        if ev not in scheduled:
            raise Refused('event %s never scheduled at engage' % labels[0])
        acts, extra = actions_of(stmts, consts, allow=(r'events\.(?:ScheduleEvent|RescheduleEvent)\(.*\)', r'events\.Repeat\(.*\)'))
        repeat = [0, 0]
        for s in extra:
            a = args_of(s)
            if s.startswith('events.Repeat'):
                times = a
            else:
                if pis.evaluate(a[0], consts) != ev:
                    raise Refused('schedules another event: ' + s)
                times = a[1:]
            if not 1 <= len(times) <= 2 or repeat != [0, 0]:
                raise Refused(s)
            repeat = [duration(times[0], consts), duration(times[-1], consts)]
        if not acts:
            raise Refused('event %s without actions' % labels[0])
        events[ev] = {'event': EV_UPDATE_IC, 'p': [scheduled[ev][0], scheduled[ev][1]] + repeat, 'actions': acts}
    missing = set(scheduled) - set(events)
    if missing:
        raise Refused('scheduled events without a case: %s' % sorted(missing))
    abilities.extend(events[ev] for ev in sorted(events))
    for timer, stmts in sorted(manual.items()):
        if timer not in initial:
            raise Refused('timer %s without a Reset value' % timer)
        acts, extra = actions_of(stmts, consts, allow=(r'%s\s*=\s*.+' % re.escape(timer),))
        if len(extra) != 1:
            raise Refused('timer %s reset' % timer)
        repeat = range_of(extra[0].split('=', 1)[1], consts)
        if not acts:
            raise Refused('timer %s without actions' % timer)
        abilities.append({'event': EV_UPDATE_IC, 'p': list(initial[timer]) + list(repeat), 'actions': acts})
    unused = set(timers) - set(manual)
    if unused:
        raise Refused('member timers not run: %s' % sorted(unused))
    if not abilities:
        raise Refused('no abilities')
    return abilities


def range_of(expr, consts):
    e = expr.strip()
    m = re.fullmatch(r'urand\((.+),(.+)\)', e)
    if m:
        return duration(m.group(1), consts), duration(m.group(2), consts)
    v = duration(e, consts)
    return v, v


def lambda_body(text):
    i = text.index('{')
    end = scan_to(text, i + 1, '}')
    return text[i + 1:end], text[end + 1:]


def scheduler_ability(s, consts):
    """scheduler.Schedule(A[, B], [this](TaskContext context) { ...; context.Repeat(C[, D]); })"""
    a = args_of(s)
    lam = [x for x in a if x.startswith('[')]
    times = [x for x in a if not x.startswith('[')]
    if len(lam) != 1 or not 1 <= len(times) <= 2 or not re.match(r'\[(?:this|&)\]\s*\((?:TaskContext(?:\s+\w+)?)?\)', lam[0]):
        raise Refused(s[:80])
    body, _ = lambda_body(lam[0])
    acts, extra = actions_of(parse_block(body), consts, allow=(r'\w+\.Repeat\(.*\)',))
    repeat = [0, 0]
    for r in extra:
        ra = args_of(r)
        if not 1 <= len(ra) <= 2:
            raise Refused(r)
        repeat = [duration(ra[0], consts), duration(ra[-1], consts)]
    if not acts:
        raise Refused('empty task')
    return {'event': EV_UPDATE_IC, 'p': [duration(times[0], consts), duration(times[-1], consts)] + repeat, 'actions': acts}


def timed_event_ability(s, consts):
    """ScheduleTimedEvent([min,] max, [&]{ ... }, repeatMin[, repeatMax])"""
    a = args_of(s)
    idx = next((k for k, x in enumerate(a) if x.startswith('[')), None)
    if idx is None or idx not in (1, 2) or len(a) - idx - 1 not in (1, 2):
        raise Refused(s[:80])
    first = [duration(x, consts) for x in a[:idx]]
    first = [0, first[0]] if len(first) == 1 else first
    rep = [duration(x, consts) for x in a[idx + 1:]]
    rep = rep if len(rep) == 2 and rep[1] else [rep[0], rep[0]]
    body, _ = lambda_body(a[idx])
    acts, _ = actions_of(parse_block(body), consts)
    if not acts:
        raise Refused('empty timed event')
    return {'event': EV_UPDATE_IC, 'p': first + rep, 'actions': acts}


def health_abilities(s, consts):
    """ScheduleHealthCheckEvent(pct | {pcts}, [&]{ ... }[, allowedWhileCasting]):
    once per percentage, in combat."""
    a = args_of(s)
    if len(a) not in (2, 3) or not a[1].startswith('[') or (len(a) == 3 and a[2] != 'true'):
        raise Refused(s[:80])
    pcts = [pis.evaluate(x, consts) for x in a[0].strip('{}').split(',')] if a[0].startswith('{') else [pis.evaluate(a[0], consts)]
    if not pcts or any(p is None or not 0 < p < 100 for p in pcts):
        raise Refused(s[:80])
    body, _ = lambda_body(a[1])
    acts, _ = actions_of(parse_block(body), consts)
    if not acts:
        raise Refused('empty health check')
    return [{'event': EV_HEALTH_PCT, 'p': [0, p, 0, 0], 'flags': FLAG_NOT_REPEATABLE, 'actions': acts} for p in pcts]


def chained(s, owner):
    """`owner.Schedule(..).Schedule(..)` -> each `owner.Schedule(..)`."""
    parts, i = [], len(owner) + 1
    while i < len(s):
        if not s.startswith('Schedule(', i):
            raise Refused(s[:80])
        end = scan_to(s, i + len('Schedule('), ')')
        parts.append(owner + '.' + s[i:end + 1])
        i = end + 1
        if i < len(s):
            if s[i] != '.':
                raise Refused(s[:80])
            i += 1
    return parts


def rows_of(entry, abilities):
    """smart_scripts rows. A timed ability's first action carries the timer
    and the rest follow as LINK rows (one roll for all); the other events are
    deterministic, so each action is its own row on the same event."""
    rows, rid = [], 0
    for ab in abilities:
        chain = ab['event'] == EV_UPDATE_IC
        for k, act in enumerate(ab['actions']):
            last = not chain or k == len(ab['actions']) - 1
            first = not chain or k == 0
            ev = ab['event'] if first else EV_LINK
            p = ab['p'] if first else [0, 0, 0, 0]
            a = (act['a'] + [0] * 6)[:6]
            t = (act['t'] + [0] * 4)[:4]
            rows.append({'entryorguid': entry, 'source_type': 0, 'id': rid, 'link': 0 if last else rid + 1, 'event_type': ev,
                         'event_phase_mask': 0, 'event_chance': 100, 'event_flags': ab.get('flags', 0) if first else 0,
                         'event_param1': p[0], 'event_param2': p[1], 'event_param3': p[2], 'event_param4': p[3],
                         'event_param5': 0, 'event_param6': 0, 'action_type': act['action'],
                         'action_param1': a[0], 'action_param2': a[1], 'action_param3': a[2], 'action_param4': a[3],
                         'action_param5': a[4], 'action_param6': a[5], 'target_type': act['target'],
                         'target_param1': t[0], 'target_param2': t[1], 'target_param3': t[2], 'target_param4': t[3],
                         'target_x': 0, 'target_y': 0, 'target_z': 0, 'target_o': 0,
                         'comment': 'translated C++ boss script'})
            rid += 1
    return rows


def inject(tables, path=OUTPUT):
    """The translated creatures as plain SmartAI creatures in loaded
    AzerothCore tables: their template loses the C++ script and gains the
    SmartAI rows (any unused SmartAI rows of theirs are replaced)."""
    if not path.exists():
        return tables
    data = json.loads(path.read_text())
    entries = {int(e) for e in data}
    if 'creature_template' in tables:
        for t in tables['creature_template']:
            if t['entry'] in entries:
                t['ainame'], t['scriptname'] = 'SmartAI', ''
    if 'smart_scripts' in tables:
        tables['smart_scripts'] = [r for r in tables['smart_scripts'] if not (r['source_type'] == 0 and r['entryorguid'] in entries)] + \
            [dict(row) for _, v in sorted(data.items(), key=lambda kv: int(kv[0])) for row in v['rows']]
    return tables


def ai_structs(files):
    """Registered creature AIs: script name -> (file, struct name, body)."""
    macros = pis.creature_macros(files)
    register = re.compile(r'\b(?:%s)\s*\(\s*(\w+)\s*\)' % '|'.join(sorted(macros)))
    out = {}
    for path, text in sorted(files.items()):
        if not path.endswith('.cpp'):
            continue
        registered = set(register.findall(text)) | set(re.findall(r'RegisterCreatureAIWithFactory\s*\(\s*(\w+)\s*,', text))
        holders = []
        for cm in re.finditer(r'class\s+(\w+)\s*(?:final\s*)?:\s*public\s+CreatureScript\b', text):
            body, end = pis.block(text, cm.end())
            name = re.search(r'CreatureScript\s*\(\s*"(\w+)"', body or '')
            if body is not None and name:
                holders.append((cm.start(), end, name.group(1)))
        for sm in re.finditer(r'(?:struct|class)\s+(\w+)\s*(?:final\s*)?:\s*public\s+(BossAI|ScriptedAI)\b', text):
            body, _ = pis.block(text, sm.end())
            if body is None:
                continue
            names = {h[2] for h in holders if h[0] < sm.start() < h[1]}
            if sm.group(1) in registered:
                names.add(sm.group(1))
            for name in names:
                out.setdefault(name, (path, sm.group(1), body))
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=OUTPUT)
    parser.add_argument('--report', type=Path, default=ROOT / 'tools/tests/fixtures/BOSS_SCRIPT_TRANSLATION_REPORT.json')
    args = parser.parse_args()
    files = pis.read_archive()
    from patch_instance_catalog import load
    world = load(HERE / 'world_source_sql.tar.gz', ('creature_template',))
    templates = {t['entry']: t for t in world['creature_template']}
    encounters = [tuple(int(v.rstrip('u')) for v in line.strip().strip('{},').split(','))
                  for line in (ROOT / 'include/game/local_instance_encounters_generated.inc').read_text().splitlines() if line.startswith('{')]
    bosses = sorted({c for _, _, d, _, t, c in encounters if t == 0 and c in templates and templates[c]['scriptname']})
    structs = ai_structs(files)
    # 3.07: a hand-ported script (creature_ports.json, reviewed with its
    # instance script hooks) replaces the statement-by-statement translation.
    ported = {p['entry'] for p in json.loads((HERE / 'creature_ports.json').read_text())['ports']}
    translated, refused, reasons = {}, {}, Counter()
    for entry in bosses:
        script = templates[entry]['scriptname']
        if entry in ported:
            refused[entry] = 'hand-ported (creature_ports.json)'
            reasons['hand-ported'] += 1
            continue
        if script not in structs:
            refused[entry] = 'no creature AI named ' + script
            reasons['no creature AI'] += 1
            continue
        path, struct, body = structs[script]
        try:
            abilities = translate(struct, body, pis.file_constants(files, path))
        except Refused as e:
            refused[entry] = str(e)[:120]
            reasons[str(e).split(' ')[0][:40]] += 1
            continue
        translated[str(entry)] = {'script': script, 'file': path, 'rows': rows_of(entry, abilities)}
    args.output.write_text(json.dumps(translated, indent=1, sort_keys=True) + '\n')
    report = {'bosses': len(bosses), 'translated': len(translated), 'refused': dict(sorted((str(k), v) for k, v in refused.items())),
              'refusedBy': dict(reasons.most_common())}
    args.report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    print(json.dumps({'bosses': len(bosses), 'translated': len(translated)}))


if __name__ == '__main__':
    main()
