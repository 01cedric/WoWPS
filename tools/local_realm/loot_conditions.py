"""4.1859 loot conditions (AzerothCore 4e80596 ConditionMgr on loot sources).

LootTemplate::LoadAndCollectLootIds / ConditionMgr::addToLootTemplate attach the conditions rows of
CONDITION_SOURCE_TYPE_CREATURE_LOOT_TEMPLATE (1) ... REFERENCE_LOOT_TEMPLATE (10) to the (loot id, item) row; the row is
still rolled (LootStoreItem::Roll ignores them), and LootItem::AllowedForPlayer shows it only to a looter for whom
ConditionMgr::IsObjectMeetToConditions holds (the conditions of one ElseGroup all hold; any group holding is enough).

This module loads those rows from the pinned vendor_source_sql.tar.gz and answers, for the quest gate and the runtime
audit, whether a condition list can hold for some character on a quest's path. The rules, per ConditionTypes:
  - team (6), race (16), class (15), gender (20): a character can meet them; with a quest's allowable race mask the team /
    race must fit it;
  - quest rewarded (8), taken (9), complete (28), quest state (47): the named quest is a catalog quest (or the
    quest asking: a quest item's own quest is taken while its item drops); quest none (14) un-negated always holds (4.1978);
  - item (2), item equipped (3): the item is obtainable (the caller's set);
  - aura (1): a carried source gives the aura (the caller's set: item use auras, quest marker auras, spell_area auras);
  - active event (12): the event is one the realm's calendar runs (the caller's set);
  - skill (7), spell (25), level (27), reputation rank (5), map (22): reachable by a character;
  - near game object (30): an object an item's use places (the caller's set, 4.1861);
  - instance info 13 (INSTANCE_INFO_DATA): met only for PORTED_INSTANCE_DATA; anything else (world state 11, ...): not met.
A negated condition holds unless it names the character's only possibility (a negated team against a one-team quest).
The runtime evaluates the same rows per looter through LocalGameplay::gossipConditionHolds.
"""
from __future__ import annotations
import tarfile, tempfile
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
LOOT_SOURCES = {1: 'creature', 4: 'gameobject', 5: 'item', 8: 'pickpocketing', 10: 'reference', 11: 'skinning'}
ALLIANCE_RACES = 0x44D  # Human 1, Dwarf 3, Night Elf 4, Gnome 7, Draenei 11
HORDE_RACES = 0x2B2     # Orc 2, Undead 5, Tauren 6, Troll 8, Blood Elf 10
ALWAYS = {5, 7, 15, 16, 20, 22, 25, 27}
QUEST_STATES = {8, 9, 14, 28, 47}


def load(sources=(1, 10)):
    """(source type, loot id, item) -> [{elseGroup, type, negative, value1, value2, value3}] in table order."""
    from import_azerothcore import sql_rows
    with tempfile.TemporaryDirectory() as tmp, tarfile.open(HERE / 'vendor_source_sql.tar.gz') as tar:
        tar.extract('conditions.sql', tmp, filter='data')
        rows = list(sql_rows(Path(tmp) / 'conditions.sql', 'conditions'))
    out = defaultdict(list)
    for c in rows:
        st = c['sourcetypeorreferenceid']
        if st not in sources or c['conditiontarget'] not in (0,):
            if st in sources:  # a loot condition on another target (none in the pin): never met
                out[(st, c['sourcegroup'], c['sourceentry'])].append({'elseGroup': c['elsegroup'], 'type': 255, 'negative': 0,
                                                                     'value1': 0, 'value2': 0, 'value3': 0})
            continue
        out[(st, c['sourcegroup'], c['sourceentry'])].append({
            'elseGroup': c['elsegroup'], 'type': c['conditiontypeorreference'] if c['conditiontypeorreference'] > 0 else 255,
            'negative': c['negativecondition'], 'value1': c['conditionvalue1'] & 0xFFFFFFFF,
            'value2': c['conditionvalue2'] & 0xFFFFFFFF, 'value3': c['conditionvalue3'] & 0xFFFFFFFF})
    return dict(out)


# P15 the CONDITION_INSTANCE_INFO (13, INSTANCE_INFO_DATA = value3 0) rows (data index, value) a ported script sets in the instance, which the
# runtime evaluates through LocalGameplay::gossipConditionHolds case 13 (instanceDataValue): Scholomance's DATA_RAS_HUMAN 2 = 1, set as
# the Soulbound Keepsake's Boon of Life 17179 runs out on Ras Frostwhisper (patch_quest_catalog SCRIPTED_ITEM_RECORDS 17179, useEvent
# expireDataSet) - the Human Head of Ras Frostwhisper 13626's drop. The only (2, 1) row of the pin's loot conditions.
PORTED_INSTANCE_DATA = {(2, 1)}


def _met(c, quest_races, ctx):
    t, neg = c['type'], bool(c['negative'])
    if t == 6:
        team_races = ALLIANCE_RACES if c['value1'] == 469 else HORDE_RACES if c['value1'] == 67 else 0
        allowed = quest_races or 0x7FF
        races = allowed & ~team_races if neg else allowed & team_races
        return bool(races)
    if t == 16:
        allowed = quest_races or 0x7FF
        return bool(allowed & ~c['value1'] if neg else allowed & c['value1'])
    # 4.1978 CONDITION_QUEST_NONE (14, ConditionMgr.cpp:201-208: GetQuestStatus == QUEST_STATUS_NONE): a
    # quest neither taken nor rewarded is every character's state before it - whether or not the catalog carries the quest
    # (the Sealed Chest 51315's "has not completed Personal Property 24914", the quest its own drop starts).
    if t == 14 and not neg:
        return True
    if neg:
        return True  # an unmet state is reachable (quest not taken, aura not held, item not carried, ...)
    if t in ALWAYS:
        return True
    if t in QUEST_STATES:
        return c['value1'] in ctx.get('quests', ()) or c['value1'] == ctx.get('quest')
    if t in (2, 3):
        return c['value1'] in ctx.get('items', ())
    if t == 1:
        return c['value1'] in ctx.get('auras', ())
    if t == 12:
        return c['value1'] in ctx.get('events', ())
    if t == 13:
        return c['value3'] == 0 and (c['value1'], c['value2']) in PORTED_INSTANCE_DATA
    if t == 30:
        # 4.1861 near game object: an object of that entry the realm places by an item's use (the caller's set) - the runtime
        # searches its summoned objects (LocalGameplay::gossipConditionHolds case 30)
        return c['value1'] in ctx.get('objects', ())
    return False


def satisfiable(conds, quest_races=0, **ctx):
    """ConditionMgr::IsObjectMeetToConditions for some character on the path: one ElseGroup whose conditions all can hold."""
    if not conds:
        return True
    groups = defaultdict(list)
    for c in conds:
        groups[c['elseGroup']].append(c)
    return any(all(_met(c, quest_races, ctx) for c in g) for g in groups.values())


def carried_auras(include: Path = HERE.parent.parent / 'include/game'):
    """The auras a character can come to hold through a carried source the gate can name: an item's on-use spell
    (local_item_use_spells_generated.inc) and a spell_area aura (local_area_auras_generated.inc)."""
    import re
    out = set()
    p = include / 'local_item_use_spells_generated.inc'
    if p.exists():
        out |= {int(m.group(1)) for m in re.finditer(r'^\{\d+u,(\d+)u', p.read_text(), re.M)}
    p = include / 'local_area_auras_generated.inc'
    if p.exists():
        out |= {int(m.group(1)) for m in re.finditer(r'^\{(\d+)u', p.read_text(), re.M)}
    # the worn marker auras the runtime reads from equipment (local_npc_gossip.inc kLocalWornMarkerAuras {spell, item, set, n})
    p = include / 'local_npc_gossip.inc'
    if p.exists():
        m = re.search(r'kLocalWornMarkerAuras\[\]=\{(.*?)\};', p.read_text())
        if m:
            out |= {int(x.group(1)) for x in re.finditer(r'\{(\d+),', m.group(1))}
    # the quest marker auras an item's use holds (local_item_use_spells.hpp kLocalQuestMarkerItemAuras)
    p = include / 'local_item_use_spells.hpp'
    if p.exists():
        m = re.search(r'kLocalQuestMarkerItemAuras\[\] = \{(.*?)\};', p.read_text())
        if m:
            out |= {int(x) for x in re.findall(r'(\d+)u', m.group(1))}
    return out


def summoned_objects(root: Path = HERE.parent.parent):
    """4.1861 the objects an item's use places in the realm (items.pack useEvent / useTarget objectEntry): what a
    CONDITION_NEAR_GAMEOBJECT on loot can rest on (the Ectoplasmic Distiller 181057 of item 21946)."""
    from patch_quest_catalog import read_pack
    pack = root / 'assets/local_realm/catalog/items.pack'
    if not pack.exists():
        return set()
    out = set()
    for rec in read_pack(pack).values():
        if not isinstance(rec, dict):
            continue
        for k in ('useEvent', 'useTarget'):
            u = rec.get(k)
            if isinstance(u, dict) and u.get('objectEntry'):
                out.add(u['objectEntry'])
    return out


def calendar_events(root: Path = HERE.parent.parent):
    """The game events the realm's calendar runs: the reviewed content's enabled worldEvents (0x70000000 | game_event id,
    LocalGameplay::setActiveWorldEvents strips the bit) and its forcedEvents."""
    import json
    data = json.loads((root / 'assets/local_realm/reviewed_original_content.json').read_text())
    out = {e['id'] - 0x70000000 if e['id'] >= 0x70000000 else e['id'] for e in data.get('worldEvents', ()) if e.get('enabled', True)}
    for e in data.get('forcedEvents', ()):
        out.add(e if isinstance(e, int) else e.get('id', 0))
    return out
