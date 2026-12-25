#!/usr/bin/env python3
"""4.1854 Quest contacts a character can talk to (Player::GetNPCIfCanInteractWith).

AzerothCore lets a character deal with a quest giver or ender only while the creature's reaction to it is above
REP_UNFRIENDLY (Unit::GetReactionTo: a forced reaction first - SPELL_AURA_FORCE_REACTION -, then the reputation rank
for a faction with reputation, else the template relations). patch_quest_catalog.py's 4.1852 test only refuses a
contact of a faction with reputation; this module applies the whole rule to every catalog quest, with the forced
reactions the realm actually carries:

* the forced reactions a taken quest applies ('sourceForcedReactions' of the catalog records);
* the spell_area auras of local_area_auras_generated.inc (the runtime's updateAreaAuras; their spell_linked_spell
  type 2 auras ride on the same rows since 4.1854) whose spell holds a FORCE_REACTION at the caster: from the moment
  the row's quest_start is taken when the row names one, else always (its race mask);
* an obtainable item's on-use spell the runtime carries (local_item_use_spells_generated.inc) with a FORCE_REACTION
  at the caster (the disguises);
* a SET_FACTION row (SmartAI action 2) installed on the contact itself (local_npc_spell_profiles_generated.inc): the
  faction it sets counts as well - 4.1855 only when the row can fire (EventTrace: its event followed back through
  links, timed events, SET_DATA senders, the spell it hears and the quest it names);
* an installed SmartAI cast of a FORCE_REACTION spell at a character, when its row can fire (4.1855);
* a reviewed creature port's faction change on the contact (PORT_FACTION_ROUTES), its port admitted and, where the
  route needs one, an obtainable item whose carried use aims at the contact (4.1855).

A quest whose contacts no allowed race / class can meet is returned with the reason; quest_runtime_audit.py lists it as
suspect (the measure leaves it out).
"""
from __future__ import annotations
import json
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))

AURA_FORCE_REACTION = 139
SPELL_EFFECT_APPLY_AURA = 6
TARGET_UNIT_CASTER = 1
QUEST_TAKEN_STATUSES = 2 | 8 | 64  # spell_area quest_start_status: complete, incomplete, rewarded


def _rows(path: Path):
    out = []
    if not path.exists():
        return out
    for line in path.read_text().splitlines():
        s = line.strip()
        if s.startswith('{'):
            vals = []
            for x in s.split('}')[0].lstrip('{').split(','):
                x = x.strip().rstrip('uf')
                try:
                    vals.append(int(float(x)) if x and x not in ('true', 'false') else (1 if x == 'true' else 0))
                except ValueError:
                    vals.append(0)
            out.append(vals)
    return out


def forced_effects(spells, spell):
    """(faction, rank) of a spell's FORCE_REACTION auras at the caster (rank = base points + die)."""
    row = spells.get(spell)
    out = []
    for k in range(3) if row else ():
        if row[71 + k] == SPELL_EFFECT_APPLY_AURA and row[95 + k] == AURA_FORCE_REACTION and row[86 + k] == TARGET_UNIT_CASTER:
            rank = struct.unpack('<i', struct.pack('<I', row[80 + k]))[0] + row[74 + k]
            if 0 <= rank <= 7 and 0 < row[110 + k] <= 0xffff:
                out.append((row[110 + k], rank))
    return out


# contact -> (admitted port that changes it, the template it sets, evidence[, items one of which must be obtainable with
# its use aimed at the contact - items.pack useTarget naming the contact's entry - for the route to fire])
PORT_FACTION_ROUTES = {
    # boss_emperor_dagran_thaurissan.cpp JustDied: Moira->SetFaction(FACTION_FRIENDLY) - PortEmperorDagranThaurissan
    8929: (9019, 35, 'Emperor Dagran Thaurissan\'s death makes Moira Bronzebeard friendly'),
    # zone_terokkar_forest.cpp npc_unkor_the_ruthless: below 30 % with Don't Kill the Fat One he submits (faction 35)
    18262: (18262, 35, 'Unkor the Ruthless submits (friendly) under 30 % health during 9889'),
    # 4.1855 zone_the_barrens.cpp npc_taskmaster_fizzule: two Flare (10113, Flare Gun 8051) or Folly (10137, Fizzule's
    # Whistle 8066) hits, then a /salute: DoFriend sets FACTION_FRIENDLY (35) - PortTaskmasterFizzule
    7233: (7233, 35, 'two Flare / Folly hits and a /salute make Taskmaster Fizzule friendly', (8051, 8066)),
}

# 4.1855 SMART_EVENT types of an installed row and whether it can fire in the shipped world. The default is that it fires
# for a present owner (combat, timers, spawn, movement - the creature's own life); these need something more:
SMART_EVENT_DEATH, SMART_EVENT_SPELLHIT, SMART_EVENT_ACCEPTED_QUEST, SMART_EVENT_REWARD_QUEST = 6, 8, 19, 20
SMART_EVENT_DATA_SET, SMART_EVENT_TIMED_EVENT_TRIGGERED, SMART_EVENT_LINK = 38, 59, 61
SMART_EVENT_GOSSIP_SELECT, SMART_EVENT_GOSSIP_HELLO = 62, 64
SMART_ACTION_CAST, SMART_ACTION_SET_DATA, SMART_ACTION_CREATE_TIMED_EVENT = 11, 45, 67
SELF_TARGETS = (1,)                      # SMART_TARGET_SELF
ENTRY_TARGETS = (9, 10, 11, 12, 19)      # creature range / guid / distance / stored / closest creature by entry


class EventTrace:
    """Whether an installed SmartAI row can fire (SmartScript::ProcessEvent's causes, followed back):

    * LINK (61): a row of the same owner whose link names it fires;
    * TIMED_EVENT_TRIGGERED (59): a row of the same owner creating that timed event (CREATE_TIMED_EVENT 67) fires;
    * DATA_SET (38): a firing row sends that data (SET_DATA 45, field and value) at the owner - itself, or by entry;
    * SPELLHIT (8): any spell, or the named spell is cast by something the realm carries - an obtainable item's use
      spell or aimed use (useTarget), or a firing SmartAI cast;
    * ACCEPTED_QUEST / REWARD_QUEST (19 / 20): any quest, or the named one is a catalog quest;
    * DEATH (6) and GOSSIP_HELLO / GOSSIP_SELECT (64 / 62) cannot change the contact itself (a dead creature, or a
      creature the character must already be able to talk to) - they count only on another owner;
    * any other event fires for a present owner."""

    def __init__(self, rows, quest_ids, item_spells, npcs):
        self.rows = [r for r in rows if len(r) > 25]
        self.by_owner = {}
        for r in self.rows:
            self.by_owner.setdefault(r[0], []).append(r)
        self.quest_ids, self.item_spells, self.npcs = quest_ids, item_spells, npcs
        self.cast_spells = {r[15] for r in self.rows if r[14] == SMART_ACTION_CAST and r[15]}
        self.memo = {}

    def fires(self, r, contact=None):
        key = (r[0], r[1], contact)
        if key in self.memo:
            return self.memo[key]
        self.memo[key] = False  # a cycle does not fire by itself
        self.memo[key] = ok = self._fires(r, contact)
        return ok

    def _fires(self, r, contact):
        event, p1, p2 = r[3], r[4], r[5]
        if r[2] not in self.npcs:
            return False  # the owner is not in the world
        same = self.by_owner.get(r[0], ())
        if event == SMART_EVENT_LINK:
            return any(o[13] == r[1] and o[1] != r[1] and self.fires(o, contact) for o in same)
        if event == SMART_EVENT_TIMED_EVENT_TRIGGERED:
            return any(o[14] == SMART_ACTION_CREATE_TIMED_EVENT and o[15] == p1 and self.fires(o, contact) for o in same)
        if event == SMART_EVENT_DATA_SET:
            for o in self.rows:
                if o[14] != SMART_ACTION_SET_DATA or o[15] != p1 or o[16] != p2:
                    continue
                if (o[21] in SELF_TARGETS and o[0] == r[0]) or (o[21] in ENTRY_TARGETS and o[22] == r[2]):
                    if self.fires(o, contact):
                        return True
            return False
        if event == SMART_EVENT_SPELLHIT:
            return not p1 or p1 in self.item_spells or p1 in self.cast_spells
        if event in (SMART_EVENT_ACCEPTED_QUEST, SMART_EVENT_REWARD_QUEST):
            return not p1 or p1 in self.quest_ids
        if event in (SMART_EVENT_DEATH, SMART_EVENT_GOSSIP_HELLO, SMART_EVENT_GOSSIP_SELECT):
            return contact is None or r[2] != contact
        return True


def forced_effects_any(spells, spell):
    """(faction, rank) of a spell's FORCE_REACTION auras on its target (a creature's cast at a character)."""
    row = spells.get(spell)
    out = []
    for k in range(3) if row else ():
        if row[71 + k] == SPELL_EFFECT_APPLY_AURA and row[95 + k] == AURA_FORCE_REACTION:
            rank = struct.unpack('<i', struct.pack('<I', row[80 + k]))[0] + row[74 + k]
            if 0 <= rank <= 7 and 0 < row[110 + k] <= 0xffff:
                out.append((row[110 + k], rank))
    return out


def contact_blocked(quests, npcs, got_items, factions):
    """qid -> reason for the catalog quests whose giver / ender no allowed race / class can talk to."""
    from reputation_reach import catalog_entries, reach_all
    if getattr(factions, 'reputation', None) is None:
        factions.prepare_reputation(ROOT / 'assets/local_realm/catalog')
    rep, spells = factions.reputation, factions.spells
    include = ROOT / 'include/game'
    quest_forced, always = {}, []
    for r in _rows(include / 'local_area_auras_generated.inc'):
        if len(r) < 10 or not r[9]:
            continue  # only the autocast rows cast the aura
        spell, quest_start, status, races = r[0], r[2], r[3], r[7]
        for faction, rank in forced_effects(spells, spell):
            if quest_start and status & QUEST_TAKEN_STATUSES:
                quest_forced.setdefault(quest_start, []).append((faction, rank, races))
            elif not quest_start:
                always.append((faction, rank, races))
    item_spells = set()
    for r in _rows(include / 'local_item_use_spells_generated.inc'):
        if len(r) >= 2 and r[0] in got_items:
            always += [(f, k, 0) for f, k in forced_effects(spells, r[1])]
            item_spells.add(r[1])
    # 4.1855 the obtainable items' aimed uses (items.pack useTarget: the spell and the entries its rules name)
    from patch_quest_catalog import read_pack
    aimed = {}
    items_pack = ROOT / 'assets/local_realm/catalog/items.pack'
    for item_id, item in (read_pack(items_pack).items() if items_pack.exists() else ()):
        if not isinstance(item, dict) or item_id not in got_items:
            continue
        for kind in ('useTarget', 'useEvent', 'useSpell'):  # the use records the runtime casts (spellId)
            use = item.get(kind)
            if isinstance(use, dict) and use.get('spellId'):
                item_spells.add(use['spellId'])
                named = {r.get('entry') for r in use.get('rules', ()) if isinstance(r, dict)} | set(use.get('hitEntries', ()))
                if kind != 'useSpell':
                    aimed.setdefault(item_id, set()).update(named)
    rows = _rows(include / 'local_npc_spell_profiles_generated.inc')
    trace = EventTrace(rows, {q['id'] for q in quests.values()} if isinstance(quests, dict) else {q['id'] for q in quests},
                       item_spells, npcs)
    set_faction = {}
    for r in trace.rows:
        # SMART_ACTION_SET_FACTION on a creature owner - 4.1855 only when the row can fire (EventTrace) for that contact
        if r[0] > 0 and r[14] == 2 and r[15] and trace.fires(r, contact=r[2]):
            set_faction.setdefault(r[2], set()).add(r[15])
        # an installed SmartAI cast (SMART_ACTION_CAST) of a FORCE_REACTION spell at a character - the invoker or the
        # players around (target types 7, 16, 17, 18, 21): Mizzle the Crafty's King of the Gordok 22799 (4.1845);
        # 4.1855 only when the row can fire.
        if r[14] == SMART_ACTION_CAST and r[21] in (7, 16, 17, 18, 21) and forced_effects_any(spells, r[15]) and trace.fires(r):
            always += [(f, k, 0) for f, k in forced_effects_any(spells, r[15])]
    # the faction changes a reviewed creature port makes on a contact (local_creature_ports.inc), its port admitted
    admitted = set(json.loads((ROOT / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json').read_text()).get('creaturePorts', {}).get('admitted', ()))
    for entry, (port, template, why, *needed) in PORT_FACTION_ROUTES.items():
        if port not in admitted:
            continue
        if needed and not any(i in aimed and (entry in aimed[i] or not aimed[i]) for i in needed[0]):
            continue  # 4.1855 the route's item is not obtainable, or its use is not carried at the contact
        set_faction.setdefault(entry, set()).add(template)
    entries = []
    for q, starters, enders in catalog_entries(quests, npcs):
        def extend(role, entry):
            extra = sorted(set_faction.get(entry, ())) if entry else []
            return role + [t for t in extra if t not in role]
        entries.append((q, extend(starters, q.get('giverEntry')), extend(enders, q.get('turnInEntry'))))
    killable = {}

    def killable_for(race):
        if race not in killable:
            killable[race] = [e for e, n in npcs.items() if factions.attackable(n, 1 << (race - 1))]
        return killable[race]
    reached = reach_all(rep, entries, killable_for, reputation_only=False, quest_forced=quest_forced, always_forced=always)
    out = {}
    for i, (q, starters, enders) in enumerate(entries):
        combos = [c for c in rep.allowed(q.get('allowableRaces', 0), q.get('allowableClasses', 0)) if c in reached]
        if combos and not any(i in reached[c][1] for c in combos):
            names = []
            for role, entry in (('giver', q.get('giverEntry')), ('ender', q.get('turnInEntry'))):
                if entry in npcs:
                    names.append(f"{role} {entry} {npcs[entry].get('name', '')} (template {npcs[entry].get('faction', 0)})")
            out[q['id']] = 'contact: ' + ', '.join(names) + ' reacts unfriendly or worse to every allowed race / class, ' \
                           'and no forced reaction the realm carries changes that'
    return out


if __name__ == '__main__':
    from patch_quest_catalog import Factions, read_pack
    DBC = Path('Data/dbc')
    cat = ROOT / 'assets/local_realm/catalog'
    f = Factions(DBC)
    f.prepare_reputation(cat)
    items = read_pack(cat / 'items.pack')
    res = contact_blocked(read_pack(cat / 'quests.pack'), read_pack(cat / 'npcs.pack'), set(items), f)
    for q, r in sorted(res.items()):
        print(q, r)
    print(len(res))
