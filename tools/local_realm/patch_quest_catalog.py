#!/usr/bin/env python3
"""Add the ordinary original quests the base import left out (2.69).

import_world_catalog.py keeps a quest only when its kill targets carry a
faction from two hand-written lists and its collected items drop directly
from such a creature; it also refuses exclusive groups, negative previous
quests and quest source items. The runtime has since gained what those rules
stood in for:

- LocalGameplay::npcDisposition resolves attackability from the client's
  FactionTemplate.dbc against the player race's template (ChrRaces.dbc), a
  neutral creature included unless it is a quest contact;
- import_quest_chains.py compiles the admission rules of PlayerQuest.cpp
  (previous / next / exclusive groups / breadcrumbs / conditions) into gates
  that replace the scalar prerequisite;
- 2.69: a quest source item (quest_template.StartItem,
  quest_template_addon.ProvidedItemCount) is given at acceptance
  (Player::CanAddQuest / GiveQuestSourceItem), taken back on abandonment
  (TakeQuestSourceItem) and the ItemDrop items are destroyed with the reward
  (Player::RewardQuest).

This tool adds every quest whose starter and ender are spawned catalog
creatures and whose objectives the runtime represents faithfully:

- no PvP kills or reward spell (4.1056: a timer, title, talents, honor and arena points are
  carried by local_quest_extra_rewards.hpp);
- no special flag but the auto-accept bit (4) (repeatable, event and
  exploration quests stay out; patch_event_quests.py adds credited events);
  2.94: an event quest an installed SmartAI row credits
  (CALL_AREAEXPLOREDOREVENTHAPPENS / CALL_GROUPEVENTHAPPENS) is admitted
  with its event objective;
- no source spell, required skill or reward mail; no extra item objectives
  (5, 6); no money payment;
- kill targets: spawned catalog creatures one of the quest's races may attack
  (the runtime disposition rule above), or (2.70) catalog creatures an
  installed SmartAI row credits (SMART_ACTION_CALL_KILLEDMONSTER);
- 2.94: a collected item may also be the reward of another catalog quest
  one of the quest's races may take (least fixpoint from the base quests);
- collected items: dropped (creature_loot_template, references followed,
  loot mode 1) by such creatures; the item joins their catalog loot, which
  the runtime drops whole (ordinary items give way, at most eight per
  creature);
- at most four objectives; a quest without any is a talk to its ender;
- items and rewards are catalog items;
- the previous quest (positive or negative) is in the catalog or added.

The starter and ender become quest givers and gain the quest in
contacts.pack; the manifest fingerprint is refreshed. The added records
carry 'expanded': a second run recomputes them and writes the same packs.
import_quest_chains.py must run afterwards (it gates every quest).
"""
from __future__ import annotations
import argparse, json, os, re, struct, tarfile, tempfile
from collections import Counter, defaultdict
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows, clean  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest  # noqa: E402
from patch_trigger_catalog import read_spawns  # noqa: E402
from patch_phase_catalog import player_phase_aura  # noqa: E402  4.1451


def phase_of_place(mask):
    """4.1462 a spell focus's or send-event place's phase (WorldObject::InSamePhase with the caster): {} for the baseline
    phase, else its phaseMask - the runtime's focus check takes the place only for a character sharing a bit with it."""
    mask &= 0xffffffff
    return {} if mask == 1 else {'phaseMask': mask}

WORLD_TABLES = ('quest_template', 'quest_template_addon', 'creature_queststarter', 'creature_questender',
                'creature_template', 'creature_loot_template', 'item_template',
                'creature', 'game_event_creature', 'instance_template')  # 2.95: the refusal detail
SCRIPT_TABLES = ('reference_loot_template', 'gameobject', 'gameobject_template', 'gameobject_template_addon',
                 'gameobject_loot_template', 'game_event_gameobject', 'pool_gameobject',
                 'gameobject_queststarter', 'gameobject_questender', 'smart_scripts', 'game_event',
                 'game_event_creature_quest', 'game_event_gameobject_quest')  # 3.32: event quest starters
CONDITION_ARCHIVE = 'vendor_source_sql.tar.gz'  # 2.86: conditions (spell targets)
# 2.71: catalog quest chests - object ids carry this bit above the spawn guid.
QUEST_OBJECT_ID_BIT = 0x40000000
QOBJECT_MAGIC = b'WPQOBJ1\0'
GO_FLAG_INTERACT_COND, GO_FLAG_NODESPAWN = 0x4, 0x20
# 4.1117 GO_FLAG_LOCKED: the client shows the chest locked and opens it through its Lock.dbc row
# (Spell::EffectOpenLock - the open type, skill or key the lock check above already demands).
GO_FLAG_LOCKED = 0x2
# 2.72: areatrigger_involvedrelation at the pin (the exploration quests).
AREATRIGGER_SOURCE = HERE / 'areatrigger_quest_source.sql'
AREATRIGGER_SHA256 = '60e9fb100d574e3f067e016d3db5141df60f9e71c6d951c48dea4e4e3054a31d'
QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT = 2
# 2.74: the professions the runtime models (local_services.cpp
# localBuiltinProfessions); a quest may ask for one (SatisfyQuestSkill).
PROFESSION_SKILLS = {129, 164, 165, 171, 182, 185, 186, 197, 202, 333, 356, 393, 755, 773}
# QUEST_SPECIAL_FLAGS_AUTO_ACCEPT (4); 2.70: QUEST_SPECIAL_FLAGS_REPEATABLE (1)
# without QUEST_FLAGS_DAILY (0x1000) / QUEST_FLAGS_WEEKLY (0x8000).
# 3.35: QUEST_SPECIAL_FLAGS_NO_REP_SPILLOVER (64) - the reputation reward
# spills to no other faction (ReputationMgr::ModifyReputation's noSpillOver).
QUEST_SPECIAL_FLAGS_NO_REP_SPILLOVER = 64
# 3.40: QUEST_SPECIAL_FLAGS_CAST (32) changes nothing the reference does:
# ObjectMgr::LoadQuests sets KILL | CAST | SPEAKTO on every quest with a
# RequiredNpcOrGo (a kill, a spell's credit and a talk all count, as the
# catalog's objectives do), and without one Player::KillCreditGO has nothing
# to credit.
QUEST_SPECIAL_FLAGS_CAST = 32
QUEST_SPECIAL_FLAGS_MONTHLY = 16  # 4.1726 the realm resets monthly quests (resetKind 3)
ALLOWED_SPECIAL_FLAGS = 4 | 1 | QUEST_SPECIAL_FLAGS_NO_REP_SPILLOVER | QUEST_SPECIAL_FLAGS_CAST | QUEST_SPECIAL_FLAGS_MONTHLY
# 3.08 ObjectMgr::LoadQuests: a SpecialFlags bit beyond QUEST_SPECIAL_FLAGS_DB_ALLOWED
# (REPEATABLE .. NO_LOREMASTER_COUNT) is an internal flag the server computes
# itself (DELIVER 0x80, SPEAKTO 0x100, ...): it is logged and masked away.
QUEST_SPECIAL_FLAGS_DB_ALLOWED = 0x7f
QUEST_FLAGS_DAILY, QUEST_FLAGS_WEEKLY = 0x1000, 0x8000
QUEST_FLAGS_DAILY_OR_WEEKLY = QUEST_FLAGS_DAILY | QUEST_FLAGS_WEEKLY
# 2.85: the quests of daily pools (pool_quest, pinned in quest_pool_source_sql.tar.gz).
QUEST_POOL_ARCHIVE = Path(__file__).resolve().parent / 'quest_pool_source_sql.tar.gz'
QUEST_POOL_SHA256 = '11b221ebecf30ea7d0f375663891bb74192ca64d6f1906dce4da423bbd9150bd'


def _object_pool_limits():
    """4.1340 pool id -> how many members PoolMgr keeps spawned at once (pool_template.max_limit; 0 is every
    member), 1 for a pool under a mother pool (pool_pool: the mother decides, not modelled)."""
    with tempfile.TemporaryDirectory() as directory:
        with tarfile.open(Path(__file__).resolve().parent / 'world_script_source_sql.tar.gz') as tar:
            for table in ('pool_template', 'pool_pool'):
                tar.extract(table + '.sql', directory, filter='data')
        limits = {r['entry']: r['max_limit'] for r in sql_rows(Path(directory) / 'pool_template.sql', 'pool_template')}
        children = {r['pool_id'] for r in sql_rows(Path(directory) / 'pool_pool.sql', 'pool_pool')}
    return defaultdict(lambda: 1, {pool: (1 if pool in children else (limit if limit > 0 else 1 << 30)) for pool, limit in limits.items()})


def _pooled_quests():
    """quest -> (pool id, max_limit, sorted member quests) of the quest pools
    (pool_quest; pool_template in the world script archive). 2.87: a pool
    under a mother pool is not modelled (None)."""
    import hashlib
    data = QUEST_POOL_ARCHIVE.read_bytes()
    if hashlib.sha256(data).hexdigest() != QUEST_POOL_SHA256:
        raise ValueError('Unexpected quest pool archive')
    with tempfile.TemporaryDirectory() as directory:
        with tarfile.open(QUEST_POOL_ARCHIVE) as tar:
            tar.extract('pool_quest.sql', directory, filter='data')
        with tarfile.open(Path(__file__).resolve().parent / 'world_script_source_sql.tar.gz') as tar:
            for table in ('pool_template', 'pool_pool'):
                tar.extract(table + '.sql', directory, filter='data')
        rows = list(sql_rows(Path(directory) / 'pool_quest.sql', 'pool_quest'))
        limits = {r['entry']: r['max_limit'] for r in sql_rows(Path(directory) / 'pool_template.sql', 'pool_template')}
        children = {r['pool_id'] for r in sql_rows(Path(directory) / 'pool_pool.sql', 'pool_pool')}
    members = defaultdict(list)
    for r in rows:
        members[r['pool_entry']].append(r['entry'])
    out = {}
    for r in rows:
        pool = r['pool_entry']
        limit = limits.get(pool, 0)
        out[r['entry']] = None if pool in children or not 0 < limit < len(members[pool]) or len(members[pool]) > 32 else \
            (pool, limit, sorted(members[pool]))
    return out
MAX_LOOT_ITEMS = 18  # 4.1569 LootMgr.h MAX_NR_LOOT_ITEMS: the ordinary stacks a loot holds
MAX_QUEST_LOOT = 32  # 4.1569 LootMgr.h MAX_NR_QUEST_ITEMS: the quest stacks, counted apart
MAX_LOOT = MAX_LOOT_ITEMS + MAX_QUEST_LOOT  # 4.1569 (was 16, 4.1096) the whole fixed list; kLocalMaxNpcLootStacks
# 4.1565 Quest::GetQuestObjectives' capacity: QUEST_OBJECTIVES_COUNT (4) creatures/objects, QUEST_ITEM_OBJECTIVES_COUNT (6)
# items and the explore event (was 4: the runtime's old progress cap, kLocalMaxQuestObjectives).
MAX_OBJECTIVES = 11
BIND_QUEST_ITEM = 4
QUEST_SPECIAL_FLAGS_REPEATABLE = 1


def dbc_rows(path: Path):
    """id -> row of u32 fields (WDBC)."""
    data = path.read_bytes()
    magic, records, fields, size, _ = struct.unpack_from('<4s4I', data, 0)
    if magic != b'WDBC' or size != fields * 4:
        raise ValueError(f'{path}: unsupported DBC')
    out = {}
    for i in range(records):
        row = struct.unpack_from('<%dI' % fields, data, 20 + i * size)
        out[row[0]] = row
    return out


class Factions:
    """FactionTemplate relations as LocalGameplay::npcDisposition reads them."""

    def __init__(self, dbc: Path):
        self.dbc = dbc
        self.templates = dbc_rows(dbc / 'FactionTemplate.dbc')
        self.spells = dbc_rows(dbc / 'Spell.dbc')  # 2.74: the reward spells' LEARN_SPELL effects
        self.locks = lock_rows(dbc)  # 2.71: the client lock table travels with the DBC tables
        self.explore = exploration_triggers(dbc)  # 2.72: AreaTrigger.dbc of the exploration quests
        # 2.73: the world events the reviewed content schedules (holiday objects).
        from patch_event_spawn_catalog import scheduled_events
        SCHEDULED_EVENTS.clear()
        SCHEDULED_EVENTS.update(scheduled_events(HERE.parent.parent / 'assets/local_realm/reviewed_original_content.json'))
        # 2.84: the spells a script handles (spell_script_names, any rank;
        # spell_scripts): their dummy effects do something.
        self.scripted_spells = set()
        self.spell_script_rows, self.named_spells = defaultdict(list), set()  # 4.1196 spell_scripts by spell; SpellScript owners
        with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'spell_script_source_sql.tar.gz') as tar:
            for table, column in (('spell_script_names', 'spell_id'), ('spell_scripts', 'id')):
                tar.extract(table + '.sql', directory, filter='data')
                rows = list(sql_rows(Path(directory) / (table + '.sql'), table))
                if table == 'spell_script_names':  # 4.1900 a say-only script leaves its spell unscripted here
                    rows = [r for r in rows if r['scriptname'] not in SAY_ONLY_SPELL_SCRIPTS]
                self.scripted_spells |= {abs(r[column]) for r in rows}
                if table == 'spell_scripts':
                    for r in rows:
                        self.spell_script_rows[r['id']].append(r)
                else:
                    self.named_spells |= {abs(r[column]) for r in rows}
        races = dbc_rows(dbc / 'ChrRaces.dbc')
        self.race_templates = {race: row[2] for race, row in races.items() if 1 <= race <= 11}

    def learned_spells(self, spell):
        """2.74: the spells a reward spell teaches when every effect it has is
        SPELL_EFFECT_LEARN_SPELL (36; EffectTriggerSpell), else None."""
        row = self.spells.get(spell)
        if row is None:
            return None
        effects = [(row[71 + k], row[116 + k]) for k in range(3) if row[71 + k]]
        if not effects or any(e != 36 or not t for e, t in effects):
            return None
        return [t for _, t in effects]

    def riding_reward(self, spell):
        """4.1211 the class mount quests' reward (Summon Charger 23215, Summon Deathcharger 52382): LEARN_SPELL
        effects and a SKILL_STEP (44) of riding (762). A learned riding rank (a spell of SKILL 118 of riding and
        dummies alone: Journeyman Riding 33391) and the step raise the riding skill to step * 75
        (Spell::EffectSkill / EffectSkillStep, the local model's one riding value); the rest are taught.
        ([learned], riding) or None."""
        row = self.spells.get(spell)
        if row is None:
            return None
        learn, riding, step = [], 0, False
        for k in range(3):
            effect, trigger = row[71 + k], row[116 + k]
            if not effect:
                continue
            if effect == 44 and row[110 + k] == 762:
                riding, step = max(riding, (struct.unpack('<i', struct.pack('<I', row[80 + k]))[0] + 1) * 75), True
                continue
            if effect != 36 or not trigger:
                return None
            child = self.spells.get(trigger)
            if child is None:
                return None
            child_effects = [(child[71 + j], child[110 + j], child[80 + j]) for j in range(3) if child[71 + j]]
            if child_effects and all(e in (3, 118) for e, _, _ in child_effects) and \
                    any(e == 118 and m == 762 for e, m, _ in child_effects) and all(m == 762 for e, m, _ in child_effects if e == 118):
                riding = max(riding, max((struct.unpack('<i', struct.pack('<I', b))[0] + 1) * 75 for e, _, b in child_effects if e == 118))
            else:
                learn.append(trigger)
        if not step or riding not in (75, 150, 225, 300) or not learn:
            return None
        return learn, riding

    def specialization_reward(self, spell):
        """4.1120 (learned, [unlearned]) of a reward spell whose effects are one LEARN_SPELL (36) and
        UNLEARN_SPECIALIZATION (133) of SPELL_EFFECT_TRADE_SKILL (47) spells, else None."""
        row = self.spells.get(spell)
        if row is None:
            return None
        learn, unlearn = [], []
        for k in range(3):
            effect, trigger = row[71 + k], row[116 + k]
            if not effect:
                continue
            child = self.spells.get(trigger) if trigger else None
            if child is None or child[71] != 47 or child[72] or child[73]:
                return None
            if effect == 36:
                learn.append(trigger)
            elif effect == 133:
                unlearn.append(trigger)
            else:
                return None
        return (learn[0], unlearn) if len(learn) == 1 else None

    def crafted_items(self, include: Path, recipes=()):
        """2.85: item -> recipe spells a trainer teaches (trainer_spell) that
        create it (SPELL_EFFECT_CREATE_ITEM 24) in a profession
        (SkillLineAbility.dbc), with every reagent (Spell.dbc Reagent[8]).
        4.1171 and the spells `recipes` names (a recipe item a merchant sells teaches them)."""
        taught = set()
        path = include / 'local_trainer_spells_generated.inc'
        if path.exists():
            taught = {int(line.strip().rstrip(',')) for line in path.read_text().splitlines()
                      if line.strip() and line.strip()[0].isdigit()}
        professions = {row[2] for row in dbc_rows(self.dbc / 'SkillLineAbility.dbc').values() if row[1] in PROFESSION_SKILLS}
        spell_loot = defaultdict(list)  # 4.1422 spell -> the direct items of its spell_loot_template
        path = include / 'local_spell_loot_generated.inc'
        if path.exists():
            for line in path.read_text().splitlines():
                if line.startswith('{'):
                    fields = [int(v.strip().rstrip('uf').split('.')[0] or 0) for v in line.strip('{},').split(',')[:2]]
                    if fields[0] < 0x80000000 and fields[1]:
                        spell_loot[fields[0]].append(fields[1])
        out = defaultdict(list)
        for spell in sorted((taught | set(recipes)) & professions):
            row = self.spells.get(spell)
            if row is None:
                continue
            reagents = [(row[52 + k], row[60 + k]) for k in range(8) if 0 < row[52 + k] < 0x80000000 and 0 < row[60 + k] < 0x80000000]
            for k in range(3):
                if row[71 + k] == 24 and row[107 + k]:
                    out[row[107 + k]].append((spell, reagents))
            # 4.1422 CREATE_ITEM_2 (157) with an item: the item, or for a loot-crafting spell (SpellInfo::IsLootCrafting: a
            # TotemCategory) the items of its spell_loot_template the placeholder is replaced by (the Darkmoon cards).
            if row[71] == 157 and row[107]:
                for item in (spell_loot.get(spell, ()) if row[222] else (row[107],)):
                    out[item].append((spell, reagents))
        return out

    def prepare_reputation(self, catalog: Path):
        """4.1852 the standing each race / class reaches with the catalog's quests and kills (reputation_reach.py),
        read before the run from the catalog the previous run wrote (a second run settles it)."""
        from reputation_reach import Reputation, catalog_entries, reach_all
        self.reputation = Reputation(self.dbc, self.templates, self.race_templates)
        quests, npcs = read_pack(catalog / 'quests.pack'), read_pack(catalog / 'npcs.pack')
        self.reached = reach_all(self.reputation, catalog_entries(quests, npcs),
                                 lambda race: [e for e, n in npcs.items() if self.attackable(n, 1 << (race - 1))])
        self._friendly = {}

    def friendly(self, npc, races):
        """2.85: whether a player of one of `races` (0: all) may deal with the creature.
        4.1852 Player::GetNPCIfCanInteractWith: the creature's reaction (Unit::GetFactionReactionTo) above
        REP_UNFRIENDLY - for a faction with reputation the character's rank (the standing reputation_reach.py finds
        reachable with the catalog), for the others the template relations; the character's own relation to the
        creature no longer counts (before: neither side hostile)."""
        rep = getattr(self, 'reputation', None)
        if rep is None:
            for race, template in self.race_templates.items():
                if races and not races & (1 << (race - 1)):
                    continue
                forward = self.relation(npc.get('faction', 0), template)
                if forward is None:
                    continue
                if forward <= 0 and (self.relation(template, npc.get('faction', 0)) or 0) <= 0:
                    return True
            return False
        key = (npc.get('faction', 0), races)
        if key not in self._friendly:
            self._friendly[key] = any(
                self.relation(npc.get('faction', 0), self.race_templates[race]) is not None and
                rep.interacts(npc.get('faction', 0), race, cls, *self.reached[(race, cls)][0::2])
                for race, cls in rep.allowed(races, 0) if (race, cls) in self.reached)
        return self._friendly[key]

    def inert_reward_spell(self, spell):
        """2.84: a reward spell whose every effect is SPELL_EFFECT_DUMMY (3)
        on its caster (TARGET_UNIT_CASTER) and that no script handles: the
        reference casts it for its visual only (the Lunar Festival elders'
        Force Self - Bow, the cosmetic casts). The realm plays no visual."""
        row = self.spells.get(spell)
        if spell in PRESENTATION_REWARD_SPELLS and row is not None:
            return True
        if row is None or spell in self.scripted_spells:
            return False
        effects = [(row[71 + k], row[86 + k], row[89 + k]) for k in range(3) if row[71 + k]]
        return bool(effects) and all(e == 3 and a == 1 and b in (0, 1) for e, a, b in effects)

    def relation(self, a, b):
        A, B = self.templates.get(a), self.templates.get(b)
        if A is None or B is None:
            return None
        if a == b:
            return -1
        if B[1]:
            if B[1] in A[6:10]:
                return 1
            if B[1] in A[10:14]:
                return -1
        if A[5] & B[3]:
            return 1
        if (A[4] & B[3]) or (A[3] & B[4]):
            return -1
        return 0

    def attackable(self, npc, races):
        """Whether a player of one of `races` (a race mask, 0: all) may attack the creature."""
        for race, template in self.race_templates.items():
            if races and not races & (1 << (race - 1)):
                continue
            forward = self.relation(npc.get('faction', 0), template)
            if forward is None:
                if npc.get('hostile') and not npc.get('questGiver'):
                    return True
                continue
            if forward > 0:
                return True
            if forward < 0 or self.relation(template, npc.get('faction', 0)) < 0:
                continue
            if not npc.get('questGiver'):
                return True
        return False


def load_tables(world: Path, scripts: Path):
    tables = {}
    with tempfile.TemporaryDirectory() as directory:
        for archive, names in ((world, WORLD_TABLES), (scripts, SCRIPT_TABLES)):
            with tarfile.open(archive) as tar:
                for table in names:
                    tar.extract(table + '.sql', directory, filter='data')
                    tables[table] = list(sql_rows(Path(directory) / (table + '.sql'), table))
        with tarfile.open(HERE / CONDITION_ARCHIVE) as tar:
            tar.extract('conditions.sql', directory, filter='data')
            tables['conditions'] = list(sql_rows(Path(directory) / 'conditions.sql', 'conditions'))
    return tables


_LOOT_CONDITION_CTX = {}


def prime_loot_condition_items(include: Path, tables, factions):
    """4.1859 the items installed SmartAI rows hand out (ADD_ITEM, a cast of a create-item spell) a loot condition's item
    can rest on (the Vitreous Focuser 13370 Alchemist Arbington's gossip cast 17529 makes); main() and the rerun test."""
    _LOOT_CONDITION_CTX.clear()
    _LOOT_CONDITION_CTX['extra_items'] = set(smart_created_items(
        include, factions.spells, summoned_goober_creates(include, tables, factions.spells,
                                                          factions.scripted_spells | factions.named_spells)))


def loot_condition_context(tables):
    """4.1859 what a loot condition can rest on for some character (loot_conditions.satisfiable): the catalog's quests and
    the quests that collect the item, the items the world gives without a condition, the carried auras, the calendar."""
    if 'ctx' in _LOOT_CONDITION_CTX:
        return _LOOT_CONDITION_CTX['ctx']
    import loot_conditions
    catalog = HERE.parent.parent / 'assets/local_realm/catalog'
    quest_records = read_pack(catalog / 'quests.pack')
    quests = set(quest_records)
    item_quests = defaultdict(set)
    items = set()
    # the items the catalog's quests hand out (start item, source items, rewards, reward letters)
    for q in quest_records.values():
        if (q.get('startItem') or {}).get('itemId'):
            items.add(q['startItem']['itemId'])
        if q.get('rewardItem'):
            items.add(q['rewardItem'])
        for k in ('rewardChoices', 'additionalRewards', 'sourceItems'):
            for r in q.get(k) or ():
                for x in (r if isinstance(r, list) else [r]):
                    if isinstance(x, dict) and x.get('itemId'):
                        items.add(x['itemId'])
    for q in tables['quest_template']:
        for k in range(1, 7):
            if q.get(f'requireditemid{k}', 0) > 0:
                item_quests[q[f'requireditemid{k}']].add(q['id'])
        for k in ('rewarditem1', 'rewarditem2', 'rewarditem3', 'rewarditem4', 'startitem', 'itemdrop1', 'itemdrop2', 'itemdrop3', 'itemdrop4',
                  'rewardchoiceitemid1', 'rewardchoiceitemid2', 'rewardchoiceitemid3', 'rewardchoiceitemid4',
                  'rewardchoiceitemid5', 'rewardchoiceitemid6'):
            if q.get(k, 0) > 0 and q['id'] in quests:
                items.add(q[k])
    conds = loot_conditions.load((1, 10))
    for r in tables['creature_loot_template']:
        if r['item'] > 0 and not r['reference'] and (1, r['entry'], r['item']) not in conds:
            items.add(r['item'])
    items |= set(vendor_sources(HERE.parent.parent / 'include/game/local_vendor_stock_generated.inc'))
    items |= _LOOT_CONDITION_CTX.get('extra_items', set())
    items |= port_items()  # 4.1861 the items admitted creature ports hand out (npcs_riverbreeze_and_silversky's Cenarion Beacon 11511)
    _LOOT_CONDITION_CTX['ctx'] = ctx = {'conds': conds, 'quests': quests, 'item_quests': item_quests, 'items': items,
                                        'auras': loot_conditions.carried_auras(), 'events': loot_conditions.calendar_events(),
                                        'objects': loot_conditions.summoned_objects()}
    return ctx


def loot_condition_met(ctx, source, loot_id, item):
    """4.1859 a conditioned loot row counts as a source only when its condition list can hold for some character
    (LootItem::AllowedForPlayer); an unconditioned row always."""
    import loot_conditions
    conds = ctx['conds'].get((source, loot_id, item))
    if not conds:
        return True
    return loot_conditions.satisfiable(conds, quests=ctx['quests'] | ctx['item_quests'].get(item, set()), items=ctx['items'],
                                       auras=ctx['auras'], events=ctx['events'], objects=ctx['objects'])


# 4.1975 the loot modes a ported boss sets on itself (Creature::SetLootMode / AddLootMode; the runtime's
# LocalCreatureAI::lootMode, which LootTemplate::Process reads through creatureAILootMode): every mode it can reach, by entry.
# A difficulty template (Creature::InitEntry's difficulty_entry_1-3) rolls its own table with the same creature's mode.
# Each entry names the AzerothCore line and the port struct whose lootMode() carries it (checked in the includes every run).
PORT_LOOT_MODES = {
    36853: (1 | 2, 'boss_sindragosa.cpp:1156 SetLootMode(3)', 'PortSindragosa'),
    33293: (1 | 2, 'boss_xt002.cpp:405 AddLootMode(LOOT_MODE_HARD_MODE_1)', 'PortXt002'),
    33113: (1 | 2 | 4 | 8 | 16, 'boss_flame_leviathan.cpp:506 AddLootMode(1 << _towersCount)', 'PortFlameLeviathan'),
    28860: (1 | 2 | 4 | 8, 'boss_sartharion.cpp:379 AddLootMode(1 << dragonsCount)', 'PortSartharion'),
    33271: (1 | 2, 'boss_general_vezax.cpp:160 SetLootMode(3)', 'PortVezax'),
    # boss_yoggsaron.cpp:1170 SetLootMode(31) and its SpellHit's AddLootMode(32) (:1324-1325, In the Maws of the Old God 64184,
    # the Shattered Fragments of Val'anyr's spell: PortYoggSaron::mawLoot) - the Reforged Hammer of Ancient Kings 45897 (13629).
    33288: (1 | 2 | 4 | 8 | 16 | 32, 'boss_yoggsaron.cpp:1170 SetLootMode(31), :1325 AddLootMode(32)', 'PortYoggSaron'),
}

# P15 instance_shattered_halls.cpp:69-71 OnCreatureCreate: the Shattered Hand Executioner (17301, heroic 20585) created while the
# rescue timer is above 25 min - at the instance's start always - gets AddLootMode(2): the Unused Axe of the Executioner 31716
# (Trial of the Naaru: Mercy 10884). The runtime's instanceScriptLootMode carries it with the timer (:96-108, :137-152).
INSTANCE_SCRIPT_LOOT_MODES = {17301: (1 | 2, 'instance_shattered_halls.cpp:69-71 AddLootMode(2)', 'kShatteredExecutioner')}


def port_loot_modes(tables):
    """loot id -> the loot mode mask its creature can reach (PORT_LOOT_MODES, only where the port struct carries lootMode())."""
    include = HERE.parent.parent / 'include/game'
    text = '\n'.join(f.read_text(errors='replace') for f in sorted(include.glob('local_boss_ports*.inc')))
    templates = {r['entry']: r for r in tables['creature_template']}
    out = {}
    for entry, (mask, _cite, port) in PORT_LOOT_MODES.items():
        body = text.split('struct ' + port + ' ', 1)
        if len(body) < 2 or 'lootMode() override' not in body[1].split('\nstruct ', 1)[0]:
            continue
        t = templates.get(entry)
        for e in ([entry] + [t.get(c, 0) for c in ('difficulty_entry_1', 'difficulty_entry_2', 'difficulty_entry_3')] if t else []):
            if e and templates.get(e, {}).get('lootid'):
                out[templates[e]['lootid']] = out.get(templates[e]['lootid'], 1) | mask
    # P15 and the loot modes a ported instance script adds (Impl::instanceScriptLootMode, local_instance_ports.inc), only while the
    # runtime carries it.
    instance_path = include / 'local_instance_ports.inc'
    instance_text = instance_path.read_text(errors='replace') if instance_path.exists() else ''
    for entry, (mask, _cite, marker) in INSTANCE_SCRIPT_LOOT_MODES.items():
        if marker not in instance_text:
            continue
        t = templates.get(entry)
        for e in ([entry] + [t.get(c, 0) for c in ('difficulty_entry_1', 'difficulty_entry_2', 'difficulty_entry_3')] if t else []):
            if e and templates.get(e, {}).get('lootid'):
                out[templates[e]['lootid']] = out.get(templates[e]['lootid'], 1) | mask
    return out


def loot_items(tables, modes=None):
    """creature_loot_template id -> items (references followed, loot mode 1 or the port's reachable modes (4.1975);
    4.1859 a conditioned row only when its conditions can hold for some character)."""
    modes = modes or {}
    ctx = loot_condition_context(tables)
    direct, reference = defaultdict(list), defaultdict(list)
    for r in tables['creature_loot_template']:
        direct[r['entry']].append(r)
    for r in tables['reference_loot_template']:
        reference[r['entry']].append(r)
    out = {}

    def walk(rows, depth, into, mask=1):
        for r in rows:
            if r['reference']:
                if depth < 4 and r['lootmode'] & mask:
                    walk(reference[r['reference']], depth + 1, into, mask)
            elif r['item'] > 0 and r['lootmode'] & mask and \
                    loot_condition_met(ctx, 10 if depth else 1, r['entry'], r['item']):
                into.add(r['item'])
    for loot_id, rows in direct.items():
        items = set()
        walk(rows, 0, items, modes.get(loot_id, 1))
        out[loot_id] = items
    return out


# 4.1097 the entries the runtime credits from ported C++ (Player::KilledMonsterCredit):
# BattlegroundAV::EventPlayerAssaultsPoint's tower and graveyard markers and
# HandleKillUnit's mine marker (local_alterac_valley_runtime.inc, Alterac banners).
# 4.1239 the GameObjectScripts src/game/local_gameplay.cpp ports (the goober's use runs them): go_arcane_prison.
# 4.1331 and go_bristlelimb_cage (a GAMEOBJECT_TYPE_DOOR the use opens: its lock is data1).
PORTED_GO_SCRIPTS = {'go_arcane_prison', 'go_bristlelimb_cage', 'go_tadpole_cage', 'go_warmaul_prison',
                     'go_resonite_cask', 'go_gilded_brazier',  # 4.1444
                     'go_sacred_fire_of_life', 'go_dragonflayer_cage',  # 4.1545
                     'go_scourge_enclosure',  # 4.1636 (Our Only Hope!: the Gymer Lock Dummy's credit)
                     'go_ethereum_prison', 'go_ethereum_stasis',  # 4.1642 (doors with a key lock: their use summons a random prisoner)
                     'go_southfury_moonstone'}  # 4.1739 (Chasing the Moonstone: the stone's use summons Rizzle Sprysprocket)
# 4.1431 goober scripts whose work is presentation only: GameObject::Use goes on as for an unscripted goober (KillCreditGO).
# go_beacon's OnStateChanged walks the Stoneschye Whelps within 40 yd to the beacon and home again (not kept);
# go_duskwither_spire_power_source's OnGossipHello despawns the invisible bunny beside it and returns false.
PRESENTATION_GO_SCRIPTS = {'go_beacon', 'go_duskwither_spire_power_source'}
# 4.1405 the ported goobers no catalog objective names, placed with the quest their script credits: go_tadpole_cage's
# cage (Oh Noes, the Tadpoles! 11560: its tadpoles' KilledMonsterCredit, local_creature_ai.inc tadpoleCageUsed).
PORTED_GO_SCRIPT_QUESTS = {'go_tadpole_cage': 11560, 'go_warmaul_prison': 9948}  # 4.1406 the Warmaul prisons
PORTED_GO_SCRIPT_QUESTS.update({'go_resonite_cask': 6481, 'go_gilded_brazier': 9678})  # 4.1444 Earthen Arise, The First Trial
PORTED_GO_SCRIPT_QUESTS.update({'go_sacred_fire_of_life': 5088, 'go_dragonflayer_cage': 11255})  # 4.1545 Arikara, Prisoners of Wyrmskull
PORTED_GO_SCRIPT_QUESTS.update({'go_scourge_enclosure': 12916})  # 4.1636 Our Only Hope!
PORTED_GO_SCRIPT_QUESTS.update({'go_southfury_moonstone': 10994})  # 4.1739 Chasing the Moonstone
# 4.1835 go_arcane_prison (4.1239, Prison Break 11587: the prison's use credits 25318): no objective names the prison, so it
# was never placed and the quest's credit had no carrier.
PORTED_GO_SCRIPT_QUESTS.update({'go_arcane_prison': 11587})
# 4.1744 go_simon_cluster (Blade's Edge, the Apexis relic game: An Apexis Relic 11058): OnGossipHello hands the press to the nearest
# Simon Game Bunny (SetData) and returns true - no data10 cast. The record carries simonCluster (LocalGameplay::simonClusterUse).
PORTED_GO_SCRIPTS.add('go_simon_cluster')
PORTED_GO_SCRIPT_QUESTS.update({'go_simon_cluster': 11058})
# 4.1444 the creatures those ported goobers summon (Goggeroc, Sangrias Stillblade).
GO_SCRIPT_SUMMONS = {11920, 17716, 10882, 13301,
                     # 4.1642 go_ethereum_prison's NpcPrisonEntry (the Ethereum Prisoner I.D. Tag's droppers) and go_ethereum_stasis's
                     # NpcStasisEntry (the Mark of the Nexus-King's droppers): GameObjectScript::OnGossipHello's SummonCreature
                     22810, 22811, 22812, 22813, 22814, 22815, 20783, 20784, 20785, 20786, 20788, 20789, 20790,
                     22825, 20888, 22827, 22826, 22828,
                     22920,  # 4.1642 Stasis Chamber Alpha's Thuk the Defiant (PORTED_SMART_DOORS); 4.1545
                     23002,  # 4.1739 go_southfury_moonstone's Rizzle Sprysprocket (her port: local_creature_ports_quests.inc)
                     22923, 22275}  # 4.1744 go_apexis_relic's Simon Game Bunny and its Apexis Guardian (PortSimonBunny)
# P15 go_skull_pile's descendants (Gezzarak 23163, Darkscreecher Akkarai 23161, Karrog 23165, Vakkiz 23162) and the Ancient Skull
# Pile's Terokk 21838 (event 15014): Adversarial Blood 11885, Tokens of the Descendants 11074, Terokk's Downfall 11073.
GO_SCRIPT_SUMMONS |= {23161, 23162, 23163, 23165, 21838}
# P15 npc_nether_drake's UpdateEntry (zone_blades_edge_mountains.cpp:311-347; PortNetherDrake): the Nether Drake Egg's Nether
# Whelp 20021 hit by the Temporal Phase Modulator becomes a Proto-Nether Drake 21821, an Adolescent 21817 or a Mature Nether
# Drake 21820 (What Came First, the Drake or the Egg? 10609) - no spawn places them.
GO_SCRIPT_SUMMONS |= {21817, 21820, 21821}
# P15 the Serpent Statue 177673 (a button with the Gem of the Serpent's key lock 1299; Book of the Ancients 6027): its state change's
# Naga Beam summons Lord Kragaru 12369 3.5 s later (src/game/local_gameplay.cpp's delayedObjectSummons).
GO_SCRIPT_SUMMONS |= {12369}
PORTED_SMART_DOOR_QUESTS = {177673: 6027}  # P15 placed with the quest its summon serves (no objective names the statue)
PORTED_SMART_DOORS = {185512, 177673}  # 4.1642 Stasis Chamber Alpha (its SmartGameObjectAI state-change summon, carried on the use) and Arikara (go_sacred_fire_of_life); 4.1625 the Hive'Ashi Ambushers (go_hive_pod)
TRIGGER_SCRIPT_SUMMONS = {23928, 9683, 15625, 15362}  # 4.1962 at_malfurion_stormrage's Malfurion Stormrage (starts 8733); 4.1629 at_nats_landing's Lurking Shark; 4.1789 at_scent_larkorwi's Lar'korwi Mate (admitted area trigger ports); 4.1790 at_twilight_grove's Twilight Corrupter
# 4.1841 the creatures a ported instance script's CreatureLooted summons (LocalGameplay's skinning): The Beast 10430 skinned
# (LOOT_SKINNING) casts Finkle Is Einhorn 16710 - Finkle Einhorn 10776, the giver of Finkle Einhorn, At Your Service! 5047.
SKIN_SCRIPT_SUMMONS = {10776}
# P15 the creatures a ported instance script summons (include/game/local_instance_ports.inc): Solakar Flamewreath 10264, the fifth wave
# of the Upper Blackrock Spire rookery (instance_blackrock_spire.cpp SolakarWave / SolakarPosBoss; kBrsSolakarWaves) - his loot holds the
# Devout Mantle 16695 of Anthion's Parting Words 8955 / 9019.
INSTANCE_PORT_SUMMONS = {10264}
# 4.1403 GameObjectScripts whose OnGossipHello, with a quest incomplete, casts at the user a spell that only creates an item
# (and returns true: no gossip, the object's SmartGameObjectAI never hears it) - go_seer_of_zebhalak (Sacrifices Must be
# Made 12007: Create Eye of the Prophets 47293). The object becomes a goober gated by the quest that gives the item.
PORTED_GO_GOSSIP_CREATES = {'go_seer_of_zebhalak': (12007, 47293)}
# 4.1742 go_fel_crystalforge / go_bashir_crystalforge (Blade's Edge, Our Boy Wants To Be A Skyguard Ranger 11030 and A Father's
# Duty 11061): the gossip's first option casts at the user Create 1 Unstable Flask of the Beast 40964 / of the Sorcerer 40968,
# whose reagent is 10 Apexis Shards (Spell::TakeReagents: refused without them). No quest gate. NOT kept: the menu itself and its
# 5-flask option (40965 / 40970), the spell's ACTIVATE_OBJECT animation of the forge.
PORTED_GO_GOSSIP_CREATES.update({'go_fel_crystalforge': (0, 40964), 'go_bashir_crystalforge': (0, 40968)})
# 4.1756 go_tablet_of_the_seven (go_scripts.cpp; the Tablet of the Seven 169294, a QUESTGIVER that gives and takes no quest):
# OnGossipHello with Tablet of the Seven (4296) incomplete casts at the user 15065, which only creates the Tablet Transcript
# (11470), and returns true.
PORTED_GO_GOSSIP_CREATES['go_tablet_of_the_seven'] = (4296, 15065)
# P15 go_amberpine_outhouse (go_scripts.cpp; the Amberpine Outhouse 188666, gossip menu 9492): with Doing Your Duty (12227) incomplete,
# complete or rewarded the option casts at the user Indisposed (48323 male / 53017 female: a transform into the Outhouse Invisible Man 27324
# and a stun) beside 48324 / 48341; spell_linked_spell -48323 / -53017 casts Create Amberseeds 48330 (CREATE_ITEM Partially Processed
# Amberseeds 37250) when Indisposed expires. GERATEN: the create is read as made at the use - the Indisposed transform, stun and its
# run of the Outhouse Groans / camera shake (spell_q12227_outhouse_groans, spell_q12227_camera_shake: sound, shake, dust field) are not
# kept; the character is not held in the outhouse for the aura's duration.
PORTED_GO_GOSSIP_CREATES['go_amberpine_outhouse'] = (12227, 48330)
# 4.1405 GameObjectScripts whose OnGossipHello hands the use to a ported creature (src/game/local_gameplay.cpp) and returns
# true - go_finklestein_cauldron (a SPELLCASTER whose spell never runs) for Alchemist Finklestein's task (Troll Patrol: The
# Alchemist's Apprentice 12541). The object becomes a goober gated by the quest; the quest's ingredients' chests are placed
# with it (PORTED_GO_QUEST_ITEMS).
# 4.1406 item spells a ported creature's SpellHit answers (include/game/local_creature_ports.inc): spell -> the port entries.
# Offer Jungle Punch 51962 (the Jungle Punch Sample, The Taste Test 12645): npc_jungle_punch_target.
PORT_HIT_SPELLS = {51962: (27986, 28047, 28568),
                   # 4.1742 The Way to His Heart... (11472): the Tasty Reef Fish 44454 at a Reef Bull (24786, its SmartAI's summon of
                   # the Attracted Reef Bull, ported) or at the Attracted Reef Bull (npc_attracted_reef_bull: it walks to the caster).
                   44454: (24786, 24804)}
# 4.1900 item spells whose only effect is an APPLY_AURA at the explicit unit target, the aura a ported creature carries from its
# SpellHit: spell -> the port entries (cast conditions naming only them). The Pulsing Life Crystal 50851's Life Infusion 72424
# on Sindragosa (Respite for a Tormented Soul: boss_sindragosa's Soul Preservation). A summoned port entry counts.
PORT_HIT_AURA_SPELLS = {72424: (36853,)}
# 4.1408 GameObjectScripts of quest-giver objects whose gossip the runtime ports (local_creature_ai.inc windStone*): the
# object is placed with its gossip menu (data3) and no quests; the creatures it summons count as summoned.
PORTED_GOSSIP_OBJECTS = {'go_wind_stone'}
PORTED_GOSSIP_OBJECTS.add('go_apexis_relic')  # 4.1744 the Apexis Relic / Monument: GossipSelect starts the colour game (apexisRelicSelect)
# P15 go_skull_pile / go_ancient_skull_pile (zone_terokkar_forest.cpp:486-619): the Skull Piles' options summon the descendants
# with 10 Time-Lost Scrolls, the Ancient Skull Pile's sends Terokk's event 15014 with a Time-Lost Offering (skullPileSelect).
PORTED_GOSSIP_OBJECTS |= {'go_skull_pile', 'go_ancient_skull_pile'}
# 4.1410 quest-giver objects whose C++ OnQuestAccept the runtime ports (src/game/local_gameplay.cpp): go_crystalline_tear; P15 go_crystal_prison (Battle of the Crimson Watch: the Lord Illidan event of local_creature_ports_quests.inc).
PORTED_QUESTGIVER_OBJECTS = {'go_crystalline_tear', 'go_pumpkin_shrine', 'go_crystal_prison'}  # 4.1562 go_pumpkin_shrine: its GossipSelect alone (patch_instance_catalog.py PORTED_QUESTGIVER_GOSSIP)
# 4.1430 the creatures a ported vehicle ability summons (src/game/local_gameplay.cpp executeVehicleAbility): Call Out Injured
# Soldier's Injured 7th Legion Soldier.
VEHICLE_ABILITY_SUMMONS = {27788}
WIND_STONE_SUMMONS = {15209, 15211, 15212, 15307, 15206, 15207, 15208, 15220, 15203, 15204, 15205, 15305}
PORTED_GO_QUEST_USES = {'go_finklestein_cauldron': 12541}
PORTED_GO_QUEST_ITEMS = {12541: (38336, 39669, 38342, 38340, 38344, 38369, 38396, 38398, 38338, 38386, 38341, 38384, 38397, 38381,
                                 38337, 38393, 38339, 39668, 39670, 38346, 38379, 38345, 38343, 38370)}
# 4.1332 the quest source spells imported as a self aura (include/game/local_spell_import.hpp kLocalQuestSourceAuras).
# 4.1970 SourceSpellID mounts the realm imports (local_spell_import.hpp: a triggered-only ground mount at TARGET_UNIT_TARGET_ANY,
# the accepting character) and rides at the acceptance (sourceSelfAura): Kessel's Elekk 31973 (The Kessel Run 9663).
QUEST_SOURCE_MOUNTS = {31973}
QUEST_SOURCE_AURAS = {30448, 71450, 47740, 31609, 9991, 51573}  # P15 On Patrol (51573, the Troll Patrol dailies 12501 / 12563 / 12587): a 20 min DUMMY marker Congratulations!' (12604) CONDITION_AURA reads (with the dailies' RewardSpell 53707);  4.1415 World of Shadows (47740): its PHASE aura, 10 min; 4.1789 Exarch's Enchantment (31609, What We Don't Know... 9756): 10 min of the Captured Sunhawk Agent's model (TRANSFORM 17971) and MOD_LANGUAGE (the local chat is universal) - the agent's gossip option (condition: aura 31609) gives the credit 17974
# 4.1790 Touch of Zanzil (9991, Hinott's Assistance 2479 / The Touch of Zanzil 2607): 7 days of -15 Agility (MOD_STAT at the
# accepting character); a poison dispel (the rewards' Hinott's Oil / Eau de Mixilpixil, 10723) ends it.
# 4.1383 reward spells whose whole work is a presentation the realm does not play: Breaking Through Jin'Alai's 51863
# (FORCE_CAST of 51862, whose spell_scripts rows cast the four summons of the Zul'Aman loa images - Nalorakk, Jan'alai,
# Akil'zon, Halazzi, 60 s, an Arcane Explosion Visual at their just-summoned - at the ELM bunnies their conditions name).
# 4.1437 The Boon of Alexstrasza's 57680 (FORCE_CAST of 57679: 8 s of a 0.5 s periodic Summon Ruby Flower 57681 - the
# Ruby Flower 30634, a scriptless critter, around the rewarded character).
# 4.1690 The Sacred and the Corrupt's Mograine Forge 70366 (one DUMMY at TARGET_UNIT_NEARBY_ENTRY with no conditions row, no
# spell script, no SmartAI SPELLHIT on it: the forge visual only).
PRESENTATION_REWARD_SPELLS = {51863, 57680, 70366,
                              # P15 CLUCK! 3861's Farm Chicken Egg 13563 (SUMMON_OBJECT_WILD 161513 at the Chicken): carried by
                              # PortChickenCluck's questReward (the chest, 120 s), not by the reward runtime.
                              13563,
                              29535,  # 4.1722 Hand of the Vindicator's two decorative Runes (181599/181600, GENERIC, 8 s)
                              # 4.1722 Spawn of Jubjub's Jubling Cooldown 23853 (spell_gen_jubling_cooldown: the character casts
                              # 23852, a DUMMY at itself - only the item's one-week category cooldown; not kept), Rampage's 52932
                              # (-> 52933's spell_scripts summon the four Zul'Aman spirits 29021-29024, who flash, talk and despawn:
                              # a scene) and Hungry Nether Rays' 41449 (the Nether Ray Desummoner 23442, no AI, no script rows).
                              23853, 52932, 41449,
                              # 4.1742 A Father's Duty's 41109: a periodic trigger of Summon Torkus Jr. 41108 (23365, no AI, no
                              # script, no text; a timed summon at its spell_target_position) - the son appears, nothing else.
                              41109,
                              # 4.1821 Summon Ahune's 45926 (Summoning Rhyme Aura): 11691 is QUEST_FLAGS_TRACKING, so
                              # Player::CompleteQuest auto-rewards it with the character as its questGiver; RewardQuest's
                              # questGiver->IsUnit() branch then looks the character up as a creature, finds none and casts
                              # nothing (45926 is not self-cast: TARGET_UNIT_TARGET_ANY). spell_summoning_rhyme_aura also
                              # returns without a creature caster - Luma Skymother's own cast (the Ice Stone) is the scene.
                              45926}
# 4.1384 the quest source spells whose one periodic tick teleports the accepting character (delayed_source_teleport).
QUEST_SOURCE_DELAYED_TELEPORTS = {6716}
# 4.1383 the quest source FORCE_CASTs at the accepting character whose forced spell is such a self aura (source -> forced):
# An End to the Suffering's 51968 -> 51967 (MOD_DAMAGE_DONE_VERSUS and MOD_SCALE_2, endless).
# P15 npc_khunok_the_behemoth::MoveInLineOfSight (zone_borean_tundra.cpp:211-237): a creature of the companion entry within
# the distance whose owner is a character makes that owner cast the credit spell (Mammoth Calf Escort Credit 46231:
# QUEST_COMPLETE of the quest) and despawns - the runtime's kLocalCompanionProximityCredits; the gate counts the quest as
# event-credited when the listener is spawned and a quest's source companion is that entry.
# listener entry -> (companion entry, yards, quest)
COMPANION_PROXIMITY_CREDITS = {25862: (25861, 10.0, 11878)}
FORCED_SOURCE_AURAS = {51968: 51967,
                       40197: 40195}  # 4.1722 the Skettis bombing quests' Sky Sight: INVISIBILITY_DETECT 8 (UntilRemoved)
SCRIPTED_HIT_SPELLS = {42339: ((23537, 23686), 42348)}  # 4.1347 landing spell -> (target entries, the spell they hear)
CONTAINER_USED = {}  # 4.1340 quest -> the containers whose contents give its items (their chests are placed)
COLLECT_ROUTES = {}  # 4.1799 collected item -> the gate route that first admitted it (report collectRoutes)
SCRIPTED_SOURCE_AURAS = {71450}  # 4.1334 a script the runtime reproduces (local_holiday.hpp kLocalServiceUniform)
# 4.1334 the quest source FORCE_CASTs whose forced spell is an inert marker aura (source spell -> forced spell).
INERT_SOURCE_FORCE_CASTS = {71520: 71507}
# 4.1449 source spells whose one effect force-casts an unread self DUMMY aura on the accepting character.
INERT_SOURCE_MARKER_FORCES = {46429: 46424}
# 4.1460 the source spells that force a gender costume script on the accepting character (gender_costume_reaction): source
# spell -> (the forced script spell, its male and female images), and the script each trigger must carry.
GENDER_COSTUME_SOURCES = {48774: (48762, (48763, 48761))}
GENDER_COSTUME_SCRIPTS = {48762: 'spell_q12274_a_fall_from_grace_costume'}
# 4.1284 goober spells whose SpellScript only has the hit unit say a broadcast text (presentation, not kept):
# spell_shango_tracks' Correct Tracks 52160 (Dreadsaber Mastery: Stalking the Prey).
# 4.1431 Stamp Out Necromantic Rune 48738: DUMMY at the user and at the Necromantic Rune Bunny (27369, no script hears it).
PRESENTATION_GOOBER_SPELLS = {52160, 48738}
# 4.1233 the quests a ported SpellScript completes (GroupEventHappens): src/game/local_gameplay.cpp.
SPELL_SCRIPT_QUEST_EVENTS = {12720: 'spell_chapter2_persuasive_strike'}
# 4.1265 the quests the runtime's battlefields complete (AreaExploredOrEventHappens): BattlefieldWG::OnBattleEnd's Victory in Wintergrasp.
# 4.1266 the reward spells whose SpellScript the runtime ports: spell_fire_festival_fortitude (29235, every character in
# the zone - src/game/local_gameplay.cpp's RewardQuest).
PORTED_REWARD_SPELL_SCRIPTS = {29235}
RUNTIME_QUEST_EVENTS = {13181: 'BattlefieldWG (Alliance)', 13183: 'BattlefieldWG (Horde)',
                        # 4.1685 npc_blessed_banner's Crusader's Spire Victory (58084: QUEST_COMPLETE 13141 within 12 yd;
                        # local_creature_ports_quests.inc PortBlessedBanner).
                        13141: 'npc_blessed_banner',
                        # 4.1724 OPvPCapturePointTF::ChangeState's AreaExploredOrEventHappens of the taking team's quest for
                        # the characters in the objective (local_outdoor_pvp.inc tickOutdoorTf: kLocalTfAllianceQuest /
                        # kLocalTfHordeQuest).
                        11505: 'OutdoorPvPTF (Alliance)', 11506: 'OutdoorPvPTF (Horde)',
                        # 4.1434 spell_braziers_hit: the Torch Tossing Training / Practice success spells' QUEST_COMPLETE
                        # (LocalGameplay::Impl::braziersHit).
                        11731: 'spell_braziers_hit', 11921: 'spell_braziers_hit', 11922: 'spell_braziers_hit', 11926: 'spell_braziers_hit',
                        # P15 Elune's Blessing: the Elune's Blessing traps' 26393 -> 26394 QUEST_COMPLETE (npc_omen's death, the Giant
                        # Spotlight's PortGiantSpotlight, local_creature_ports_events.inc).
                        8868: 'npc_giant_spotlight',
                        # P15 spell_midsummer_fling_torch: the torch catching's success spells 46081 / 46654 (QUEST_COMPLETE; the runtime's
                        # torchCatchTick, local_creature_ai.inc).
                        11657: 'spell_midsummer_fling_torch', 11923: 'spell_midsummer_fling_torch',
                        11924: 'spell_midsummer_fling_torch', 11925: 'spell_midsummer_fling_torch',
                        # 4.1658 the battleground team rewards: BattlegroundAB::NodeOccupied casts SPELL_AB_QUEST_REWARD_4_BASES
                        # 24061 / _5_BASES 24064 on the team holding 4 / 5 bases, BattlegroundAV::HandleKillUnit casts 23658 on
                        # the team whose foe's general died; each spell's QUEST_COMPLETE completes these (LocalGameplay::Impl::
                        # battlegroundTeamQuestReward).
                        7141: 'BattlegroundAV::HandleKillUnit 23658', 7142: 'BattlegroundAV::HandleKillUnit 23658',
                        8114: 'BattlegroundAB::NodeOccupied 24061', 8115: 'BattlegroundAB::NodeOccupied 24064',
                        8121: 'BattlegroundAB::NodeOccupied 24061', 8122: 'BattlegroundAB::NodeOccupied 24064',
                        # 4.1673 Residue Rendezvous (10-man): npc_alchemist_adrianna's Harvest Blight Specimen 72155 QUEST_COMPLETE
                        # (LocalGameplay PortAlchemistAdrianna, the residues from the Festergut / Rotface ports).
                        24873: 'npc_alchemist_adrianna 72155',
                        # P15 and in the 25-player raid its SpellDifficulty.dbc 2138 form Harvest Blight Specimen 72162 (QUEST_COMPLETE
                        # 24878, Residue Rendezvous 25; the Spell ctor's GetSpellForDifficultyFromSpell).
                        24878: 'npc_alchemist_adrianna 72162'}
# 4.1434 the Torch Tossing quests' SourceSpellID (Torch Tossing Training 45716 / Practice 46630): SPELL_AURA_DETECT_AMORE,
# a marker spell_braziers_hit reads, and an unscripted SCRIPT_EFFECT; spell_torch_tossing_training's removal casts the
# inert Remove Torches. The runtime reads the quest in the log for the marker (the aura lasts the quest's own timer).
TORCH_TRAINING_SOURCES = {45716, 46630}
# 4.1549 the ram racing quests' SourceSpellID Rental Racing Ram (Events/brewfest.cpp: the realm's Brewfest ram state).
BREWFEST_RENTAL_RAM = 43883
RUNTIME_KILL_CREDITS = {24263: 'spell_brewfest_main_ram_buff trot (4.1549)', 24264: 'spell_brewfest_main_ram_buff canter (4.1549)', 24265: 'spell_brewfest_main_ram_buff gallop (4.1549)', 35074: 'BattlefieldWG Southern Tower Kill (4.1265)', 31284: 'BattlefieldWG Vehicle Protected (4.1265)', 31093: 'BattlefieldWG PvP Kill - Vehicle (4.1265)', 39019: 'BattlefieldWG PvP Kill - Horde (4.1265)', 31086: 'BattlefieldWG PvP Kill - Alliance (4.1265)', 19032: 'OutdoorPvPHP tower capture (4.1264)', 19028: 'OutdoorPvPHP', 19029: 'OutdoorPvPHP', 17690: 'OutdoorPvPEP tower capture (4.1264)', 17696: 'OutdoorPvPEP', 17698: 'OutdoorPvPEP', 17689: 'OutdoorPvPEP', 17090: 'OutdoorPvPSI silithyst turn-in (4.1264)', 18199: 'OutdoorPvPSI', 24867: 'OutdoorPvPNA Halaa (4.1264)', 27453: 'OutdoorPvPGH (4.1264)', 27341: 'spell_q12237_drop_off_villager (4.1255)', 25318: 'go_arcane_prison (4.1239)', 25201: 'go_tadpole_cage (4.1405)', 24124: 'go_dragonflayer_cage (4.1545)', 29928: 'go_scourge_enclosure (4.1636)', 18428: 'go_warmaul_prison (4.1406)', 21092: 'npc_enraged_spirit (4.1237)', 21094: 'npc_enraged_spirit', 21095: 'npc_enraged_spirit', 21096: 'npc_enraged_spirit', 28845: 'npc_dkc1_gothik (the Gift of the Harvester ghouls, 4.1233)', 13756: 'BG_AV_QUEST_CREDIT_GRAVEYARD', 13778: 'BG_AV_QUEST_CREDIT_TOWER', 13796: 'BG_AV_QUEST_CREDIT_MINE', 15001: 'BG_AB_QUEST_CREDIT_BASE + node (4.1569)', 15002: 'BG_AB_QUEST_CREDIT_BASE', 15003: 'BG_AB_QUEST_CREDIT_BASE', 15004: 'BG_AB_QUEST_CREDIT_BASE', 15005: 'BG_AB_QUEST_CREDIT_BASE', 36764: 'spell_pos_slave_trigger_closest (the Ball and chain 71291, 4.1621)', 36770: 'spell_pos_slave_trigger_closest (4.1621)'}


def with_serverside(spells):
    """4.1352 the client Spell.dbc rows with the serverside spells (spell_dbc) it lacks: the reference's sSpellStore
    gains them from the database (DBCStorage::LoadFromDB), so a SmartAI cast of one (the Scalewing Serpent's invoker
    cast of 37829, a KILL_CREDIT2) credits its entry like any other spell's."""
    if spells is None:
        return None
    from generate_npc_spell_profiles import serverside_spells
    merged = dict(serverside_spells())
    merged.update(spells)
    return merged


def credited_kills(include: Path, spells=None):
    """2.70: the entries an installed SmartAI row credits by
    SMART_ACTION_CALL_KILLEDMONSTER (33): Player::KilledMonsterCredit gives
    the kill objective without a kill (the generated owner and list rows).
    2.86: also a cast of a KILL_CREDIT / KILL_CREDIT2 spell
    (Spell::EffectKillCredit credits its EffectMiscValue); and each entry maps
    to the creatures whose script credits it (a list's owner is its id / 100),
    since only a creature in the world can run it."""
    out = defaultdict(set)
    rows = []
    spells = with_serverside(spells)  # 4.1352
    for name in ('local_npc_spell_profiles_generated.inc', 'local_npc_spell_lists_generated.inc'):
        path = include / name
        if path.exists():
            lists = name.endswith('lists_generated.inc')
            rows += [(lists, [int(v.strip().rstrip('uf').split('.')[0]) for v in line[1:].split(',')[:22]])
                     for line in path.read_text().splitlines() if line.startswith('{')]
    # The creatures that run a timed action list: CALL_TIMED_ACTIONLIST (80),
    # CALL_RANDOM_TIMED_ACTIONLIST (87), CALL_RANDOM_RANGE_TIMED_ACTIONLIST (88).
    callers = defaultdict(set)
    for lists, f in rows:
        if lists:
            continue
        action, a = f[14], f[15:21]
        if action == 80:
            callers[a[0]].add(f[2])
        elif action == 87:
            for list_id in a:
                if list_id:
                    callers[list_id].add(f[2])
        elif action == 88 and a[0] <= a[1] and a[1] - a[0] < 64:
            for list_id in range(a[0], a[1] + 1):
                callers[list_id].add(f[2])
    for lists, f in rows:
        owners = callers.get(f[0], set()) if lists else {f[2]}
        action, param = f[14], f[15]
        if action == 33 and param:
            out[param] |= owners
        elif spells is not None and action in (11, 85, 86, 134) and param in spells:
            row = spells[param]
            for k in range(3):
                if row[71 + k] in (90, 134) and row[110 + k]:
                    out[row[110 + k]] |= owners
                # 4.1657 or a PERIODIC_TRIGGER_SPELL (23 / 42) on the caster whose tick casts a credit at the creature's enemy
                # (TARGET_UNIT_TARGET_ENEMY: its victim, the player it fights) - the Venomhide Ravasaur's Venomhide Poison 14108 ->
                # 14792 (Toxic Tolerance's 34157).
                elif row[71 + k] == 6 and row[95 + k] in (23, 42) and (row[86 + k], row[89 + k]) == (1, 0) and row[116 + k] in spells:
                    trow = spells[row[116 + k]]
                    for j in range(3):
                        if trow[71 + j] in (90, 134) and trow[110 + j] and (trow[86 + j], trow[89 + j]) == (6, 0):
                            out[trow[110 + j]] |= owners
                # 4.1965 or a FORCE_CAST (140) whose forced spell credits the forced character itself (KILL_CREDIT / KILL_CREDIT2 at
                # its caster): Banshee's Magic Mirror 48648 -> The Perfect Dissemblance's 48655 (27419). The generator admits the
                # forced spell only in forms the runtime casts (utility spells, the character's summons).
                elif row[71 + k] == 140 and row[116 + k] in spells:
                    trow = spells[row[116 + k]]
                    for j in range(3):
                        if trow[71 + j] in (90, 134) and trow[110 + j] and (trow[86 + j], trow[89 + j]) in ((1, 0), (0, 0)):
                            out[trow[110 + j]] |= owners
    # 4.1177 an installed object script's KILLEDMONSTER (SmartGameObjectAI: the Rusty Cage's Goblin Prisoner):
    # the object must be one a character uses (a usable instance or world script object), marked ('object', entry).
    usable = set()
    iobjects = HERE.parent.parent / 'assets/local_realm/catalog/iobjects.pack'
    if iobjects.exists():
        for r in read_pack(iobjects).values():
            if r.get('usable'):
                usable |= {r['entry'], -(r['id'] & ~0x20000000)}
    for name in ('local_go_smart_profiles_generated.inc', 'local_go_smart_lists_generated.inc'):
        path = include / name
        if not path.exists():
            continue
        lists = name.endswith('lists_generated.inc')
        for line in path.read_text().splitlines():
            if not line.startswith('{'):
                continue
            f = [int(v.strip().rstrip('uf').split('.')[0]) for v in line[1:].split(',')[:22]]
            owner = f[0] // 100 if lists and f[0] > 0 else f[0]
            if f[14] == 33 and f[15] and not lists and owner >= 0x40000000:
                # 4.1304 a SmartTrigger's (smart_scripts source_type 2, the pseudo owner 0x40000000 + trigger id):
                # RewardPlayerAndGroupAtEvent for the character entering the trigger.
                out[f[15]].add(('trigger', owner - 0x40000000))
            elif f[14] in (11, 85, 86, 134) and spells is not None and f[15] in spells and not lists and owner >= 0x40000000:
                # 4.1382 or its cast of a KILL_CREDIT (90) / KILL_CREDIT2 (134) at the character entering it (Sneak Preview's
                # gate triggers 5284-5287: Kill Credit South / Central / North / Northwest).
                row = spells[f[15]]
                for k in range(3):
                    if row[71 + k] in (90, 134) and row[110 + k]:
                        out[row[110 + k]].add(('trigger', owner - 0x40000000))
            elif f[14] == 33 and f[15] and (owner in usable or (lists and any(o in usable for o in (f[0] // 100, f[2])))):
                out[f[15]].add(('object', owner))
    # 4.1155 the admitted creature ports' credits (creature_ports.json "credits"; the generator
    # report's creaturePorts.admitted): the port's own creature must be in the world to give them.
    ports_path, report_path = HERE / 'creature_ports.json', HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    if ports_path.exists() and report_path.exists():
        admitted = set(json.loads(report_path.read_text()).get('creaturePorts', {}).get('admitted', []))
        for port in json.loads(ports_path.read_text())['ports']:
            if port['entry'] in admitted:
                for credit in port.get('credits', []):
                    out[credit].add(port['entry'])
        # 4.1475 and an admitted InstanceScript part's credits (its KilledMonsterCredit to the characters inside).
        maps = set(json.loads(report_path.read_text()).get('creaturePorts', {}).get('instances', []))
        for inst in json.loads(ports_path.read_text()).get('instances', []):
            if inst['map'] in maps:
                for credit in inst.get('credits', []):
                    out[credit].add(('instance', inst['map']))
    return out


def cast_quest_events(include: Path, spells):
    """4.1167 the quests an installed SmartAI cast row (11, 85, 86, 134) completes: its spell's
    SPELL_EFFECT_QUEST_COMPLETE (16; Spell::EffectQuestComplete - AreaExploredOrEventHappens), which the
    generator admits in the forms of a kill credit (the spell's row is in the generated rows)."""
    out = set()
    spells = with_serverside(spells)  # 4.1352
    for name in ('local_npc_spell_profiles_generated.inc', 'local_npc_spell_lists_generated.inc'):
        path = include / name
        if not path.exists():
            continue
        for line in path.read_text().splitlines():
            if not line.startswith('{'):
                continue
            f = [int(v.strip().rstrip('uf').split('.')[0]) for v in line[1:].split(',')[:22]]
            if f[14] in (11, 85, 86, 134) and f[15] in spells:
                row = spells[f[15]]
                out |= {row[110 + k] for k in range(3) if row[71 + k] == 16 and row[110 + k] > 0}
    return frozenset(out)


def summoned_questgiver_objects(tables, report=HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'):
    """4.1242 the GAMEOBJECT_TYPE_QUESTGIVER templates an installed SmartAI row or cast summons."""
    if not report.exists():
        return frozenset()
    placed = set(json.loads(report.read_text()).get('objects', ()))
    return frozenset(t['entry'] for t in tables['gameobject_template'] if t['entry'] in placed and t['type'] == 2)


def summoned_chest_items(tables, report=HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'):
    """4.1170 the items a chest an installed SmartAI row or cast summons yields (the generator report's
    objects: WorldObject::SummonGameObject; GameObject::Use CHEST - Player::SendLoot of data1, the runtime's
    kLocalSalvageSummonedChest table, references followed, loot mode 1)."""
    if not report.exists():
        return frozenset()
    placed = set(json.loads(report.read_text()).get('objects', ())) | PORTED_SCRIPT_CHESTS  # 4.1237
    loot_ids = {t['data1'] for t in tables['gameobject_template'] if t['entry'] in placed and t['type'] == 3 and t['data1'] > 0}
    direct, reference = defaultdict(list), defaultdict(list)
    for r in tables['gameobject_loot_template']:
        if r['entry'] in loot_ids:
            direct[r['entry']].append(r)
    for r in tables['reference_loot_template']:
        reference[r['entry']].append(r)
    out = set()

    def walk(rows, depth):
        for r in rows:
            if r['reference']:
                if depth < 4 and r['lootmode'] & 1:
                    walk(reference[r['reference']], depth + 1)
            elif r['item'] > 0 and r['lootmode'] & 1:
                out.add(r['item'])
    for rows in direct.values():
        walk(rows, 0)
    return frozenset(out)


def goober_spell_create(t, spells, scripted=frozenset()):
    """4.1732 / 4.1735 (item, count) a GOOBER template's own spell (data10) gives its user: one SPELL_EFFECT_CREATE_ITEM at
    the user beside nothing but an unscripted dummy aura; else None."""
    if t['type'] != 10 or not t['displayid'] or t['data10'] <= 0 or t['scriptname'] or t['data10'] in scripted:
        return None
    row = spells.get(t['data10'])
    if row is None:
        return None
    effects = [k for k in range(3) if row[71 + k]]
    creates = [k for k in effects if row[71 + k] == 24 and row[107 + k] and (row[86 + k], row[89 + k]) in ((1, 0), (0, 0), (25, 0))]
    if len(creates) != 1 or not all(k in creates or (row[71 + k] == 6 and row[95 + k] == 4) for k in effects):
        return None
    bp = struct.unpack('<i', struct.pack('<I', row[80 + creates[0]]))[0]
    return row[107 + creates[0]], min(max(1, bp + row[74 + creates[0]]), 20)


def item_placed_objects(catalog: Path = HERE.parent.parent / 'assets/local_realm/catalog'):
    """4.1735 the templates a catalog item's use places (items.pack useEvent.objectEntry, 4.1171)."""
    path = catalog / 'items.pack'
    if not path.exists():
        return set()
    return {v['useEvent']['objectEntry'] for v in read_pack(path).values() if v.get('useEvent', {}).get('objectEntry')}


def summoned_goober_creates(include: Path, tables, spells, scripted=frozenset(), extra=frozenset()):
    """4.1732 goober entry -> (item, count): the GAMEOBJECT_TYPE_GOOBER objects an installed SmartAI row summons
    (SMART_ACTION_SUMMON_GO 50, creature or object owner) whose own spell (data10, cast by the user at GameObject::Use)
    is one SPELL_EFFECT_CREATE_ITEM at the user (TARGET_UNIT_CASTER / TARGET_UNIT_TARGET_ANY / none), beside nothing
    but an unscripted dummy aura - Felwood's cleansed plants (164881 Cleansed Night Dragon -> Night Dragon's Breath
    11952, summoned for 30 s by the Corrupted Night Dragon's reward row). The runtime's summoned-goober use gives the
    item (local_summoned_goober_creates_generated.inc)."""
    summoned = set()
    for name in ('local_npc_spell_profiles_generated.inc', 'local_go_smart_profiles_generated.inc'):
        path = include / name
        if not path.exists():
            continue
        for line in path.read_text().splitlines():
            if line.startswith('{') and not line.startswith('{-'):
                f = [v.strip().rstrip('uf') for v in line[1:].split(',')[:16]]
                if len(f) > 15 and f[14] == '50' and f[15].isdigit():
                    summoned.add(int(f[15]))
    summoned |= set(extra)  # 4.1735 and the goobers a catalog item's use places (Sturdy Crates' Captured Jormungar Spawn)
    out = {}
    for t in tables['gameobject_template']:
        if t['entry'] not in summoned:
            continue
        made = goober_spell_create(t, spells, scripted)
        if made:
            out[t['entry']] = made
    return out


def smart_created_items(include: Path, spells, goober_creates=None):
    """4.1157 item -> the creatures whose installed SmartAI rows give it to a character:
    SMART_ACTION_ADD_ITEM (56) or a cast (11, 85, 86, 134) of a spell whose every effect is a
    SPELL_EFFECT_CREATE_ITEM (Spell::EffectCreateItem on the player target); a list's rows
    count for the creatures that run it (credited_kills' callers)."""
    spells = with_serverside(spells)  # 4.1381 a serverside create (spell_dbc: Summon Blood Knight Insignia 31314)
    rows = []
    for name in ('local_npc_spell_profiles_generated.inc', 'local_npc_spell_lists_generated.inc'):
        path = include / name
        if path.exists():
            lists = name.endswith('lists_generated.inc')
            rows += [(lists, [int(v.strip().rstrip('uf').split('.')[0]) for v in line[1:].split(',')[:22]])
                     for line in path.read_text().splitlines() if line.startswith('{')]
    callers = defaultdict(set)
    for lists, f in rows:
        if lists:
            continue
        action, a = f[14], f[15:21]
        if action == 80:
            callers[a[0]].add(f[2])
        elif action == 87:
            for list_id in a:
                if list_id:
                    callers[list_id].add(f[2])
        elif action == 88 and a[0] <= a[1] and a[1] - a[0] < 64:
            for list_id in range(a[0], a[1] + 1):
                callers[list_id].add(f[2])
    # 4.1381 and the open-world objects' own SmartGameObjectAI rows (an object's gossip casting the create at its
    # user: the Ashi Glyphed Crystals' Hive'Ashi Rubbing), as ('object', entry) owners - the objects
    # patch_quest_catalog.py places (the profile report's objectScripts.worldOwners); they call no creature list.
    report = include.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    scripts_report = json.loads(report.read_text()).get('objectScripts', {}) if report.exists() else {}
    world_objects = set(scripts_report.get('worldOwners', []))
    # 4.1830 or an open-world object the instance catalog places as a script object (iobjects.pack, world) whose
    # SmartGameObjectAI the generator installed: since 4.1826 the always-standing gossip objects (event 0, the Hive Glyphed
    # Crystals 180453-180455 of Glyph Chasing 8309) are those - the generator, reading that catalog, installs them as
    # instance-catalog owners rather than worldOwners, and their gossip still casts the create at the user.
    iobjects_path = include.parent.parent / 'assets/local_realm/catalog/iobjects.pack'
    if iobjects_path.exists():
        installed_owners = set(scripts_report.get('installed', []))
        world_objects |= {r['entry'] for r in read_pack(iobjects_path).values() if r.get('world') and r['entry'] in installed_owners}
        # P15 and an instance gossip object of the same catalog (kind questgiver with its gossip menu) whose SmartGameObjectAI
        # the generator installed: GameObject::Use QUESTGIVER shows the menu (GameObject.cpp:1510-1520) and its GOSSIP_SELECT
        # rows cast the create at the user - the Gnomeregan Matrix Punchographs' Blue / Red / Prismatic Punch Cards.
        world_objects |= {r['entry'] for r in read_pack(iobjects_path).values()
                          if r.get('kind') == 'questgiver' and r.get('gossipMenuId') and r['entry'] in installed_owners}
    path = include / 'local_go_smart_profiles_generated.inc'
    if path.exists():
        for line in path.read_text().splitlines():
            if line.startswith('{'):
                f = [int(v.strip().rstrip('uf').split('.')[0]) for v in line[1:].split(',')[:22]]
                if f[0] in world_objects:
                    rows.append(('object', f))
    out = defaultdict(set)
    for lists, f in rows:
        owners = {('object', f[0])} if lists == 'object' else callers.get(f[0], set()) if lists else {f[2]}
        action, param = f[14], f[15]
        if action == 56 and param:
            out[param] |= owners
        elif action == 50 and goober_creates and param in goober_creates:  # 4.1732 a summoned goober whose use creates it
            out[goober_creates[param][0]] |= owners
        elif action in (11, 85, 86, 134) and param in spells:
            row = spells[param]
            effects = [k for k in range(3) if row[71 + k]]
            # 4.1703 an unscripted DUMMY aura beside the creates changes nothing (Demoniac Visitation 38708: the Demoniac
            # Scryer Reading 31607 and a 4 s dummy aura on the character - the Demoniac Scryer's gossip, 10838).
            creates = [k for k in effects if row[71 + k] == 24 and row[107 + k]]
            # 4.1737 or a FORCE_CAST beside the creates (the installed owner's spell passed the generator, its forced cast
            # included): the Fjord Turkey's 44327 gives the Fjord Turkey 34112 and makes the character summon 44387.
            if creates and all(k in creates or (row[71 + k] == 6 and row[95 + k] == 4) or row[71 + k] == 140 for k in effects):
                for k in creates:
                    out[row[107 + k]] |= owners
    return out


def skinning_items(path: Path, creatures=None):
    """4.1642 item -> the creature entries whose skinning loot yields it (local_skinning_loot_generated.inc, 4.966:
    creature_template.skinloot's skinning_loot_template and the reference rows it reaches - Spell::EffectSkinning's
    Player::SendLoot(LOOT_SKINNING) on a looted corpse). creatures narrows to those entries."""
    if not path.exists():
        return {}
    section, owners, loot = None, defaultdict(list), defaultdict(list)
    for line in path.read_text().splitlines():
        if line.startswith('#ifdef'):
            section = line.split()[1]
        elif line.startswith('#else'):
            section = 'LOCAL_SKINNING_LOOT'  # the file's second half (#ifdef LOCAL_SKINNING_CREATURES ... #else ... #endif)
        elif line.startswith('{') and section:
            f = [x.strip().rstrip('uf') for x in line.strip().rstrip(',').strip('{}').split(',')]
            if section == 'LOCAL_SKINNING_CREATURES':
                owners[int(f[1])].append(int(f[0]))
            elif section == 'LOCAL_SKINNING_LOOT':
                loot[int(f[0])].append((int(f[1]), int(f[7])))

    def walk(loot_id, seen):
        for item, reference in loot.get(loot_id, ()):
            if reference > 0:
                if reference not in seen:
                    seen.add(reference)
                    yield from walk(reference, seen)
            elif item:
                yield item
    out = defaultdict(set)
    for loot_id, entries in owners.items():
        entries = [e for e in entries if creatures is None or e in creatures]
        if entries:
            for item in walk(loot_id, set()):
                out[item].update(entries)
    return out


# 4.1991 SpellFamilyName (Spell.dbc 208) -> the class's mask (1 << (class - 1)): SPELLFAMILY_MAGE 3, WARRIOR 4,
# WARLOCK 5, PRIEST 6, DRUID 7, ROGUE 8, HUNTER 9, PALADIN 10, SHAMAN 11, DEATHKNIGHT 15.
FAMILY_CLASS_MASKS = {3: 128, 4: 1, 5: 256, 6: 16, 7: 1024, 8: 8, 9: 4, 10: 2, 11: 64, 15: 32}


def class_death_items(include: Path, spells):
    """4.1991 item -> the class masks whose trainer-taught spell (trainer_spell, local_trainer_spells_generated.inc) holds a
    SPELL_AURA_CHANNEL_DEATH_ITEM (86) naming it, with no reagent: AuraEffect::HandleChannelDeathItem
    (SpellAuraEffects.cpp) gives the item when the target dies under the aura - a warlock's Drain Soul / Shadowburn and
    their Soul Shard 6265 (the runtime's 4.12 / 4.13 death item auras)."""
    path = include / 'local_trainer_spells_generated.inc'
    if not path.exists():
        return {}
    taught = {int(line.strip().rstrip(',')) for line in path.read_text().splitlines() if line.strip()[:1].isdigit()}
    out = defaultdict(set)
    for spell in taught:
        row = spells.get(spell)
        if row is None or row[208] not in FAMILY_CLASS_MASKS or any(0 < row[52 + k] < 0x80000000 for k in range(8)):
            continue
        for k in range(3):
            if row[71 + k] == 6 and row[95 + k] == 86 and row[107 + k]:
                out[row[107 + k]].add(FAMILY_CLASS_MASKS[row[208]])
    return out


def pickpocket_items(path: Path, creatures=None):
    """4.1680 item -> the creature entries whose pick-pocketing loot yields it (local_pickpocket_loot_generated.inc, 4.161:
    creature_template.pickpocketloot's pickpocketing_loot_template and the reference rows it reaches -
    Player::SendLoot(LOOT_PICKPOCKETING), a rogue's Pick Pocket). creatures narrows to those entries."""
    if not path.exists():
        return {}
    section, owners, loot = None, defaultdict(list), defaultdict(list)
    for line in path.read_text().splitlines():
        if line.startswith('#ifdef'):
            section = 'creatures'
        elif line.startswith('#else'):
            section = 'loot'
        elif line.startswith('{') and section:
            f = [x.strip().rstrip('uf') for x in line.strip().rstrip(',').strip('{}').split(',')]
            if section == 'creatures':
                owners[int(f[1])].append(int(f[0]))
            else:
                loot[int(f[0])].append((int(f[1]), int(f[7])))

    def walk(loot_id, seen):
        for item, reference in loot.get(loot_id, ()):
            if reference > 0:
                if reference not in seen:
                    seen.add(reference)
                    yield from walk(reference | 0x80000000, seen)
            elif item:
                yield item
    out = defaultdict(set)
    for loot_id, entries in owners.items():
        entries = [e for e in entries if creatures is None or e in creatures]
        if entries:
            for item in walk(loot_id, set()):
                out[item].update(entries)
    return out


def fishing_items(path: Path, tables=(4,)):
    """4.1156 the items fishing yields (local_salvage_loot_generated.inc: table 4,
    fishing_loot_template by area or zone, and the reference rows it names, table 3) -
    the runtime's fishing loot (4.869). 4.1171 tables (0,): disenchanting's
    (disenchant_loot_template, Player::SendLoot LOOT_DISENCHANTING)."""
    if not path.exists():
        return frozenset()
    rows = []
    for line in path.read_text().splitlines():
        if line.startswith('{'):
            f = line.strip().rstrip(',').strip('{}').split(',')
            rows.append((int(f[0]), int(f[1].rstrip('u')), int(f[2].rstrip('u')), int(f[3])))
    refs = defaultdict(list)
    for table, entry, item, reference in rows:
        if table == 3:
            refs[entry].append((item, reference))
    out, seen = set(), set()
    queue = [(item, reference) for table, _, item, reference in rows if table in tables]
    while queue:
        item, reference = queue.pop()
        if reference > 0:
            if reference not in seen:
                seen.add(reference)
                queue.extend(refs.get(reference, ()))
        elif item:
            out.add(item)
    return frozenset(out)


def fishing_hole_items(include: Path):
    """4.1684 the items the placed fishing holes yield (GameObject::Use FISHINGHOLE: LOOT_FISHINGHOLE of the template's
    data1; local_fishing_holes_generated.inc, the runtime's localFishingHoles, holes of no calendar event) - their
    gameobject_loot_template rows are local_salvage_loot_generated.inc's table 5: the Steam Pump Flotsam's Strange Engine Part."""
    holes_path, loot_path = include / 'local_fishing_holes_generated.inc', include / 'local_salvage_loot_generated.inc'
    if not holes_path.exists() or not loot_path.exists():
        return frozenset()
    loot_ids, section = set(), None
    for line in holes_path.read_text().splitlines():
        if line.startswith('#ifdef'):
            section = line.split()[1]
        elif line.startswith('{') and section == 'LOCAL_FISHING_HOLES':
            f = [v.strip().rstrip('uf') for v in line.strip().rstrip(',').strip('{}').split(',')]
            if int(f[14]) == 0:  # no calendar event
                loot_ids.add(int(f[9]))
    rows = []
    for line in loot_path.read_text().splitlines():
        if line.startswith('{'):
            f = line.strip().rstrip(',').strip('{}').split(',')
            rows.append((int(f[0]), int(f[1].rstrip('u')), int(f[2].rstrip('u')), int(f[3])))
    refs = defaultdict(list)
    for table, entry, item, reference in rows:
        if table == 3:
            refs[entry].append((item, reference))
    out, seen = set(), set()
    queue = [(item, reference) for table, entry, item, reference in rows if table == 5 and entry in loot_ids]
    while queue:
        item, reference = queue.pop()
        if reference > 0:
            if reference not in seen:
                seen.add(reference)
                queue.extend(refs.get(reference, ()))
        elif item:
            out.add(item)
    return frozenset(out)


def vendor_sources(path: Path):
    """2.85: item -> merchant entries of the generated vendor stock
    ({entry, item, maxCount, restock, reputation faction, rank})."""
    out = defaultdict(set)
    if path.exists():
        for line in path.read_text().splitlines():
            if line.startswith('{'):
                fields = [int(v.strip().rstrip('u')) for v in line.strip().rstrip(',').strip('{}').split(',')]
                out[fields[1]].add(fields[0])
    return out


def port_taught_recipes():
    """4.1181 the recipes an admitted creature port teaches (creature_ports.json "teaches": Gloom'rel's
    Smelt Dark Iron; the generator report's creaturePorts.admitted)."""
    ports_path, report_path = HERE / 'creature_ports.json', HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    if not ports_path.exists() or not report_path.exists():
        return set()
    admitted = set(json.loads(report_path.read_text()).get('creaturePorts', {}).get('admitted', []))
    return {spell for port in json.loads(ports_path.read_text())['ports'] if port['entry'] in admitted for spell in port.get('teaches', [])}


def port_quest_events():
    """4.1197 the quests an admitted creature port completes (creature_ports.json "questEvents": an escort's
    GroupEventHappens / AreaExploredOrEventHappens)."""
    ports_path, report_path = HERE / 'creature_ports.json', HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    if not ports_path.exists() or not report_path.exists():
        return set()
    admitted = set(json.loads(report_path.read_text()).get('creaturePorts', {}).get('admitted', []))
    registry = json.loads(ports_path.read_text())
    maps = set(json.loads(report_path.read_text()).get('creaturePorts', {}).get('instances', []))
    # 4.1475 and an admitted InstanceScript part's (its AreaExploredOrEventHappens for the characters inside).
    return {q for port in registry['ports'] if port['entry'] in admitted for q in port.get('questEvents', [])} | \
        {q for inst in registry.get('instances', []) if inst['map'] in maps for q in inst.get('questEvents', [])}


def wintergrasp_creatures():
    """4.1265 the creatures BattlefieldWG spawns (include/game/local_wintergrasp_creatures_generated.inc: the keep's
    and the camps' Horde / Alliance pairs, the runtime places them by the controlling team)."""
    path = HERE.parent.parent / 'include/game/local_wintergrasp_creatures_generated.inc'
    if not path.exists():
        return set()
    out, pairs = set(), False
    for line in path.read_text().splitlines():
        line = line.strip()
        if 'std::array<' in line:
            pairs = 'LocalWgCreaturePair' in line
        elif pairs and line.startswith('{') and line.endswith('},'):
            out.update(int(v.strip().rstrip('u')) for v in line[1:-2].split(',')[4:6])
    return out - {0}


_INSTALLED_GO = None


def installed_go_scripts():
    """4.1285 the object entries whose SmartGameObjectAI the generator installed (NPC_SPELL_PROFILE_REPORT objectScripts)."""
    global _INSTALLED_GO
    if _INSTALLED_GO is None:
        report = HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
        _INSTALLED_GO = {int(e) for e in json.loads(report.read_text()).get('objectScripts', {}).get('installed', [])} if report.exists() else set()
    return _INSTALLED_GO


def world_script_object_guids():
    """4.1725 the open-world spawns the instance catalog places as world script objects (iobjects.pack 'world': the
    SmartAI targets of patch_instance_catalog.world_script_targets). The pipe writes iobjects.pack before this script,
    so this is the same run's placement: a spawn placed there is not placed again as a quest object."""
    path = HERE.parent.parent / 'assets/local_realm/catalog/iobjects.pack'
    if not path.exists():
        return set()
    return {oid & ~0x20000000 for oid, r in read_pack(path).items() if r.get('world')}


def port_hostile():
    """4.1263 the admitted creature ports that turn themselves hostile (creature_ports.json "turnsHostile": Lord Gregor
    Lescovar's FACTION_MONSTER for himself and Marzon at The Attack!'s end) - a kill objective on the creature."""
    ports_path, report_path = HERE / 'creature_ports.json', HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    if not ports_path.exists() or not report_path.exists():
        return set()
    admitted = set(json.loads(report_path.read_text()).get('creaturePorts', {}).get('admitted', []))
    out = set()
    for port in json.loads(ports_path.read_text())['ports']:
        if port['entry'] in admitted:
            out |= {port['entry']} if port.get('turnsHostile') else set()
            out |= set(port.get('hostileSummons', ()))  # 4.1399 the summons it turns hostile (Twiggy's Big Will)
    return out


def port_items():
    """4.1249 the items an admitted creature port gives a character (creature_ports.json "items": the Maiden of
    Ashwood Lake's Ashwood Brand)."""
    ports_path, report_path = HERE / 'creature_ports.json', HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    if not ports_path.exists() or not report_path.exists():
        return set()
    report = json.loads(report_path.read_text()).get('creaturePorts', {})
    admitted = set(report.get('admitted', []))
    registry = json.loads(ports_path.read_text())
    triggers = set(report.get('areaTriggers', []))  # 4.1534 an admitted area trigger port's items (at_stormwright_shelf)
    return {i for port in registry['ports'] if port['entry'] in admitted for i in port.get('items', [])} | \
        {i for t in registry.get('areaTriggers', []) if t['id'] in triggers for i in t.get('items', [])}


def port_event_quests():
    """P15 the quests an admitted area trigger port completes (creature_ports.json "areaTriggers" "quests": Player::
    AreaExploredOrEventHappens in the script - at_celestial_planetarium_enterance, ulduar.cpp:545-547, The Celestial
    Planetarium 13607 / its 25-player heroic 13816 by the instance's raid size)."""
    ports_path, report_path = HERE / 'creature_ports.json', HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    if not ports_path.exists() or not report_path.exists():
        return set()
    triggers = set(json.loads(report_path.read_text()).get('creaturePorts', {}).get('areaTriggers', []))
    return {q for t in json.loads(ports_path.read_text()).get('areaTriggers', []) if t['id'] in triggers for q in t.get('quests', [])}


def level_mail_items():
    """4.1545 item -> the race masks of the level letters (mail_level_reward, Player::GiveLevel's MailDraft) that carry it:
    include/game/local_level_mail_generated.inc's itemId column (generate_level_mail.py) - the Riding Training Pamphlets."""
    path = HERE.parent.parent / 'include/game/local_level_mail_generated.inc'
    out = defaultdict(set)
    if path.exists():
        for m in re.finditer(r'^\{(\d+)u,(\d+)u,\d+u,.*,(\d+)u,(\d+)u\},$', path.read_text(), re.M):
            if int(m.group(3)) and int(m.group(4)):
                out[int(m.group(3))].add(int(m.group(2)))
    return out


def port_escorts():
    """4.1206 the admitted creature ports that walk an escort path (creature_ports.json "escort")."""
    ports_path, report_path = HERE / 'creature_ports.json', HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    if not ports_path.exists() or not report_path.exists():
        return set()
    admitted = set(json.loads(report_path.read_text()).get('creaturePorts', {}).get('admitted', []))
    return {port['entry'] for port in json.loads(ports_path.read_text())['ports'] if port['entry'] in admitted and port.get('escort')}


def port_followers():
    """4.1386 the admitted creature ports a character's item summons to follow it (creature_ports.json "follower":
    npc_jenny, Fezzix's Pack Mule): their summon is the use's work."""
    ports_path, report_path = HERE / 'creature_ports.json', HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    if not ports_path.exists() or not report_path.exists():
        return set()
    admitted = set(json.loads(report_path.read_text()).get('creaturePorts', {}).get('admitted', []))
    return {port['entry'] for port in json.loads(ports_path.read_text())['ports'] if port['entry'] in admitted and port.get('follower')}


def sold_recipe_spells(items, vendors, present):
    """4.1171 the recipe spells a catalog recipe item teaches (teachRecipe, 3.37: Player::CastItemUseSpell's
    learning case) that a merchant in the world sells."""
    # 4.1222 or that a container such a merchant sells yields (the Bountiful Cookbook's Pilgrim's Bounty recipes).
    boxed = {row['itemId'] for e, r in items.items() if r.get('contents') and any(v in present for v in vendors.get(e, ()))
             for row in r['contents']}
    return {r['teachRecipe']['spellId'] for e, r in items.items()
            if r.get('teachRecipe') and (any(v in present for v in vendors.get(e, ())) or e in boxed)}


def other_source_items(catalog, tables, factions, quests, npcs, chest_items, items, use_creates, contents=None, rewarded=None,
                       taught=None):
    """2.85: the collected items no creature loot or chest carries and where
    they come from instead: 'vendor', 'craft', 'use', 'container' (2.88) or
    'reward' (2.94: another catalog quest rewards it) (item -> kind)."""
    looted = {s['itemId'] for n in npcs.values() for s in n.get('loot', [])}
    spawned = {row[1] for rows in read_spawns(catalog).values() for row in rows}
    vendors = vendor_sources(HERE.parent.parent / 'include/game/local_vendor_stock_generated.inc')
    crafted = factions.crafted_items(HERE.parent.parent / 'include/game', sold_recipe_spells(items, vendors, spawned) | port_taught_recipes())
    fished = fishing_items(HERE.parent.parent / 'include/game/local_salvage_loot_generated.inc')  # 4.1156
    fished |= fishing_hole_items(HERE.parent.parent / 'include/game')  # 4.1684 the placed fishing holes' loot
    smart_given = smart_created_items(HERE.parent.parent / 'include/game', factions.spells,  # 4.1157
                                      summoned_goober_creates(HERE.parent.parent / 'include/game', tables, factions.spells,
                                                              factions.scripted_spells | factions.named_spells))  # 4.1732
    summoned_chests = summoned_chest_items(tables)  # 4.1170
    disenchanted = fishing_items(HERE.parent.parent / 'include/game/local_salvage_loot_generated.inc', (0,))  # 4.1171
    made = {r['itemId'] for r in use_creates.values()}
    out = {}
    for q in quests.values():
        for o in q['objectives']:
            item = o['entry']
            if o['type'] != 'collect' or item in looted or chest_items.get(item) or item in out:
                continue
            if q.get('startItem', {}).get('itemId') == item or q.get('starterItem', {}).get('itemId') == item:
                continue
            if any(v in spawned and v in npcs for v in vendors.get(item, ())):
                out[item] = 'vendor'
            elif crafted.get(item):
                out[item] = 'craft'
            elif item in fished:
                out[item] = 'fishing'  # 4.1156
            elif any(isinstance(v, tuple) or (v in spawned and v in npcs) for v in smart_given.get(item, ())):  # 4.1381 a placed object's row
                out[item] = 'smart'  # 4.1157
            elif item in summoned_chests:
                out[item] = 'summonedChest'  # 4.1170
            elif item in disenchanted:
                out[item] = 'disenchant'  # 4.1171
            elif item in made:
                out[item] = 'use'
            elif any(any(r['itemId'] == item for r in rows) for rows in (contents or {}).values()):
                out[item] = 'container'  # 2.88
            elif item in (rewarded or {}):
                out[item] = 'reward'  # 2.94
            elif item in (taught or {}):
                out[item] = 'recipe'  # 3.37
    return {str(k): v for k, v in sorted(out.items())}


def lock_rows(dbc: Path):
    """2.71: every Lock.dbc row (extract_lock_rows.py layout); lock_rows.json
    carries only the rows of the reviewed region."""
    return {lid: {'id': lid, 'type': list(v[1:9]), 'index': list(v[9:17]), 'skill': list(v[17:25])}
            for lid, v in dbc_rows(dbc / 'Lock.dbc').items()}


SCHEDULED_EVENTS = set()
OBJECT_EXTRA_EVENTS = {}  # 4.1795 a spawn guid's further scheduled events (object_event)


def object_event(spawn_guid, memberships):
    """2.73: (ok, event) for a gameobject spawn's calendar membership: no
    membership (0), or one positive membership in a scheduled world event
    (patch_event_spawn_catalog.scheduled_events) - the object then stands only
    while that event runs."""
    ids = memberships.get(spawn_guid)
    if not ids:
        return True, 0
    if len(ids) == 1 and next(iter(ids)) in SCHEDULED_EVENTS:
        return True, next(iter(ids))
    # 4.1795 several positive memberships: GameEventMgr::GameEventUnspawn keeps the object while another of its events
    # runs (hasGameObjectActiveEventExcept), so it stands while any of them runs - the Midsummer / Love is in the Air
    # hanging doors, the Call to Arms signposts, New Year's and Brewfest's party tables, hay bales and kegs. The first
    # scheduled one is the record's 'event', the other scheduled ones its 'events' (write_quest_objects); a membership
    # in an event the realm never runs adds nothing (it never starts).
    scheduled = sorted(e for e in ids if e in SCHEDULED_EVENTS)
    if scheduled and all(e > 0 for e in ids):
        if len(scheduled) > 1:
            OBJECT_EXTRA_EVENTS[spawn_guid] = scheduled[1:]
        return True, scheduled[0]
    return False, 0


def object_memberships(tables):
    out = defaultdict(set)
    for r in tables['game_event_gameobject']:
        out[r['guid']].add(r['evententry'])
    return out


def inert_trap(trap, templates):
    """2.84: a chest's linked trap (data7) that does nothing the realm would
    have to model: a GAMEOBJECT_TYPE_TRAP without a spell (data3), AI or
    script - the sparkle and dummy traps quest objects carry. A trap that
    casts (ambush summons, poison clouds) still refuses its chest."""
    if not trap:
        return True
    t = templates.get(trap)
    return bool(t) and t['type'] == 6 and (not t['data3'] or t['data3'] in INERT_DUMMY_SPELLS or t['data3'] in INERT_TRAP_MARKER_AURAS) and \
        not t['ainame'] and not t['scriptname']


# 4.1417 a trap's unscripted SPELL_AURA_DUMMY on the opener that no condition, SpellScript or SmartAI row reads: the
# Harvested Blight Crystal's 52261 (a visual marker) - nothing the realm keeps.
INERT_TRAP_MARKER_AURAS = frozenset({52261})
# 4.1243 the spells whose every effect is a DUMMY (3) nothing hears: no SpellScript or spell_scripts row, no
# condition picking its targets, no SmartAI SPELLHIT row - cast by an object (a trap's data3, a goober's data10)
# they do nothing the realm has to model (Cosmetic Explosion Trap's Explosion 62987).
INERT_DUMMY_SPELLS = set()
# 4.1810 Spell::EffectScriptEffect's Mug Transformation (41931, the Brewfest Festive Kegs' and Wagons' data10) sits in a
# /* ... */ block in 4e80596 (SpellEffects.cpp): the spell does nothing.
SCRIPT_EFFECT_COMMENTED_OUT = frozenset({41931})


def load_inert_dummy_spells(tables, factions):
    from generate_npc_spell_profiles import SCRIPT_EFFECT_CODED  # 4.1283
    heard = {r['event_param1'] for r in tables.get('smart_scripts', ()) if r['event_type'] in (8, 22)}
    heard |= {r['sourceentry'] for r in tables.get('conditions', ()) if r['sourcetypeorreferenceid'] in (13, 17)}
    INERT_DUMMY_SPELLS.clear()
    # 4.1284 the serverside spells (spell_dbc) too - the Grove Seedling's unheard dummy 36024.
    from generate_npc_spell_profiles import serverside_spells
    every = dict(serverside_spells())
    every.update(factions.spells)
    for spell, row in every.items():
        effects = [row[71 + k] for k in range(3) if row[71 + k]]
        # 4.1283 or a SCRIPT_EFFECT (77) no spell_scripts row, SpellScript or coded effect handles (Spell::EffectScriptEffect
        # does nothing): the Rune Plate Prophecies, Correct Tracks' plain casts.
        # 4.1810 SCRIPT_EFFECT_COMMENTED_OUT: a case of Spell::EffectScriptEffect commented out in 4e80596 handles nothing.
        coded = spell in SCRIPT_EFFECT_CODED and spell not in SCRIPT_EFFECT_COMMENTED_OUT
        inert = all(e == 3 or (e == 77 and not factions.spell_script_rows.get(spell) and not coded)
                    for e in effects)
        # 4.1971 not a goober spell whose possession is a linked spell (GOOBER_NEARBY_POSSESS: the Fel Reaver Controllers' DUMMY
        # casts 38003 through spell_linked_spell).
        if effects and inert and spell not in factions.scripted_spells and spell not in heard and spell not in GOOBER_NEARBY_POSSESS:
            INERT_DUMMY_SPELLS.add(spell)


# 4.1118 the herb traps the runtime casts at the looter (kLocalChestTrapCasts): Dreaming Glory,
# Netherbloom, Mana Thistle.
REVIEWED_CHEST_TRAP_SPELLS = frozenset({28698, 28702, 28718, 61712,  # 4.1340 the Easter Egg Trap's 61712
                                        # 4.1684 the lockbox traps' auras at the looter (unscripted APPLY_AURA at TARGET_UNIT_TARGET_ANY):
                                        # Touch of Zanzil 9991 (the Duskwood Chest, Gallywix's Lockbox) and Haunted 18347 (Davil's Libram).
                                        9991, 18347,
                                        # 4.1735 the Strange Lockbox Agility Trap (177793, linked to the Strange Lockboxes 177792 /
                                        # 177794 that hold the Half Pendant of Aquatic Agility for Trial of the Sea Lion 30 / 272):
                                        # 19727, an unscripted MOD_INCREASE_SWIM_SPEED -50 % at the looter (TARGET_UNIT_TARGET_ENEMY).
                                        19727})


# P16 a summon spell whose SpellScript only prevents an effect by chance: {spell: [percent each effect summons]} -
# spell_zulfarrak_summon_zulfarrak_zombies (instance_zulfarrak.cpp: EFFECT_0 prevented 30 %, EFFECT_1 40 %).
SCRIPTED_SUMMON_CHANCES = {10247: (70, 60)}


def chest_trap_summons(factions):
    """4.1193 trap spell -> {entry, count, durationMs}: a linked trap whose spell only summons a wild creature
    (SUMMON, SummonProperties category 0 type 0, not personal) at the trap (TARGET_DEST_CASTER 18 or
    TARGET_DEST_CASTER_SUMMON 32) - the Serpentbloom Snapper, the Deepmoss Venomspitters."""
    props = dbc_rows(factions.dbc / 'SummonProperties.dbc')
    durations = dbc_rows(factions.dbc / 'SpellDuration.dbc')
    out = {}
    # 4.1431 the serverside spells too (spell_dbc: the Cursed Egg trap's 38854, a Malevolent Hatchling).
    from generate_npc_spell_profiles import serverside_spells
    every = dict(serverside_spells())
    every.update(factions.spells)
    for spell, row in every.items():
        effects = [k for k in range(3) if row[71 + k]]
        # P16 the effects may summon different creatures (Summon Zul'Farrak Zombies 10247: 7286 and 7276 - the Shallow Graves):
        # each SUMMON effect is its own Spell::EffectSummonType, so one of each, listed in `entries`.
        if not effects or (spell in factions.scripted_spells and spell not in SCRIPTED_SUMMON_CHANCES) or any(
                row[71 + k] != 28 or (row[86 + k], row[89 + k]) not in ((18, 0), (32, 0)) or row[110 + k] <= 0 or
                props.get(row[113 + k]) is None or props[row[113 + k]][1] or
                props[row[113 + k]][3] or props[row[113 + k]][5] & 0x10 for k in effects):
            continue
        duration = durations.get(row[40])
        duration_ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
        if row[40] and duration_ms == 0:
            continue
        out[spell] = {'entry': row[110 + effects[0]], 'count': len(effects), 'durationMs': min(max(0, duration_ms), 86400000)}
        if len({row[110 + k] for k in effects}) > 1:
            out[spell]['entries'] = [row[110 + k] for k in effects]
        if spell in SCRIPTED_SUMMON_CHANCES:
            out[spell]['chances'] = list(SCRIPTED_SUMMON_CHANCES[spell])
    return out


def smart_chest(entry, smart_rows, trap_summons):
    """4.1195 a SmartGameObjectAI chest whose every row is SMART_EVENT_GO_LOOT_STATE_CHANGED to GO_ACTIVATED (70, 2):
    RESPAWN_TARGET of itself (70: GameObject::SetRespawnTime) and a summon spell (chest_trap_summons) it CASTs
    (11, at itself) or its looter casts (INVOKER_CAST 134) - with the event chance. {respawnMs?, trapSummon?} or None."""
    rows = smart_rows.get(entry, ())
    out = {}
    if not rows:
        return None
    for r in rows:
        if r['event_type'] != 70 or r['event_param1'] != 2 or r['link'] or r['event_phase_mask'] or r['event_flags'] & ~1 or \
                not 0 < r['event_chance'] <= 100:
            return None
        if r['action_type'] == 70 and r['target_type'] == 1 and 0 < r['action_param1'] <= 86400 and r['event_chance'] == 100 and \
                'respawnMs' not in out:
            out['respawnMs'] = r['action_param1'] * 1000
        elif ((r['action_type'] == 11 and r['target_type'] == 1) or (r['action_type'] == 134 and r['target_type'] == 7)) and \
                r['action_param1'] in (trap_summons or {}) and 'trapSummon' not in out:
            out['trapSummon'] = dict(trap_summons[r['action_param1']], **({'chancePct': r['event_chance']} if r['event_chance'] < 100 else {}))
        else:
            return None
    return out


def reviewed_chest_trap(trap, templates):
    """4.1118 the spell of a chest's linked trap the runtime reproduces, else 0."""
    t = templates.get(trap) if trap else None
    if not t or t['type'] != 6 or t['ainame'] or t['scriptname'] or t['data3'] not in REVIEWED_CHEST_TRAP_SPELLS:
        return 0
    return t['data3']


def reviewed_object_spawns(path=HERE.parent.parent / 'assets/local_realm/reviewed_original_content.json'):
    """3.34: the (map, entry, x, y, z) of the objects the reviewed original
    content already places (compile_reviewed_original_content.py)."""
    if not path.exists():
        return set()
    return {(g['mapId'], g['entry'], round(g['x'], 2), round(g['y'], 2), round(g['z'], 2))
            for g in json.loads(path.read_text()).get('gameObjects', ())}


SKILL_RIDING = 762  # 4.1121 Player::SatisfyQuestSkill reads the riding skill too
MAX_CHEST_REFERENCE_DEPTH = 4  # 4.1116 as patch_instance_catalog's boss loot
# 4.1119 a chest table above the record's 192 rows (the world treasure chests' 200 - 1411) is carried once
# in oloot.pack (keyed by gameobject_loot_template entry) and named by the record's lootId.
MAX_SHARED_LOOT_ROWS = 2048
SHARED_CHEST_LOOT = {}


def chest_loot_with_references(loot_id, loot, reference_loot, max_rows=192):
    """4.1116 LootTemplate::Process of a gameobject_loot_template whose rows name
    reference_loot_template entries (LootStoreItem::reference, processed MaxCount times):
    (rows, {reference: rows}, reason) in the catalog's row form - a reference row carries
    'reference' and no item; loot mode 1 alone; at most four levels."""
    def convert(rows):
        out = []
        for row in sorted(rows, key=lambda r: (r['groupid'], r['item'], r['reference'])):
            if row['lootmode'] != 1 or row['mincount'] < 1 or row['maxcount'] < row['mincount'] or row['maxcount'] > 255:
                return None
            if row['groupid'] == 0 and row['chance'] <= 0:
                return None
            entry = {'chance': row['chance'], 'group': row['groupid'], 'minCount': row['mincount'], 'maxCount': row['maxcount']}
            if row['reference']:
                if row['reference'] < 0 or row['questrequired']:
                    return None
                entry['reference'] = row['reference']
            else:
                entry['itemId'] = row['item']
                if row['questrequired']:
                    entry['questRequired'] = True
            out.append(entry)
        return out
    rows = loot.get(loot_id, [])
    if not rows:
        return None, None, "missing loot template"
    table = convert(rows)
    if table is None:
        return None, None, "unsupported loot row"
    refs, pending = {}, [(r['reference'], 1) for r in table if 'reference' in r]
    while pending:
        ref, level = pending.pop()
        if ref in refs:
            continue
        if level > MAX_CHEST_REFERENCE_DEPTH or not reference_loot.get(ref):
            return None, None, "unsupported loot reference"
        converted = convert(reference_loot[ref])
        if converted is None:
            return None, None, "unsupported loot row"
        refs[ref] = converted
        pending += [(r['reference'], level + 1) for r in converted if 'reference' in r]
    if len(table) > max_rows or any(len(v) > max_rows for v in refs.values()):
        return None, None, "loot template too large"
    return table, refs, None


_HANDLED_EVENTS = []


def handled_event_ids(tables):
    """4.1190 the events something runs: event_scripts rows (carried or not), SMART_EVENT_GO_EVENT_INFORM (71).
    Another event does nothing (Map::ScriptsStart finds no rows) - 4.1193 an open-world object's too."""
    if not _HANDLED_EVENTS:
        with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'world_script_source_sql.tar.gz') as tar:
            tar.extract('event_scripts.sql', directory, filter='data')
            handled = {r['id'] for r in sql_rows(Path(directory) / 'event_scripts.sql', 'event_scripts')}
        handled |= {r['event_param1'] for r in tables.get('smart_scripts', ()) if r['event_type'] == 71}
        _HANDLED_EVENTS.append(frozenset(handled))
    return _HANDLED_EVENTS[0]


def quest_chests(tables, items, instance_maps, locks, carried_events=frozenset(), trap_summons=None):
    """2.71: GAMEOBJECT_TYPE_CHEST spawns any character may open and loot:
    a displayed template without AI or script, the normal spawn of the
    baseline phase, no calendar event, the first spawn of a pool, an open
    lock (no key; 3.34: or a herbalism / mining skill - a resource node),
    a positive respawn, no looted event (4.1164: or one the realm runs), no linked
    trap that acts (inert_trap; 2.84), and a supported loot template - a
    restocking chest that stays refills after its restock time (2.84) (compile_reviewed_original_content
    rules; the chest's quest id (data8) is carried as its gate). Returns
    ({spawn guid: object record}, {item: [spawn guids]})."""
    from compile_reviewed_original_content import _lock_requirement, _loot_rows
    templates = {r['entry']: r for r in tables['gameobject_template']}
    addons = {r['entry']: r for r in tables['gameobject_template_addon']}
    loot = defaultdict(list)
    for r in tables['gameobject_loot_template']:
        loot[r['entry']].append(r)
    reference_loot = defaultdict(list)
    for r in tables['reference_loot_template']:
        reference_loot[r['entry']].append(r)
    events = object_memberships(tables)
    pool_first, pooled = {}, {}
    for r in sorted(tables['pool_gameobject'], key=lambda r: r['guid']):
        pool_first.setdefault(r['pool_entry'], r['guid'])
        pooled[r['guid']] = r['pool_entry']
    records, by_item = {}, defaultdict(list)
    accepted_pools = set()
    # 4.1340 a pool keeps max_limit members spawned (PoolGroup::SpawnObject): its first members that pass every check,
    # up to that many, none at an accepted member's spot (a spot's alternative objects share it).
    pool_limits, pool_kept = _object_pool_limits(), defaultdict(list)
    reviewed = reviewed_object_spawns()
    world_guids = world_script_object_guids()  # 4.1725
    smart_rows = defaultdict(list)
    for r in tables.get('smart_scripts', ()):
        if r['source_type'] == 1 and r['entryorguid'] > 0:
            smart_rows[r['entryorguid']].append(r)
    for spawn in sorted(tables['gameobject'], key=lambda r: r['guid']):
        t = templates.get(spawn['id'])
        smart = smart_chest(spawn['id'], smart_rows, trap_summons) if t and t['ainame'] == 'SmartGameObjectAI' else None
        # 4.1717 a SmartGameObjectAI chest the reviewed rule does not cover, whose script the generator installed (the Massive
        # Treasure Chest 185220: GO_STATE_CHANGED to GO_ACTIVATED summons its creature group): the runtime hands the loot
        # state to the installed script (smartLoot) - its rows run there, nothing of them is carried on the record.
        if smart is None and t and t['ainame'] == 'SmartGameObjectAI' and t['type'] == 3 and spawn['id'] in installed_go_scripts():
            # 4.1725 unless the instance catalog already places the spawn as a world script object (a SmartAI row reaches
            # it: the Azsharite Formations' Felhound Tracker). Placing it here too made patch_instance_catalog drop it on
            # the next regen (it skips spawns qobjects.pack holds), which uninstalled the script and refused 3602 - every
            # second regen flipped. One owner per spawn keeps the chain idempotent.
            if spawn['guid'] in world_guids:
                continue
            smart = {'smartLoot': True}
        if not t or t['type'] != 3 or not t['displayid'] or (t['ainame'] and smart is None) or t['scriptname'] or spawn['scriptname']:
            continue
        scheduled, event = object_event(spawn['guid'], events)
        # 4.1067 a chest of another phase too: seen by the characters in one of its phases (WorldObject::InSamePhase).
        if spawn['spawnmask'] != 1 or not spawn['phasemask'] or spawn['map'] in instance_maps or not scheduled:
            continue
        # 4.1232 a pool's representative: its first spawn that passes every check below (accepted_pools), not
        # its first spawn - a pool mixing chests with other objects kept none of its chests.
        if spawn['guid'] in pooled and pooled[spawn['guid']] in accepted_pools and \
                (len(pool_kept[pooled[spawn['guid']]]) >= pool_limits[pooled[spawn['guid']]] or
                 any((spawn['position_x'] - x) ** 2 + (spawn['position_y'] - y) ** 2 < 4.0 for x, y in pool_kept[pooled[spawn['guid']]])):
            continue
        # 4.1153 a spawntimesecs of 0 (spawned by default, no respawn delay): GameObject::Update's
        # GO_JUST_DEACTIVATED returns the looted chest to GO_READY at once (respawnMs 0: never depleted).
        if spawn['guid'] >= QUEST_OBJECT_ID_BIT or spawn['spawntimesecs'] < 0 or spawn['spawntimesecs'] > 86400:
            continue
        data = [t['data%d' % i] for i in range(24)]
        requirement, reason = _lock_requirement(data[0], locks)
        key = key_item_lock(data[0], locks) if reason else 0  # 4.1097 a chest its key opens
        if reason and not key:
            continue
        if key:
            requirement = (0, 0, [])
        rows, reason = _loot_rows(data[1], loot)
        refs = {}
        if reason == "unsupported loot row":
            # 4.1116 the rows that name reference_loot_template entries (the TBC and
            # Northrend ore and herb nodes' gems and motes, many chests).
            rows, refs, reason = chest_loot_with_references(data[1], loot, reference_loot)
        shared = False
        if reason == "loot template too large":
            rows, refs, reason = chest_loot_with_references(data[1], loot, reference_loot, MAX_SHARED_LOOT_ROWS)
            shared = reason is None  # 4.1119
        trap_spell = 0 if inert_trap(data[7], templates) else reviewed_chest_trap(data[7], templates)
        # 4.1193 or a trap that summons (chest_trap_summons): its creatures at the chest.
        trap_t = templates.get(data[7]) if data[7] else None
        trap_summon = (trap_summons or {}).get(trap_t['data3']) if trap_t and trap_t['type'] == 6 and not trap_t['ainame'] and \
            not trap_t['scriptname'] and not trap_spell and not inert_trap(data[7], templates) else None
        if data[6] and data[6] not in carried_events and data[6] not in handled_event_ids(tables):
            data[6] = 0  # 4.1193 a looted event nothing handles
        if reason or (data[6] and data[6] not in carried_events) or data[4] > 1 or data[5] > 1 or not (inert_trap(data[7], templates) or trap_spell or trap_summon):
            continue
        rows = [r for r in rows if r.get('itemId', 0) in items or 'reference' in r]
        refs = {k: [r for r in v if r.get('itemId', 0) in items or 'reference' in r] for k, v in refs.items()}
        # A reference whose rows all went (unknown items) yields nothing: drop it and the rows naming it.
        while True:
            empty = {k for k, v in refs.items() if not v}
            if not empty:
                break
            for k in empty:
                del refs[k]
            rows = [r for r in rows if r.get('reference') not in empty]
            refs = {k: [r for r in v if r.get('reference') not in empty] for k, v in refs.items()}
        flags = addons.get(spawn['id'], {}).get('flags', 0)
        # 4.1417 bits above GO_FLAG_DESTROYED (0x400) name no GameObjectFlags value (the New Avalon Patrol Schedule's and
        # Iron Chain's 0x640004): the reference sets them into GAMEOBJECT_FLAGS and nothing reads them.
        flags &= 0x7ff
        if not rows or flags & ~(GO_FLAG_INTERACT_COND | GO_FLAG_NODESPAWN | GO_FLAG_LOCKED):
            continue
        if flags & GO_FLAG_INTERACT_COND and not any(r.get('questRequired') for r in rows):
            continue
        if not all(map(lambda v: abs(v) < 1e6, (spawn['position_x'], spawn['position_y'], spawn['position_z']))) or \
                not MIN_OBJECT_SIZE <= t['size'] <= 10:
            continue
        if spawn['guid'] in pooled:
            accepted_pools.add(pooled[spawn['guid']])
            pool_kept[pooled[spawn['guid']]].append((spawn['position_x'], spawn['position_y']))
        record = {'id': QUEST_OBJECT_ID_BIT | spawn['guid'], 'entry': spawn['id'], 'name': clean(t['name'])[:96] or 'Chest',
                  'displayId': t['displayid'], 'scale': round(t['size'], 4), 'mapId': spawn['map'],
                  'x': round(spawn['position_x'], 3), 'y': round(spawn['position_y'], 3), 'z': round(spawn['position_z'], 3),
                  'orientation': round(spawn['orientation'], 4), 'lootTable': rows,
                  'respawnMs': spawn['spawntimesecs'] * 1000}
        if shared:
            # 4.1119 the table once in oloot.pack.
            SHARED_CHEST_LOOT[data[1]] = {'lootTable': rows, **({'lootRefs': {str(k): v for k, v in sorted(refs.items())}} if refs else {})}
            record.pop('lootTable')
            record['lootId'] = data[1]
        elif refs:
            record['lootRefs'] = {str(k): v for k, v in sorted(refs.items())}  # 4.1116
        if trap_spell:
            record['trapSpell'] = trap_spell  # 4.1118
        if trap_summon:
            record['trapSummon'] = trap_summon  # 4.1193
        if smart:
            record.update(smart)  # 4.1195
        if data[6]:
            record['useEvent'] = data[6]  # 4.1164 WorldSession::DoLootRelease: ScriptsStart(chest.eventId, player, go)
        if event:
            record['event'] = event
        if spawn['phasemask'] != 1:
            record['phaseMask'] = spawn['phasemask']  # 4.1067
        if data[3] != 1 and data[2]:
            # 2.84: chestRestockTime - a chest that stays (not consumable)
            # empties when looted and refills after data2 seconds
            # (GameObject::Update, GO_JUST_DEACTIVATED -> restock).
            record['respawnMs'] = min(86400, data[2]) * 1000
        elif data[3] != 1:
            record['persistent'] = True
        if flags & GO_FLAG_INTERACT_COND:
            record['questLootOnly'] = True
        if key:
            record['keyItem'] = key
        if requirement[0]:
            # 3.34: a herbalism / mining lock - a gathering node the skill (and
            # for ore a mining pick) opens (Spell::CanOpenLock's skill case).
            record.update({'kind': 'resource', 'requiredSkillId': requirement[0], 'requiredSkill': requirement[1]})
            if requirement[2]:
                record['toolItemIds'] = requirement[2]
        # 3.34: a spawn the reviewed content already places stays a source of
        # its items but is not placed a second time (one chest, one loot).
        if (spawn['map'], spawn['id'], round(spawn['position_x'], 2), round(spawn['position_y'], 2),
                round(spawn['position_z'], 2)) not in reviewed:
            records[spawn['guid']] = record
        for r in rows + [x for v in refs.values() for x in v]:
            if 'itemId' in r:
                by_item[r['itemId']].append(spawn['guid'])
    return records, by_item


# 2.85: SmartGameObjectAI rows a quest-giver object may carry. REWARD_QUEST
# (20) -> SEND_GO_CUSTOM_ANIM (93) is a visual. GOSSIP_SELECT (62) -> CAST /
# INVOKER_CAST (11 / 134) of a spell that credits and creates nothing, with
# its LINK (61) -> CLOSE_GOSSIP (72), is an option of the object's gossip menu,
# which the realm does not show for objects (the Midsummer bonfires' Stamp
# Out Bonfire). Quest credit, summons and despawns still refuse the object.
QUEST_CREDIT_EFFECTS = {16, 24, 90, 134}


# 4.1673 a quest-giver object's scene (the Archivum Console's Archivum System lines and keeper images, Hodir's Helm's
# Helm Sparkle Bunnies): its quest reward, gossip select, gossip hello and data set rows only talk (1), summon a timed
# image (12, TEMPSUMMON_TIMED_DESPAWN), set data (45: the told creature's scene), flag the object (104), reset (78),
# close the gossip (72) or call a timed action list (80) made of those. The realm does not play the scene (the object
# hands out and takes its quests like an AI-less one); a credit, cast, despawn or object summon still refuses it.
SCENE_OBJECT_EVENTS = {20, 38, 61, 62, 64}
SCENE_OBJECT_ACTIONS = {1, 45, 72, 78, 104}


def scene_action(r, action_lists, depth=0):
    action = r['action_type']
    if action in SCENE_OBJECT_ACTIONS:
        return True
    if action == 12:
        return r['action_param2'] == 3 and 0 < r['action_param3'] <= 300000
    if action == 80 and action_lists is not None and depth < 2:
        rows = action_lists.get(r['action_param1'])
        return bool(rows) and all(x['event_type'] == 0 and scene_action(x, action_lists, depth + 1) for x in rows)
    return False


def presentable_object_ai(rows, spells, action_lists=None):
    if not rows:
        return False
    for r in rows:
        event, action = r['event_type'], r['action_type']
        if event == 20 and action == 93:
            continue
        if action_lists is not None and event in SCENE_OBJECT_EVENTS and scene_action(r, action_lists):
            continue  # 4.1673
        if event == 61 and action == 72:
            continue
        if event == 62 and action in (11, 134):
            row = spells.get(r['action_param1'])
            if row is not None and not any(row[71 + k] in QUEST_CREDIT_EFFECTS for k in range(3)):
                continue
        return False
    return True


def quest_giver_spawns(tables, instance_maps, instances=False):
    """3.08: the GAMEOBJECT_TYPE_QUESTGIVER spawns the catalog can place, any AI:
    a displayed template without a C++ script, the normal spawn of the
    baseline phase, no calendar event but a scheduled one, the first spawn of
    a pool, open world (3.09: `instances` - the instance maps' instead, the
    instance catalog's spawns), a sane size: [(spawn, template, event)]."""
    templates = {r['entry']: r for r in tables['gameobject_template']}
    events = object_memberships(tables)
    pool_first, pooled = {}, {}
    for r in sorted(tables['pool_gameobject'], key=lambda r: r['guid']):
        pool_first.setdefault(r['pool_entry'], r['guid'])
        pooled[r['guid']] = r['pool_entry']
    out = []
    for spawn in sorted(tables['gameobject'], key=lambda r: r['guid']):
        t = templates.get(spawn['id'])
        if not t or t['type'] != 2 or not t['displayid'] or (t['scriptname'] and t['scriptname'] not in PORTED_GOSSIP_OBJECTS | PORTED_QUESTGIVER_OBJECTS) or spawn['scriptname']:
            continue
        scheduled, event = object_event(spawn['guid'], events)
        if instances:
            # 4.1562 or one of a scheduled world event whose script the realm ports (the Pumpkin Shrine, Hallow's End): it
            # stands while the event runs (the instance catalog's record carries the event, LocalGameplay::questObjectPresent).
            if spawn['map'] not in instance_maps or not spawn['spawnmask'] & 1 or not spawn['phasemask'] & 1 or \
                    (event and t['scriptname'] not in PORTED_QUESTGIVER_OBJECTS):
                continue
        # 4.1396 an open-world quest giver of another phase too: seen by the characters in one of its phases
        # (WorldObject::InSamePhase), as 4.1067's chests - the Saronite Bomb Stack (A Short Fuse, phases 2 and 8).
        elif spawn['spawnmask'] != 1 or not spawn['phasemask'] or spawn['map'] in instance_maps or not scheduled:
            continue
        if spawn['guid'] in pooled and pool_first[pooled[spawn['guid']]] != spawn['guid']:
            continue
        if spawn['guid'] >= QUEST_OBJECT_ID_BIT or spawn['spawntimesecs'] < 0 or not MIN_OBJECT_SIZE <= t['size'] <= QUESTGIVER_MAX_SIZE:
            continue
        out.append((spawn, t, event))
    return out


def installed_world_object_scripts(report_path=None, key='worldOwners'):
    """3.08: the open-world object scripts generate_npc_spell_profiles.py
    installed (SmartGameObjectAI owners: an entry, or a spawn as -guid);
    3.09: `key` 'installed' for every installed owner (the instance ones)."""
    path = report_path or HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    if not path.exists():
        return set()
    return set(json.loads(path.read_text()).get('objectScripts', {}).get(key, ()))


def instance_key_items(catalog: Path):
    """3.09: the key items the instance catalog's objects ask for (iobjects
    keyItem): an item whose use creates one is carried (the Staff of
    Prehistoria from the Gni'kiv Medallion and the Shaft of Tsol)."""
    path = catalog / 'iobjects.pack'
    if not path.exists():
        return set()
    return {r['keyItem'] for r in read_pack(path).values() if r.get('keyItem')}


def instance_chest_items(catalog: Path):
    """3.33: {item: [object ids]} of the instance catalog's chests (iobjects.pack,
    patch_instance_catalog.instance_chest: an open lock, a supported loot
    template) - a character loots them in the instance like an open-world
    quest chest."""
    path = catalog / 'iobjects.pack'
    out = defaultdict(list)
    if path.exists():
        for r in read_pack(path).values():
            if r.get('kind') == 'chest' and r.get('usable') and r.get('lootTable'):
                # 4.1442 the reference rows' items too (lootRefs), and a gathering node's (resource: its skill opens it).
                for row in r['lootTable'] + [x for v in r.get('lootRefs', {}).values() for x in v]:
                    if 'itemId' in row:
                        out[row['itemId']].append(r['id'])
    return out


def world_script_questgivers(catalog: Path, installed_scripts):
    """4.1729 the object entries the instance catalog places as open-world quest givers (iobjects.pack kind 'questgiver',
    world) whose SmartGameObjectAI the generator installed, or that carry no script: the runtime offers and takes their
    questStarts / questEnds (localGameObjectUsable: an instanceObject with worldObject in the open world)."""
    path = catalog / 'iobjects.pack'
    if not path.exists():
        return set()
    return {r['entry'] for r in read_pack(path).values()
            if r.get('kind') == 'questgiver' and r.get('world') and (r.get('questStarts') or r.get('questEnds'))
            and r['entry'] in installed_scripts}


# 4.1730 the SmartGameObjectAI events of a quest-giver object that only answer the quest's own reward or acceptance
# (SMART_EVENT_ACCEPTED_QUEST 19, SMART_EVENT_REWARD_QUEST 20, their links 61): the Broken Trap's despawn and Fixed Trap
# summon, the Monument of Franclorn's hammer - side effects after the quest, not a condition of starting or ending it.
QUEST_EVENT_ONLY_OBJECT_EVENTS = frozenset({19, 20, 61})


def instance_catalog_questgivers(catalog: Path, tables):
    """4.1730 the quest-giver objects the instance catalog places (iobjects.pack kind 'questgiver', instance or open world;
    patch_instance_catalog.py already refused the unported C++ scripts) that stand from the start: their spawn's
    spawntimesecs not negative (a negative one waits for a script's respawn - GameObject::LoadFromDB m_spawnedByDefault -
    which is not counted here), and an AI that, if any, only answers the quest's acceptance or reward
    (QUEST_EVENT_ONLY_OBJECT_EVENTS; those side effects are not carried). The runtime offers and takes their questStarts /
    questEnds (localGameObjectUsable: an instanceObject; 4.1562 the event the record carries); counted like the instance
    givers, so qobjects.pack gets no second copy. The Broken Trap (Dire Maul, 1193), the Monument of Franclorn Forgewright
    (Blackrock Depths, 3802), the Ice Stone (the Slave Pens, Midsummer: Summon Ahune 11691)."""
    path = catalog / 'iobjects.pack'
    if not path.exists():
        return set()
    from patch_instance_catalog import INSTANCE_OBJECT_ID_BIT
    spawn_times = {g['guid']: g['spawntimesecs'] for g in tables['gameobject']}
    templates = {r['entry']: r for r in tables['gameobject_template']}
    events = defaultdict(set)
    for r in tables.get('smart_scripts', ()):
        if r['source_type'] == 1:
            events[r['entryorguid']].add(r['event_type'])
    out = set()
    for r in read_pack(path).values():
        if r.get('kind') != 'questgiver' or not (r.get('questStarts') or r.get('questEnds')):
            continue
        guid = r['id'] & ~INSTANCE_OBJECT_ID_BIT
        t = templates.get(r['entry'])
        if t is None or spawn_times.get(guid, -1) < 0:
            continue
        if t['ainame'] and (t['ainame'] != 'SmartGameObjectAI' or not events.get(r['entry']) or
                            not events[r['entry']] <= QUEST_EVENT_ONLY_OBJECT_EVENTS or events.get(-guid)):
            continue
        out.add(r['entry'])
    return out


def instance_object_events(catalog: Path):
    """4.1164 the events the instance catalog's goobers and chests run (their useEvent)."""
    path = catalog / 'iobjects.pack'
    if not path.exists():
        return set()
    return {r['useEvent'] for r in read_pack(path).values() if r.get('useEvent') and r.get('usable')}


def instance_object_credits(catalog: Path):
    """4.1760 the kill credits the instance catalog's usable goobers' own spells give their user (useSpell credits: the
    Abbey Bell Rope's Ringing)."""
    path = catalog / 'iobjects.pack'
    if not path.exists():
        return set()
    return {e for r in read_pack(path).values() if r.get('usable') for e in (r.get('useSpell') or {}).get('credits', ())}


def instance_object_summons(catalog: Path):
    """4.1774 the creatures the instance catalog's usable goobers' own spells summon (useSpell creatureEntry: the Power
    Converter's Electromental 21729)."""
    path = catalog / 'iobjects.pack'
    if not path.exists():
        return set()
    return {r['useSpell']['creatureEntry'] for r in read_pack(path).values() if r.get('usable') and (r.get('useSpell') or {}).get('creatureEntry')}


def quest_giver_objects(tables, instance_maps, spells=None, world_scripts=frozenset(), instance_scripts=None):
    """2.71: GAMEOBJECT_TYPE_QUESTGIVER spawns without AI (2.85: or only
    presentable_object_ai rows; 3.08: or a SmartGameObjectAI script the
    generator installed - SmartScript::GetScript reads the spawn's guid
    script, else its entry's) or script, the normal spawn of the baseline
    phase, no calendar event, the first spawn of a pool, open world: {entry:
    [object record without quests]}."""
    object_ai = defaultdict(list)
    action_lists = defaultdict(list)  # 4.1673
    guid_ai = set()
    for r in tables.get('smart_scripts', ()):
        if r['source_type'] == 9:
            action_lists[r['entryorguid']].append(r)
        if r['source_type'] == 1 and r['entryorguid'] > 0:
            object_ai[r['entryorguid']].append(r)
        elif r['source_type'] == 1:
            guid_ai.add(-r['entryorguid'])
    out = defaultdict(list)
    # 3.09: the instance maps' quest givers (the instance catalog places them
    # as `instance` records, which are not written to qobjects.pack): without
    # AI, or with their SmartGameObjectAI installed.
    candidates = [(spawn, t, event, False) for spawn, t, event in quest_giver_spawns(tables, instance_maps)]
    if instance_scripts is not None:
        candidates += [(spawn, t, event, True) for spawn, t, event in quest_giver_spawns(tables, instance_maps, instances=True)]
    # 4.1841 an open-world spawn the instance catalog places as a world script object (a SmartAI row reaches it by guid or
    # entry: patch_instance_catalog.world_script_targets) keeps that one record - its iobjects.pack questgiver carries the
    # quests (4.1729 / 4.1730 count it as an instance giver). Placing it here too made patch_instance_catalog drop it on the
    # next regen (it skips spawns qobjects.pack holds), which refused the row aiming at it: Malyfous's Catalogue 175927
    # (5063 / 5067 / 5068, once Finkle Einhorn's 5047 is kept) and Malyfous Darkhammer's SET_ORIENTATION at its guid 49074.
    world_guids = world_script_object_guids()
    for spawn, t, event, instance in candidates:
        if not instance and spawn['guid'] in world_guids:
            # counted as a giver only where the runtime offers its quests there (no AI, or its SmartGameObjectAI installed:
            # localGameObjectUsable, 4.1729)
            owner = -spawn['guid'] if spawn['guid'] in guid_ai else spawn['id']
            if not t['ainame'] or (t['ainame'] == 'SmartGameObjectAI' and owner in world_scripts):
                out[spawn['id']].append({'instance': True, 'entry': spawn['id']})
            continue
        record = {'instance': True} if instance else {}
        if instance and t['ainame']:
            owner = -spawn['guid'] if spawn['guid'] in guid_ai else spawn['id']
            if t['ainame'] != 'SmartGameObjectAI' or (owner not in instance_scripts and not (
                    owner > 0 and spells is not None and presentable_object_ai(object_ai.get(spawn['id']), spells, action_lists))):
                continue  # 4.1673 or only a scene
        elif t['ainame']:
            owner = -spawn['guid'] if spawn['guid'] in guid_ai else spawn['id']
            if t['ainame'] == 'SmartGameObjectAI' and owner in world_scripts:
                # 3.08: the object's respawn delay (FORCE_DESPAWN,
                # SET_GO_LOOT_STATE GO_JUST_DEACTIVATED).
                record = {'respawnMs': min(spawn['spawntimesecs'], 86400) * 1000}
            elif not (t['ainame'] == 'SmartGameObjectAI' and owner > 0 and spells is not None and
                      presentable_object_ai(object_ai.get(spawn['id']), spells, action_lists)):  # 4.1673 action lists
                continue
        if not instance and spawn['phasemask'] != 1:
            record['phaseMask'] = spawn['phasemask']  # 4.1396
        if t['scriptname'] in PORTED_GOSSIP_OBJECTS and t['data3']:
            if instance:
                continue
            record['gossipMenuId'] = t['data3']  # 4.1408
        out[spawn['id']].append({**({'event': event} if event else {}), 'id': QUEST_OBJECT_ID_BIT | spawn['guid'], 'entry': spawn['id'], 'kind': 'questgiver',
                                 'name': clean(t['name'])[:96] or 'Object', 'displayId': t['displayid'], 'scale': round(t['size'], 4),
                                 'mapId': spawn['map'], 'x': round(spawn['position_x'], 3), 'y': round(spawn['position_y'], 3),
                                 'z': round(spawn['position_z'], 3), 'orientation': round(spawn['orientation'], 4), **record})
    return out


def exploration_triggers(dbc: Path):
    """2.72: quest -> the AreaTrigger.dbc rows of areatrigger_involvedrelation
    (Player::AreaExploredOrEventHappens on entering them): map, centre,
    radius (a sphere) or box size and orientation."""
    import hashlib
    data = AREATRIGGER_SOURCE.read_bytes()
    if hashlib.sha256(data).hexdigest() != AREATRIGGER_SHA256:
        raise ValueError('Unexpected areatrigger source')
    triggers = dbc_rows(dbc / 'AreaTrigger.dbc')
    f = lambda v: round(struct.unpack('<f', struct.pack('<I', v))[0], 3)
    out = defaultdict(list)
    for r in sql_rows(AREATRIGGER_SOURCE, 'areatrigger_involvedrelation'):
        t = triggers.get(r['id'])
        if t is None:
            continue
        row = {'mapId': t[1], 'x': f(t[2]), 'y': f(t[3]), 'z': f(t[4]), 'radius': f(t[5])}
        if not row['radius']:
            row.update(boxX=f(t[6]), boxY=f(t[7]), boxZ=f(t[8]), boxO=f(t[9]))
        out[r['quest']].append(row)
    return out


# 4.1168 gameobject_template.size down to the 0.05 herbs and spores (Blood Mushroom, Ysera's Tear, Fulgor Spore).
MIN_OBJECT_SIZE = 0.01
PORTED_DOOR_MAX_SIZE = 20  # 4.1835 LocalWorldCatalog's quest object scale cap
# P15 a quest-giver object up to gameobject_template size 100: Hodir's Helm 192080 (Polishing the Helm 13006; its scene rows are
# presentable_object_ai's) is the only one above 10 - LocalWorldCatalog's quest object scale cap follows.
QUESTGIVER_MAX_SIZE = 100


def key_item_lock(lock_id, locks):
    """4.1096 the key item of a lock whose one alternative is LOCK_KEY_ITEM (Lock.dbc
    type 1; Spell::EffectOpenLock with the key in the user's bags), else 0."""
    lock = locks.get(lock_id)
    if not lock:
        return 0
    keys = [index for kind, index in zip(lock["type"], lock["index"]) if kind]
    kinds = [kind for kind in lock["type"] if kind]
    if kinds == [1] and keys[0] > 0:
        return keys[0]
    # 4.1168 a key or a gathering skill of rank 0 (LOCK_KEY_SKILL, LOCKTYPE_HERBALISM 2 / MINING 3; Spell::CanOpenLock:
    # any rank opens): the key, which the quest hands out (Black Blood of Yogg-Saron, Enchanted Earth) - the
    # gatherer without it is not modelled.
    alternatives = [(kind, index, skill) for kind, index, skill in zip(lock["type"], lock["index"], lock["skill"]) if kind]
    item_keys = [index for kind, index, _ in alternatives if kind == 1 and index > 0]
    # 4.1185 also beside LOCKTYPE_PICKLOCK (1, a rogue's Pick Lock - not modelled) and a second key (the first one opens).
    # P15 and beside a LOCK_KEY_SKILL of lock type 0 (no LockType: Spell::CanOpenLock matches it only to an OPEN_LOCK of
    # MiscValue 0 - Opening 3366 and other creature / item spells, no character's opening spell): the Locked ball and chain
    # 1721 / 1722 (Lock 36 / 37: the Dull Iron Key 3467 / Burnished Gold Key 3499, Pick Lock 100, type 0 - The Rescue 498).
    if item_keys and all(kind == 1 or (kind == 2 and ((index in (2, 3) and not skill) or index in (0, 1))) for kind, index, skill in alternatives):
        return item_keys[0]
    return 0


# 4.1762 GAMEOBJECT_TYPE_SPELLCASTER (22) objects whose data0 spell the port resolves: GameObject::Use casts it from the user at
# the user. The Summoning Stone 193939's 60578 (Dark Messenger 13342 / 13344): conditions SOURCE_TYPE_SPELL 60578 -
# CONDITION_ITEM 5 Dark Matter 44434 carried, not taken; FORCE_CAST 60561 at the user, whose PERIODIC_TRIGGER_SPELL at
# the Summoning Stone Bunny 32318 casts 60563 from the user (SpellInfo::NeedsToBeTriggeredByCaster's 60563 case):
# KILL_CREDIT 32314 for the user. 60563's summon of the Dark Messenger 32316 (no AI, no script) is not kept.
SPELLCASTER_QUEST_USES = {193939: {'spellId': 60578, 'credits': [32314], 'needItem': (44434, 5)}}
# 4.1960 and those whose data0 force-casts a summon beside an event (generate_npc_spell_profiles.py SPELLCASTER_EVENT_SUMMONS,
# which also lists the summons): the Bloodstained Stone 194023's Arthas 2 Forcecast 61626 -> Arthas 2 61622 (Prince Arthas
# Menethil 32326 and event 20723's Illidan Stormrage). Its visibility condition (conditions source type 30: The Hunter and
# the Prince 13361 / 13400 complete or in progress) is the quests the use needs. src/game/local_gameplay.cpp runs the use.
SPELLCASTER_SUMMON_USES = {194023: {'spellId': 61626, 'credits': [], 'needItem': None, 'quests': (13361, 13400)}}
# P15 the Musty Coffin 190949 (Voltarus' top floor; Disclosure 12710): GameObject::Use SPELLCASTER (GameObject.cpp:1876-1904; no
# charges, not party-only) casts data0 Summon Escort Aura 52839 at the user - a SPELL_AURA_DUMMY of 0.5 s (SpellDuration 327) whose
# removal casts Summon Escort 52775 (spell_linked_spell -52839 -> 52775, 'Disclosure quest, summon malmortis'): SUMMON Malmortis
# 28948 (SummonProperties 547: SUMMON_CATEGORY_ALLY, title 0 - Unit::SummonCreature with the caster as summoner; duration -1)
# at TARGET_DEST_CASTER_FRONT_LEFT, 4 yd (SpellRadius 26). His SmartAI (JUST_SUMMONED: STORE_TARGETLIST 25 the invoker, the
# coffin despawned for 60 s, lists 2894800-2894806 walking paths 2894800-2894805) casts Kill Credit 53101 (KILL_CREDIT 28929,
# Drakuru's Upper Chamber Bunny) at the stored character and despawns. Kept as the summon at the user's front left 0.5 s after
# the use (creatureDelayMs, creatureOffset: the spot fixed at the use). Deviations: the ALLY summon's owner and faction (the
# summoner's) are not set; an aura removed early still summons.
SPELLCASTER_SUMMON_USES[190949] = {'spellId': 52839, 'credits': [], 'needItem': None, 'quests': (12710,),
                                   'summon': {'creatureEntry': 28948, 'creatureDest': 0, 'creatureRadius': 0.0, 'creatureDurationMs': 0,
                                              'creatureCount': 1, 'creatureDelayMs': 500, 'creatureOffset': [2.828, 2.828, 0.0]}}


def goober_objects(tables, instance_maps, locks, carried_events=frozenset(), trap_summons=None):
    """2.72: GAMEOBJECT_TYPE_GOOBER spawns a character uses for a quest
    objective (GameObject::Use: KillCreditGO): displayed, without AI or
    script, the normal spawn of the baseline phase, no calendar event, the
    first spawn of a pool, open world, an open lock and no page, gossip,
    event script (4.1164: but one the realm runs), spell or linked trap. data1 (questId) gates the use; data3
    (autoCloseTime, ms) is the character's wait before the next use.
    {entry: [object record]}."""
    from compile_reviewed_original_content import _lock_requirement
    templates = {r['entry']: r for r in tables['gameobject_template']}
    events = object_memberships(tables)
    pool_first, pooled = {}, {}
    for r in sorted(tables['pool_gameobject'], key=lambda r: r['guid']):
        pool_first.setdefault(r['pool_entry'], r['guid'])
        pooled[r['guid']] = r['pool_entry']
    out = defaultdict(list)
    state_casts = smart_state_cast_buttons(tables)  # 4.1814
    reviewed_spawns = reviewed_object_spawns()  # 4.1819 (the cannons)
    for spawn in sorted(tables['gameobject'], key=lambda r: r['guid']):
        t = templates.get(spawn['id'])
        # 4.1814 a SmartAI button that casts at its user as it is used (smart_state_cast_buttons: the Darkmoon Faire's Tonk
        # Control Consoles -> Using Steam Tonk Controller 45257, the Steam Tonk the user possesses). GameObject::Use: its lock
        # (data1), UseDoorOrButton (closed again after data2 ms), its linked trap (data3), then the cast. Placed as a goober
        # whose use casts the spell. NOT kept: SMART_TARGET_INVOKER_PARTY's other group members (only the user casts) and
        # the console's GO_ACTIVATED state for everyone until it closes (the record's wait is the user's own, as a goober's).
        state_cast = state_casts.get(t['entry']) if t and t['displayid'] and not spawn['scriptname'] else None
        if state_cast and state_cast in GOOBER_SPELL_USES and t['data3'] and not inert_trap(t['data3'], templates):
            state_cast = None
        if state_cast and state_cast not in GOOBER_SPELL_USES:
            state_cast = None
        ported = t and t['scriptname'] in PORTED_GO_SCRIPTS and not t['ainame'] and not spawn['scriptname']  # 4.1239
        gossip_create = PORTED_GO_GOSSIP_CREATES.get(t['scriptname']) if t and not spawn['scriptname'] else None  # 4.1403
        quest_use = PORTED_GO_QUEST_USES.get(t['scriptname']) if t and not spawn['scriptname'] and not t['ainame'] else None  # 4.1405
        if quest_use and t['displayid'] and t['type'] in (10, 22):
            gossip_create = (quest_use, 0)
        spellcaster = (SPELLCASTER_QUEST_USES.get(t['entry']) or SPELLCASTER_SUMMON_USES.get(t['entry'])) if t and t['type'] == 22 and \
            t['displayid'] and not t['ainame'] and not t['scriptname'] and not spawn['scriptname'] else None  # 4.1762, 4.1960
        # 4.1294 a SmartGameObjectAI goober stays out: the instance catalog carries it as an open-world script object
        # (world_script_targets; its use, script and KillCreditGO on the instance object path - 4.1174), so one
        # catalog places it (4.1285's quest-object form made the two catalogs alternate).
        smart_ok = False
        # 4.1642 a SmartGameObjectAI door whose rows src/game/local_gameplay.cpp carries on the quest object's use (Stasis Chamber
        # Alpha: its opened state summons Thuk the Defiant) - placed as the ported doors are.
        if t and t['entry'] in PORTED_SMART_DOORS and not spawn['scriptname']:
            ported = smart_ok = True
        # 4.1819 a Blastenheimer cannon (BLASTENHEIMER_CANNONS): its SmartGameObjectAI only animates (a timed event's
        # SEND_GO_CUSTOM_ANIM, not kept); its data10 Cannon Prep is the runtime's blastenheimerCannonUse.
        # A spawn the reviewed content already places (the Elwynn faire's cannon, an event decoration there) stays the reviewed
        # content's: no catalog object stands on it.
        cannon = bool(t) and t['entry'] in BLASTENHEIMER_CANNONS and t['data10'] == BLASTENHEIMER_CANNONS[t['entry']] and \
            not spawn['scriptname'] and t['displayid'] and \
            (spawn['map'], spawn['id'], round(spawn['position_x'], 2), round(spawn['position_y'], 2),
             round(spawn['position_z'], 2)) not in reviewed_spawns
        if t and t['entry'] in BLASTENHEIMER_CANNONS and not cannon:
            continue
        smart_ok = smart_ok or cannon
        ported_door = ported and t['type'] == 0  # 4.1331 the cage's use is its script's (a door the realm keeps closed)
        # 4.1545 go_dragonflayer_cage's cages are doors and buttons (GAMEOBJECT_TYPE_BUTTON 1, the same data1 lock): UseDoorOrButton.
        ported_door = ported_door or (ported and t['type'] == 1 and (t['scriptname'] == 'go_dragonflayer_cage' or t['entry'] in PORTED_SMART_DOORS))
        presentation = t and t['scriptname'] in PRESENTATION_GO_SCRIPTS and not t['ainame']  # 4.1431
        presentation = presentation or (t and t['scriptname'] in TELE_CRYSTAL_GO_SCRIPTS and not t['ainame'])  # P15 its gate is the runtime's
        smart_ok = smart_ok or bool(state_cast)  # 4.1814
        if not gossip_create and not spellcaster and (not t or (t['type'] != 10 and not ported_door and not state_cast) or not t['displayid'] or (t['ainame'] and not smart_ok) or
                                  (t['scriptname'] and not ported and not presentation) or spawn['scriptname']):
            continue
        if gossip_create and (not t['displayid'] or t['type'] not in ((2, 10, 22) if quest_use else (2, 10))):
            continue
        scheduled, event = object_event(spawn['guid'], events)
        # 4.1451 a goober of another phase too: seen and used by the characters in one of its phases (WorldObject::InSamePhase;
        # the record's phaseMask, as a chest's - 4.1067).
        if spawn['spawnmask'] != 1 or not spawn['phasemask'] or spawn['map'] in instance_maps or not scheduled:
            continue
        if spawn['guid'] in pooled and pool_first[pooled[spawn['guid']]] != spawn['guid']:
            continue
        # 4.1835 a ported door up to size 20: the Scourge Enclosure 191548 (go_scourge_enclosure, Our Only Hope! 12916) is 14.61 -
        # the 10 cap left it unplaced, so the quest its script credits (the Gymer Lock Dummy 29928) could not be done.
        if spawn['guid'] >= QUEST_OBJECT_ID_BIT or spawn['spawntimesecs'] < 0 or \
                not MIN_OBJECT_SIZE <= t['size'] <= (PORTED_DOOR_MAX_SIZE if ported_door else 10):
            continue
        data = [t['data%d' % i] for i in range(24)]
        if ported_door:
            data = [t['data1']] + [0] * 23  # a door's lock is data1; no quest gate, event, spell or trap of a goober
        if gossip_create:
            data = [0] * 24  # 4.1403 the script's quest gate alone (OnGossipHello comes before the lock and the menu)
            data[1] = gossip_create[0]
        if spellcaster:
            data = [0] * 24  # 4.1762 a SPELLCASTER's data0 is its spell, data1 its charges: no lock, gate, event or trap
        if state_cast:
            # 4.1814 a button's lock is data1, its close time data2 (the wait), its linked trap data3 (inert, above).
            data = [t['data1'], 0, 0, t['data2']] + [0] * 20
            data[10] = state_cast
        if ported:
            data[10] = 0  # 4.1239 the ported script's OnGossipHello returns true: GameObject::Use stops before data10
        ribbon_pole = t['entry'] in RIBBON_POLES and data[10] == RIBBON_POLES[t['entry']]
        if ribbon_pole:
            # 4.1800 the Ribbon Pole's data10 (45406, spell_midsummer_ribbon_pole) is the runtime's ribbonPoleTick; its linked
            # trap (181604: Summon Ribbon Pole Critter, one more debug target at the foot) is not kept.
            data[10] = data[12] = 0
        if cannon:
            data[10] = 0  # 4.1819 Cannon Prep and its linked chain are the runtime's (local_holiday.hpp)
        if data[2] and data[2] not in carried_events and data[2] not in handled_event_ids(tables):
            data[2] = 0  # 4.1193 a use event nothing handles
        if data[10] in INERT_DUMMY_SPELLS or data[10] in PRESENTATION_GOOBER_SPELLS:
            data[10] = 0  # 4.1243 the user's triggered cast does nothing (4.1284: or only its chat line, not kept)
        requirement, reason = _lock_requirement(data[0], locks)
        key = key_item_lock(data[0], locks) if reason else 0
        # 4.1121 data7 pageId: GameObject::Use sends the page text (SMSG_GAMEOBJECT_PAGETEXT) beside the
        # credit - presentation only, the objective counts the same.
        # 4.1185 a linked trap that does nothing (inert_trap: no spell, AI or script) stays beside the goober.
        # 4.1431 or a linked trap whose spell only summons a wild creature at the trap (chest_trap_summons): the creatures
        # at the goober as it is used (the Cursed Eggs' Malevolent Hatchlings).
        trap_t = templates.get(data[12]) if data[12] else None
        trap_summon = (trap_summons or {}).get(trap_t['data3']) if trap_t and trap_t['type'] == 6 and not trap_t['ainame'] and \
            not trap_t['scriptname'] and not inert_trap(data[12], templates) else None
        if (reason and not key) or (requirement and requirement[0]) or (data[2] and data[2] not in carried_events) or \
                (data[10] and not goober_use(data[10]) and data[10] not in GOOBER_CREATE_SPELLS) or \
                (data[12] and not inert_trap(data[12], templates) and not trap_summon) or data[19]:
            continue
        record = {'id': QUEST_OBJECT_ID_BIT | spawn['guid'], 'entry': spawn['id'], 'kind': 'goober',
                  'name': clean(t['name'])[:96] or 'Object', 'displayId': t['displayid'], 'scale': round(t['size'], 4),
                  'mapId': spawn['map'], 'x': round(spawn['position_x'], 3), 'y': round(spawn['position_y'], 3),
                  'z': round(spawn['position_z'], 3), 'orientation': round(spawn['orientation'], 4)}
        if data[1] > 0:
            record['questId'] = data[1]
        if key:
            record['keyItem'] = key  # 4.1096
            # 4.1407 the key's own on-use spell: OPEN_LOCK at the object (TARGET_GAMEOBJECT_TARGET) beside QUEST_COMPLETE at the
            # caster (and an event, Spell::EffectSendEvent) - the key used on the object completes the quest
            # (KEY_QUEST_SPELLS, resolved by the caller: keyQuest, keyConsume).
            record['keySpellCheck'] = key
        if data[2]:
            record['useEvent'] = data[2]  # 4.1164 GameObject::Use: ScriptsStart(goober.eventId, player, this)
        if data[10] and data[10] in GOOBER_CREATE_SPELLS and not goober_use(data[10]):
            record['createSpell'] = data[10]  # 4.1780 resolved to createItem by the caller, as a ported gossip create
        elif data[10]:
            record['useSpell'] = goober_use(data[10])  # 4.1186 GameObject::Use: the user casts data10 (triggered)
        if spellcaster:  # 4.1762
            record['useSpell'] = {'spellId': spellcaster['spellId'], 'credits': list(spellcaster['credits']), 'castMs': 0,
                                  'cooldownMs': 0, 'consume': False}
            record['useSpell'].update(spellcaster.get('summon', {}))  # P15 the Musty Coffin's delayed summon
            if spellcaster['needItem']:
                record['useNeedItem'], record['useNeedCount'] = spellcaster['needItem']
        if gossip_create and gossip_create[1]:
            record['createSpell'] = gossip_create[1]  # 4.1403 resolved to createItem by the caller (patch)
        if event:
            record['event'] = event
        if 0 < data[3] <= 3600000:
            record['respawnMs'] = data[3]
        if trap_summon:
            record['trapSummon'] = trap_summon  # 4.1431
        if spawn['phasemask'] != 1:
            record['phaseMask'] = spawn['phasemask']  # 4.1451
        if ported and t['scriptname'] == 'go_simon_cluster':
            record['simonCluster'] = True  # 4.1744
        if ribbon_pole:
            record['ribbonPole'] = True  # 4.1800
        if cannon:
            record['cannon'] = True  # 4.1819
            # GameObject::Use's goober cooldown (data6, seconds: m_cooldownTime) as the user's wait before the next use.
            record['respawnMs'] = min(max(int(t['data6']), 0), 3600) * 1000 or record.get('respawnMs', 0)
        out[spawn['id']].append(record)
    return out


EVENT_DECORATION_TYPES = (5, 7, 8)  # GAMEOBJECT_TYPE_GENERIC, 4.1342 _CHAIR, _SPELL_FOCUS
# 4.1810 the holiday music doodads (go_scripts.cpp): every 5 s while the holiday runs WorldObject::PlayDirectMusic to the
# players in the object's visibility range - go_midsummer_music (12319 to the Alliance, 12325 to the Horde) and
# go_pirate_day_music (12845). The runtime's holidayMusicTick (local_creature_ports_quests.inc) reads 'music'.
# 4.1863 go_bells (3: holidayBellTick) and go_brewfest_music (4) by the object's zone / area from the client's map data at
# runtime (local_map_area.hpp) - unknown there, they stay silent.
MUSIC_DOODAD_SCRIPTS = {'go_midsummer_music': 1, 'go_pirate_day_music': 2, 'go_bells': 3, 'go_brewfest_music': 4}
# 4.1810 an event object's ScriptName whose script does nothing: go_darkmoon_faire_music plays only when the Elwynn, Mulgore
# and Shattrath faires all run at once (`!IsHolidayActive(A) || !IsHolidayActive(B) || !IsHolidayActive(C)` breaks out),
# which never happens - its doodad is a plain decoration.
INERT_EVENT_OBJECT_SCRIPTS = frozenset({'go_darkmoon_faire_music'})
# 4.1810 an event trap the runtime reads from its placement: the Brewfest Apple Trap (spell_brewfest_apple_trap 43450, a
# fatigued rental-ram rider in reach loses the fatigue - local_creature_ports_quests.inc brewfestRamTick, 4.1549).
REALM_READ_EVENT_TRAPS = frozenset({186331, 180797})
# 4.1814 the PX-238 Winter Wondervolt TRAP (180797, Winter Veil): an environmental trap (diameter 8, the players within 4 yd)
# whose 26275 (spell_winter_wondervolt_trap) turns a player without a transform into a gnome or goblin by team and gender
# (26157 / 26272 / 26273 / 26274, 30 min); the trap's 4 s cooldown after each cast. Its template's size is 0 and it is
# invisible (trap.invisible): it stands at the smallest scale the catalog keeps (MIN_OBJECT_SIZE). The runtime's
# wondervoltTick (local_creature_ports_quests.inc) reads 'wondervolt'.
WONDERVOLT_TRAPS = frozenset({180797})
# 4.1814 go_flames (World/go_scripts.cpp) on a world event's fire (the Pilgrim's Bounty Cooking Fires, Hallow's End's
# Bonfires): every 3 s a player standing in it (IsInRange3d 0.3 yd) has a World Invisible Trigger (12999, faction 114:
# hostile to players) cast Flames (7897: ENVIRONMENTAL_DAMAGE 10-15 as DAMAGE_FIRE at the players within 2 yd) at his spot.
# The runtime's flamesTick (local_creature_ports_quests.inc) reads 'flames'. 4.1825 go_heat (go_scripts.cpp, the same AI with
# Heat 7902: ENVIRONMENTAL_DAMAGE 20-25 as DAMAGE_FIRE at the players within 3 yd) on Midsummer's Bonfire 180444: 'heat' too.
GO_FLAG_NOT_SELECTABLE = 0x10
# 4.1800 Midsummer's Ribbon Pole -> its data10 (Ribbon Pole Periodic Visual, spell_midsummer_ribbon_pole): include/game/
# local_holiday.hpp, the runtime's ribbonPoleUse / ribbonPoleTick.
RIBBON_POLES = {181605: 45406}
# 4.1819 the Darkmoon Faire's Blastenheimer 5000 Ultra Cannons: object -> its goober spell Cannon Prep (data10), the start of
# the SQL chain local_holiday.hpp's kLocalBlastenheimerCannons carries (the runtime's blastenheimerCannonUse / Tick).
BLASTENHEIMER_CANNONS = {180452: 24743, 180515: 24832, 186560: 42825}


# 4.1422 a goober's linked trap that only stands the scenery up (Midsummer Bonfire Spawn Trap 181290: the bonfire's
# trigger, its fire object and the despawner) - nothing the item hand-out needs.
PRESENTATION_GOOBER_TRAPS = frozenset({181290})


def event_item_goobers(tables, instance_maps, factions, items, locks):
    """4.1347 the world events' GOOBERs that hand out an item: data10 a spell whose effects are a CREATE_ITEM at the
    user (TARGET_UNIT_TARGET_ANY / CASTER) beside unscripted SCRIPT_EFFECTs, no spell script; no quest, event, page,
    linked trap or gossip; an open lock. GameObject::Use casts it at the user: the item (the Water Barrel's Water
    Bucket, the Complimentary Brewfest Sampler)."""
    from compile_reviewed_original_content import _lock_requirement
    templates = {r['entry']: r for r in tables['gameobject_template']}
    events = object_memberships(tables)
    out = []
    for spawn in sorted(tables['gameobject'], key=lambda r: r['guid']):
        t = templates.get(spawn['id'])
        if not t or t['type'] != 10 or not t['displayid'] or t['scriptname'] or t['ainame'] or spawn['scriptname'] or \
                any(t['data%d' % i] for i in (1, 2, 7, 19)) or (t['data12'] and t['data12'] not in PRESENTATION_GOOBER_TRAPS) or not t['data10']:
            continue
        scheduled, event = object_event(spawn['guid'], events)
        if not scheduled or not event or spawn['spawnmask'] != 1 or not spawn['phasemask'] or spawn['map'] in instance_maps:  # 4.1451 any phase
            continue
        if spawn['guid'] >= QUEST_OBJECT_ID_BIT or not MIN_OBJECT_SIZE <= t['size'] <= 10 or \
                abs(spawn['rotation0']) > 1e-3 or abs(spawn['rotation1']) > 1e-3:
            continue
        requirement, reason = _lock_requirement(t['data0'], locks)
        if reason or requirement != (0, 0, []):
            continue
        row = factions.spells.get(t['data10'])
        if row is None:
            continue
        # 4.1422 or a SCRIPT_EFFECT at the user whose one spell_scripts row is SCRIPT_COMMAND_CAST_SPELL (15) target to
        # target of a CREATE_ITEM at the caster, beside a DUMMY and a 12-point SCHOOL_DAMAGE (not kept): the capitals'
        # Midsummer flames (Flame of Orgrimmar 29136 -> 29130).
        script_rows = factions.spell_script_rows.get(t['data10'], ())
        if t['data10'] in factions.scripted_spells and t['data10'] not in factions.named_spells and len(script_rows) == 1 and \
                script_rows[0]['command'] == 15 and script_rows[0]['datalong2'] == 2 and not script_rows[0]['delay'] and \
                row[71 + script_rows[0]['effindex']] == 77 and (row[86 + script_rows[0]['effindex']], row[89 + script_rows[0]['effindex']]) == (25, 0) and \
                all(row[71 + k] in (0, 2, 3, 77) for k in range(3)):
            inner = factions.spells.get(script_rows[0]['datalong'])
            if inner is None or script_rows[0]['datalong'] in factions.scripted_spells or \
                    [(inner[71 + k], inner[86 + k], inner[89 + k]) for k in range(3) if inner[71 + k]] != [(24, 1, 0)] or inner[107] not in items:
                continue
            row, creates = inner, [0]
        elif t['data10'] in factions.scripted_spells:
            continue
        else:
            creates = [k for k in range(3) if row[71 + k] == 24 and (row[86 + k], row[89 + k]) in ((25, 0), (1, 0), (0, 0)) and row[107 + k]]
            others = [k for k in range(3) if row[71 + k] and k not in creates]
            if len(creates) != 1 or any(row[71 + k] != 77 for k in others) or row[107 + creates[0]] not in items:
                continue
        count = max(1, struct.unpack('<i', struct.pack('<I', row[80 + creates[0]]))[0] + row[74 + creates[0]])
        out.append({'event': event, 'id': QUEST_OBJECT_ID_BIT | spawn['guid'], 'entry': spawn['id'], 'kind': 'goober',
                    'name': clean(t['name'])[:96] or 'Object', 'displayId': t['displayid'], 'scale': round(t['size'], 4),
                    'mapId': spawn['map'], 'x': round(spawn['position_x'], 3), 'y': round(spawn['position_y'], 3),
                    'z': round(spawn['position_z'], 3), 'orientation': round(spawn['orientation'], 4),
                    'createItem': {'itemId': row[107 + creates[0]], 'count': min(count, 20)}})
        if spawn['phasemask'] != 1:
            out[-1]['phaseMask'] = spawn['phasemask']  # 4.1451
    return out


def never_armed_traps(tables, templates):
    """4.1800 GAMEOBJECT_TYPE_TRAP templates AzerothCore's GameObject::Update never fires: not a bomb (trap.type 2), no
    diameter (data2) and a cooldown (data5) other than 3 - 'cast in other case (at some triggering/linked go/etc explicit
    call)' - with nothing to make that call: no other template names the entry in its data (a linked trap), no
    smart_scripts row names it, no AI or script; and sent to the client (not serverOnly, data8). The Fire Festival Fury
    Traps (181431: Fire Festival Fortitude 29235, diameter 0) - their displays stand while Midsummer runs, nothing more."""
    named = set()
    for r in templates.values():
        named |= {r['data%d' % i] for i in range(24) if r['data%d' % i] > 0}
    for r in tables.get('smart_scripts', ()):
        named |= {r.get('target_param1', 0), r.get('action_param1', 0), r.get('action_param2', 0)}
        if r.get('source_type') == 1:
            named.add(r['entryorguid'])
    out = set()
    for e, t in templates.items():
        if t['type'] != 6 or t['ainame'] or t['scriptname'] or e in named:
            continue
        if t['data4'] == 2 or t['data2'] or t['data5'] == 3 or t['data8']:
            continue
        out.add(e)
    return out


def event_decorations(tables, instance_maps):
    """4.1339 the open world's world-event decorations: every GENERIC (5) and SPELL_FOCUS (8) spawn of one scheduled
    world event (GameEventMgr::GameEventSpawn: the event's game_event_gameobject rows stand while it runs) - a
    displayed template without AI or script, the normal spawn of the baseline phase, the first spawn of a pool, a
    yaw-only rotation, a sane size: the Midsummer bonfires' braziers, the Hallow's End pumpkins, the Winter Veil
    trees, the Brewfest kegs. Nothing uses them (localGameObjectUsable); a spell focus check reads its own spawns."""
    templates = {r['entry']: r for r in tables['gameobject_template']}
    events = object_memberships(tables)
    pool_first, pooled = {}, {}
    for r in sorted(tables['pool_gameobject'], key=lambda r: r['guid']):
        pool_first.setdefault(r['pool_entry'], r['guid'])
        pooled[r['guid']] = r['pool_entry']
    inert_traps = never_armed_traps(tables, templates)  # 4.1800
    addon_flags = {r['entry']: r['flags'] for r in tables.get('gameobject_template_addon', ())}
    out = []
    for spawn in sorted(tables['gameobject'], key=lambda r: r['guid']):
        t = templates.get(spawn['id'])
        # 4.1343 or a GOOBER with nothing to do (no quest, event, page, spell, linked trap or gossip): GameObject::Use
        # only plays its animation (the Lunar Festival's Firecrackers). 4.1810 or whose data10 spell does nothing
        # (INERT_DUMMY_SPELLS: the Brewfest Festive Kegs and Wagons' 41931, Spell::EffectScriptEffect's case commented out).
        inert_goober = t is not None and t['type'] == 10 and not any(t['data%d' % i] for i in (1, 2, 7, 12, 19)) and \
            (not t['data10'] or t['data10'] in INERT_DUMMY_SPELLS)
        inert_goober = inert_goober or (t is not None and t['entry'] in inert_traps)  # 4.1800 a trap AC never arms
        # 4.1810 a BUTTON no character can use: GO_FLAG_NOT_SELECTABLE, no lock, no linked trap (Hallow's End's Wickerman).
        inert_goober = inert_goober or (t is not None and t['type'] == 1 and addon_flags.get(t['entry'], 0) & GO_FLAG_NOT_SELECTABLE and
                                        not t['data1'] and not t['data3'])
        inert_goober = inert_goober or (t is not None and t['entry'] in REALM_READ_EVENT_TRAPS)  # 4.1810
        # 4.1814 or a DOOR / BUTTON a character uses to no further end: no lock (data1), no linked trap (a button's data3), no
        # AI or script - GameObject::Use only runs UseDoorOrButton, the open / pressed state until data2 ms close it (the Darkmoon
        # Faire's cage doors G_Cage 02 / 03, the Brewfest Cheer Speakers). NOT kept: that state change; the object stands closed.
        inert_goober = inert_goober or (t is not None and t['type'] in (0, 1) and not t['data1'] and not (t['type'] == 1 and t['data3']) and
                                        not t['ainame'] and not t['scriptname'] and spawn['state'] == 1)
        music = MUSIC_DOODAD_SCRIPTS.get(t['scriptname'], 0) if t else 0
        flames = t is not None and t['scriptname'] in ('go_flames', 'go_heat') and t['type'] in EVENT_DECORATION_TYPES  # 4.1814 FLAMES_SCRIPT, 4.1825 go_heat
        script_ok = t is not None and (not t['scriptname'] or music or flames or t['scriptname'] in INERT_EVENT_OBJECT_SCRIPTS)
        if not t or (t['type'] not in EVENT_DECORATION_TYPES and not inert_goober) or not t['displayid'] or not script_ok or \
                t['ainame'] or spawn['scriptname']:
            continue
        scheduled, event = object_event(spawn['guid'], events)
        if not scheduled or not event or spawn['spawnmask'] != 1 or not spawn['phasemask'] or spawn['map'] in instance_maps:  # 4.1451 any phase
            continue
        if spawn['guid'] in pooled and pool_first[pooled[spawn['guid']]] != spawn['guid']:
            continue
        wondervolt = t['entry'] in WONDERVOLT_TRAPS and t['size'] == 0  # 4.1814 the invisible size-0 trap
        if spawn['guid'] >= QUEST_OBJECT_ID_BIT or (not MIN_OBJECT_SIZE <= t['size'] <= 10 and not wondervolt) or \
                abs(spawn['rotation0']) > 1e-3 or abs(spawn['rotation1']) > 1e-3:
            continue
        chair = {}
        if t['type'] == 7:
            # 4.1342 a chair (GAMEOBJECT_TYPE_CHAIR: data0 slots, data1 height), as the reviewed content's chairs.
            if not 1 <= t['data0'] <= 32 or not 0 <= t['data1'] <= 2:
                continue
            chair = {'kind': 'chair', 'chairSlots': t['data0'], 'chairHeight': t['data1']}
        out.append({'event': event, 'id': QUEST_OBJECT_ID_BIT | spawn['guid'], 'entry': spawn['id'], 'kind': 'decorative',
                    'name': clean(t['name'])[:96] or 'Object', 'displayId': t['displayid'], 'scale': round(t['size'], 4),
                    'mapId': spawn['map'], 'x': round(spawn['position_x'], 3), 'y': round(spawn['position_y'], 3),
                    'z': round(spawn['position_z'], 3), 'orientation': round(spawn['orientation'], 4), **chair})
        if music:
            out[-1]['music'] = music  # 4.1810
        if wondervolt:
            out[-1]['scale'] = MIN_OBJECT_SIZE
            out[-1]['wondervolt'] = True  # 4.1814
        if flames:
            out[-1]['flames'] = True  # 4.1814 go_flames (the runtime's flamesTick)
            if t['scriptname'] == 'go_heat':
                out[-1]['heat'] = True  # 4.1825 go_heat: the same tick with Heat 7902 (20-25 fire, 3 yd)
        if spawn['phasemask'] != 1:
            out[-1]['phaseMask'] = spawn['phasemask']  # 4.1451
    return out


def write_quest_objects(catalog: Path, records):
    """qobjects.pack (keyed by object id) and qobjects.idx: a sorted list of
    (id, map, x, y, z) the catalog keeps in memory for its range queries."""
    for r in records:
        extra = OBJECT_EXTRA_EVENTS.get(r['id'] - QUEST_OBJECT_ID_BIT) if r.get('event') and r['id'] & QUEST_OBJECT_ID_BIT else None
        if extra:
            r['events'] = list(extra)  # 4.1795 the object stands while any of 'event' and these runs
    write_pack(catalog / 'qobjects.pack', {r['id']: r for r in records})
    rows = sorted((r['mapId'], r['id'], r['x'], r['y'], r['z']) for r in records)
    with (catalog / 'qobjects.idx').open('wb') as f:
        f.write(struct.pack('<8sII', QOBJECT_MAGIC, len(rows), 20))
        for mapid, oid, x, y, z in rows:
            f.write(struct.pack('<IIfff', oid, mapid, x, y, z))


# 2.85 SPELL_EFFECT_CREATE_ITEM (24) on-use spells of quest items.
COOKING_FIRE_FOCUS = 4  # 4.1423 SpellFocusObject.dbc: Cooking Fire
# 4.1428 possession (include/game/local_possess.inc): the spells whose SUMMON makes a puppet the user possesses -
# SummonProperties category 3 (SUMMON_CATEGORY_PUPPET: Puppet::InitSummon's SetCharmedBy(owner, CHARM_TYPE_POSSESS)),
# with SpellInfoCorrections' fixes: The Smallest Creatures' Kodohide Drum 38544 (properties 427, at the caster, its
# invisibility EFFECT_1 removed) and That's Abominable's 59565 (properties 1721, "controllable guardian", carried as a
# possession - the deviation: the reference's pet bar commands it beside its owner). A FORCE_CAST of such a spell at
# the user (the Eye of Acherus Control Mechanism's 51888 -> The Eye of Acherus 51852) is its record too.
POSSESS_SPELL_FIXES = {38544: {'props': 427, 'target': (1, 0), 'drop': (1,)}, 59565: {'props': 1721, 'puppet': True},
                       # 4.1760 the Robotron Control Unit's Summon Robotron (30009) and the Trained Rock Falcon's Summon Falcon
                       # (50019): a SUMMON_CATEGORY_PUPPET summon beside an unscripted DUMMY aura at the caster that nothing reads.
                       30009: {'drop': (1,)}, 50019: {'drop': (1,)},
                       # 4.1814 Using Steam Tonk Controller (45257, the Tonk Control Consoles' SmartAI cast): the Steam Tonk 19405
                       # puppet (SummonProperties 428, SUMMON_CATEGORY_PUPPET) beside SPELL_AURA_EFFECT_IMMUNITY (to
                       # SUMMON_PLAYER) and MOD_PACIFY on the controlling character for the possession's 300 s - neither is kept
                       # (the character sits in the possession's seat, local_possess.inc).
                       45257: {'drop': (1, 2)},
                       # P15 the Crashin' Thrashin' Racer Controllers (37710 / 54343: Summon Crashin' Thrashin' Racer 49352 / 75111,
                       # the red 27664 / blue 40281 racer puppet - SummonProperties 427, SUMMON_CATEGORY_PUPPET, 5 min) beside
                       # MOD_PACIFY on the controlling character, not kept (the character sits in the possession's seat).
                       49352: {'drop': (1,)}, 75111: {'drop': (1,)}}
POSSESS_FORCE_CASTS = {51888: 51852}


def smart_state_cast_buttons(tables):
    """4.1814 GAMEOBJECT_TYPE_BUTTON (1) templates whose SmartGameObjectAI is one row: SMART_EVENT_GO_STATE_CHANGED (70)
    at GO_ACTIVATED (2: GameObject::Use -> UseDoorOrButton -> SetLootState(GO_ACTIVATED, user) -> OnStateChanged) that
    casts a spell (SMART_ACTION_CAST 11, no cast flags) at the user (SMART_TARGET_ACTION_INVOKER 7 or
    SMART_TARGET_INVOKER_PARTY 16), always (100 %, no phase, no flags), no condition on the row. GameObject::CastSpell of
    a spell whose every effect targets the caster has the target cast it itself - the Tonk Control Console's 45257.
    {entry: spell}."""
    rows = defaultdict(list)
    for r in tables.get('smart_scripts', ()):
        if r['source_type'] == 1:
            rows[r['entryorguid']].append(r)
    conditioned = {(r['sourceentry'], r['sourcegroup']) for r in tables.get('conditions', ()) if r['sourcetypeorreferenceid'] == 22}
    out = {}
    for t in tables['gameobject_template']:
        if t['type'] != 1 or t['ainame'] != 'SmartGameObjectAI' or t['scriptname']:
            continue
        own = rows.get(t['entry'], [])
        if len(own) != 1:
            continue
        r = own[0]
        if (r['event_type'], r['event_param1'], r['action_type']) != (70, 2, 11) or r['target_type'] not in (7, 16) or \
                r['event_chance'] != 100 or r['event_flags'] or r['event_phase_mask'] or r['link'] or r['action_param2'] or \
                (t['entry'], r['id'] + 1) in conditioned or r['action_param1'] <= 0:
            continue
        out[t['entry']] = r['action_param1']
    return out
# 4.1428 the kill credits the possessed creatures' ported bar spells give their possessor (local_possess.inc
# possessAbility): Siphon of Acherus at the New Avalon buildings, the Poison Keg at the kegs, Burst at the Seams.
ALLY_SUMMON_PORTS = {27435}  # 4.1629 the Wintergarde Mine Bomb (PortWintergardeMineBomb)
# 4.1774 minipet ally summons (SummonProperties 41: SUMMON_CATEGORY_ALLY, SUMMON_TYPE_MINIPET) of an installed SmartAI owner whose
# rows credit its owner: Spell::EffectSummonType's MINIPET case - it follows its owner as a companion does (the runtime's
# summonCompanion, the summoner its owner). The Golem Control Unit's Summon War Golem 47794 -> the Depleted War Golem 27017
# (... Or Maybe We Don't 12138 / 12198): a Lightning Sentry's death row SET_DATA 0 1 at the closest golem within 25 yd, whose
# DATA_SET row casts War Golem Charge Credit 47797 (KILL_CREDIT2 27017) at its owner (SMART_TARGET_OWNER_OR_SUMMONER).
# P15 the Nether Ray Cage's Release Lucille 41423 -> the Hungry Nether Ray 23439 (SummonProperties 41, Hungry Nether Rays 11093): a
# Blackwind Warp Chaser's death row (smart_scripts 23219 row 6) SET_DATA 1 1 at the rays within 50 yd, whose DATA_SET row casts
# Lucille Feed Credit Trigger 41427 (KILL_CREDIT2 23438 at TARGET_UNIT_MASTER) at its owner.
MINIPET_SMART_SUMMONS = {27017, 23439}
POSSESS_PORT_CREDITS = {28511: (28525, 28543, 28542, 28544), 22189: (22356, 22367, 22368), 31692: (31743, 32168, 32167),
                        28843: (29099, 28873), 21909: (21924,), 21949: (21959,), 28750: (28740,),
                        22443: (22504, 22503)}  # 4.1993 the Death's Door Fel Cannon's Artillery on the Warp-Gate (zone_blades_edge_mountains.cpp:57-212)  # 4.1992 the Blight Geist's Harvest Blight Crystal (52245 -> 52248's KILL_CREDIT2)
                         # 4.1971 the Fel Reaver's infernals  # 4.1762 the Arcano-Scorp's Tag (37851 -> 37907's KILL_CREDIT2 for the master)  # 4.1629 spell_q12690_burst_at_the_seams (52590 / 52616's KILL_CREDIT2)
# 4.1760 the items the possessed creatures' ported bar spells create at their possessor (local_possess.inc possessAbility:
# CREATE_ITEM at TARGET_UNIT_MASTER) - the Robotron 3000's Fill Moonwell Water (29992 at the Thalanaar moonwell's focus: Thalanaar
# Moonwell Water 23670, A Dip in the Moonwell 9433), the Rock Falcon's Scavenge (44422 at a Fjord Hawk Egg 186946 -> 44437:
# Fjord Hawk Egg 34123, There Exists No Honor Among Birds 11470).
POSSESS_PORT_ITEMS = {17178: (23670,), 24783: (34123,)}
MAX_FOCUS_OBJECTS = 256  # 4.1188 a common focus (a Forge) has some 200 spawns


# 4.1154 spell_q12619_emblazon_runeblade (spell_quest.cpp): the channel's PERIODIC_TRIGGER_SPELL at the
# Runeforge (its TARGET_UNIT_NEARBY_ENTRY condition's creature) makes the caster cast the trigger, whose
# SCRIPT_EFFECT (spell_q12619_emblazon_runeblade_effect) casts its effect value - the CREATE_ITEM spell.
SCRIPTED_CHANNEL_CREATES = {51769: 'spell_q12619_emblazon_runeblade',
                            # 4.1520 spell_q2203_thaumaturgy_channel (spell_quest.cpp): the Empty Thaumaturgy Vessel's channel 9712
                            # (5 s, PERIODIC_TRIGGER_SPELL with no trigger at TARGET_UNIT_NEARBY_ENTRY, its condition the Scorched
                            # Guardian 2726) - OnEffectPeriodic's PreventDefaultAction and the caster's cast of Thaumaturgy Channel
                            # 21029, the CREATE_ITEM of the Filled Thaumaturgy Vessel (Seeing What Happens / Thaumaturgy Vessel).
                            9712: 'spell_q2203_thaumaturgy_channel'}
# 4.1520 a SCRIPTED_CHANNEL_CREATES channel whose script casts the CREATE_ITEM spell itself at the tick (no trigger spell).
SCRIPTED_CHANNEL_DIRECT = {9712: 21029}


def scripted_channel_create(spell, row, factions, tables, maps, instance_maps):
    """4.1154 the use-create record of a SCRIPTED_CHANNEL_CREATES channel, or None."""
    if spell not in SCRIPTED_CHANNEL_CREATES or not row[5] & 0x4:  # SPELL_ATTR1_IS_CHANNELED
        return None
    effects = [k for k in range(3) if row[71 + k]]
    direct = SCRIPTED_CHANNEL_DIRECT.get(spell)
    if effects != [0] or row[71] != 6 or row[95] != 23 or (row[86], row[89]) != (38, 0) or (not row[116] and not direct):
        return None
    if direct:
        create = factions.spells.get(direct)
    else:
        trigger = factions.spells.get(row[116])
        if trigger is None or trigger[71] != 77 or trigger[72] or trigger[73]:
            return None
        bp = trigger[80] - (1 << 32) if trigger[80] & 0x80000000 else trigger[80]
        create = factions.spells.get(bp + 1)  # SpellEffectInfo::CalcValue: BasePoints + 1 (no die)
    if create is None or create[71] != 24 or create[72] or create[73] or (create[86], create[89]) != (1, 0) or not create[107]:
        return None
    entries = [r['conditionvalue2'] for r in tables.get('conditions', ()) if r['sourcetypeorreferenceid'] == 13 and r['sourceentry'] == spell and
               r['conditiontypeorreference'] == 31 and r['conditionvalue1'] == 3 and not r['negativecondition']]
    if len(set(entries)) != 1:
        return None
    ranges = dbc_rows(factions.dbc / 'SpellRange.dbc')
    rng = ranges.get(row[46])
    reach = max(_float(rng[3]), _float(rng[4])) if rng else 5.0
    durations = dbc_rows(factions.dbc / 'SpellDuration.dbc')
    channel = durations.get(row[40], (0, 0))[1]
    if not 0 < channel <= 60000 or row[98] != channel:
        return None
    places = [{'mapId': s['map'], 'x': round(s['position_x'], 3), 'y': round(s['position_y'], 3), 'z': round(s['position_z'], 3),
               'radius': float(max(1, min(reach, 50)))}
              for s in sorted(tables['creature'], key=lambda s: s['guid'])
              if s['id1'] == entries[0] and s['map'] in maps and s['map'] not in instance_maps and s['spawnmask'] & 1]
    unique = []
    for p in places:
        if p not in unique:
            unique.append(p)
    if not unique or len(unique) > MAX_FOCUS_OBJECTS:
        return None
    return {'spellId': spell, 'itemId': create[107], 'count': 1, 'reagents': [], 'consume': False, 'cooldownMs': 0,
            'focus': unique, 'channelMs': channel}


EVENT_REPORT = HERE.parent.parent / 'tools/tests/fixtures/EVENT_SCRIPT_REPORT.json'


def item_taxi_events(tables, factions, items):
    """4.1963 the TaxiPathNode.dbc arrival / departure events of the paths the catalog items' on-use spells fly: SEND_TAXI
    (123) at the caster, the spell unscripted, every other effect a DUMMY aura at the caster (the Stormcrow Amulet's 31606,
    Toalu'u's Spiritual Incense's 47190). The last waypoint's departure event never runs."""
    paths = set()
    for row in tables['item_template']:
        if row['entry'] not in items:
            continue
        for i in range(1, 6):
            spell = row.get('spellid_%d' % i, 0)
            if spell <= 0 or row.get('spelltrigger_%d' % i, 0) != 0 or spell in factions.scripted_spells:
                continue
            srow = factions.spells.get(spell)
            if srow is None:
                continue
            effects = [k for k in range(3) if srow[71 + k]]
            taxi = [k for k in effects if srow[71 + k] == 123 and (srow[86 + k], srow[89 + k]) in ((1, 0), (0, 0)) and srow[110 + k] > 0]
            if len(taxi) == 1 and all(k in taxi or (srow[71 + k] == 6 and srow[95 + k] == 4 and (srow[86 + k], srow[89 + k]) == (1, 0))
                                      for k in effects):
                paths.add(srow[110 + taxi[0]])
    if not paths:
        return set()
    nodes = defaultdict(list)
    for row in dbc_rows(factions.dbc / 'TaxiPathNode.dbc').values():
        if row[1] in paths:
            nodes[row[1]].append((row[2], row[9], row[10]))
    out = set()
    for path, points in nodes.items():
        points.sort()
        for i, (_, arrival, departure) in enumerate(points):
            out |= {arrival} if arrival else set()
            if departure and i + 1 < len(points):
                out.add(departure)
    return out


def event_respawn_chest_items(tables):
    """P15 event -> the items of the chests its SCRIPT_COMMAND_RESPAWN_GAMEOBJECT rows (command 9, a spawn guid) bring back, for
    the events generate_event_scripts.py carries (EVENT_REPORT): a GAMEOBJECT_TYPE_CHEST template's gameobject_loot_template
    rows (data1) with a chance or a group, references not followed."""
    if not EVENT_REPORT.exists():
        return {}
    with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'world_script_source_sql.tar.gz') as tar:
        tar.extract('event_scripts.sql', directory, filter='data')
        rows = list(sql_rows(Path(directory) / 'event_scripts.sql', 'event_scripts'))
    carried = set(json.loads(EVENT_REPORT.read_text()).get('events', []))
    spawn_entry = {g['guid']: g['id'] for g in tables['gameobject']}
    templates = {t['entry']: t for t in tables['gameobject_template']}
    loot = defaultdict(set)
    for r in tables['gameobject_loot_template']:
        if r['item'] > 0 and not r['reference'] and (r['chance'] > 0 or r['groupid']):
            loot[r['entry']].add(r['item'])
    out = defaultdict(set)
    for r in rows:
        if r['id'] in carried and r['command'] == 9:
            t = templates.get(spawn_entry.get(r['datalong'], 0))
            if t and t['type'] == 3 and t['data1']:
                out[r['id']] |= loot.get(t['data1'], set())
    return dict(out)


def event_report():
    """4.1162 generate_event_scripts.py's report: the events the realm runs, by event: (summons, credits, quests)."""
    if not EVENT_REPORT.exists():
        return {}
    with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'world_script_source_sql.tar.gz') as tar:
        tar.extract('event_scripts.sql', directory, filter='data')
        rows = list(sql_rows(Path(directory) / 'event_scripts.sql', 'event_scripts'))
    carried = set(json.loads(EVENT_REPORT.read_text()).get('events', []))
    out = {}
    for r in rows:
        if r['id'] in carried:
            summons, credits, quests = out.setdefault(r['id'], (set(), set(), set()))
            if r['command'] == 10:
                summons.add(r['datalong'])
            elif r['command'] == 8:
                credits.add(r['datalong'])
            elif r['command'] == 7:
                quests.add(r['datalong'])
    return out


# 4.1171 SUMMON_OBJECT_WILD's caster destinations (Spell::SelectImplicitCasterDestTargets) -> the item record's objectDest:
# TARGET_DEST_CASTER (0), TARGET_DEST_CASTER_SUMMON front left at 2 yd (1, also behind TARGET_SRC_CASTER), _FRONT (2), _BACK (3).
# 4.1182 the item spells whose SpellScript only checks the aimed unit (CheckCast): spell -> (entry, dead).
SCRIPTED_ITEM_TARGETS = {27360: (16042, True),  # spell_gen_valthalak_amulet: the dead Lord Valthalak
                         # 4.1259 spell_gen_yehkinya_bramble: a dead Rogue Vale Screecher or Vale Screecher (the summon at its
                         # spot: TARGET_UNIT_TARGET_ENEMY with TARGET_DEST_NEARBY_ENTRY behind it, no condition row)
                         12699: ((5308, 5307), True)}
# 4.1216 spell_item_summon_or_dismiss (the Westguard / Valgarde sergeants' horns, 4.1217 the Sholazar helpers): the summon, or the summoned
# one dismissed - a companion's summon and second use (creatureCompanion).
SUMMON_OR_DISMISS_SPELLS = {43042, 43102, 51186, 51188, 51189, 51190, 51191, 51192}
# 4.1218 spell_calling_korkron_or_wildhammer: TARGET_DEST_CASTER's RelocateOffset (-14, -14, 16) - the wind rider or
# gryphon comes down to the caster (npc_korkron_or_wildhammer, creature_ports.json).
# 4.1392 the scripted state of an open-world object no catalog record places, kept by its spawn (guid): an item spell's
# SPELL_EFFECT_OPEN_LOCK at it (GameObject::Use of a BUTTON: GO_STATE_ACTIVE until its autoCloseTime, data2) and an item
# spell whose SpellScript CheckCast needs it so - spell_gen_planting_scourge_banner (16989: the Command Tent 176210
# within 20 yd and not GO_STATE_READY, Scarlet Diversions) and Flame in a Bottle's 17015 that burns it.
# 4.1657 and the Warden's Key 35707 at Captain Tyralius's Prison 184588 (a DOOR: its SmartGameObjectAI's SPELLHIT credits the user).
SPAWN_STATE_OPEN_SPELLS = {17015: 176210, 35707: 184588}
GOOBER_CREATED = {}  # 4.1403 item -> goober entries (candidates' goober_created, for the writer)
# 4.1402 spell_image_of_drakuru_reagent_check (Drakuru's Elixir 47110): within 40 yd (WorldObject::GetDistance) of one of
# the points, in this order, the branch's GroupEventHappens and its cast at the caster - the Image of Drakuru's sight
# auras (47118 / 47150 / 47317 / 47406: MOD_INVISIBILITY_DETECT) or Envision Drakuru 50440, whose spell_linked_spell hit
# casts Summon Drakuru 50446 (Drakuru 28016 at the caster, a wild summon until it dies). (x, y, z, quest, aura, summon).
ITEM_LOCATION_SCRIPTS = {47110: (571, [(3385.0, -1807.0, 114.0, 11991, 47118, 0), (4244.0, -2025.0, 238.0, 0, 47150, 0),
                                       (4524.0, -3472.0, 228.0, 12802, 47317, 0), (4599.0, -4877.0, 48.0, 0, 47406, 0),
                                       (-236.0, -614.0, 116.0, 0, 0, 28016)]),
                         # 4.1437 spell_q12735_song_of_cleansing (Chime of Cleansing 52941): by the caster's area, Summon Spirit of
                         # Atha 52954 (Bittertide Lake 4385), Ha-Khalan 52958 (Rivers' Heart 4290), Koosu 52959 (Wintergrasp River
                         # 4388) - their creatures at the user (A Cleansing Song).
                         52941: (571, [(0.0, 0.0, 0.0, 0, 0, 29033, 4385), (0.0, 0.0, 0.0, 0, 0, 29018, 4290), (0.0, 0.0, 0.0, 0, 0, 29034, 4388)])}
# 4.1398 an item spell's aura whose AuraScript changes its creature target at the aura's expiry: spell_inoculate_nestlewood_owlkin
# (29528 on a Nestlewood Owlkin 16518: UpdateEntry(16534), Talk 0, MoveRandom(15), IMMUNE_TO_PC, DespawnOrUnsummon(15 s),
# RewardPlayerAndGroupAtEvent(16534) of the caster - Inoculation).
AURA_EXPIRE_ENTRY_USES = {29528: (16518, 16534)}
SPAWN_STATE_CHECK_SPELLS = {16989: (176210, 20.0)}
SUMMON_DEST_OFFSETS = {38119: (-14.0, -14.0, 16.0), 38249: (-14.0, -14.0, 16.0)}
# 4.1657 a SpellScript whose only hook is a CheckCast refusing the cast while a creature of the entry is within the distance:
# the record's notNearCreature - spell_challenge_veraku 34895 (Challenge of the Blue Flight: Veraku 18544 within 100 yd
# without the spell's own aura, which a SEND_EVENT spell never applies).
CHECK_CAST_NOT_NEAR = {34895: (18544, 100.0),
                       # 4.1980 spell_disrupt_summoning_ritual (zone_shadowmoon_valley.cpp:1681-1698): an Infernal Oversoul 21735 within
                       # 100 yd without the SEND_EVENT spell's own aura (The Summoning Chamber 10585 / 10602).
                       37285: (21735, 100.0)}
# 4.1751 an item spell whose SpellScript only adds a summon beside its SEND_EVENT (OnEffectHit): the event's record as
# without the script. spell_q9847_a_spirit_ally (32037, A Spirit Ally?: event 11413 summons the Feralfen Serpent Spirit).
# NOT KEPT: the script's Feralfen Totem 18186 at 5 yd left-front for a minute.
SEND_EVENT_EXTRA_SUMMON_SCRIPTS = {32037}
# 4.1219 spell_item_branns_communicator (61122): KilledMonsterCredit(29579) and the user's CastSpell of Contact
# Brann (55038), which summons Brann's image - the item's record is the inner spell's with the credit.
SCRIPTED_ITEM_CASTS = {61122: (55038, [29579])}
# 4.1235 spell_q12066_bunny_kill_credit: the Ley Line Focus Control Ring's channel (47374, its condition: within 7 yd of an
# ELM General Purpose Bunny) ticks 50546 on the bunny, whose script makes the bunny cast 47390 back at the user - that
# beam's periodic 47391 is KILL_CREDIT2 26773. Carried as one use at the nearest bunny within 7 yd with the credit.
SCRIPTED_ITEM_RECORDS = {# P15 the Shattered Sun Banner (34414, start item of The Battle Must Go On 11537 / The Battle for the Sun's Reach Armory
                         # 11538): Shattered Sun Banner 45030 - its SUMMON_OBJECT_WILD of the banner 187123 at the target (20 s) and its
                         # DUMMY at TARGET_UNIT_NEARBY_ENTRY within the spell's 5 yd, which may take a corpse (SPELL_ATTR2_CAN_TARGET_DEAD;
                         # conditions: the Emissary of Hate 25003, not alive); the spell_scripts row on that effect (SCRIPT_COMMAND_CAST_SPELL
                         # 45088, KILL_CREDIT2 25065 at TARGET_UNIT_TARGET_ANY) credits the user. Carried as the use at an Emissary's corpse
                         # within 5 yd with the credit and the banner at the user's spot; not consumed, 60 s cooldown.
                         45030: {'spellId': 45030, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 60000,
                                 'nearCreature': 25003, 'nearCreatureDistance': 5.0, 'nearCreatureDead': True, 'credits': [25065],
                                 'objectEntry': 187123, 'objectDest': 0, 'objectRadius': 0.0, 'objectDurationMs': 20000},
                         # P15 the Forsaken Stink Bomb Cluster (20387, Stinking Up Southshore 1657's source item, from Darkcaller Yanka's
                         # Hallow's End stock): Drop Stink Bomb 24706 (2 s, at the spell focus 1345, aimed at a location - TARGET_FLAG_
                         # DEST_LOCATION) - two TRANS_DOORs (the Forsaken Stink Bomb 180449 and its cloud 180450, a trap of 24918) and
                         # SEND_EVENT 9417, whose event_scripts row is KILL_CREDIT 15415 (the Southshore Stink Bomb Counter) for the user.
                         # Carried as the use at the focus with the event and the bomb object at the user's spot for 4 min (10 s cooldown).
                         # The item's 3 charges (spellcharges -3): the third use takes it. NOT kept: the aimed location (the object lands
                         # at the user) and the cloud trap.
                         24706: {'spellId': 24706, 'targetSelf': True, 'castMs': 2000, 'consume': True, 'charges': 3, 'cooldownMs': 10000, 'focusId': 1345,
                                 'eventId': 9417, 'objectEntry': 180449, 'objectDest': 0, 'objectRadius': 0.0, 'objectDurationMs': 240000},
                         # 4.1780 the Earthshaker Drum (46893, Breakfast Of Champions 14076 / 14092's source item): Pound Drum 66512 (2 s, 5 yd) -
                         # its ACTIVATE_OBJECT (Despawn) at the nearest Mysterious Snow Mound (TARGET_GAMEOBJECT_NEARBY_ENTRY, conditions:
                         # 195308 / 195309; only 195308 is placed) and spell_linked_spell 66512 -> 66510: Summon Deep Jormungar (34920,
                         # TARGET_DEST_CASTER_SUMMON, 60 s), whose loot holds the Jormungar Egg Sac (questrequired). Carried as the use at
                         # a mound spawn (focusObject) with the summon beside the user. NOT kept: the mound's despawn.
                         66512: {'spellId': 66512, 'targetSelf': True, 'castMs': 2000, 'consume': False, 'cooldownMs': 1500,
                                 'focusObject': 195308, 'creatureEntry': 34920, 'creatureDest': 1, 'creatureRadius': 3.0,
                                 'creatureDurationMs': 60000, 'creatureCount': 1},
                         # 4.1780 Fresh Chum (47036, from the Buckets of Fresh Chum: What Do You Feed a Yeti, Anyway? 14112 / 14145): Chum
                         # the Water 66741 (1 s; CONDITION_IN_WATER on the cast) - spell_q14112_14145_chum_the_water's SCRIPT_EFFECT casts
                         # RAND(Summon Angry Kvaldir 66737, North Sea Mako 66738, Thresher 66739, Blue Shark 66740): one of 35072 / 35071 /
                         # 35060 / 35061 for 60 s; the sharks' loot (35060) holds the North Sea Shark Meat (questrequired). Carried as a
                         # random pick at a random point within 20 yd (TARGET_DEST_CASTER_RANDOM; the Kvaldir, Thresher and Blue Shark use
                         # TARGET_DEST_CASTER_RADIUS - the full 20 yd at a random angle - NOT kept apart).
                         66741: {'spellId': 66741, 'targetSelf': True, 'castMs': 1000, 'consume': True, 'cooldownMs': 1500, 'inWater': True,
                                 'creatureChoices': [35072, 35071, 35060, 35061], 'creatureDest': 5, 'creatureRadius': 20.0,
                                 'creatureDurationMs': 60000, 'creatureCount': 1},
                         # 4.1754 the Complimentary Brewfest Sampler (33096: Chug and Chuck! 12022 / 12191, the Brewfest Revelers' wave
                         # emote hands it out, 42518): Toss Mug 42436 - spell_brewfest_toss_mug moves the destination 14 yd ahead and
                         # keeps the first unit in line of the area's targets (TARGET_UNIT_SRC_AREA_ENTRY, the S.T.O.U.T. Utility Target
                         # 24108 its condition names), whose SmartAI SPELLHIT credits the thrower (33 24108). Carried as a hit on the
                         # nearest Utility Target within 14 yd. NOT kept: the line check (P15: the brewer's mug thrown back, 42300, and
                         # Weak Alcohol 42523 are the runtime's, local_gameplay.cpp). The target's SPELLHIT credit (KILL_CREDIT 24108 for the thrower) is the
                         # record's own credit: the target's SmartAI owner is not installed locally (the catalog places it as a
                         # summon-only trigger), so nothing else hears the hit.
                         # 4.1823 the cast's second condition group (elsegroup 1: CONDITION_OBJECT_ENTRY_GUID 23709): the Dark Iron
                         # Guzzler of the Brewfest Dark Iron attack (port 23709) is hit too - its SpellHit kills it; the Utility
                         # Target's credit only for a hit on the Utility Target (creditsOnHitEntry).
                         42436: {'spellId': 42436, 'targetSelf': True, 'castMs': 0, 'consume': True, 'cooldownMs': 0,
                                 'hitEntries': [24108, 23709], 'hitRange': 14.0, 'credits': [24108], 'creditsOnHitEntry': 24108},
                         # 4.1766 Arete's Gate (40730, Second Chances 12847's start item): Summon Arete's Gate 26560. The plain use
                         # (record_of: the focus Archbishop Landgren's Corpse 191578 at his spawn, the DUMMY at Landgren, KILL_CREDIT2
                         # 29550, Arete's Gate 191579 10 yd before the user, no Arete within 100 yd) stays; merged in (mergePlain): the
                         # gate's 85 s (its SmartAI's despawn UPDATE) and the gate's own SmartAI cast - UPDATE after 3 s: 18280 Second
                         # Chances: Summon Lord-Commander Arete (29560) at itself - carried as Arete's summon at the gate's spot 3 s
                         # after the use (the user its summoner, not the gate). npc_lord_arete is ported (local_creature_ports_quests.inc):
                         # the soul scene, then the quest giver of 12852 and the ender of 12847.
                         26560: {'spellId': 26560, 'mergePlain': True, 'objectDurationMs': 85000,
                                 'creatureEntry': 29560, 'creatureDest': 2, 'creatureRadius': 10.0, 'creatureDurationMs': 0,
                                 'creatureCount': 1, 'creatureDelayMs': 3000},
                         # 4.1726 the Sacred Frostsaber Meat (12733, at the spell focus 783): Summon Shy-Rotam 16796's SEND_EVENT 4975
                         # (event_scripts: quest 5056 explored after 1 s) and spell_q5056_summon_shy_rotam's AfterCast summon of
                         # Shy-Rotam (10737, 15 min) at its fixed spot, attacking the caster (the hostile beast attacks by itself).
                         16796: {'spellId': 16796, 'targetSelf': True, 'castMs': 2500, 'consume': True, 'cooldownMs': 0, 'focusId': 783,
                                 'eventId': 4975, 'creatureEntry': 10737, 'creatureDest': 0, 'creatureDurationMs': 900000, 'creatureCount': 1,
                                 'creatureRadius': 0.0, 'creatureAt': [8072.38, -3833.81, 690.03]},
                         # 4.1716 the Oculus drakes' essences (Emerald 37815, Amber 37859, Ruby 37860: Call Emerald / Amber / Ruby Drake 49345 /
                         # 49461 / 49462, 0.5 s): their SUMMON of the drake (summon properties 941) beside the FORCE_CAST of the
                         # serverside 47067; npc_oculus_drake::IsSummonedBy boards the summoner (the Ride ... Drake Que trigger) -
                         # creatureVehicle at the caster (spell_oculus_call_ruby_emerald_amber_drake's 12 yd lift and the drake's
                         # flight down are not shown). Outside The Oculus (the items' Map 578) the drake leaves at once
                         # (local_creature_ports_oculus.inc).
                         49345: {'spellId': 49345, 'targetSelf': True, 'castMs': 500, 'consume': False, 'cooldownMs': 0,
                                 'creatureEntry': 27692, 'creatureDest': 0, 'creatureDurationMs': 0, 'creatureCount': 1, 'creatureRadius': 0.0,
                                 'creatureVehicle': True},
                         49461: {'spellId': 49461, 'targetSelf': True, 'castMs': 500, 'consume': False, 'cooldownMs': 0,
                                 'creatureEntry': 27755, 'creatureDest': 0, 'creatureDurationMs': 0, 'creatureCount': 1, 'creatureRadius': 0.0,
                                 'creatureVehicle': True},
                         49462: {'spellId': 49462, 'targetSelf': True, 'castMs': 500, 'consume': False, 'cooldownMs': 0,
                                 'creatureEntry': 27756, 'creatureDest': 0, 'creatureDurationMs': 0, 'creatureCount': 1, 'creatureRadius': 0.0,
                                 'creatureVehicle': True},
                         # 4.1689 Omokk's Head (12534): Urok's Challenge 16447 - EFFECT_0's SEND_EVENT 4845 (instance_blackrock_spire's
                         # ProcessEvent EVENT_UROK_DOOMHOWL, which starts Urok's challenge: local_instance_ports.inc
                         # blackrockSpireUrokStart) and EFFECT_1's ACTIVATE_OBJECT at the aimed Urok's Tribute Pile (175621, whose
                         # SPELLHIT row places the Challenge to Urok - carried by the same instance port). Read as a use within the
                         # spell's reach of the pile, sending the event; Urok (10584) is the instance script's summon.
                         16447: {'spellId': 16447, 'targetSelf': True, 'castMs': 2000, 'consume': False, 'cooldownMs': 0,
                                 'focusObject': 175621, 'eventId': 4845},
                         # 4.1751 the War Horn Mouthpiece (6074, charges -1): Sound War Horn 7285 - EFFECT_0's OPEN_LOCK at the aimed
                         # Mouthpiece Mount (138497, a GOOBER whose lock 159 takes this item as its key; no script) and EFFECT_1's
                         # SEND_EVENT 1033 (event_scripts: Khan Hratha 5402 and his Kolkar guards; Khan Hratha, 1380 / 1381). Read as
                         # a use within the spell's 5 yd of a Mount spawn, sending the event; the Mount's own use (its open state) is
                         # not kept.
                         7285: {'spellId': 7285, 'targetSelf': True, 'castMs': 0, 'consume': True, 'cooldownMs': 0,
                                'focusObject': 138497, 'eventId': 1033},
                         # 4.1674 the Eggscilloscope Prototype (12286): Freeze Rookery Egg - Prototype 16028, spell_item_freeze_rookery_egg -
                         # its OPEN_LOCK at the aimed Rookery Egg (175124, Blackrock Spire) only UseDoorOrButton's the egg (frozen);
                         # EFFECT_1's QUEST_COMPLETE 4734 (Egg Freezing) goes to the caster. Read as a use within the spell's reach of
                         # a Rookery Egg spawn (focusObject); the egg's frozen state (which Egg Collection's 15748 / 4735 checks) is
                         # not kept.
                         16028: {'spellId': 16028, 'targetSelf': True, 'castMs': 3000, 'consume': False, 'cooldownMs': 3000,
                                 'focusObject': 175124, 'questComplete': [4734]},
                         # 4.1757 Dawn's Gambit (12368): Dawn's Gambit 17045 - EFFECT_0's QUEST_COMPLETE 4771 (Dawn's Gambit) at the
                         # caster; EFFECT_1/2 place the gambit objects (176110, 177304, SUMMON_OBJECT_WILD in front of the caster,
                         # the Viewing Room device's look) - not placed here. No spell focus or area; 1.5 s cast; the item's charge
                         # is spent (spellcharges -1).
                         17045: {'spellId': 17045, 'targetSelf': True, 'castMs': 1500, 'consume': True, 'cooldownMs': 0,
                                 'questComplete': [4771]},
                         # 4.1674 the Stink Bomb Cleaner (20604): Clean Up Stink Bomb 24973 - its two ACTIVATE_OBJECTs at the stink bombs
                         # around (TARGET_GAMEOBJECT_SRC_AREA, the Forsaken Stink Bombs' despawn) need no target; EFFECT_2's QUEST_COMPLETE
                         # 8373 (The Power of Pine) reaches the caster at every cast. The bombs' cleanup is not kept.
                         24973: {'spellId': 24973, 'targetSelf': True, 'castMs': 1500, 'consume': True, 'cooldownMs': 60000,
                                 'questComplete': [8373]},
                         # 4.1674 the Toxic Fogger (5638): Toxic Fogger 6620 at the spell focus 15 (the Venture Co. site); its TRANS_DOOR
                         # places The Toxic Fogger (19586, SpellDuration 3: 60 s) where the caster stands (the ground point the
                         # reference aims, TARGET_FLAG_DEST_LOCATION, is the caster's spot here) and QUEST_COMPLETE 1086 (The Flying
                         # Machine Airport) reaches the caster. The item is its own totem (always carried).
                         6620: {'spellId': 6620, 'targetSelf': True, 'castMs': 5000, 'consume': True, 'cooldownMs': 0, 'focusId': 15,
                                'objectEntry': 19586, 'objectDest': 0, 'objectDurationMs': 60000, 'objectRadius': 0.0,
                                'questComplete': [1086]},
                         # 4.1629 the Scepter of Command (39238): 52487 at the aimed Bloated Abomination (28843, its implicit-target
                         # condition; 20 yd) - a PERIODIC_TRIGGER_SPELL of Charm Bloated Abomination (52488: MOD_CHARM, 180 s) on the
                         # channel target: the user possesses the abomination for the charm's 180 s (possessTarget); its bar's Burst at
                         # the Seams 52510 is a ported possess spell (POSSESS_PORT_CREDITS). Not kept: the channel's own hold.
                         52487: {'spellId': 52487, 'targetSelf': False, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                 'targetAny': True, 'targetEntry': 28843, 'castRange': 20.0, 'possessTarget': True,
                                 'creaturePossess': True, 'creaturePossessMs': 180000},
                         # 4.1992 the Scepter of Suggestion (39157): 52252 at the aimed Blight Geist (28750, its implicit-target condition;
                         # 20 yd) - the same Charm Channel, whose PERIODIC_TRIGGER_SPELL Charm Geist 52244 (MOD_CHARM, 60 s) the user holds
                         # the geist by; its bar's Harvest Blight Crystal 52245 is a ported possess spell (POSSESS_PORT_CREDITS: the
                         # geist's SmartAI walk to a crystal and its Kill Credit - Blighted Geist 52248, It Rolls Downhill 12673).
                         52252: {'spellId': 52252, 'targetSelf': False, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                 'targetAny': True, 'targetEntry': 28750, 'castRange': 20.0, 'possessTarget': True,
                                 'creaturePossess': True, 'creaturePossessMs': 60000},
                         # 4.1994 the Warsong Flare Gun (34971, Coward Delivery... Under 30 Minutes or it's Free 11711): Signal Alliance 45958
                         # (conditions SOURCE_TYPE 17: the caster holds Escorting Alliance Deserter 45957 - the Alliance Deserter 25761's
                         # creature_template_addon aura, APPLY_AREA_AURA_OWNER within 10 yd: its owner near it); its SCRIPT_EFFECT and
                         # DUMMY have no script, spell_linked_spell casts Signal Alliance 45956 - SUMMON of the Alliance Officer 25759
                         # at its spell_target_position (TARGET_DEST_DB; SpellDuration 4: 120 s), whose SmartAI walks to the camp,
                         # explores 11711 for the characters within 40 yd and despawns the deserters within 50 yd.
                         # DEVIATION: the deserter near the user is any one (nearCreature), not only the user's own.
                         45958: {'spellId': 45958, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                 'nearCreature': 25761, 'nearCreatureDistance': 10.0,
                                 'creatureEntry': 25759, 'creatureDest': 0, 'creatureDurationMs': 120000, 'creatureCount': 1,
                                 'creatureRadius': 0.0, 'creatureAt': [2921.65, 5347.06, 61.282]},
                         # 4.1993 Naturalized Ammunition (31807, Fire At Will! 10911's source item): Death's Door Fel Cannon 39219 - MOD_CHARM
                         # at TARGET_UNIT_NEARBY_ENTRY (conditions SOURCE_TYPE 13: the Death's Door Fel Cannon 22443; 35 yd; SpellDuration
                         # 25: 180 s): the user possesses the nearest cannon; its bar's Artillery on the Warp-Gate 39221 is a ported
                         # possess spell (POSSESS_PORT_CREDITS: npc_deaths_door_fell_cannon_target_bunny's gate credits).
                         39219: {'spellId': 39219, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                 'hitEntries': [22443], 'hitRange': 35.0, 'possessTarget': True,
                                 'creaturePossess': True, 'creaturePossessMs': 180000},
                         # 4.1444 the Portable Seismograph (35837): spell_q12014_steady_as_a_rock - AfterCast, with Steady as a Rock?
                         # (12014) incomplete, the caster summons the Portable Seismograph chest (188367, 60 s) 3 yd in front of
                         # itself; its loot (23406) holds the Seismograph Reading. The cast's SEND_EVENT 17566 has no handler.
                         # Read here as "not yet complete" (notQuestComplete; the reference also needs the quest in the log).
                         47130: {'spellId': 47130, 'targetSelf': True, 'castMs': 2000, 'consume': False, 'cooldownMs': 0,
                                 'objectEntry': 188367, 'objectDest': 2, 'objectRadius': 3.0, 'objectDurationMs': 60000,
                                 'notQuestComplete': 12014},
                         # 4.1444 spell_item_venomhide_feed: the Venomhide Hatchling's feeds (Hungry, Hungry Hatchling 65200, Gorishi
                         # Grub 65258, Poached, Scrambled, Or Raw? 65265) - CheckCast wants one of the caster's Venomhide Hatchlings
                         # (34320, a companion), UpdateTarget aims the triggered dummy at it, and EFFECT_1's KILL_CREDIT goes to the
                         # caster. Read as a Venomhide Hatchling within 30 yd (nearCreature; the reference wants the caster's own).
                         65200: {'spellId': 65200, 'targetSelf': True, 'castMs': 0, 'consume': True, 'cooldownMs': 0,
                                 'nearCreature': 34320, 'nearCreatureDistance': 30.0, 'credits': [34327]},
                         65258: {'spellId': 65258, 'targetSelf': True, 'castMs': 0, 'consume': True, 'cooldownMs': 0,
                                 'nearCreature': 34320, 'nearCreatureDistance': 30.0, 'credits': [34336]},
                         65265: {'spellId': 65265, 'targetSelf': True, 'castMs': 0, 'consume': True, 'cooldownMs': 0,
                                 'nearCreature': 34320, 'nearCreatureDistance': 30.0, 'credits': [34338]},
                         # 4.1739 Fresh Ice Rhino Meat (41340): Feed Stormcrest Eagle 56393 - spell_feed_stormcrest_eagle's CheckCast
                         # wants a living Stormcrest Eagle (29854) within 15 yd; EFFECT_0's dummy aura on that eagle (TARGET_UNIT_NEARBY_ENTRY)
                         # marks it fed, EFFECT_1's KILL_CREDIT2 (Eagle Feeding Kill Credit 29816) goes to the caster - Loyal Companions
                         # (12865). Deviation: the fed eagle's aura is not kept (its implicit-target condition that the same eagle can't be
                         # fed twice is not carried).
                         56393: {'spellId': 56393, 'targetSelf': True, 'castMs': 0, 'consume': True, 'cooldownMs': 0,
                                 'nearCreature': 29854, 'nearCreatureDistance': 15.0, 'credits': [29816]},
                         # 4.1434 the Practice Torches (34862): Torch Toss 45732, a TRIGGER_MISSILE at TARGET_UNIT_DEST_AREA_ENTRY around
                         # the aimed spot whose Torch Toss (land) 46054 reaches the Torch Tossing Target Bunny (25535) that carries the
                         # Target Indicator (45723, the brazier the controller's picker lit) - its SPELLHIT row casts Braziers Hit!
                         # at the thrower. (The ground point is not aimed: the nearest lit bunny within the spell's 30 yd stands
                         # for it, as for the Water Bucket.) At the Midsummer braziers' spell focus 1365.
                         # P15 the Unlit Torches (34833, the Torch Catching quests' start item): Fling Torch 46747 (0.5 s, at the
                         # Midsummer spell focus 1365) - spell_midsummer_fling_torch's torch thrown at the [PH] Torch Catching Target
                         # Bunny's circle and caught by standing where it lands (holidayGame 1: the runtime's torchCatchStart /
                         # torchCatchTick); the quests complete through it (RUNTIME_QUEST_EVENTS).
                         46747: {'spellId': 46747, 'targetSelf': True, 'castMs': 500, 'consume': False, 'cooldownMs': 5000, 'focusId': 1365,
                                 'holidayGame': 1},
                         45732: {'spellId': 45732, 'targetSelf': False, 'castMs': 100, 'consume': False, 'cooldownMs': 0, 'focusId': 1365,
                                 'hitEntries': [25535], 'hitRange': 30.0, 'hitSpell': 46054, 'hitAura': 45723},
                         # 4.1414 the Box o' Tricks (37097, at the spell focus 1438): spell_q10563_q10596_to_legion_hold_aura - at the
                         # 60 s disguise's apply Deathbringer Jovaan (21633, 64 s) at his fixed spot (the character's stun is not
                         # kept), at its removal KilledMonsterCredit(21502): creatureAt, creditDelayMs.
                         37097: {'spellId': 37097, 'targetSelf': True, 'castMs': 3000, 'consume': False, 'cooldownMs': 0, 'focusId': 1438,
                                 'creatureEntry': 21633, 'creatureDest': 0, 'creatureDurationMs': 64000, 'creatureCount': 1, 'creatureRadius': 0.0,
                                 'creatureAt': [-3311.13, 2946.15, 171.1], 'credits': [21502], 'creditDelayMs': 60000},
                         # 4.1666 the Prophet of Akali Convocation (39566: 52956, 5 s, at the circle's spell focus 1560): its SUMMON
                         # of the Prophet of Akali (29028, 300 s) at TARGET_DEST_NEARBY_ENTRY - the ELM General Purpose Bunny Large
                         # its implicit-target condition names (24021, spawn 45214 in the circle): creatureAt. The prophet's
                         # SmartAI is the port PortProphetOfAkali (creature_ports.json).
                         52956: {'spellId': 52956, 'targetSelf': True, 'castMs': 5000, 'consume': False, 'cooldownMs': 5000, 'focusId': 1560,
                                 'creatureEntry': 29028, 'creatureDest': 0, 'creatureDurationMs': 300000, 'creatureCount': 1,
                                 'creatureRadius': 0.0, 'creatureAt': [6448.94, -4475.18, 451.329]},
                         # 4.1437 Rexxar's Whistle (38173): spell_q10714_on_spirits_wings - the dummy at the ground point (10 yd,
                         # TARGET_UNIT_DEST_AREA_ENTRY of the Bloodmaul Taskmaster / Soothsayer) credits 22383 when it reaches both
                         # spawns 77757 and 78693 at once: a use within the spell's 25 yd of their midpoint (their liveness is not
                         # checked).
                         # 4.1437 the Fiery Soul Fragment (36587, at the spell focus 1425): its spell_linked_spell 36573 is
                         # spell_q10525_vision_guide - a 75 s aura whose removal gives AreaExploredOrEventHappens(10525) (Vision
                         # Guide): the quest event 75 s after the use (creditDelayMs). The vision's flight (SEND_TAXI 632), the
                         # transform and the closing teleport are not kept.
                         36587: {'spellId': 36587, 'targetSelf': True, 'castMs': 1000, 'consume': False, 'cooldownMs': 0, 'focusId': 1425,
                                 'questComplete': [10525], 'creditDelayMs': 75000},
                         # 4.1437 the Gossamer Potion (49097, at the spell focus 1537): 30 s of invisibility in Arugal's vision
                         # (a teleport to map 0); its removal casts 49098 (spell_linked_spell -49097) - QUEST_COMPLETE 12327 and
                         # the teleport back (Out of Body Experience). Carried as the quest event 30 s after the use.
                         # 4.1896 and the trip: TELEPORT_UNITS to 49097's spell_target_position (map 0, -481.042 1492.95 19.9321)
                         # and, at the expiry, 49098's (map 571, 3842.16 -3428.43 293.105 1.8776). NOT kept: the INVISIBILITY /
                         # INVISIBILITY_DETECT 10 auras and the Shade of Arugal's scene (areatrigger 4990's SmartAI data set).
                         49097: {'spellId': 49097, 'targetSelf': True, 'castMs': 2000, 'consume': False, 'cooldownMs': 0, 'focusId': 1537,
                                 'questComplete': [12327], 'creditDelayMs': 30000,
                                 'teleport': {'mapId': 0, 'x': -481.042, 'y': 1492.95, 'z': 19.9321, 'orientation': 0.0},
                                 'returnTeleport': {'mapId': 571, 'x': 3842.16, 'y': -3428.43, 'z': 293.105, 'orientation': 1.8776}},
                         # 4.1657 the Bloodgem Shard (28452): Siphon Bloodgem 34367, a 10 s channel (SPELL_ATTR1_IS_CHANNELED) whose cast
                         # condition wants a Netherstorm Crystal Target (19421) within 15 yd (its nearby-entry dummy aura); the channel's
                         # PERIODIC_TRIGGER_SPELL ticks once, at 10 s, with Bloodgem Infusion 34379 - QUEST_COMPLETE 10204 (Bloodgem
                         # Crystals) at the caster. Read as a 10 s cast at the crystal target (an interrupted channel never ticks); the
                         # infusion's party buffs (MOD_HEALING_PCT / MOD_DAMAGE_PERCENT_DONE) and the dummy auras are not kept.
                         34367: {'spellId': 34367, 'targetSelf': True, 'castMs': 10000, 'consume': True, 'cooldownMs': 0,
                                 'nearCreature': 19421, 'nearCreatureDistance': 15.0, 'questComplete': [10204]},
                         # 4.1667 Zezzak's Shard (31463): Absorb Eye of Grillok 38554 - spell_item_eye_of_grillok's CheckCast wants a living
                         # Eye of Grillok (19440) aimed (25 yd); its aura's first PERIODIC_TRIGGER_SPELL tick (3 s, the AuraScript's
                         # OnPeriodic) has the caster cast Eye of Grillok 38495 at itself and despawns the eye. 38495 (300 s) ticks every
                         # 5 s with Quest Credit for Eye of Grillok 38530 (SpellInfoCorrections' TriggerSpell) - a SCRIPT_EFFECT at
                         # TARGET_UNIT_NEARBY_ENTRY 10 yd whose condition names the Eye of Grillok Quest Credit Bunny (22177, beside
                         # Zezzak): the bunny's SmartAI SPELLHIT credits the invoker (The Eyes of Grillok) and casts the Cancel 38529
                         # that removes the aura (carry: the carry ends at that hit). The aura's dummy effect on the eye is not kept.
                         38554: {'spellId': 38554, 'targetSelf': False, 'castMs': 1000, 'consume': False, 'cooldownMs': 1000,
                                 'targetAny': True, 'targetEntry': 19440, 'castRange': 25.0,
                                 'carry': {'delayMs': 3000, 'tickMs': 5000, 'durationMs': 300000, 'entry': 22177, 'spell': 38530, 'range': 10.0}},
                         38173: {'spellId': 38173, 'targetSelf': True, 'castMs': 3000, 'consume': False, 'cooldownMs': 0,
                                 'focus': [{'mapId': 530, 'x': 3280.7, 'y': 5706.51, 'z': -5.4, 'radius': 25.0}], 'credits': [22383]},
                         32146: {'spellId': 32146, 'targetSelf': False, 'castMs': 1000, 'consume': False, 'cooldownMs': 0,
                                 'hitEntries': [18240], 'hitRange': 5.0},  # 4.1406 Torch of Liquid Fire: spell_q9874_liquid_fire (port 18240)
                         # 4.1673 the Tainted Quel'Delar's Cleanse Quel'Delar (70477 / 70548, SEND_EVENT 22833 / 22854 with no
                         # event script; 1.5 s cast, spell focus 1641, AreaGroup 2447 - the Sunwell): spell_bh_cleanse_quel_delar
                         # makes the nearest living Grand Magister Rommath within 50 yd run his scene (npc_grand_magister_rommath,
                         # local_creature_ports_quests.inc), which places Quel'Delar (201794). The focus is the Sunwell Spell
                         # Focus (201796, phase 2048, as Rommath). Not kept: the AreaGroup check (the focus stands for it).
                         70477: {'spellId': 70477, 'targetSelf': False, 'castMs': 1500, 'consume': False, 'cooldownMs': 0,
                                 'focusId': 1641, 'hitEntries': [37763], 'hitRange': 50.0},
                         70548: {'spellId': 70548, 'targetSelf': False, 'castMs': 1500, 'consume': False, 'cooldownMs': 0,
                                 'focusId': 1641, 'hitEntries': [37763], 'hitRange': 50.0},
                         47374: {'spellId': 47374, 'targetSelf': False, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                 'hitEntries': [23837], 'hitRange': 7.0, 'credits': [26773]},
                         # 4.1709 the Attuned Crystal Cores (34368, Erratic Behavior 11524 / Further Conversions 11525): Converting
                         # Sentry 44997 - EFFECT_0's dummy at the aimed Erratic Sentry (24972, whose SmartAI despawns on the hit),
                         # EFFECT_1 triggers 44999 at the caster, which summons a Converted Sentry (24981); its SmartAI casts
                         # Converted Sentry Credit 45009 (KILL_CREDIT2 24991) at its summoner. Carried as the hit on the nearest
                         # Erratic Sentry within 30 yd with the credit; the Converted Sentry (a line, random movement, 7.5 s) is not
                         # summoned.
                         44997: {'spellId': 44997, 'targetSelf': False, 'castMs': 2000, 'consume': False, 'cooldownMs': 0,
                                 'hitEntries': [24972], 'hitRange': 30.0, 'credits': [24991]},
                         # 4.1709 the Razorthorn Flayer Gland (34255, Discovering / Rediscovering Your Roots 11520 / 11521): 44881
                         # charms a Razorthorn Ravager (24922, conditions); the ravager's dig (spell_q11520_discovering_your_roots)
                         # walks to the nearest Razorthorn Dirt Mound (187073) within 20 yd, deactivates it and casts Summon
                         # Razorthorn Root 44941 (SUMMON_OBJECT_WILD 187072, 120 s, at the mound - conditions), whose loot (22993)
                         # holds the Razorthorn Root. Carried as the gland's use near a Dirt Mound placing the Root chest 3 yd
                         # away for 120 s; not kept: the charm and the ravager's walk, the mound's deactivation.
                         44881: {'spellId': 44881, 'targetSelf': True, 'castMs': 500, 'consume': False, 'cooldownMs': 0,
                                 'focusObject': 187073, 'objectEntry': 187072, 'objectDest': 2, 'objectRadius': 3.0,
                                 'objectDurationMs': 120000},
                         # 4.1735 the Ata'mal Armament's 45149 (4.1709 carried it here, but a use event's createItem is no runtime
                         # field) is now a plain use create (item_use_creates: its focus 1485 and the anvil-focus DUMMY).
                         # 4.1735 Sturdy Crates (36771, Worm Wrangler 12078): Capture Jormungar Spawn 47431 at an Ice Heart
                         # Jormungar Spawn (26359; conditions: that creature, the Ice Heart Cavern area 4195) - a DUMMY nothing
                         # hears and SUMMON_OBJECT_WILD 190510 (TARGET_DEST_TARGET_ANY, 20 s) at it. The Captured Jormungar Spawn
                         # goober's own spell (47451) gives the user the Captured Jormungar Spawn item (36772; summoned_goober_creates,
                         # the item-placed goobers too); its SmartAI's JUST_CREATED despawns the creature within 5 yd. NOT KEPT: the
                         # area condition (the spawns live only there).
                         # 4.1763 the Phial of Scrying (5251, The Master's Glaive 944's start item): Create Scrying Bowl 5809 -
                         # SUMMON_OBJECT_WILD 10076 (120 s, cast 2.5 s, item cooldown 120 s) at a ground target within 5 yd
                         # (TARGET_FLAG_DEST_LOCATION, which record_of refuses): here 3 yd before the user. The bowl ends 944 and
                         # starts The Twilight Camp 949 (summoned_givers' item-placed quest-giver objects). NOT KEPT: the chosen
                         # ground spot, the phial's 5 charges (it stays; the cooldown spaces the uses).
                         5809: {'spellId': 5809, 'targetSelf': True, 'castMs': 2500, 'consume': False, 'cooldownMs': 120000,
                                'objectEntry': 10076, 'objectDest': 2, 'objectRadius': 3.0, 'objectDurationMs': 120000},
                         # 4.1763 the Sanctified Crystal (23417, An Ambitious Plan 9383's start item): 29364 at an Uncontrolled
                         # Voidwalker (16975; its condition) - EFFECT_0's SUMMON_OBJECT_WILD Glowing Crystal 181574 (75 s) at the
                         # target (TARGET_DEST_TARGET_ANY), EFFECT_1's INSTAKILL of it (targetKill: a plain death). The crystal
                         # yields the Glowing Crystal item 23442 (PORTED_SCRIPT_CHESTS). Charges -1: spent by the use.
                         29364: {'spellId': 29364, 'targetSelf': False, 'castMs': 0, 'consume': True, 'cooldownMs': 0,
                                 'targetAny': True, 'targetEntry': 16975, 'castRange': 30.0, 'targetKill': True,
                                 'objectEntry': 181574, 'objectDest': 4, 'objectRadius': 0.0, 'objectDurationMs': 75000},
                         47431: {'spellId': 47431, 'targetSelf': False, 'castMs': 2000, 'consume': False, 'cooldownMs': 10000,
                                 'targetAny': True, 'targetEntry': 26359, 'castRange': 5.0,
                                 'objectEntry': 190510, 'objectDest': 4, 'objectRadius': 0.0, 'objectDurationMs': 20000},
                         # 4.1237 Oronok's Boar Whistle (36652, TARGET_UNIT_SRC_AREA_ENTRY 15 yd): the nearest Tuber Node hears it
                         # (npc_shadowmoon_tuber_node, include/game/local_creature_ports.inc).
                         36652: {'spellId': 36652, 'targetSelf': False, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                 'hitEntries': [21347], 'hitRange': 15.0},
                         # 4.1237 Call Totem of Spirits (36107): the Totem of Spirits (21071, an ally guardian, 120 s) at the
                         # caster's summon spot - npc_enraged_spirit credits its owner.
                         36107: {'spellId': 36107, 'targetSelf': False, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                 'creatureEntry': 21071, 'creatureDest': 1, 'creatureDurationMs': 120000, 'creatureCount': 1,
                                 'creatureRadius': 0.0},
                         # 4.1258 Freya's Horn's Call of the Lifewarden (51957): spell_q12620_the_lifewarden_wrath takes its
                         # SEND_EVENT (Freya's Presence's scene: the revived servants, Lifeforce on the saboteurs - not kept);
                         # its KILL_CREDIT2 28595 reaches the caster at the Glimmering Crystal Focus (191192: focus 1563, 20 yd).
                         51957: {'spellId': 51957, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                 'credits': [28595], 'focus': [{'mapId': 571, 'x': 6204.76, 'y': 4766.0, 'z': 221.532, 'radius': 20.0}]},
                         # 4.1260 the Exorcism Censer's Exorcise Spirits (23208, 4 s, at a Terrordale Haunting Spirit focus 1284):
                         # its SUMMON and the TRIGGER_SPELL chain 23209 -> 23253 (serverside spells, a SUMMON each) bring three
                         # Terrordale Spirits (14564, 600 s) at the summon spot; the ACTIVATE_OBJECT of the haunting spirit
                         # objects is their animation alone.
                         23208: {'spellId': 23208, 'targetSelf': False, 'castMs': 4000, 'consume': False, 'cooldownMs': 0,
                                 'creatureEntry': 14564, 'creatureDest': 1, 'creatureDurationMs': 600000, 'creatureCount': 3,
                                 'creatureRadius': 0.0, 'focusId': 1284},
                         # 4.1268 the Oscillating Frequency Scanners' spell (37390): its SUMMON of the master bunny (21760) at the
                         # caster's front (TARGET_DEST_CASTER_FRONT, wild: SummonProperties 64; 210 s) - the bunny's script
                         # (creature_ports.json) does the rest; its TRIGGER_SPELL 37503 names no spell.
                         37390: {'spellId': 37390, 'targetSelf': False, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                 'creatureEntry': 21760, 'creatureDest': 2, 'creatureDurationMs': 210000, 'creatureCount': 1,
                                 'creatureRadius': 0.0},
                         # 4.1460 the RJR Rifle's Shoot RJR (51330, 1 s, TARGET_UNIT_TARGET_ANY 15 yd): spell_q12589_shoot_rjr's
                         # check allows only Lucky Wilhelm (28054), whose port carries the dummy's roll and its apple credit.
                         51330: {'spellId': 51330, 'targetSelf': False, 'castMs': 1000, 'consume': False, 'cooldownMs': 0,
                                 'hitEntries': [28054], 'hitRange': 15.0},
                         # 4.1483 the Arcane Disruptor (37888): Arcane Disruption 49590, an APPLY_AURA DUMMY at TARGET_UNIT_NEARBY_ENTRY
                         # (8 yd) whose implicit-target conditions name the living Grain Crate Helpers (27827) - the nearest one hears
                         # it (npc_create_helper_cot, local_boss_ports_cot.inc). The item's 10 s cooldown.
                         49590: {'spellId': 49590, 'targetSelf': False, 'castMs': 0, 'consume': False, 'cooldownMs': 10000,
                                 'hitEntries': [27827], 'hitRange': 8.0},
                         # 4.1519 Ahunae's Knife (38731): spell_q12659_ahunaes_knife (spell_quest.cpp) - the DUMMY at the aimed unit
                         # (TARGET_UNIT_TARGET_ANY, 5 yd, 1 s cast), whose implicit-target conditions (source type 17) want a dead
                         # Heb'Drakkar Headhunter (28600) or Striker (28465): KilledMonsterCredit(28622) for the caster (Scalps!
                         # 12659). Not kept: the scalped corpse's DespawnOrUnsummon (the corpse stays until its own despawn).
                         52090: {'spellId': 52090, 'targetSelf': False, 'castMs': 1000, 'consume': False, 'cooldownMs': 0,
                                 'targetAny': True, 'targetEntry': 28600, 'targetEntryAlt': 28465, 'targetDead': True,
                                 'castRange': 5.0, 'credits': [28622]},
                         # 4.1519 the Tablets of Pronouncement (42442, at the spell focus 1572 - the Hodir's Helm spot 192165):
                         # spell_q12987_read_pronouncement - at the 2 s self aura's apply, with an Ice Spike Target Bunny (30215)
                         # within 25 yd, KilledMonsterCredit(30210) for the reader (Mounting Hodir's Helm 12987). The bunny's two
                         # addon-channel lines (CHAT_MSG_ADDON, no visible text) are not sent.
                         56278: {'spellId': 56278, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                 'focusId': 1572, 'nearCreature': 30215, 'nearCreatureDistance': 25.0, 'credits': [30210]},
                         # 4.1519 the Telluric Poultice (41988): Telluric Poultice 55797 at the aimed living Fallen Earthen Defender
                         # (30035, TARGET_UNIT_TARGET_ANY 10 yd) triggers Healing Finished's 8 s periodic heal 59557 on it, whose
                         # removal is spell_q12937_relief_for_the_fallen: KilledMonsterCredit(30035) for the caster (Relief for the
                         # Fallen 12937) - the credit 8 s after the use (creditDelayMs). Not kept: the defender standing up, its
                         # healed line, its DespawnOrUnsummon(5 s) and the caster's Aid of the Earthen (55809) 5 s later.
                         55797: {'spellId': 55797, 'targetSelf': False, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                 'targetAny': True, 'targetEntry': 30035, 'castRange': 10.0, 'credits': [30035], 'creditDelayMs': 8000},
                         # 4.1519 the Lifeblood Gem (40397): 54191 at the aimed dead Lifeblood Elemental (29124, 20 yd) - a 4 s
                         # PERIODIC_TRIGGER_SPELL whose one tick (4 s) casts 54190, spell_q12805_lifeblood_dummy: KilledMonsterCredit(29303)
                         # for the caster (Salvaging Life's Strength 12805) - the credit 4 s after the use. Not kept: the group members'
                         # credit within reward distance, the corpse's cast of the effect value spell and its DespawnOrUnsummon(2 s).
                         54191: {'spellId': 54191, 'targetSelf': False, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                 'targetAny': True, 'targetEntry': 29124, 'targetDead': True, 'castRange': 20.0, 'credits': [29303],
                                 'creditDelayMs': 4000},
                         # 4.1520 the Wrangling Rope (32698): spell_q11065_wrangle_some_aether_rays - CheckCast wants the aimed unit
                         # below 40 % health (its implicit-target condition: a living Aether Ray 22181, 45 yd, 1 s cast); the aura's
                         # apply sets 5 s and stops the ray, its removal gives KilledMonsterCredit(23343) to the caster (Wrangle Some
                         # Aether Rays! 11065 / 11066) - the credit 5 s after the use. NOT KEPT: the ray's AttackStop / passive
                         # state, the tamed ray (23343, 180 s) that follows the caster and the wild ray's DespawnOrUnsummon.
                         40856: {'spellId': 40856, 'targetSelf': False, 'castMs': 1000, 'consume': False, 'cooldownMs': 0,
                                 'targetAny': True, 'targetEntry': 22181, 'targetHealthBelowPct': 40, 'castRange': 45.0,
                                 'credits': [23343], 'creditDelayMs': 5000},
                         # 4.1534 Tharnariun's Hope (7586): Place Tharnariun's Trap 9437 (2 s, SUMMON_OBJECT_WILD 111148 at
                         # TARGET_DEST_CASTER_SUMMON) - the Bear Trap's spell 9439 at a Rabid Thistle Bear (2164) stepping in it is
                         # npc_rabid_thistle_bear's SpellHit (zone_darkshore.cpp): the trap's owner gets KilledMonsterCredit(11836)
                         # (Plagued Lands 2118). Carried as the credit when a Rabid Thistle Bear stands within the trap's 5 yd of the
                         # placer, merged into the plain use (the trap 111148 is still placed). Deviations: the use is refused
                         # ("Requires a nearby creature") without such a bear, so the trap can't be laid out in advance; NOT KEPT:
                         # the bear turning into the Captured Rabid Thistle Bear (11836) that follows the placer for 240 s, and
                         # Tharnarium's Heal emote.
                         9437: {'spellId': 9437, 'targetSelf': True, 'castMs': 2000, 'consume': False, 'cooldownMs': 0,
                                'nearCreature': 2164, 'nearCreatureDistance': 5.0, 'credits': [11836], 'mergePlain': True},
                         # 4.1522 Yarzill's Mutton (32503): Serving Poisoned Mutton 40468 - the Delicious Mutton (185893, SUMMON_OBJECT_WILD
                         # at TARGET_DEST_CASTER_SUMMON, 60 s) and the DUMMY at the nearby Dragonmaw Peon (TARGET_UNIT_NEARBY_ENTRY, its
                         # implicit-target condition 22252, the spell's 40 yd) - npc_dragonmaw_peon (local_creature_ports_quests.inc) eats
                         # it and credits 23209 (A Slow Death 11020). The nearest peon within 40 yd hears it.
                         40468: {'spellId': 40468, 'targetSelf': False, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                 'objectEntry': 185893, 'objectDest': 1, 'objectRadius': 0.0, 'objectDurationMs': 60000,
                                 'hitEntries': [22252], 'hitRange': 40.0},
                         # 4.1522 the Smoke Bomb (37621): 49075's DUMMY at TARGET_UNIT_DEST_AREA_ENTRY of the Venture Co. Straggler
                         # (condition 27570) - npc_venture_co_straggler gives Venture Straggler Credit 27568 (Smoke 'Em Out 12323 / 12324).
                         # The aimed spot is not carried: the nearest straggler within the spell's 40 yd of the thrower hears it (the
                         # reference: every straggler within the dummy's radius there). Its 1 s cast, the item's 10 s cooldown.
                         49075: {'spellId': 49075, 'targetSelf': False, 'castMs': 1000, 'consume': False, 'cooldownMs': 10000,
                                 'hitEntries': [27570], 'hitRange': 40.0},
                         # 4.1522 the High Executor's Branding Iron (37314): 48603 at the aimed Torturer LeCraft (TARGET_UNIT_TARGET_ANY,
                         # implicit-target condition 27209, 5 yd, 1 s cast) - npc_torturer_lecraft's SpellHit counts the brandings and
                         # credits 27394 at the fifth (Torture the Torturer 12252). The item's 5 s cooldown.
                         48603: {'spellId': 48603, 'targetSelf': False, 'castMs': 1000, 'consume': False, 'cooldownMs': 5000,
                                 'targetAny': True, 'targetEntry': 27209, 'castRange': 5.0, 'targetHit': True},
                         # 4.1522 the Battery Recharging Blaster (28369): spell_q10190_battery_recharging_blaster - CheckCast wants the
                         # aimed unit at 35 % health or below (implicit-target condition: a living Phase Hunter 18879, 45 yd); the 3 s
                         # DUMMY aura's expiry (spell_q10190_battery_recharging_blaster_aura, AURA_REMOVE_BY_EXPIRE) turns it into a
                         # Drained Phase Hunter (19595), whose kill is Recharging the Batteries' (10190) objective. An aura removed early
                         # (the hunter's death) is read the same way only while the hunter lives and keeps its entry (expireEntry).
                         34219: {'spellId': 34219, 'targetSelf': False, 'castMs': 0, 'consume': False, 'cooldownMs': 5000,
                                 'targetAny': True, 'targetEntry': 18879, 'targetHealthBelowPct': 35, 'castRange': 45.0,
                                 'expireMs': 3000, 'expireEntry': 19595},
                         # 4.1522 the Kodo Kombobulator (13892): 18153's DUMMY at the aimed Aged, Dying or Ancient Kodo
                         # (TARGET_UNIT_TARGET_ENEMY, 20 yd, 5 s cast) - npc_aged_dying_ancient_kodo turns it into a Tamed Kodo (11627)
                         # that follows the tamer to Smeed, whose gossip credits 11627 (Kodo Roundup 5561).
                         18153: {'spellId': 18153, 'targetSelf': False, 'castMs': 5000, 'consume': False, 'cooldownMs': 0,
                                 'targetAny': True, 'targetEntry': 4700, 'targetEntryAlt': 4701, 'targetEntryAlt2': 4702,
                                 'castRange': 20.0, 'targetHit': True}}
# 4.1297 AuraEffect::HandleAuraDummy at the removal of a quest tame's dummy (SpellInfo::IsQuestTame: EFFECT_0 THREAT,
# EFFECT_1 an APPLY_AURA DUMMY - the Taming Rods): the caster casts the final spell at the beast when both live and the
# aura was not cancelled - its MOD_CHARM (spell_hun_taming_the_beast: the beast leaves combat, despawns as the charm
# ends) and SPELL_EFFECT_QUEST_COMPLETE for the caster. Item spell -> final spell (SpellAuraEffects.cpp's table).
QUEST_TAME_FINALS = {19548: 19597, 19674: 19677, 19687: 19676, 19688: 19678, 19689: 19679, 19692: 19680, 19693: 19684,
                     19694: 19681, 19696: 19682, 19697: 19683, 19699: 19685, 19700: 19686, 30646: 30647, 30653: 30648,
                     30654: 30652, 30099: 30100, 30102: 30103, 30105: 30104}
# P15 Seal of Ascension 4743: Emberstrife's Flames of the Black Flight 16054 (a possessed bar spell, local_possess.inc possessAbility)
# summons the Forged Seal of Ascension chest 175322 (loot 12731: the Forged Seal 12324); Betrayal 12713: Drakuru's Bone 191458
# (loot 25108: Drakuru's Skull 40425) of PortOverlordDrakuru's Touch of Death.
SCRIPTED_ITEM_RECORDS[53102] = {'spellId': 53102, 'targetSelf': False, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                'targetAny': True, 'targetEntry': 28931, 'castRange': 20.0, 'possessTarget': True,
                                'creaturePossess': True, 'creaturePossessMs': 180000}  # P15 the Scepter of Domination (39664): Charm Channel 53102 -> Charm Blightblood Troll 53103 (MOD_CHARM, 180 s; its implicit-target condition: the Blightblood Troll 28931, 20 yd)
# GERATEN: Dominion of Soul 16053's condition "Emberstrife's HP must be 10% or less" is read as below 10 % (the use's check is strict;
# the exact 10.0 % edge is refused); its 3 s cast (SpellCastTimes 14), 20 yd (SpellRange 3) and the 60 s possession (SpellDuration 3).
SCRIPTED_ITEM_RECORDS[16053] = {'spellId': 16053, 'targetSelf': False, 'castMs': 3000, 'consume': False, 'cooldownMs': 0,
                                'targetAny': True, 'targetEntry': 10321, 'targetHealthBelowPct': 10, 'castRange': 20.0,
                                'possessTarget': True, 'creaturePossess': True, 'creaturePossessMs': 60000}  # P15 the Orb of Draconic Energy (12300)
# 4.1237 the chests the ported creature scripts summon (they yield their gameobject_loot_template).
PORTED_SCRIPT_CHESTS = {184691, 188367}  # 4.1444 the Portable Seismograph (spell_q12014_steady_as_a_rock)
PORTED_SCRIPT_CHESTS |= {175322, 191458}  # P15 (4743, 12713)
PORTED_SCRIPT_CHESTS |= {187072}  # 4.1709 the Razorthorn Root (44881 record above)
# 4.1766 the Felhound Poo the Fel Guard Hound's port places at a Deranged Helboar corpse (npc_fel_guard_hound's Summon Poo 37688;
# loot 21311 with the Shredder Keys 30794 of Shizz Work 10629).
PORTED_SCRIPT_CHESTS |= {184980}
# P15 the Witherbark Totem Stick (7273; Tabetha's Instructions / Bolt Charged Bramble 1948): Create Witherbark Totem Bundle 9055 - a
# 2 s cast (SpellCastTimes 5) at spell focus 164 (the Stone of Outer Binding Spell Focus 103660, 3 yd) taking 9 sticks (its
# reagent), whose TRANS_DOOR places the Witherbark Totem Bundle 174764 at TARGET_DEST_DB (spell_target_position 9055: map 0,
# -1350.83 -2740.16 62.74; 60 s, SpellDuration 3). The bundle's
# go_witherbark_totem_bundleAI (go_scripts.cpp:43-76) casts Bolt Charge Bramble 9056 5 s later - SUMMON_OBJECT_WILD of the Bolt
# Charged Bramble chest 103662 (loot 4754: the Bolt Charged Bramble 7272, quest-required) at the bundle (TARGET_DEST_CASTER; 120 s,
# SpellDuration 4) - and DestroyForVisiblePlayers. Carried as the use with the chest at that spot (objectAt) for 120 s.
# Deviations: the bundle itself and its 5 s wait are not shown - the chest stands at the use.
SCRIPTED_ITEM_RECORDS[9055] = {'spellId': 9055, 'targetSelf': True, 'castMs': 2000, 'consume': False, 'cooldownMs': 0, 'focusId': 164,
                               'reagents': [{'itemId': 7273, 'count': 9}], 'objectEntry': 103662, 'objectDest': 0, 'objectRadius': 0.0,
                               'objectAt': [-1350.83, -2740.16, 62.74], 'objectDurationMs': 120000}
PORTED_SCRIPT_CHESTS |= {103662}
# 4.1667 the Alterac Valley runtime's quest chests (BattlegroundAV::SetupBattleground, local_alterac_valley_runtime.inc):
# the Irondeep and Coldtooth Supplies of the mines and the Frostwolf and Stormpike Banners of the caverns.
PORTED_SCRIPT_CHESTS |= {178785, 178784, 179025, 179024}
# 4.1763 the Gordunni Dirt Mound (spell_gordunni_trap: Orwin's Shovel 11757 at a Gordunni Trap 144050 - the runtime places
# 144064 at the trap; loot Gordunni Cobalt 9463, Gordunni Cobalt 2987) and the Sanctified Crystal's Glowing Crystal (29364).
PORTED_SCRIPT_CHESTS |= {144064, 181574}
# 4.1900 Sorlof's Booty 187238 (npc_sorlof's death: Sorlof's Booty 45070 - PortSorlof, local_creature_ports_quests.inc; loot Sorlof's
# Booty 34468, Sorlof's Booty 11529).
PORTED_SCRIPT_CHESTS |= {187238}
# 4.1763 the Heart of Magic (npc_alexstrasza: SummonGameObject(HEART_OF_MAGIC = DUNGEON_MODE(194158, 194159)) 9 s after
# Malygos' death - PortAlexstraszaEoe, local_boss_ports_p16k.inc; loot the Heart of Magic 44650, Judgment at the Eye of
# Eternity 13384).
PORTED_SCRIPT_CHESTS |= {194158, 194159}
# P15 the Gift of the Observer (boss_algalon_the_observer's outro: summonGameObject(RAID_MODE(GO_ALGALON_CHEST 194821,
# GO_ALGALON_CHEST_HERO 194822)) - PortAlgalon, local_boss_ports_uld4.inc; loot 27030 / 26974 with Reply-Code Alpha 46052 /
# 46053, the start items of All Is Well That Ends Well 13631 / Heroic: All Is Well That Ends Well 13819).
PORTED_SCRIPT_CHESTS |= {194821, 194822}
# P15 the Farm Chicken Egg (CLUCK! 3861's RewardSpell 13563 - SUMMON_OBJECT_WILD at the Chicken, 120 s; PortChickenCluck's questReward,
# local_creature_ports_quests.inc; loot 10100: the Chicken Egg 11110).
PORTED_SCRIPT_CHESTS |= {161513}
OBJECT_DESTS = {(18, 0): 0, (22, 18): 0, (32, 0): 1, (22, 32): 1, (47, 0): 2, (22, 47): 2, (48, 0): 3,
                (22, 72): 5, (72, 0): 5,  # 4.1186 TARGET_DEST_CASTER_RANDOM: a random point within the radius (5)
                # 4.1751 TARGET_DEST_CASTER_FRONT_RIGHT (41): CalcDirectionAngle -pi/4 at the effect radius (6) - the
                # Exorcism Feather's Koi-Koi Spirit (38606, Exorcising the Trees).
                (41, 0): 6, (22, 41): 6,
                # P15 TARGET_DEST_CASTER_SUMMON (32) with TARGET_DEST_DEST_RANDOM (86) behind it: the summon's front-left point,
                # then a random point around it within the radius - the Seaforium Depth Charge Bundle's Planting 45503.
                # GERATEN: carried as a random point around the caster (dest 5) - the 2 yd front-left offset is dropped.
                (32, 86): 5}
# 4.1182 a summon at the explicit unit target's spot (TARGET_DEST_TARGET_ENEMY / _ANY behind the unit target): creatureDest 4.
TARGET_SUMMON_DESTS = {(6, 53), (25, 63), (6, 63), (53, 0), (63, 0)}

# P15 the Fumpers (zone_terokkar_forest.cpp:29-121): Fumping 39238 (31810, Fumping 10929) / 39246 (31825, The Big Bone Worm 10930) -
# instant, spell focus 15, category cooldown 15 s; a SPELL_AURA_DUMMY at the user of 2.5 s / 5 s (SpellDuration 66 / 28) whose
# AuraScript (spell_q10929_fumping_aura / spell_q10930_big_bone_worm_aura), as the aura expires (AURA_REMOVE_BY_EXPIRE), makes the
# holder cast (triggered) RAND of the serverside summons: Summon Sand Gnome 39240 / 39247 (22483) and Summon Mature Bone Sifter
# 39241 / 39245 (22482); for 39246 Summon Hai'Shulud 39248 (22038) and the two Bone Sifter spells. Each summon (spell_dbc) is a
# wild one (SummonProperties 64) for 120 s (SpellDuration 4) at TARGET_DEST_CASTER_RANDOM within 6 yd (SpellRadius 29); 39246's
# cast condition is a dead Decrepit Clefthoof 22105 within 5 yd (conditions SOURCE_TYPE_SPELL). Kept as the random pick after the
# aura's duration (creatureDelayMs). Deviations: the point and the pick are fixed at the use (the reference's at the expiry, where
# the holder then stands); an aura removed early (death, cancel) still summons; 39248's TARGET_DEST_NEARBY_ENTRY (no condition:
# the caster's spot) is carried as the others' random point within 6 yd. Not kept: the SpellScripts' DUMMY destination offset.
SCRIPTED_ITEM_RECORDS.update({
    39238: {'spellId': 39238, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 15000, 'focusId': 15,
            'creatureChoices': [22483, 22483, 22482, 22482], 'creatureDest': 5, 'creatureRadius': 6.0,
            'creatureDurationMs': 120000, 'creatureCount': 1, 'creatureDelayMs': 2500},
    39246: {'spellId': 39246, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 15000, 'focusId': 15,
            'nearCreature': 22105, 'nearCreatureDistance': 5.0, 'nearCreatureDead': True,
            'creatureChoices': [22038, 22482, 22482], 'creatureDest': 5, 'creatureRadius': 6.0,
            'creatureDurationMs': 120000, 'creatureCount': 1, 'creatureDelayMs': 5000}})
# P15 the Fistful of Feathers (30530, Scratches 10556's start item): Lashh'an Channel 36904 - a 4 s cast at the Lashh'an Circle
# (spell focus 1430), its DUMMY aura on the user (10 min, SpellDuration), a Kaliri Totem 21468 summoned 6 yd behind the user
# (TARGET_DEST_CASTER_BACK, SummonProperties 61: SUMMON_CATEGORY_ALLY / SUMMON_TYPE_GUARDIAN - Spell::EffectSummonType's
# SummonGuardian, the user's guardian that follows it: creatureCompanion; the spell's 10 min) and SEND_EVENT 12890, which nothing runs (no event_scripts
# row, no GO_EVENT_INFORM). npc_daranelle (PortDaranelle) answers the aura and the totem with Dispelling Analysis 37028:
# KILL_CREDIT2 21511 and spell_scripts' REMOVE_AURA 36904. The aura is read as the user's own totem of this cast (both last
# the spell's 10 min from the one cast; the realm keeps no dummy aura on a character). 1 s item cooldown.
SCRIPTED_ITEM_RECORDS[36904] = {'spellId': 36904, 'targetSelf': True, 'castMs': 4000, 'consume': False, 'cooldownMs': 1000, 'focusId': 1430,
                                'creatureEntry': 21468, 'creatureDest': 3, 'creatureRadius': 6.0, 'creatureDurationMs': 600000,
                                'creatureCount': 1, 'creatureCompanion': True}
# P15 the Sample Container (39164, Burning to Help 12683's start item): Take Sputum Sample 52308, two DUMMYs at the user.
# spell_q12683_take_sputum_sample (spell_quest.cpp:1288-1311): while the user HasAuraEffect of EFFECT_1's value - Hydra Sputum
# 52307, the Bittertide Hydra 28003's installed SmartAI cast (PERIODIC_DAMAGE, 20 s) - it casts EFFECT_0's value 52306
# (KILL_CREDIT2 28771 at the caster; its SCRIPT_EFFECT nothing handles) and RemoveAurasDueToSpell(52307); without it nothing
# happens. 15 s item cooldown, not consumed.
SCRIPTED_ITEM_RECORDS[52308] = {'spellId': 52308, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 15000,
                                'credits': [28771], 'userAuraRequired': 52307}
# P15 the Nether-wraith Beacon (31742, Becoming a Spellfire Tailor 10832's start item): Activate Nether-wraith Beacon 39105 - a 5 s
# cast (SpellCastTimes 6) at spell focus 15; a SPELL_AURA_PERIODIC_TRIGGER_SPELL of 3 s (SpellDuration 27) with a 3 s amplitude
# at the user: its one tick casts the serverside Summon Furious Nether-wraith 39111 (spell_dbc: SUMMON 22408, SummonProperties 64
# - wild, for 300 s, SpellDuration 5 - at TARGET_DEST_CASTER), whose loot holds the Nether-wraith Essence 31741. Kept as the
# summon at the user 3 s after the cast (creatureDelayMs: the tick's caster spot fixed at the use). Deviation: the cast condition
# (SOURCE_TYPE_SPELL: CONDITION_QUESTSTATE 10832 in progress) is not checked - the item is that quest's own start item.
SCRIPTED_ITEM_RECORDS[39105] = {'spellId': 39105, 'targetSelf': True, 'castMs': 5000, 'consume': False, 'cooldownMs': 0, 'focusId': 15,
                                'creatureEntry': 22408, 'creatureDest': 0, 'creatureRadius': 0.0, 'creatureDurationMs': 300000,
                                'creatureCount': 1, 'creatureDelayMs': 3000}

# P16 the Mudskunk Lure (19974): Pagle's Point Cast 24325 - instant, five Zulian Mudskunks (19975, its reagent), AreaGroup 37
# (Pagle's Pointe, area 3419), a DUMMY at TARGET_DEST_DB (spell_target_position 24325: Zul'Gurub -11688.5 -1737.74 8.41) and
# SEND_EVENT 9104, whose spell_pagles_point_cast (boss_gahzranka.cpp:97-133) - unless the instance has created Gahz'ranka or
# her boss is DONE (GetData(DATA_GAHZRANKA)) or she is within 50 yd - places the Mudskunk Lure 180346 at -11688.5 -1737.74 10.41
# 2 s later (DespawnOrUnsummon 5 s) and 5 s after that, still without her within 50 yd, summons Gahz'ranka 15114 at
# -11688.5 -1723.74 -5.78 (TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 5 days: beyond Zul'Gurub's 3-day reset, so a corpse-bound
# summon here; PortGahzranka's isSummonedBy swims her path). Deviations: the lure stands from the use (not 2 s later), the
# summon follows 7 s after the use; the 50 yd check is the cast's, and a refused check refuses the cast instead of spending it;
# the Splash 24593 visual is not shown.
SCRIPTED_ITEM_RECORDS[24325] = {'spellId': 24325, 'targetSelf': True, 'castMs': 0, 'consume': True, 'cooldownMs': 0,
                                'areaGroupId': 37, 'reagents': [{'itemId': 19975, 'count': 5}],
                                'objectEntry': 180346, 'objectDest': 0, 'objectRadius': 0.0, 'objectAt': [-11688.5, -1737.74, 10.409842],
                                'objectDurationMs': 5000, 'creatureEntry': 15114, 'creatureDest': 0, 'creatureRadius': 0.0,
                                'creatureAt': [-11688.5, -1723.74, -5.78], 'creatureDurationMs': 0, 'creatureCount': 1,
                                'creatureDelayMs': 7000, 'notNearCreature': 15114, 'notNearCreatureDistance': 50.0,
                                'instanceOnceBoss': 8 + 1}  # zulgurub.h DATA_GAHZRANKA 8

# P15 the Soulbound Keepsake (13752, The Lich, Ras Frostwhisper 5466's start item): Boon of Life 17179 - a PERIODIC_TRIGGER_SPELL aura
# (20 s, SpellDuration 18) at TARGET_UNIT_NEARBY_ENTRY (the condition 13/3/17179: Ras Frostwhisper 10508, 15 yd), its second effect a
# threat aura. spell_scholomance_boon_of_life_aura: OnApply the creature AttackStart(caster) and AddThreat(caster, 10000); OnRemove (not
# AURA_REMOVE_BY_CANCEL) Talk(TALK_RAS_HUMAN 0), SetDisplayId(MODEL_RAS_HUMAN 3975), SetHealth(max) and InstanceScript::SetData(
# DATA_RAS_HUMAN 2, 1) - which opens the Human Head of Ras Frostwhisper's loot condition (CONDITION_INSTANCE_INFO 2 = 1,
# loot_conditions.PORTED_INSTANCE_DATA). GERATEN: the aura runs as the item's own 20 s timer on the aimed Ras (a cancelled aura, a second
# application stacking and the visual trigger 17190 are not kept); the item is not consumed and has no cooldown (item row: -1).
SCRIPTED_ITEM_RECORDS[17179] = {'spellId': 17179, 'targetSelf': False, 'castMs': 0, 'consume': False, 'cooldownMs': 0, 'targetEntry': 10508,
                                'castRange': 15.0, 'expireMs': 20000, 'expireDisplayId': 3975, 'expireHeal': True, 'expireAttack': True,
                                'expireTalk': True, 'expireDataSet': True, 'expireDataType': 2, 'expireDataValue': 1}
# 4.1666 a goober's data10 FORCE_CAST (140) at the user (TARGET_UNIT_TARGET_ANY): GameObject::Use casts it at the user,
# Spell::EffectForceCast makes the user cast the trigger. The Summoning Altar's (192858, Where Are They Coming From? 13117)
# 57838 -> Summon Skeletal Constructor (57839: SUMMON 30687 for 300 s, SummonProperties 1302 - SUMMON_CATEGORY_ALLY, a
# minion: Spell::EffectSummonType's SummonGuardian, the user's guardian) at TARGET_DEST_DEST_LEFT 7 yd (no destination:
# the user's place). record_of refuses it (the FORCE_CAST, the left destination, the minion type): the guardian is kept
# as the owner's companion at its side (creatureCompanion).
GOOBER_FORCE_CAST_RECORDS = {57838: {'spellId': 57839, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                     'creatureEntry': 30687, 'creatureDest': 0, 'creatureDurationMs': 300000, 'creatureCount': 1,
                                     'creatureRadius': 0.0, 'creatureCompanion': True}}
# 4.1841 the Frostblade Shrine's (186649, The Cleansing 11317 / 11322) data10 Cleansing Soul 43351: GameObject::Use casts it at
# the user - a SPELL_AURA_DUMMY of 10 s (SpellDuration 1) whose AuraScript (zone_howling_fjord.cpp
# spell_the_cleansing_cleansing_soul) sits the holder down and, as the aura leaves, makes it cast Summon Your Inner Turmoil
# 50167 (SUMMON 27959 for 120 s, TARGET_DEST_CASTER_FRONT_LEFT at 2 yd) and Recent Meditation 61720. Kept as the summon 10 s
# after the use (creatureDelayMs) at the user's front left (creatureDest 1). Not kept: the sitting, the 60 s Recent Meditation
# lockout (goober uses carry no cooldown) and spell_the_cleansing_shrine_cast's fizzle without either quest (43365, cast by
# nothing in AzerothCore's data).
GOOBER_FORCE_CAST_RECORDS[43351] = {'spellId': 43351, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                    'creatureEntry': 27959, 'creatureDest': 1, 'creatureDurationMs': 120000, 'creatureCount': 1,
                                    'creatureRadius': 0.0, 'creatureDelayMs': 10000}
# P15 the Sturdy Vines' (190622, Some Make Lemonade, Some Make Liquor 12634 - data1 the quest gate) data10 Force Cast Fruit Drop
# Trigger 51844 (FORCE_CAST at TARGET_UNIT_TARGET_ANY): the user casts Despawn Fruit Tosser 51840, whose
# spell_q12634_despawn_fruit_tosser (spell_quest.cpp:1240-1283) OnEffectHit casts at the caster RAND urand(0, 3) of Bananas Fall
# to Ground 51836 (0 and 3), Orange Falls to Ground 51837 (1), Papaya Falls to Ground 51839 (2): SUMMON_OBJECT_WILD of the Banana
# Bunch 190625 / Orange 190624 / Papaya 190623 chests (loot 24733 / 24734 / 24732, the quest's fruit, QuestRequired) at the
# caster (TARGET_DEST_TARGET_ANY of the self cast), 90 s (SpellDuration 23). Carried as the pick among the four at the user.
# DEVIATION: the 5% roll_chance_i that casts Summon Adventurous Dwarf 52070 (28604) in place of the fruit is not kept.
GOOBER_FORCE_CAST_RECORDS[51844] = {'spellId': 51844, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                    'objectEntry': 190625, 'objectChoices': [190625, 190624, 190623, 190625], 'objectDest': 0,
                                    'objectRadius': 0.0, 'objectDurationMs': 90000}
PORTED_SCRIPT_CHESTS |= {190623, 190624, 190625}
# P15 Learning to Leave and Return: the Magical Way (12790): the two crystals' data10 spells, cast by GameObject::Use at the user
# (TARGET_UNIT_TARGET_ANY: the user). Teleport to Violet Stand 42953 - TELEPORT_UNITS to its spell_target_position (571
# 5732.47 1016.42 174.48), an unscripted SCRIPT_EFFECT and QUEST_COMPLETE of the Dalaran Teleport Crystal Flag 12845
# (QUEST_FLAGS_TRACKING: outside the log Spell::EffectQuestComplete sets it rewarded - flagQuests). Teleport Crystal: Teleport
# to Dalaran AICast Script 54620 - a SCRIPT_EFFECT whose spell_scripts row is SCRIPT_COMMAND_TELEPORT_TO (6) 571 5807.75 588.063
# 660.939 1.64659. The objects' scripts gate the use (TELE_CRYSTAL_GO_SCRIPTS, src/game/local_gameplay.cpp).
GOOBER_FORCE_CAST_RECORDS[42953] = {'spellId': 42953, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                    'teleport': {'mapId': 571, 'x': 5732.47, 'y': 1016.42, 'z': 174.48, 'orientation': 0.922},
                                    'flagQuests': [12845]}
GOOBER_FORCE_CAST_RECORDS[54620] = {'spellId': 54620, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 0,
                                    'teleport': {'mapId': 571, 'x': 5807.75, 'y': 588.063, 'z': 660.939, 'orientation': 1.647}}
TELE_CRYSTAL_GO_SCRIPTS = {'go_tele_to_violet_stand', 'go_tele_to_dalaran_crystal'}
# 4.1186 goober spell -> its use record (item_use_events' goober_spells).
GOOBER_SPELL_USES = {}
# 4.1780 the goobers' data10 spells whose one effect is a CREATE_ITEM at the user (TARGET_UNIT_TARGET_ANY / CASTER), unscripted:
# GameObject::Use casts it at the user, who gets the item - goober_objects resolves them as the ported gossip creates
# (createSpell -> createItem). The Buckets of Fresh Chum (195352 / 195353: Fresh Chum 66742, What Do You Feed a Yeti, Anyway?).
GOOBER_CREATE_SPELLS = set()
PRESENTATION_TRIGGER_SUMMONS = {47167}  # 4.1756 record_of: a triggered companion summon nothing uses (Converted Harvest Collector)
# 4.1191 quest -> the collected item without a source that refused it.
ITEM_BLOCKERS = {}
KILL_BLOCKERS = {}  # 4.1730 probe aid: the kill target that refused a quest (QUEST_GAP_TRACE)
# 4.1188 a CREATE_ITEM spell's other effects -> their use record (item_use_events' side records; item_use_creates' 'side').
CREATE_SIDE_USES = {}


def untargeted_use(record):
    """4.1186 a use record that needs no aimed unit, nearby entry or cast condition (a goober's spell, a
    created item's side effects) - with its cast time, cooldown and charge the caller's."""
    if record is None or any(k in record for k in ('targetEntry', 'castRange', 'notNearObject', 'notNearCreature', 'hitEntries', 'notQuestComplete')) or \
            record.get('creatureDest') == 4:
        return None
    return dict(record, castMs=0, cooldownMs=0, consume=False)


# 4.1762 goober spells that possess the nearest creature of an entry: the Arcano Control Units' (185008 / 185009 / 185010) data10
# 37867 / 37892 / 37894 - a DUMMY at the user whose one spell_scripts row is SCRIPT_COMMAND_CAST_SPELL (15, target to target) of
# 37868 / 37893 (MOD_POSSESS at TARGET_UNIT_NEARBY_ENTRY, conditions: an Arcano-Scorp 21909, 30 yd; SpellDuration 5: 300 s).
# spell -> (entry, range, possession ms).
GOOBER_NEARBY_POSSESS = {37867: (21909, 30.0, 300000), 37892: (21909, 30.0, 300000), 37894: (21909, 30.0, 300000)}
# 4.1971 and the Fel Reaver Control Consoles' (185034 / 185057 - 185061) data10 Fel Reaver Controller 38002 / 38120 / 38122 /
# 38125 / 38127 / 38129 - a DUMMY at the user whose spell_linked_spell row casts 38003 (MOD_POSSESS at TARGET_UNIT_NEARBY_ENTRY,
# conditions: a Fel Reaver Sentinel 21949 not already charmed; radius 200 yd; SpellDuration 5: 300 s).
GOOBER_NEARBY_POSSESS.update({spell: (21949, 200.0, 300000) for spell in (38002, 38120, 38122, 38125, 38127, 38129)})


def goober_use(spell):
    """4.1186 the use record of a goober's data10 spell, or None: GameObject::Use casts it triggered
    (CastSpell(user, spellId, true)) - no cast time, cooldown or reagent; a spell focus, an aimed target
    or a cast condition stays the item path's, refused here."""
    if spell in GOOBER_NEARBY_POSSESS:  # 4.1762 the nearest such creature possessed (possessTarget without an aimed unit)
        entry, reach, ms = GOOBER_NEARBY_POSSESS[spell]
        return {'spellId': spell, 'castMs': 0, 'cooldownMs': 0, 'consume': False, 'hitEntries': [entry], 'hitRange': reach,
                'possessTarget': True, 'creaturePossess': True, 'creaturePossessMs': ms}
    record = GOOBER_SPELL_USES.get(spell)
    return None if record is None or 'focus' in record else untargeted_use(record)


# 4.1226 the vehicles vehicles.idx boards by their summoning spell alone (flags 2), read by load_summoned_vehicles.
SUMMONED_VEHICLES = set()
CHAIN_NEXT_PREVIOUS = {}  # 4.1437 quest -> the quest whose RewardNextQuest it is (its starter that quest's ender)
CREDIT_USED = {}  # 4.1236 quest -> the entries it takes from other quests' RewardSpell credits
WORN_DEATH_CREDIT_USED = {}  # 4.1977 credit entry -> the worn item whose death mark gives it (worn_death_credits)
REWARD_CREDIT_QUESTS = {}
RECIPE_USED = {}  # 4.1486 quest -> the items it crafts with a recipe another quest's reward spell teaches
# 4.1680 quest -> the items it takes from another quest's source item (quest_template.StartItem: Player::GiveQuestSourceItem
# at the acceptance, not the completion - AQ War Effort's Field Duty 8507/8731 and Field Duty Papers 8508/8732 source each
# other's papers: 21143 -> use 28745 -> 23024 for the second, its 20810 for the first). The givers: item -> [(quest,
# AllowableRaces, the quest's previous-quest ancestors)]; patch()'s stale pass keeps a taker only with a kept giver whose
# acceptance does not wait for the taker itself.
ACCEPT_USED = {}
ACCEPT_GIVERS = {}
REWARD_RECIPE_QUESTS = {}  # 4.1486 item -> {teaching quest: its AllowableRaces}
VEHICLE_CREDITS = set()
# P15c the items a transient fishing hole yields: Animal Blood 46221's removal in water casts Spawn Blood Pool 63471 (TRANS_DOOR of the
# Pool of Blood 194479, LOOT_FISHINGHOLE 27003: Bloodtooth Frenzy 45905 QuestRequired, 2-3 per catch) - Blood Is Thicker 13833
# (local_fishing_holes.inc spawnBloodPool). Its death casters are the SmartAI rows of the Borean Tundra beasts.
TRANSIENT_HOLE_ITEMS = {45905}
VEHICLE_ITEMS = set()  # 4.1762 the items a ported SpellScript ability creates at the driver (SCRIPTED_ABILITY_ITEMS)


def load_summoned_vehicles(catalog: Path):
    """4.1226 the entries of catalog/vehicles.idx (WPVEHI3) flagged as boarded by their summoning."""
    path = catalog / 'vehicles.idx'
    SUMMONED_VEHICLES.clear()
    if not path.exists():
        return
    data = path.read_bytes()
    magic, count, width = struct.unpack_from('<8sII', data, 0)
    if magic != b'WPVEHI3\0' or width != 184:
        return
    for i in range(count):
        row = 16 + i * width
        if data[row + 180] & 2:
            SUMMONED_VEHICLES.add(struct.unpack_from('<I', data, row)[0])
    # 4.1227 the KILL_CREDIT entries of the vehicle quest abilities (vehiclekits.idx WPVKIT2: u32 hit, u32 credit).
    VEHICLE_CREDITS.clear()
    VEHICLE_ITEMS.clear()  # 4.1762
    kits = catalog / 'vehiclekits.idx'
    if kits.exists():
        data = kits.read_bytes()
        magic, count, width = struct.unpack_from('<8sII', data, 0)
        if magic == b'WPVKIT2\0' and width == 360:
            for i in range(count):
                for slot in range(6):
                    hit, credit = struct.unpack_from('<II', data, 16 + i * width + 24 + slot * 56 + 48)
                    # 4.1430 a creature-cast ability's creditEntry is its target kind (4.1427), not a credit.
                    if credit and hit not in (0xFFFFFFFF, 0xFFFFFFFD, 0xFFFFFFFC):
                        VEHICLE_CREDITS.add(credit & 0x7FFFFFFF)  # 4.1580 bit 31: the ability kills its target
                    # 4.1436 a ported SpellScript ability: its script's credits (patch_vehicle_catalog SCRIPTED_ABILITY_CREDITS).
                    if hit == 0xFFFFFFFD:
                        from patch_vehicle_catalog import SCRIPTED_ABILITY_CREDITS
                        VEHICLE_CREDITS.update(SCRIPTED_ABILITY_CREDITS.get(credit, ()))
                        from patch_vehicle_catalog import SCRIPTED_ABILITY_ITEMS  # 4.1762
                        VEHICLE_ITEMS.update(SCRIPTED_ABILITY_ITEMS.get(credit, ()))


# 4.1354 item -> (holder item, world event, chance %): Player::ApplyItemObtainSpells keeps the holder's
# ITEM_SPELLTRIGGER_ON_NO_DELAY_USE (5) aura while it is carried - the Lovely Charm Collector's Kit's 69510, a
# PROC_TRIGGER_SPELL (42) on PROC_FLAG_KILL (a kill that yields experience or honor), 34 % - whose triggered 69511
# (CONDITION_ACTIVE_EVENT 8: only during Love is in the Air) creates the Lovely Charm (local_holiday.hpp
# kLocalKillProcItems).
KILL_PROC_ITEMS = {49655: (49661, 8, 34)}
# 4.1405 item -> the entry its carried aura credits: spell_gen_have_item_auras (51060 / 51068 / 51094 / 51088, the
# ITEM_SPELLTRIGGER_ON_NO_DELAY_USE auras Player::ApplyItemObtainSpells keeps while the item is carried) calls
# KilledMonsterCredit when the aura is applied - the Lab Work ingredients (local_gameplay.cpp kLocalHaveItemCredits).
HAVE_ITEM_CREDITS = {38339: 28294, 38386: 28293, 38346: 28296, 38340: 28295}


def worn_death_credits(tables, dbc: Path, include: Path = None):
    """4.1977 item -> (credit entry, the maps where its mark holds, the entries it marks whatever they are): a worn item's
    equip proc that marks the struck creature, whose death then credits the wielder (the runtime's kLocalItemDeathCreditProcs,
    local_item_equip_spells.hpp; read from the header every run so the gate counts only what the runtime carries).
    Shadow's Edge 49888's Unsated Craving 71168 -> Shadow's Fate 71169 -> Soul Feast 71203, KILL_CREDIT of 38121
    (spell_item.cpp:2468-2556 spell_item_unsated_craving / spell_item_shadows_fate): CheckProc takes a player's hit at a
    creature that is not a critter and not a summon (the five exception entries always); 71169's AreaGroupId 2452 holds it
    to Icecrown Citadel (SpellInfo::CheckLocation at the wielder, Spell.cpp:6007-6015). The item is one whose
    ITEM_SPELLTRIGGER_ON_EQUIP (1) slot names the proc spell (item_template)."""
    include = include or HERE.parent.parent / 'include/game'
    header = include / 'local_item_equip_spells.hpp'
    if not header.exists():
        return {}
    text = header.read_text(errors='replace')
    m = re.search(r'kLocalItemDeathCreditProcs\[\]\s*=\s*\{(.*?)\};', text, re.S)
    if not m:
        return {}
    rows = [[int(v) for v in re.findall(r'\d+', r)] for r in re.findall(r'\{(\d+\s*,\s*\d+\s*,\s*\d+\s*,\s*\d+\s*,\s*\{[^}]*\})\s*\}', m.group(1))]
    groups, areas = dbc_rows(dbc / 'AreaGroup.dbc'), dbc_rows(dbc / 'AreaTable.dbc')
    out = {}
    for row in rows:
        spell, _mark, credit, group = row[:4]
        maps, hops = set(), 0
        while group and group < 0x80000000 and group in groups and hops < 16:
            maps |= {areas[a][1] for a in groups[group][1:7] if a in areas}
            group, hops = groups[group][7], hops + 1
        for t in tables['item_template']:
            if any(t.get(f'spellid_{k}') == spell and t.get(f'spelltrigger_{k}') == 1 for k in range(1, 6)):
                out[t['entry']] = (credit, frozenset(maps) if row[3] and row[3] < 0x80000000 else None, frozenset(row[4:]))
    return out


def linked_cast_credits(factions):
    """4.1353 trigger spell -> the entries its spell_linked_spell casts credit: the rows of type 0
    (SPELL_LINK_CAST: Spell::_cast casts the linked spell, triggered, at the unit target or the caster) whose linked
    spell has only KILL_CREDIT / KILL_CREDIT2 effects (90 / 134) at the caster or the explicit target - for a cast
    without a unit target the caster (the Lunar Festival rockets' questcredit links 44430 / 44429)."""
    from generate_npc_spell_profiles import SOURCE_HASHES
    import hashlib
    spells = with_serverside(factions.spells)
    archive = HERE / 'spell_rules_source_sql.tar.gz'
    assert hashlib.sha256(archive.read_bytes()).hexdigest() == SOURCE_HASHES['spell_rules_source_sql.tar.gz'], 'Unexpected spell rules archive'
    out = defaultdict(list)
    with tempfile.TemporaryDirectory() as directory, tarfile.open(archive) as tar:
        tar.extract('spell_linked_spell.sql', directory, filter='data')
        for r in sql_rows(Path(directory) / 'spell_linked_spell.sql', 'spell_linked_spell'):
            trigger, linked = r['spell_trigger'], r['spell_effect']
            if trigger <= 0 or linked <= 0 or r['type'] != 0 or linked not in spells:
                continue
            row = spells[linked]
            effects = [k for k in range(3) if row[71 + k]]
            if effects and all(row[71 + k] in (90, 134) and (row[86 + k], row[89 + k]) in ((1, 0), (0, 0), (25, 0)) and row[110 + k] > 0
                               for k in effects):
                out[trigger] += [row[110 + k] for k in effects if row[110 + k] not in out[trigger]]
    return {k: tuple(v) for k, v in out.items()}


# 4.1838 the reviewed ground-target item spells whose point stands at the caster (record_of): the Levine Family Termites
# 37300's 48427 (A Means to an End 12240) - its TRANS_DOOR termites 188689, its Levine Family Termite Bunny 27353 (whose
# On Spawn row summons Foreman Kaleiki 27238 at his own fixed spot, so the point decides nothing) and an unscripted SEND_EVENT
# 17868 (no event_scripts row). NOT KEPT: the aimed point itself (within the spell's 12 yd in AC).
GROUND_AT_CASTER_SPELLS = {48427}


def summoned_focus_places(tables, report=None):
    """4.1980 focus id -> places for the GAMEOBJECT_TYPE_SPELL_FOCUS templates no spawn places but an installed SmartAI row or
    cast summons (the generator report's objects): Spell::CheckCast's GameObjectFocusCheck finds a summoned object as well as a
    spawned one. The place names the object entry (the runtime's itemFocusNear searches its summoned objects of that entry
    within the template's data1 radius) - Acolyte Magaz's Summoning Circle 92388 (action list 625200 SUMMON_GO) for the
    Tome of the Cabal's Summon Felhunter 8712 (The Binding 1795)."""
    report = report or HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    if not report.exists():
        return {}
    placed = set(json.loads(report.read_text()).get('objects', ()))
    spawned = {g['id'] for g in tables['gameobject']}
    out = defaultdict(list)
    for t in tables['gameobject_template']:
        if t['entry'] in placed and t['entry'] not in spawned and t['type'] == 8 and t['data0']:
            out[t['data0']].append({'mapId': 0, 'x': 0.0, 'y': 0.0, 'z': 0.0, 'radius': float(max(1, min(t['data1'] or 10, 50))),
                                    'objectEntry': t['entry']})
    return out


def item_use_events(tables, factions, events, maps, instance_maps, goober_spells=()):
    """4.1162 item -> the on-use spell whose only effect is SPELL_EFFECT_SEND_EVENT of a carried
    event (Spell::EffectSendEvent -> Map::ScriptsStart, the caster the source), as a record:
    {spellId, eventId, targetSelf (TARGET_UNIT_CASTER: the caster the target too), castMs,
    consume, cooldownMs, focus}. Refused: a script, a cast condition, a target other than the
    caster or none, a reagent, totem or area requirement. 4.1166 or the only effect
    SPELL_EFFECT_QUEST_COMPLETE (16) of a quest at the caster (Spell::EffectQuestComplete:
    AreaExploredOrEventHappens), beside the event or alone: {..., questComplete: [quests]}."""
    focus_spawns = defaultdict(list)
    templates = {r['entry']: r for r in tables['gameobject_template']}
    go_templates = templates  # 4.1819 (record_of's focus spell hits)
    for spawn in sorted(tables['gameobject'], key=lambda r: r['guid']):
        t = templates.get(spawn['id'])
        # 4.1171 an instance's spell focus too (the Ring of Law's 1360): its spawn stands in every instance of the map.
        if t and t['type'] == 8 and t['data0'] and spawn['map'] in maps and \
                spawn['spawnmask'] & 1 and spawn['phasemask']:  # 4.1451 a focus of another phase too (4.1462 its phaseMask)
            focus_spawns[t['data0']].append({'mapId': spawn['map'], 'x': round(spawn['position_x'], 3), 'y': round(spawn['position_y'], 3),
                                             'z': round(spawn['position_z'], 3), 'radius': float(max(1, min(t['data1'] or 10, 50))),
                                             **phase_of_place(spawn['phasemask'])})
    for focus, places in summoned_focus_places(tables).items():  # 4.1980 a summoned spell focus
        focus_spawns[focus] += places
    # 4.1171 the cast conditions (CONDITION_SOURCE_TYPE_SPELL, 17) and the implicit-target ones (13), apart.
    cast_conditions, target_conditions = defaultdict(list), defaultdict(list)
    for r in tables.get('conditions', ()):
        if r['sourcetypeorreferenceid'] == 17:
            cast_conditions[r['sourceentry']].append(r)
        elif r['sourcetypeorreferenceid'] == 13:
            target_conditions[r['sourceentry']].append(r)
    spawned_creatures = {r['id1'] for r in tables.get('creature', ())}
    # 4.1399 and the creatures an item's on-use SUMMON (28) brings (the Plaguehound Cage's Hungry Plaguehound): an entry-selected
    # dummy finds them beside the user who summoned them.
    item_summoned = set()
    for item in tables['item_template']:
        for slot in range(1, 6):
            srow = factions.spells.get(item[f'spellid_{slot}']) if item[f'spellid_{slot}'] > 0 and item[f'spelltrigger_{slot}'] == 0 else None
            if srow is not None:
                item_summoned |= {srow[110 + k] for k in range(3) if srow[71 + k] == 28 and srow[110 + k] > 0}
    hit_spells = {r['event_param1'] for r in tables.get('smart_scripts', ()) if r['event_type'] == 8}
    # 4.1400 spell -> the creature entries whose SmartAI SPELLHIT rows (source 0) name it.
    spawn_entry_of = {r['guid']: r['id1'] for r in tables.get('creature', ())}
    hit_owners = defaultdict(set)
    for r in tables.get('smart_scripts', ()):
        if r['event_type'] == 8 and r['source_type'] == 0 and r['event_param1']:
            e = r['entryorguid'] if r['entryorguid'] > 0 else spawn_entry_of.get(-r['entryorguid'])
            if e:
                hit_owners[r['event_param1']].add(e)
    # 4.1190 the events something runs: event_scripts rows (carried or not), SMART_EVENT_GO_EVENT_INFORM (71).
    handled_events = handled_event_ids(tables)
    casts = dbc_rows(factions.dbc / 'SpellCastTimes.dbc')
    durations = dbc_rows(factions.dbc / 'SpellDuration.dbc')
    radii = dbc_rows(factions.dbc / 'SpellRadius.dbc')
    ranges = dbc_rows(factions.dbc / 'SpellRange.dbc')
    summon_props = dbc_rows(factions.dbc / 'SummonProperties.dbc')
    from generate_npc_spell_profiles import SUMMON_COUNT_PROPERTIES
    escort_ports = port_escorts()
    follower_ports = port_followers()  # 4.1386
    # 4.1413 the installed SmartAI owners (entries) with a WP_START row (53): an ally guardian of such an entry walks its
    # script's path instead of following its owner (the Mobile Databank of Fate of the Titans).
    smart_path_guardians = set()
    profile_inc = HERE.parent.parent / 'include/game/local_npc_spell_profiles_generated.inc'
    smart_owners = {int(line[1:line.index(',')].rstrip('u')) for line in profile_inc.read_text().splitlines()
                    if line.startswith('{') and not line.startswith('{-')} if profile_inc.exists() else set()  # 4.1786
    if profile_inc.exists():
        for line in profile_inc.read_text().splitlines():
            if line.startswith('{') and not line.startswith('{-'):
                cells = line[1:line.index('}')].split(',')
                if len(cells) > 14 and cells[14].rstrip('u') == '53':
                    smart_path_guardians.add(int(cells[0].rstrip('u')))
    # 4.1437 or a rooted one (creature_template_movement.Rooted: Creature::InitializeMovementFlags roots it, so the guardian
    # never follows) whose SmartAI is installed: the Destructive Ward of No Place to Run, which runs its own waves.
    movement_inc = HERE.parent.parent / 'include/game/local_creature_movement_generated.inc'
    if profile_inc.exists() and movement_inc.exists():
        installed_owners = {int(line[1:line.index(',')].rstrip('u')) for line in profile_inc.read_text().splitlines()
                            if line.startswith('{') and not line.startswith('{-')}
        rooted = {int(line[1:].split(',')[0].rstrip('u')) for line in movement_inc.read_text().splitlines()
                  if line.startswith('{') and line[1:].split(',')[1].strip().rstrip('u') == '1'}
        smart_path_guardians |= installed_owners & rooted
        # 4.1686 or one whose template carries UNIT_FLAG_DISABLE_MOVE (0x4: Unit::SetControlled never lets it walk, its follow
        # never shows) - the Alliance Banner 24640 of DROP IT then ROCK IT! (44117), whose installed rows run its own waves.
        smart_path_guardians |= installed_owners & {c['entry'] for c in tables.get('creature_template', ()) if c.get('unit_flags', 0) & 0x4}
        # 4.1838 or one whose JUST_SUMMONED row (54) moves it at once - MOVE_TO_POS (69) itself or in the action list it runs
        # (80) before any delayed row: SummonCreature fires IsSummonedBy (the list starts) and Spell::SummonGuardian's
        # MoveFollow follows, but the list's first update replaces it with the point move, so the follow never shows
        # (Winna's Kitten Carrier 15647 -> Common Kitten 9937, which walks to the moonwell and follows its owner by its own
        # START_FOLLOW row later).
        smart_rows = defaultdict(list)
        for r in tables.get('smart_scripts', ()):
            if r['source_type'] in (0, 9):
                smart_rows[(r['source_type'], r['entryorguid'])].append(r)
        def moves_at_once(rows):
            for r in sorted(rows, key=lambda r: r['id']):
                if r['event_param1'] or r['event_param2']:
                    return False
                if r['action_type'] == 69:
                    return True
            return False
        # Or an UPDATE row (60, SMART_EVENT_UPDATE) that first fires within 1 s with RANDOM_MOVE (89) or MOVE_TO_POS (69): the
        # follow shows for that first moment only (the Ethereal Frostworg 30219 of the Frostworg Denmother's 56313, which roams
        # and summons the Stormforged Infiltrator; NOT KEPT: that first half second of follow).
        for owner in installed_owners:
            for r in smart_rows.get((0, owner), ()):
                if r['event_type'] == 54 and (r['action_type'] == 69 or
                                               (r['action_type'] == 80 and moves_at_once(smart_rows.get((9, r['action_param1']), ())))):
                    smart_path_guardians.add(owner)
                elif r['event_type'] == 60 and r['action_type'] in (69, 89) and r['event_param1'] <= 1000 and \
                        r['event_param2'] <= 1000 and not r['event_phase_mask']:
                    smart_path_guardians.add(owner)
    linked_credits = linked_cast_credits(factions)  # 4.1353
    questgivers = {r['id'] for r in tables.get('creature_queststarter', ())} | {r['id'] for r in tables.get('creature_questender', ())}
    def companion_props(props):
        p = summon_props.get(props)
        return p is not None and not p[5] & 0x10 and (p[3] == 5 or p[1:4:2] == (1, 2))
    def quest_tame_record(spell, charges):
        # 4.1297 the quest tame (QUEST_TAME_FINALS): the beast its CONDITION_OBJECT_ENTRY_GUID cast condition names, the
        # dummy's duration the tame time, the final spell's charm duration and quest.
        row, final = factions.spells.get(spell), factions.spells.get(QUEST_TAME_FINALS[spell])
        conds = cast_conditions.get(spell, ())
        if row is None or final is None or [row[71 + k] for k in range(3)] != [63, 6, 0] or row[96] != 4 or len(conds) != 1 or \
                conds[0]['conditiontypeorreference'] != 31 or conds[0]['conditionvalue1'] != 3 or conds[0]['negativecondition'] or \
                [final[71 + k] for k in range(3)] != [6, 16, 0] or final[95] != 6 or final[111] <= 0:
            return None
        tame, charm, rng = durations.get(row[40]), durations.get(final[40]), ranges.get(row[46])
        if not tame or not charm or tame[1] <= 0 or charm[1] <= 0:
            return None
        return {'spellId': spell, 'targetSelf': False, 'castMs': 0, 'consume': charges < 0, 'cooldownMs': 0,
                'targetEntry': conds[0]['conditionvalue2'], 'tameQuest': final[111], 'tameMs': min(tame[1], 60000),
                'tameCharmMs': min(charm[1], 3600000),
                'castRange': round(min(max(max(_float(rng[3]), _float(rng[4])) if rng else 5.0, 1.0), 100.0), 2)}

    def spawn_of(entry):
        spawns = [r for r in tables['gameobject'] if r['id'] == entry and r['spawnmask'] & 1 and r['phasemask'] and r['map'] in maps and  # 4.1451
                  r['map'] not in instance_maps]
        return spawns[0] if len(spawns) == 1 else None

    # 4.1407 item -> the spells its own on-use slots cast (a spell's Totem that is such an item is always at hand).
    totem_self = defaultdict(set)
    for item_row in tables['item_template']:
        for slot in range(1, 6):
            if item_row[f'spellid_{slot}'] > 0 and item_row[f'spelltrigger_{slot}'] == 0:
                totem_self[item_row['entry']].add(item_row[f'spellid_{slot}'])

    def record_of(spell, charges, item_cooldown, creates_ok=False):
        row = factions.spells.get(spell)
        # 4.1838 a ground-target item spell (every effect at TARGET_DEST_DEST 87 or the caster) the client cannot aim (no
        # ground cursor for an item): the point stands at the caster's spot (GROUND_AT_CASTER_SPELLS, reviewed - where the
        # point does not matter to what follows).
        if row is not None and spell in GROUND_AT_CASTER_SPELLS:
            row = list(row)
            row[16] = 0  # Targets: TARGET_FLAG_DEST_LOCATION (0x40), the aimed point
            for k in range(3):
                if row[71 + k] and (row[86 + k], row[89 + k]) == (87, 0):
                    row[86 + k] = 18  # TARGET_DEST_CASTER
        # 4.1700 an ACTIVATE_OBJECT (86) at TARGET_GAMEOBJECT_NEARBY_ENTRY (40: the nearest) or TARGET_GAMEOBJECT_SRC_AREA (52:
        # every one around the caster), its implicit-target conditions only CONDITION_OBJECT_ENTRY_GUID of objects (31, type 5),
        # beside unscripted dummies alone: Spell::DoAllEffectOnTarget(GOTargetInfo) - EffectActivateObject (Disturb 5 / Open 8:
        # GameObject::Use by the caster) and then the object's SmartGameObjectAI::SpellHit (the generator's GO_ITEM_SPELL_HITS
        # admits those rows) - the Filled Cerulean Vial 21885 at a Vylestem Vine (Vyletongue Corruption), the Vial of Frost
        # Oil 55647 at the Plagued Proto-Drake Eggs (Aberrations).
        if row is not None and spell not in factions.scripted_spells and not factions.spell_script_rows.get(spell) and \
                not cast_conditions.get(spell) and not row[18] and not row[50] and not row[51]:
            acts = [k for k in range(3) if row[71 + k] == 86 and (row[86 + k], row[89 + k]) in ((40, 0), (52, 0))]
            conds = target_conditions.get(spell, ())
            if len(acts) == 1 and all(row[71 + k] in (0, 3) for k in range(3) if k != acts[0]) and conds and \
                    all(c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 5 and c['conditionvalue2'] > 0 and
                        not c['negativecondition'] and not c['conditionvalue3'] and c['sourcegroup'] & (1 << acts[0]) for c in conds) and \
                    row[110 + acts[0]] in (5, 8):
                k = acts[0]
                cast = casts.get(row[28])
                cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
                rng, radius = ranges.get(row[46]), radii.get(row[92 + k])
                area = row[86 + k] == 52
                reach = (_float(radius[1]) if radius else 0.0) if area else (max(_float(rng[3]), _float(rng[4])) if rng else 5.0)
                if cast_ms <= 60000 and reach > 0:
                    return {'spellId': spell, 'targetSelf': True, 'castMs': cast_ms, 'consume': charges < 0,
                            'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000),
                            'hitObjects': sorted({c['conditionvalue2'] for c in conds})[:8],
                            'hitObjectRange': round(min(max(reach, 1.0), 100.0), 2), 'hitObjectArea': area}
        # 4.1819 an ACTIVATE_OBJECT (86) at TARGET_GAMEOBJECT_NEARBY_ENTRY (40) with no implicit-target conditions of its own,
        # the spell needing a spell focus (RequiresSpellFocus, row[18]): Spell::CheckCast finds the focus (GameObjectFocusCheck - a
        # spawned GAMEOBJECT_TYPE_SPELL_FOCUS of that focus id within its spellFocus.dist, else SPELL_FAILED_REQUIRES_SPELL_FOCUS)
        # and SelectImplicitNearbyTargets' emergency case adds that focusObject as the effect's target; its SmartGameObjectAI
        # hears SpellHit. Only the foci patch_instance_catalog places as script objects (FOCUS_SPELLHIT_OBJECTS) are reached:
        # the Lunar Invitation (21711: 26373) at a Greater Moonlight Spell Focus (180867). The other effects unscripted dummies
        # (26373's visual DUMMY on the player). NOT kept: IsWithinDistInMap's object sizes beside the focus distance.
        if row is not None and spell not in factions.scripted_spells and not factions.spell_script_rows.get(spell) and \
                not cast_conditions.get(spell) and row[18] and not row[50] and not row[51]:
            from patch_instance_catalog import FOCUS_SPELLHIT_OBJECTS
            acts = [k for k in range(3) if row[71 + k] == 86 and (row[86 + k], row[89 + k]) == (40, 0)]
            foci = sorted(e for e, s in FOCUS_SPELLHIT_OBJECTS.items() if s == spell and e in go_templates and
                          go_templates[e]['type'] == 8 and go_templates[e]['data0'] == row[18])
            if len(acts) == 1 and foci and row[110 + acts[0]] in (5, 8) and \
                    all(row[71 + k] in (0, 3) for k in range(3) if k != acts[0]) and \
                    not any(c['sourcegroup'] & (1 << acts[0]) for c in target_conditions.get(spell, ())):
                cast = casts.get(row[28])
                cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
                reach = max(go_templates[e]['data1'] for e in foci)
                if cast_ms <= 60000 and reach > 0:
                    return {'spellId': spell, 'targetSelf': True, 'castMs': cast_ms, 'consume': charges < 0,
                            'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000),
                            'hitObjects': foci[:8], 'hitObjectRange': round(min(max(float(reach), 1.0), 100.0), 2),
                            'hitObjectArea': False}
        # 4.1394 a PERIODIC_TRIGGER_SPELL aura (23) at the explicit enemy (TARGET_UNIT_TARGET_ENEMY) alone or beside an
        # unscripted SCRIPT_EFFECT, the target one creature (a CONDITION_OBJECT_ENTRY_GUID cast condition), the aura's one
        # tick (duration = amplitude) a triggered spell whose SUMMON (28) lands at TARGET_DEST_CHANNEL_TARGET (the aura's
        # target) and whose other effects are unscripted dummies: the target hears the item spell (its SmartAI SpellHit)
        # and after the amplitude the summon stands at it, the user its summoner (Spell::EffectSummonType's
        # m_originalCaster; a wild or ally category of no type, no guardian or personal flag: Map::SummonCreature) - The Bone
        # Witch's Amulet 3921 on Iskalder (Find the Ancient Hero).
        if row is not None and spell not in factions.scripted_spells and row[71] == 6 and row[95] == 23 and (row[86], row[89]) == (6, 0) and \
                all(row[71 + k] in (0, 77) for k in (1, 2)) and row[116] and row[116] not in factions.scripted_spells:
            conds = cast_conditions.get(spell, ())
            trow = factions.spells.get(row[116])
            duration = durations.get(row[40])
            amplitude = row[98]
            if len(conds) == 1 and conds[0]['conditiontypeorreference'] == 31 and conds[0]['conditionvalue1'] == 3 and \
                    conds[0]['conditionvalue2'] and not conds[0]['negativecondition'] and not conds[0]['conditionvalue3'] and \
                    trow is not None and duration and 0 < amplitude == duration[1] <= 60000 and not row[16] and not row[50] and not row[51] and \
                    not cast_conditions.get(row[116]) and \
                    sorted(trow[71 + k] for k in range(3) if trow[71 + k]) in ([28], [3, 28]) and \
                    all((trow[86 + k], trow[89 + k]) == (76, 0) for k in range(3) if trow[71 + k] == 28) and \
                    all(trow[116 + k] == 0 for k in range(3)) and row[116] not in hit_spells:
                j = next(k for k in range(3) if trow[71 + k] == 28)
                props = summon_props.get(trow[113 + j])
                tdur = durations.get(trow[40])
                tdur_ms = struct.unpack('<i', struct.pack('<I', tdur[1]))[0] if tdur else 0
                if props is not None and props[1] in (0, 1) and props[3] == 0 and not props[5] & 0x210 and trow[110 + j] > 0 and (tdur_ms != 0 or not trow[40]):
                    cast = casts.get(row[28])
                    cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
                    rng = ranges.get(row[46])
                    return {'spellId': spell, 'targetSelf': False, 'castMs': min(cast_ms, 60000), 'consume': charges < 0,
                            'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000),
                            'targetEntry': conds[0]['conditionvalue2'], 'targetHit': True,
                            'castRange': round(min(max(max(_float(rng[3]), _float(rng[4])) if rng else 5.0, 1.0), 100.0), 2),
                            'creatureEntry': trow[110 + j], 'creatureDest': 4, 'creatureCount': 1, 'creatureRadius': 0.0,
                            'creatureDurationMs': min(max(0, tdur_ms), 86400000), 'creatureDelayMs': amplitude}
        # 4.1402 the location-branched SpellScripts (ITEM_LOCATION_SCRIPTS).
        if row is not None and spell in ITEM_LOCATION_SCRIPTS:
            map_id, branches = ITEM_LOCATION_SCRIPTS[spell]
            cast = casts.get(row[28])
            cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
            return {'spellId': spell, 'targetSelf': True, 'castMs': min(cast_ms, 60000), 'consume': charges < 0,
                    'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000), 'branchMapId': map_id,
                    'branches': [{'x': b[0], 'y': b[1], 'z': b[2], 'quest': b[3], 'aura': b[4], 'summon': b[5], **({'area': b[6]} if len(b) > 6 else {})}
                                 for b in branches]}
        # 4.1404 a DUMMY at the explicit unit target beside a KILL_CREDIT2 (134) for the caster, no script, its cast
        # conditions else-groups of the same NEAR_CREATURE (29, at the caster) and one CONDITION_OBJECT_ENTRY_GUID of the
        # target each (two at most): the use aims at one of the entries with that creature near, credits the caster and
        # fires the target's SpellHit - Bounty Hunter's Cage 47042 on a Drakkari Warrior / Shaman with Budd (Filling the Cages).
        if row is not None and spell not in factions.scripted_spells and [row[71 + k] for k in range(3) if row[71 + k]] in ([3, 134], [134, 3]) and \
                not target_conditions.get(spell) and not factions.spell_script_rows.get(spell) and not row[50] and not row[51] and not row[18]:
            k3 = next(k for k in range(3) if row[71 + k] == 3)
            kc = next(k for k in range(3) if row[71 + k] == 134)
            groups = defaultdict(list)
            for c in cast_conditions.get(spell, ()):
                groups[c['elsegroup']].append(c)
            entries, near = [], set()
            ok = (row[86 + k3], row[89 + k3]) == (25, 0) and (row[86 + kc], row[89 + kc]) in ((1, 0), (0, 0)) and row[110 + kc] > 0 and \
                0 < len(groups) <= 2
            for rows in groups.values():
                kinds = sorted(c['conditiontypeorreference'] for c in rows)
                if kinds != [29, 31] or any(c['negativecondition'] or c['conditionvalue3'] for c in rows):
                    ok = False
                    break
                n = next(c for c in rows if c['conditiontypeorreference'] == 29)
                e = next(c for c in rows if c['conditiontypeorreference'] == 31)
                if n['conditiontarget'] or e['conditiontarget'] != 1 or e['conditionvalue1'] != 3 or not 0 < n['conditionvalue2'] <= 200:
                    ok = False
                    break
                near.add((n['conditionvalue1'], n['conditionvalue2']))
                entries.append(e['conditionvalue2'])
            if ok and len(near) == 1 and entries and any(e in spawned_creatures for e in entries):
                cast = casts.get(row[28])
                cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
                rng = ranges.get(row[46])
                (near_entry, near_dist), = near
                record = {'spellId': spell, 'targetSelf': False, 'castMs': min(cast_ms, 60000), 'consume': charges < 0,
                          'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000), 'targetEntry': entries[0],
                          'castRange': round(min(max(max(_float(rng[3]), _float(rng[4])) if rng else 5.0, 1.0), 100.0), 2),
                          'nearCreature': near_entry, 'nearCreatureDistance': float(near_dist), 'credits': [row[110 + kc]],
                          'targetHit': spell in hit_spells}
                if len(entries) > 1:
                    record['targetEntryAlt'] = entries[1]
                return record
        # 4.1406 a DUMMY at the explicit unit target beside an unscripted SCRIPT_EFFECT at the caster, no condition, heard by
        # ported creatures' SpellHit (PORT_HIT_SPELLS): the cast at any creature in range; the port answers its own entries.
        # 4.1742 or cast conditions that only name the port entries as the target, alive (CONDITION_OBJECT_ENTRY_GUID 31 /
        # CONDITION_ALIVE 36 at the target): the Tasty Reef Fish 44454 at a Reef Bull or Attracted Reef Bull - the ports answer
        # their own entries alone.
        if row is not None and spell in PORT_HIT_SPELLS and spell not in factions.scripted_spells and \
                all(not c['negativecondition'] and c['conditiontarget'] == 1 and
                    ((c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 3 and c['conditionvalue2'] in PORT_HIT_SPELLS[spell] and
                      not c['conditionvalue3']) or
                     (c['conditiontypeorreference'] == 36 and not c['conditionvalue1'] and not c['conditionvalue2']))
                    for c in cast_conditions.get(spell, ())) and \
                not target_conditions.get(spell) and not row[50] and not row[51] and not row[18] and \
                all(not row[71 + k] or (row[71 + k] == 3 and (row[86 + k], row[89 + k]) == (25, 0)) or
                    (row[71 + k] == 77 and (row[86 + k], row[89 + k]) == (1, 0) and spell not in SCRIPT_EFFECT_CODED_LOCAL()) for k in range(3)) and \
                any(e in spawned_creatures for e in PORT_HIT_SPELLS[spell]):
            cast = casts.get(row[28])
            cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
            rng = ranges.get(row[46])
            return {'spellId': spell, 'targetSelf': False, 'castMs': min(cast_ms, 60000), 'consume': charges < 0,
                    'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000), 'targetAny': True, 'targetHit': True,
                    'castRange': round(min(max(max(_float(rng[3]), _float(rng[4])) if rng else 5.0, 1.0), 100.0), 2)}
        # 4.1900 an APPLY_AURA at the explicit unit target whose aura a ported creature's SpellHit carries (PORT_HIT_AURA_SPELLS),
        # its cast conditions naming only those entries: the cast at any creature in range; the port answers its own entries.
        if row is not None and spell in PORT_HIT_AURA_SPELLS and spell not in factions.scripted_spells and \
                all(not c['negativecondition'] and c['conditiontarget'] == 1 and c['conditiontypeorreference'] == 31 and
                    c['conditionvalue1'] == 3 and c['conditionvalue2'] in PORT_HIT_AURA_SPELLS[spell] and not c['conditionvalue3']
                    for c in cast_conditions.get(spell, ())) and \
                not target_conditions.get(spell) and not row[50] and not row[51] and not row[18] and \
                all(not row[71 + k] or (row[71 + k] == 6 and (row[86 + k], row[89 + k]) == (25, 0)) for k in range(3)):
            cast = casts.get(row[28])
            cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
            rng = ranges.get(row[46])
            return {'spellId': spell, 'targetSelf': False, 'castMs': min(cast_ms, 60000), 'consume': charges < 0,
                    'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000), 'targetAny': True, 'targetHit': True,
                    'castRange': round(min(max(max(_float(rng[3]), _float(rng[4])) if rng else 5.0, 1.0), 100.0), 2)}
        # 4.1400 an item spell at the explicit unit target (TARGET_UNIT_TARGET_ANY) of control auras (DUMMY, STUN, ROOT,
        # PACIFY), unscripted SCRIPT_EFFECTs and DUMMYs, no script or condition, heard by one spawned creature's SmartAI
        # (SPELLHIT): the cast at that creature, whose script answers it - the Sparrowhawk Net 39810 on a Wild Sparrowhawk
        # (it gives the Captured Sparrowhawk and despawns). The controls are not kept (the script ends the creature).
        if row is not None and spell not in factions.scripted_spells and spell not in SCRIPT_EFFECT_CODED_LOCAL() and \
                not target_conditions.get(spell) and len(hit_owners.get(spell, ())) == 1 and \
                all(c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 3 and c['conditionvalue2'] in hit_owners[spell] and
                    c['conditiontarget'] == 1 and not c['negativecondition'] and not c['conditionvalue3'] for c in cast_conditions.get(spell, ())) and \
                next(iter(hit_owners[spell])) in spawned_creatures and not row[50] and not row[51] and not row[18] and \
                any(row[71 + k] for k in range(3)) and \
                all(not row[71 + k] or ((row[86 + k], row[89 + k]) == (25, 0) and
                                        (row[71 + k] in (3, 77) or (row[71 + k] == 6 and row[95 + k] in (4, 12, 26, 60)))) for k in range(3)) and \
                not factions.spell_script_rows.get(spell):
            cast = casts.get(row[28])
            cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
            rng = ranges.get(row[46])
            return {'spellId': spell, 'targetSelf': False, 'castMs': min(cast_ms, 60000), 'consume': charges < 0,
                    'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000), 'targetEntry': next(iter(hit_owners[spell])),
                    'targetHit': True, 'castRange': round(min(max(max(_float(rng[3]), _float(rng[4])) if rng else 5.0, 1.0), 100.0), 2)}
        # 4.1398 the expiring aura's entry change (AURA_EXPIRE_ENTRY_USES): the aura's duration, the target creature.
        if row is not None and spell in AURA_EXPIRE_ENTRY_USES and row[71] == 6 and (row[86], row[89]) == (25, 0) and not any(row[72:74]):
            duration = durations.get(row[40])
            source, changed = AURA_EXPIRE_ENTRY_USES[spell]
            if duration and 0 < duration[1] <= 60000 and source in spawned_creatures and not row[50] and not row[51]:
                cast = casts.get(row[28])
                cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
                rng = ranges.get(row[46])
                return {'spellId': spell, 'targetSelf': False, 'castMs': min(cast_ms, 60000), 'consume': charges < 0,
                        'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000), 'targetEntry': source,
                        'castRange': round(min(max(max(_float(rng[3]), _float(rng[4])) if rng else 5.0, 1.0), 100.0), 2),
                        'expireMs': duration[1], 'expireEntry': changed}
        # 4.1392 the object-state uses (SPAWN_STATE_OPEN_SPELLS / SPAWN_STATE_CHECK_SPELLS).
        if row is not None and (spell in SPAWN_STATE_OPEN_SPELLS or spell in SPAWN_STATE_CHECK_SPELLS):
            entry = SPAWN_STATE_OPEN_SPELLS.get(spell) or SPAWN_STATE_CHECK_SPELLS[spell][0]
            spawn, template = spawn_of(entry), templates.get(entry)
            if spawn is None or template is None or cast_conditions.get(spell) or target_conditions.get(spell) or row[50] or row[51]:
                return None
            cast = casts.get(row[28])
            cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
            record = {'spellId': spell, 'targetSelf': spell in SPAWN_STATE_CHECK_SPELLS, 'castMs': min(cast_ms, 60000), 'consume': charges < 0,
                      'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000), 'spawnGuid': spawn['guid'], 'spawnMapId': spawn['map'],
                      'spawnX': round(spawn['position_x'], 3), 'spawnY': round(spawn['position_y'], 3), 'spawnZ': round(spawn['position_z'], 3)}
            effects = [k for k in range(3) if row[71 + k]]
            if spell in SPAWN_STATE_OPEN_SPELLS:
                # SPELL_EFFECT_OPEN_LOCK (33) at TARGET_GAMEOBJECT_TARGET alone, a BUTTON whose lock the use opens.
                # 4.1657 or a DOOR (0: the same startOpen / lockId / autoCloseTime data) whose SmartGameObjectAI hears the hit: its
                # SPELLHIT's KILL_CREDIT (33) to the invoker is the user's credit; the links beside it that talk to or despawn a
                # creature near the object (Captain Tyralius thanks the user and leaves) are not kept.
                credits = []
                if template['type'] == 0 and template.get('ainame') == 'SmartGameObjectAI':
                    rows = [r for r in tables.get('smart_scripts', ()) if r['entryorguid'] == entry and r['source_type'] == 1]
                    hits = [r for r in rows if r['event_type'] == 8 and r['event_param1'] == spell]
                    links = [r for r in rows if r['event_type'] == 61]
                    if len(hits) != 1 or hits[0]['action_type'] != 33 or hits[0]['target_type'] != 7 or not hits[0]['action_param1'] or \
                            len(rows) != 1 + len(links) or any(r['action_type'] not in (1, 41) or r['target_type'] != 19 for r in links):
                        return None
                    credits = [hits[0]['action_param1']]
                elif template['type'] != 1:
                    return None
                if [row[71 + k] for k in effects] != [33] or (row[86], row[89]) != (23, 0) or not template['data2']:
                    return None
                rng = ranges.get(row[46])
                record.update({'spawnOpenMs': min(template['data2'], 600000),
                               'spawnRange': round(min(max(max(_float(rng[3]), _float(rng[4])) if rng else 5.0, 1.0), 100.0), 2)})
                if credits:
                    record['credits'] = credits
                return record
            # TRANS_DOOR / SUMMON_OBJECT_WILD at the caster's spot, an event nothing handles, QUEST_COMPLETE at the caster.
            kinds = {row[71 + k] for k in effects}
            if not kinds <= {50, 76, 61, 16} or any(row[71 + k] == 61 and row[110 + k] in handled_events for k in effects):
                return None
            for k in effects:
                if row[71 + k] in (50, 76):
                    if (row[86 + k], row[89 + k]) not in OBJECT_DESTS:
                        return None
                    duration = durations.get(row[40])
                    record.update({'objectEntry': row[110 + k], 'objectDest': OBJECT_DESTS[(row[86 + k], row[89 + k])],
                                   'objectDurationMs': max(0, min(duration[1], 86400000)) if duration and duration[1] > 0 else 0})
                elif row[71 + k] == 16:
                    if (row[86 + k], row[89 + k]) not in ((1, 0), (0, 0)) or row[110 + k] <= 0:
                        return None
                    record.setdefault('questComplete', []).append(row[110 + k])
            record['spawnActiveDistance'] = SPAWN_STATE_CHECK_SPELLS[spell][1]
            return record
        # 4.1334 a lone TRIGGER_MISSILE / TRIGGER_SPELL (32 / 64) at a destination whose triggered spell is a DUMMY at
        # TARGET_UNIT_NEARBY_ENTRY (Snagglebolt's Khorium Bomb 71024 -> 71599 at the Chemical Wagon): the triggered
        # dummy's record, the target hearing the triggered spell (SMART_EVENT_SPELLHIT) within the item spell's reach.
        if row is not None and spell not in factions.scripted_spells and not target_conditions.get(spell) and \
                [row[71 + k] for k in range(3) if row[71 + k]] in ([32], [64]) and \
                ((row[86], row[89]) in ((46, 0), (18, 0), (1, 0)) or ((row[86], row[89]) == (87, 0) and row[116] in SCRIPTED_HIT_SPELLS)) and \
                row[116] and row[116] != spell:
            if row[116] in SCRIPTED_HIT_SPELLS:
                # 4.1347 a scripted landing spell whose hit casts another at the unit it lands on (spell_hallows_end_bucket_lands:
                # Water Splash 42348 at the first fire of its target conditions): the nearest such creature in reach hears it.
                entries, hit = SCRIPTED_HIT_SPELLS[row[116]]
                inner = {'spellId': spell, 'targetSelf': False, 'castMs': 0, 'consume': charges < 0, 'cooldownMs': 0,
                         'hitEntries': list(entries), 'hitRange': 1.0, 'hitSpellOverride': hit}
            else:
                inner = record_of(row[116], charges, item_cooldown)
            if inner is None or not inner.get('hitEntries') or set(inner) - {'spellId', 'targetSelf', 'castMs', 'consume', 'cooldownMs',
                                                                              'hitEntries', 'hitRange', 'hitSpellOverride'}:
                return None
            # (TARGET_FLAG_DEST_LOCATION 0x40 of a ground-aimed landing spell: the nearest target stands for the aimed spot)
            if (row[16] and not (row[16] == 0x40 and row[116] in SCRIPTED_HIT_SPELLS)) or row[50] or row[51] or row[222] or row[223] or \
                    row[5] & 0x44 or cast_conditions.get(spell):
                return None
            cast = casts.get(row[28])
            cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
            if cast_ms > 60000:
                return None
            rng, radius = ranges.get(row[46]), radii.get(row[92])
            reach = (max(_float(rng[3]), _float(rng[4])) if rng else 5.0) + (_float(radius[1]) if radius else 0.0)
            inner.update({'spellId': spell, 'hitSpell': inner.pop('hitSpellOverride', row[116]), 'castMs': cast_ms, 'targetSelf': False,
                          'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000),
                          'hitRange': round(min(max(reach, 1.0), 100.0), 2)})
            if row[224]:
                inner['areaGroupId'] = row[224]
            if row[18]:  # the item spell's spell focus (the bomb's 1650 at the wagons)
                places = focus_spawns.get(row[18], [])
                if not places or len(places) > MAX_FOCUS_OBJECTS:
                    return None
                inner['focus'] = places
            return inner
        # 4.1756 a TRIGGER_SPELL (64) at the caster of a reviewed spell that only summons a creature no script, quest or AI uses
        # (PRESENTATION_TRIGGER_SUMMONS): dropped - the item 35943's 47166 (Repurposed Technology 12035) summons a Converted
        # Harvest Collector (47167 -> 26561: no spawn, no AI) beside its credit 25993 at the aimed dead Harvest Collector.
        # NOT KEPT: that companion.
        if row is not None and any(row[71 + k] == 64 and (row[86 + k], row[89 + k]) in ((1, 0), (0, 0)) and
                                   row[116 + k] in PRESENTATION_TRIGGER_SUMMONS for k in range(3)):
            row = list(row)
            for k in range(3):
                if row[71 + k] == 64 and row[116 + k] in PRESENTATION_TRIGGER_SUMMONS:
                    row[71 + k] = row[116 + k] = 0
        # 4.1412 a TRIGGER_SPELL (64) at the caster whose triggered spell is one unscripted SUMMON (28) at a caster destination
        # of the same duration: Spell::EffectTriggerSpell casts it at once - read as the item spell's own summon (the Makeshift
        # Cover's Summon Scarlet Courier 53063). A MOD_STEALTH (16) self aura beside it, the cover, is not kept.
        if row is not None and spell not in factions.scripted_spells:
            for k in range(3):
                if row[71 + k] != 64 or (row[86 + k], row[89 + k]) not in ((1, 0), (0, 0)) or not row[116 + k]:
                    continue
                trow = factions.spells.get(row[116 + k])
                t_effects = [j for j in range(3) if trow and trow[71 + j]] if trow else []
                # 4.1786 or of another duration when the item spell's other effects are only DUMMYs (no aura reads its duration):
                # the summon keeps the triggered spell's own duration (the Totemic Beacon 47129's Summon Totemic Beacon 47131).
                other_dummies = all(row[71 + m] in (0, 3) for m in range(3) if m != k)
                if trow is None or row[116 + k] in factions.scripted_spells or len(t_effects) != 1 or trow[71 + t_effects[0]] != 28 or \
                        (trow[40] != row[40] and not other_dummies) or factions.spell_script_rows.get(row[116 + k]):
                    continue
                j = t_effects[0]
                patched = list(row)
                patched[40] = trow[40]
                patched[71 + k], patched[86 + k], patched[89 + k] = 28, trow[86 + j], trow[89 + j]
                patched[110 + k], patched[113 + k], patched[116 + k] = trow[110 + j], trow[113 + j], 0
                patched[80 + k], patched[74 + k], patched[92 + k] = trow[80 + j], trow[74 + j], trow[92 + j]
                for m in range(3):
                    if patched[71 + m] == 6 and patched[95 + m] == 16 and (patched[86 + m], patched[89 + m]) == (1, 0):
                        patched[71 + m] = 0
                row = patched
                break
        # 4.1572 a TRIGGER_SPELL (64) - at the caster or at the explicit unit (TARGET_UNIT_TARGET_ANY, 25) - of an unscripted, unheard
        # spell whose one effect is a KILL_CREDIT / KILL_CREDIT2 at its caster: the triggered spell needs no explicit unit
        # (SpellInfo::NeedsToBeTriggeredByCaster false), so Spell::EffectTriggerSpell casts it once at LAUNCH with the user as its
        # caster - Player::KilledMonsterCredit for the user, read as the item spell's own credit. And a TRIGGER_SPELL /
        # TRIGGER_MISSILE (32) at the explicit unit of an unscripted, unheard spell whose one effect is a SPELL_AURA_DUMMY (4) or a
        # SPELL_AURA_PERIODIC_DUMMY (226) with no trigger at its explicit unit: a visual on the aimed unit, read as that aura.
        # The Crown Perfume Sprayer / Cologne Sprayer / Chocolate Sampler (69445 / 69563 / 69489 -> 69438, 71002: credit 37990).
        # DEVIATION: the use's targetAny aims at a creature only (the runtime's item-use target is a creature), where
        # TARGET_UNIT_TARGET_ANY also takes another character.
        if row is not None and spell not in factions.scripted_spells:
            patched = None
            for k in range(3):
                if row[71 + k] not in (32, 64) or (row[86 + k], row[89 + k]) not in ((25, 0), (1, 0), (0, 0)) or not row[116 + k]:
                    continue
                trow = factions.spells.get(row[116 + k])
                t_effects = [j for j in range(3) if trow and trow[71 + j]] if trow else []
                if trow is None or row[116 + k] in factions.scripted_spells or factions.spell_script_rows.get(row[116 + k]) or \
                        row[116 + k] in hit_spells or len(t_effects) != 1 or target_conditions.get(row[116 + k]) or cast_conditions.get(row[116 + k]):
                    continue
                j = t_effects[0]
                if row[71 + k] == 64 and trow[71 + j] in (90, 134) and (trow[86 + j], trow[89 + j]) in ((1, 0), (0, 0)) and trow[110 + j] > 0:
                    patched = patched or list(row)
                    patched[71 + k], patched[86 + k], patched[89 + k], patched[110 + k], patched[116 + k] = trow[71 + j], 1, 0, trow[110 + j], 0
                elif (row[86 + k], row[89 + k]) == (25, 0) and trow[71 + j] == 6 and (trow[86 + j], trow[89 + j]) == (25, 0) and \
                        (trow[95 + j] == 4 or (trow[95 + j] == 226 and not trow[116 + j])):
                    patched = patched or list(row)
                    patched[71 + k], patched[95 + k], patched[116 + k] = 6, 4, 0
            if patched is not None:
                row = patched
        if row is None or (spell in factions.scripted_spells and spell not in SCRIPTED_ITEM_TARGETS and spell not in SUMMON_OR_DISMISS_SPELLS and
                           spell not in SUMMON_DEST_OFFSETS and spell not in CHECK_CAST_NOT_NEAR and
                           spell not in SEND_EVENT_EXTRA_SUMMON_SCRIPTS):  # 4.1751
            return None
        effects = [k for k in range(3) if row[71 + k]]
        # 4.1353 a launcher rocket (the Lunar Festival's Small Red Rocket 26286, Red Rocket Cluster 26327): ACTIVATE_OBJECT
        # (86) at TARGET_GAMEOBJECT_NEARBY_ENTRY and a wild SUMMON (28) at TARGET_DEST_NEARBY_ENTRY, both on the launchers
        # their CONDITION_OBJECT_ENTRY_GUID rows name, cast at a spell focus (the launchers are that focus): the launcher's
        # animation and the firework creature are cosmetic, the use's work is its spell_linked_spell cast (Spell::_cast:
        # the linked spell at the caster) - the KILL_CREDIT2 of Lunar Fireworks' credit 44430.
        if spell in linked_credits and row[18] and sorted(row[71 + k] for k in effects) == [28, 86] and \
                all((row[86 + k], row[89 + k]) == ((40, 0) if row[71 + k] == 86 else (46, 0)) for k in effects) and \
                target_conditions.get(spell) and all(c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 5 and
                                                     not c['negativecondition'] and not c['conditiontarget'] and not c['conditionvalue3']
                                                     for c in target_conditions[spell]) and \
                not cast_conditions.get(spell) and not row[16] and not row[50] and not row[51] and not row[222] and not row[223] and \
                not row[5] & 0x44 and not any(0 < row[52 + j] < 0x80000000 for j in range(8)):
            places = focus_spawns.get(row[18], [])
            cast = casts.get(row[28])
            cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
            if not places or len(places) > MAX_FOCUS_OBJECTS or cast_ms > 60000:
                return None
            record = {'spellId': spell, 'targetSelf': True, 'castMs': cast_ms, 'consume': charges < 0,
                      'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000), 'focus': places,
                      'credits': list(linked_credits[spell])}
            if row[224]:
                record['areaGroupId'] = row[224]
            return record
        # 4.1188 a CREATE_ITEM on the caster (item_use_creates makes the item; this record holds the rest).
        creates = [k for k in effects if creates_ok and row[71 + k] == 24 and row[86 + k] in (0, 1) and not row[89 + k] and row[107 + k]]
        if creates:
            effects = [k for k in effects if k not in creates]
            if not effects:
                return None
        # 4.1190 or an event nothing handles (no event_scripts row, no GO_EVENT_INFORM) at a spell focus - open world,
        # no InstanceScript::ProcessEvent: Spell::EffectSendEvent does nothing.
        inert_sends = [k for k in effects if row[71 + k] == 61 and row[110 + k] not in handled_events and row[18]]
        sends = [k for k in effects if row[71 + k] == 61 and row[110 + k] in events]
        # 4.1190 KILL_CREDIT (90) / KILL_CREDIT2 (134) for the caster: Player::KilledMonsterCredit.
        kill_credits = [k for k in effects if row[71 + k] in (90, 134) and (row[86 + k], row[89 + k]) in ((1, 0), (0, 0)) and row[110 + k] > 0]
        completes = [k for k in effects if row[71 + k] == 16 and row[110 + k] > 0 and (row[86 + k], row[89 + k]) in ((1, 0), (0, 0))]
        # 4.1420 REPUTATION (103) for the caster beside a QUEST_COMPLETE (Spell::EffectReputation: the faction of its MiscValue,
        # the effect's value through CalculateReputationGain) - A Bijou for Zanza's 24377.
        reputations = [k for k in effects if row[71 + k] == 103 and (row[86 + k], row[89 + k]) in ((1, 0), (0, 0)) and 0 < row[110 + k] < 0x10000 and
                       row[74 + k] <= 1 and 0 < struct.unpack('<i', struct.pack('<I', row[80 + k]))[0] + row[74 + k] <= 10000] if completes else []
        if len(reputations) > 1:
            return None
        effects = [k for k in effects if k not in reputations]
        # 4.1421 a TRIGGER_SPELL of Invisibility (32612: SANCTUARY and the mage's invisibility aura, which the realm casts as the
        # mage's fade does) at the caster beside a QUEST_COMPLETE - the Phantom Ghostfish's 64366.
        invisibility = [k for k in effects if row[71 + k] == 64 and (row[86 + k], row[89 + k]) in ((1, 0), (0, 0)) and row[116 + k] == 32612] if completes else []
        effects = [k for k in effects if k not in invisibility]
        # 4.1395 TELEPORT_UNITS (5) of the caster to its spell_target_position (TARGET_DEST_DB), on the item spell's own map
        # beside a quest event (Transporter Power Cell 54963: Opening the Backdoor).
        from generate_npc_spell_profiles import load_spell_rules
        teleport_rules = load_spell_rules()['teleport']
        teleports = [k for k in effects if row[71 + k] == 5 and (row[86 + k], row[89 + k]) == (1, 17) and (spell, k) in teleport_rules] \
            if completes and spell not in factions.scripted_spells else []
        # 4.1334 beside a KILL_CREDIT for the caster: an unscripted SCRIPT_EFFECT (77) and a SPELL_AURA_DUMMY at the
        # explicit unit target (TARGET_UNIT_TARGET_ANY, 25) that no SPELLHIT hears - the cast needs a creature in range,
        # nothing else (Snagglebolt's Air Analyzer 70192: Fragrant Air Analysis, Something Stinks' credit 37558).
        # 4.1419 or a MOD_TAUNT (11) at the explicit enemy (TARGET_UNIT_TARGET_ENEMY, 6): the creature turns on the user, which a
        # hostile creature in the cast's range does by itself (Toxic Test's Fresh Carcass 7211 at the devilsaurs).
        # 4.1686 implicit-target conditions that only steer an object effect at TARGET_UNIT_TARGET_ANY -> TARGET_DEST_NEARBY_ENTRY
        # (aimed_dest below): the aimed credit's own target stays unconditioned.
        aimed_only = bool(target_conditions.get(spell)) and all(
            all(row[71 + k] in (50, 76) and (row[86 + k], row[89 + k]) == (25, 46) for k in range(3) if c['sourcegroup'] & (1 << k))
            for c in target_conditions[spell]) if target_conditions.get(spell) else False
        any_target = [k for k in effects if ((row[86 + k], row[89 + k]) == (25, 0) and (row[71 + k] in (3, 77) or (row[71 + k] == 6 and row[95 + k] == 4))) or
                      ((row[86 + k], row[89 + k]) == (6, 0) and row[71 + k] == 6 and row[95 + k] == 11) or
                      # 4.1444 or a MOD_TAUNT (11) / MOD_DECREASE_SPEED (33) at the explicit unit (TARGET_UNIT_TARGET_ANY) beside a credit: the
                      # creature turns on the user, which an aimed hostile creature does by itself; the slow is not kept (Vrykul Insult
                      # 43315 at Bjorn Halgurdsson).
                      ((row[86 + k], row[89 + k]) == (25, 0) and row[71 + k] == 6 and row[95 + k] in (11, 33) and kill_credits) or
                      # 4.1657 or a SPELL_AURA_AOE_CHARM (177) there beside a caster credit: Dertrok's First and Fourth Wands
                      # (37221 / 37323, Trial and Error) - the brief charm is not kept, only the aimed creature in range.
                      ((row[86 + k], row[89 + k]) == (25, 0) and row[71 + k] == 6 and row[95 + k] == 177 and kill_credits)] \
            if (kill_credits or completes) and spell not in factions.scripted_spells and (not target_conditions.get(spell) or aimed_only) else []  # 4.1407 or beside a QUEST_COMPLETE
        # 4.1444 a SPELLHIT row hears the aimed unit's hit: the use carries it (targetHit, the creature's SmartAI SpellHit).
        any_target_heard = bool(any_target) and spell in hit_spells
        # 4.1171 SUMMON_OBJECT_WILD (76) at a caster destination, and a DUMMY (3) beside it no creature's SPELLHIT hears.
        # 4.1184 and TRANS_DOOR (50, Spell::EffectTransmitted) alike: the Beacon Torch.
        # 4.1407 a TRANS_DOOR with no destination: Spell::EffectTransmitted at the caster's close point (the caster's spot here).
        # 4.1419 a SUMMON_OBJECT_WILD at TARGET_DEST_NEARBY_ENTRY (46) whose implicit-target conditions name the creature a
        # cast condition requires within 10 yd (CONDITION_NEAR_CREATURE): the object beside it - at the caster's spot here
        # (Place Draenei Banner 30988 at Lord Xiz's corpse).
        # 4.1657 an unscripted SCRIPT_EFFECT (77) at TARGET_UNIT_NEARBY_ENTRY that may take a corpse (SPELL_ATTR2_CAN_TARGET_DEAD)
        # under ElseGroups of one NEAR_CREATURE (29, dead) each - the entries its implicit-target conditions name - and at most
        # one negated NEAR_GAMEOBJECT alike in every group: the cast needs such a corpse that near, which then is the nearby target
        # (the spell's range is wider); the effect itself does nothing, a SUMMON_OBJECT_WILD at TARGET_DEST_NEARBY_ENTRY beside it
        # places its object at that corpse (at the caster's spot here), the event to the caster is the use's work - the Warmaul
        # Ogre / Kil'sorrow Banners 32307 / 32314 (Ruthless Cunning, Returning the Favor).
        corpse_near, corpse_hits = None, [k for k in effects if row[71 + k] == 77 and (row[86 + k], row[89 + k]) == (38, 0)]
        if corpse_hits and row[6] & 0x1 and spell not in factions.scripted_spells and spell not in hit_spells and target_conditions.get(spell) and \
                all(c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 3 and c['conditionvalue2'] and not c['negativecondition'] and
                    not c['conditionvalue3'] and not c['conditiontarget'] for c in target_conditions[spell]):
            named = {c['conditionvalue2'] for c in target_conditions[spell]}
            covered = 0
            for c in target_conditions[spell]:
                covered |= c['sourcegroup']
            groups = defaultdict(list)
            for c in cast_conditions.get(spell, ()):
                groups[c['elsegroup']].append(c)
            shapes = []
            for g in groups.values():
                near = [c for c in g if c['conditiontypeorreference'] == 29]
                rest = [c for c in g if c['conditiontypeorreference'] != 29]
                if len(near) != 1 or near[0]['negativecondition'] or near[0]['conditiontarget'] or near[0]['conditionvalue3'] != 1 or \
                        not 0 < near[0]['conditionvalue2'] <= 10 or near[0]['conditionvalue1'] not in named or len(rest) > 1 or \
                        any(c['conditiontypeorreference'] != 30 or not c['negativecondition'] or c['conditiontarget'] or
                            not 0 < c['conditionvalue2'] <= 200 for c in rest):
                    shapes = []
                    break
                shapes.append((near[0]['conditionvalue1'], near[0]['conditionvalue2'], tuple((c['conditionvalue1'], c['conditionvalue2']) for c in rest)))
            corpse_objects = [k for k in effects if row[71 + k] == 76 and (row[86 + k], row[89 + k]) == (46, 0)]
            if shapes and len({x[1:] for x in shapes}) == 1 and all(covered & (1 << k) for k in corpse_hits + corpse_objects) and \
                    {row[71 + k] for k in effects} <= {76, 77, 61}:
                corpse_near = {'entries': sorted({x[0] for x in shapes}), 'distance': shapes[0][1], 'objects': corpse_objects}
        if corpse_near is None:
            corpse_hits = []
        def entry_dest(k):
            near = [c for c in cast_conditions.get(spell, ()) if c['conditiontypeorreference'] == 29 and not c['negativecondition'] and
                    0 < c['conditionvalue2'] <= 10]
            named = [c for c in target_conditions.get(spell, ()) if c['sourcegroup'] & (1 << k) and c['conditiontypeorreference'] == 31]
            return row[71 + k] == 76 and (row[86 + k], row[89 + k]) == (46, 0) and len(near) == 1 and len(named) == 1 and \
                named[0]['conditionvalue1'] == 3 and named[0]['conditionvalue2'] == near[0]['conditionvalue1'] and \
                all(c['conditiontypeorreference'] in (31, 36) for c in target_conditions.get(spell, ()))
        # 4.1686 or a SUMMON_OBJECT_WILD at TARGET_DEST_NEARBY_ENTRY with no implicit-target conditions at all, cast at a spell
        # focus: Spell::SelectImplicitNearbyTargets takes the focus object's spot as the destination (TARGET_CHECK_ENTRY without
        # a condition list) - the object at the caster's spot here, which stands at the focus (the Challenge from the Horde's
        # 39010 flag at the Throne of Kil'jaeden, beside its event 14379 that summons the Hand of Kargath).
        # 4.1686 or a TRANS_DOOR / SUMMON_OBJECT_WILD at TARGET_UNIT_TARGET_ANY -> TARGET_DEST_NEARBY_ENTRY beside an aimed credit
        # (any_target) whose implicit-target conditions only repeat the cast conditions' aimed entry (CONDITION_OBJECT_ENTRY_GUID,
        # CONDITION_ALIVE negated or not): the destination is the aimed creature itself - the object at the caster's spot here
        # (the Miner's Lantern 48974's lantern 182071 at a dead Undead Miner, Rekindling an Old Flame's credit 27561).
        aimed_entries = {(c['conditiontypeorreference'], c['conditionvalue1'], c['conditionvalue2'], c['negativecondition'])
                         for c in cast_conditions.get(spell, ()) if c['conditiontarget'] == 1 and not c['elsegroup']}
        def aimed_dest(k):
            conds = [c for c in target_conditions.get(spell, ()) if c['sourcegroup'] & (1 << k)]
            return row[71 + k] in (50, 76) and (row[86 + k], row[89 + k]) == (25, 46) and any_target and conds and \
                len(conds) == len(target_conditions.get(spell, ())) and any(c['conditiontypeorreference'] == 31 for c in conds) and \
                all(c['conditiontypeorreference'] in (31, 36) and not c['conditiontarget'] and not c['elsegroup'] and
                    (c['conditiontypeorreference'], c['conditionvalue1'], c['conditionvalue2'], c['negativecondition']) in aimed_entries for c in conds)
        objects = [k for k in effects if row[71 + k] in (76, 50) and row[110 + k] > 0 and
                   ((row[86 + k], row[89 + k]) in OBJECT_DESTS or (row[71 + k] == 50 and (row[86 + k], row[89 + k]) == (0, 0)) or entry_dest(k) or
                    (corpse_near and k in corpse_near['objects']) or aimed_dest(k) or
                    (row[71 + k] == 76 and (row[86 + k], row[89 + k]) == (46, 0) and row[18] and not target_conditions.get(spell) and sends))]
        # 4.1172 a DUMMY at TARGET_UNIT_NEARBY_ENTRY: the creatures its implicit-target conditions name, one of them spawned
        # (Spell::SelectImplicitNearbyTargets fails the cast without one).
        # 4.1414 or a SEND_EVENT there nothing handles (no event_scripts row, no GO_EVENT_INFORM): the hit alone, which the
        # creature's SPELLHIT hears (the Fel Bomb 37055 at the Legion Hold glyph).
        nearby = [k for k in effects if (row[71 + k] == 3 or (row[71 + k] == 61 and row[110 + k] not in handled_events and row[110 + k] not in events))
                  and (row[86 + k], row[89 + k]) == (38, 0)]
        # 4.1786 a DUMMY there without any implicit-target condition of the spell, beside a summon, the spell unscripted and
        # unheard: Spell::SelectImplicitNearbyTargets takes the nearest unit (no conditions, the emergency case finds no object
        # or destination to fall back to) and Spell::EffectDummy has nothing for it - nothing kept (the Totemic Beacon 47129,
        # whose work is its triggered Summon Totemic Beacon). A SPELLHIT row of any spell (param 0) on that unit is not kept.
        inert_nearby = [k for k in nearby if row[71 + k] == 3 and not target_conditions.get(spell) and spell not in factions.scripted_spells and
                        spell not in hit_spells and not factions.spell_script_rows.get(spell) and
                        any(row[71 + m] == 28 for m in effects if m != k)]
        nearby = [k for k in nearby if k not in inert_nearby]
        # 4.1437 an ACTIVATE_OBJECT (86) / DUMMY at TARGET_GAMEOBJECT_NEARBY_ENTRY (40) whose implicit-target conditions name
        # only the spell focus objects the cast needs (RequiresSpellFocus): the focus check covers the target; its hit only
        # makes the object's SmartGameObjectAI deactivate it (SET_LOOT_STATE), not kept - the Horn of Fecundity 53020 at
        # the Soaked Fertile Dirt (Song of Fecundity).
        focus_hits = [k for k in effects if row[71 + k] in (3, 86) and (row[86 + k], row[89 + k]) == (40, 0) and row[18] and
                      target_conditions.get(spell) and spell not in factions.scripted_spells and
                      all(c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 5 and not c['negativecondition'] and
                          templates.get(c['conditionvalue2'], {}).get('type') == 8 and templates[c['conditionvalue2']]['data0'] == row[18]
                          for c in target_conditions[spell])]
        # 4.1572 or an ACTIVATE_OBJECT at TARGET_GAMEOBJECT_NEARBY_ENTRY with no implicit-target conditions at all, cast at a spell
        # focus: Spell::SelectImplicitNearbyTargets takes the focus object itself (RequiresSpellFocus, focusObject) - its custom
        # animation, nothing kept. The warlocks' binding items (Pure Hearts 9223, Dogran's Pendant 9224, Heartswood Core 8674,
        # the Moldy Tome 8712: the SEND_EVENT beside it summons the demon of The Binding at the circle).
        focus_hits += [k for k in effects if row[71 + k] == 86 and (row[86 + k], row[89 + k]) == (40, 0) and row[18] and
                       not target_conditions.get(spell) and spell not in factions.scripted_spells and k not in focus_hits]
        # 4.1912 or a DUMMY at TARGET_UNIT_NEARBY_ENTRY (38) whose implicit-target conditions name only game objects - the
        # spell focus objects the cast needs: SearchNearbyTarget looks for a unit, none matches, and
        # Spell::SelectImplicitNearbyTargets returns without a target (no failure at the pin) - the cast needs its focus and
        # does nothing else (Throw Booze 42391 at the Burning Troll Hut 186323, itself the focus 1462).
        focus_hits += [k for k in nearby if row[71 + k] == 3 and row[18] and target_conditions.get(spell) and
                       spell not in factions.scripted_spells and spell not in hit_spells and not factions.spell_script_rows.get(spell) and
                       all(c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 5 and not c['negativecondition'] and
                           templates.get(c['conditionvalue2'], {}).get('type') == 8 and templates[c['conditionvalue2']]['data0'] == row[18]
                           for c in target_conditions[spell]) and k not in focus_hits]
        focus_nearby = [k for k in nearby if k in focus_hits]
        nearby = [k for k in nearby if k not in focus_hits]
        # entry: the event starts once the cast finds that creature within the spell's range (Spell::SelectImplicitNearbyTargets
        # fails it otherwise) - the creature's spawns are the use's places; a TRIGGER_SPELL of an unscripted, unheard self aura
        # dummy beside it is nothing kept (Imperean's Primal 45594 at Snarlfang's Totem: Vision of Air's event 16716).
        send_places = []
        if len(sends) == 1 and (row[86 + sends[0]], row[89 + sends[0]]) == (38, 0) and spell not in factions.scripted_spells:
            conds = target_conditions.get(spell, ())
            if len(conds) == 1 and conds[0]['conditiontypeorreference'] == 31 and conds[0]['conditionvalue1'] == 3 and \
                    not conds[0]['negativecondition'] and not conds[0]['conditionvalue3']:
                rng = ranges.get(row[46])
                reach = round(min(max(max(_float(rng[3]), _float(rng[4])) if rng else 5.0, 1.0), 100.0), 2)
                send_places = [{'mapId': c['map'], 'x': round(c['position_x'], 3), 'y': round(c['position_y'], 3), 'z': round(c['position_z'], 3),
                                'radius': reach, **phase_of_place(c['phasemask'])} for c in tables.get('creature', ())
                               if c['id1'] == conds[0]['conditionvalue2'] and
                               c['spawnmask'] & 1 and c['phasemask'] and c['map'] in maps]  # 4.1451 any phase (4.1462 its phaseMask)
                if not send_places or len(send_places) > MAX_FOCUS_OBJECTS:
                    return None
        if send_places:
            def inert_self_trigger(k):
                trow = factions.spells.get(row[116 + k])
                return row[71 + k] == 64 and (row[86 + k], row[89 + k]) in ((1, 0), (0, 0)) and trow is not None and \
                    row[116 + k] not in factions.scripted_spells and row[116 + k] not in hit_spells and \
                    all((trow[71 + j] == 6 and trow[95 + j] == 4 and (trow[86 + j], trow[89 + j]) == (1, 0)) for j in range(3) if trow[71 + j])
            visual_triggers = [k for k in effects if k not in sends and inert_self_trigger(k)]
            focus_hits = focus_hits + visual_triggers
        hit_entries = []
        if nearby:
            rules = target_rules([r for r in target_conditions.get(spell, ()) if r['sourcegroup'] & sum(1 << j for j in nearby)])
            if not rules or any(r['aura'] or not r['entry'] or 'alive' in r for r in rules) or not {r['entry'] for r in rules} & (spawned_creatures | item_summoned):
                return None
            hit_entries = sorted({r['entry'] for r in rules})
        elif target_conditions.get(spell) and not any(entry_dest(k) or aimed_dest(k) for k in objects) and not focus_hits and not send_places and not corpse_near:  # 4.1686
            return None
        # 4.1175 SUMMON (28) of a wild summon (SummonProperties category 0, type 0, not personal) at a caster destination.
        # 4.1206 an ally guardian (category 1, type 2) of an escort port alike: the port's escort path leads it from
        # its owner (the summoner), so the guardian's follow never shows.
        summons = [k for k in effects if row[71 + k] == 28 and row[110 + k] > 0 and
                   ((row[86 + k], row[89 + k]) in OBJECT_DESTS or ((row[86 + k], row[89 + k]) in TARGET_SUMMON_DESTS or (spell in SCRIPTED_ITEM_TARGETS and (row[86 + k], row[89 + k]) == (6, 46)))) and
                   summon_props.get(row[113 + k]) is not None and
                   (not summon_props[row[113 + k]][5] & 0x10 or (row[110 + k] in questgivers and summon_props[row[113 + k]][3] == 0) or
                    (summon_props[row[113 + k]][1] == 4 and row[110 + k] in SUMMONED_VEHICLES)) and
                   ((summon_props[row[113 + k]][1] == 0 and summon_props[row[113 + k]][3] == 0) or
                    # 4.1226 SUMMON_CATEGORY_VEHICLE of a vehicle vehicles.idx boards by its summoning (patch_vehicle_catalog.py).
                    (summon_props[row[113 + k]][1] == 4 and row[110 + k] in SUMMONED_VEHICLES) or
                    (summon_props[row[113 + k]][1:4:2] == (1, 2) and row[110 + k] in escort_ports) or
                    # 4.1413 or of an installed SmartAI owner that walks its own waypoint path (smart_path_guardians).
                    (summon_props[row[113 + k]][1:4:2] == (1, 2) and row[110 + k] in smart_path_guardians) or
                    # 4.1386 an ally summon (SUMMON_CATEGORY_ALLY) of a follower port: Jenny's Whistle 46338.
                    (summon_props[row[113 + k]][1] == 1 and row[110 + k] in follower_ports) or
                    # 4.1629 or of a creature port whose own script is the use's whole work (ALLY_SUMMON_PORTS): the
                    # Wintergarde Mine Bomb 48741 -> 27435 (its port credits its owner, spell_q12277_wintergarde_mine_explosion).
                    (summon_props[row[113 + k]][1] == 1 and row[110 + k] in ALLY_SUMMON_PORTS) or
                    # 4.1774 or a minipet ally summon of a crediting SmartAI owner (MINIPET_SMART_SUMMONS): a companion.
                    (summon_props[row[113 + k]][1] == 1 and summon_props[row[113 + k]][3] == 5 and row[110 + k] in MINIPET_SMART_SUMMONS) or
                    # 4.1786 or an ally summon of no type (SUMMON_TYPE_NONE, no 0x200 guardian flag) of an installed SmartAI owner:
                    # Spell::EffectSummonType's default case, a plain TempSummon whose own script is the use's work (the Totemic
                    # Beacon 26534, which summons the Earthen Ring Guide). NOT KEPT: its owner and the summoner's faction.
                    (summon_props[row[113 + k]][1] == 1 and summon_props[row[113 + k]][3] == 0 and not summon_props[row[113 + k]][5] & 0x200 and
                     row[110 + k] in smart_owners and row[110 + k] not in questgivers) or
                    (row[110 + k] in questgivers and companion_props(row[113 + k])) or
                    # 4.1219 a plain TempSummon (SUMMON_TYPE_NONE) of a questgiver, personal or not (Brann's image).
                    (row[110 + k] in questgivers and summon_props[row[113 + k]][3] == 0 and
                     not summon_props[row[113 + k]][5] & ~0x50))]
        # 4.1216 a minipet or an ally guardian that gives or takes quests (Goregek, the Venomhide Hatchling, the
        # Westguard Sergeant): it follows its owner as a companion does (Spell::EffectSummonType's MINIPET case).
        companion = bool(summons) and row[110 + summons[0]] in questgivers and companion_props(row[113 + summons[0]]) and \
            not (summon_props[row[113 + summons[0]]][1:4:2] == (1, 2) and row[110 + summons[0]] in escort_ports)
        companion = companion or (bool(summons) and row[110 + summons[0]] in MINIPET_SMART_SUMMONS and companion_props(row[113 + summons[0]]))  # 4.1774
        # 4.1184 an ACTIVATE_OBJECT (86) beside the placed object: the objects' custom animation, nothing kept.
        dummies = [k for k in effects if (row[71 + k] == 3 and k not in nearby and spell not in hit_spells) or row[71 + k] == 86] if objects else []
        # 4.1187 a DUMMY at the caster beside the spell's other effects: no script hears it (the caster a player), nothing kept.
        # 4.1196 an APPLY_AURA of SPELL_AURA_DUMMY (4) at the caster alike.
        dummies += [k for k in effects if (row[71 + k] == 3 or (row[71 + k] == 6 and row[95 + k] == 4)) and k not in nearby and
                    k not in dummies and (row[86 + k], row[89 + k]) in ((1, 0), (0, 0)) and spell not in hit_spells and len(effects) > 1]
        dummies += [k for k in inert_nearby if k not in dummies]  # 4.1786
        # 4.1686 a MOD_STUN (12) / MOD_ROOT (26) / MOD_PACIFY (25) aura on the caster beside a SEND_EVENT at the caster: the user
        # holds still while the event's script runs (the Sandfern Disguise's 51319 while event 18503 brings the Bushwhacker after
        # 12 s) - the hold is not kept, the event is the use's work.
        dummies += [k for k in effects if row[71 + k] == 6 and row[95 + k] in (12, 25, 26) and (row[86 + k], row[89 + k]) == (1, 0) and
                    k not in dummies and sends and spell not in factions.scripted_spells and spell not in hit_spells]
        # 4.1383 a TRIGGER_SPELL at TARGET_DEST_DEST beside the summon whose triggered spell only places a GENERIC (5)
        # object there (TRANS_DOOR / SUMMON_OBJECT_WILD, no script): the Tether to the Plane of Water's Water Rift
        # 50893 under the Watery Lord - a display the realm does not place.
        def visual_trigger(k):
            if row[71 + k] != 64 or (row[86 + k], row[89 + k]) != (87, 0) or not summons:
                return False
            trow = factions.spells.get(row[116 + k])
            if trow is None or row[116 + k] in factions.scripted_spells:
                return False
            t_effects = [j for j in range(3) if trow[71 + j]]
            return len(t_effects) == 1 and trow[71 + t_effects[0]] in (50, 76) and (trow[86 + t_effects[0]], trow[89 + t_effects[0]]) == (87, 0) and \
                templates.get(trow[110 + t_effects[0]], {}).get('type') == 5 and not templates[trow[110 + t_effects[0]]].get('scriptname') and \
                not templates[trow[110 + t_effects[0]]].get('ainame')
        visuals = [k for k in effects if k not in summons and visual_trigger(k)]
        # 4.1451 a TRIGGER_SPELL / TRIGGER_MISSILE at the caster of a phase aura (player_phase_aura): the user's phase
        # (the Lorehammer's 56900 beside its summon) - userAura.
        phase_triggers = [k for k in effects if row[71 + k] in (32, 64) and (row[86 + k], row[89 + k]) in ((1, 0), (0, 0)) and
                          row[116 + k] not in factions.scripted_spells and player_phase_aura(factions.spells.get(row[116 + k]), durations) and
                          k not in visuals]
        # 4.1576 a TRIGGER_SPELL at the caster beside the summon whose triggered spell (spell_dbc's serverside rows too:
        # with_serverside) is one more SUMMON of the same creature, SummonProperties and destination, itself at most
        # triggering the next alike: each link summons one more (Spell::EffectTriggerSpell casts it triggered) - the Temporal
        # Displacer 16613 -> Temporal Parasite Summon #2 16630 -> #3 16631, three Temporal Parasites per use (A Matter of Time).
        chain_triggers, chain_extra = [], 0
        if len(summons) == 1:
            sj = summons[0]
            all_spells = with_serverside(factions.spells)
            for k in effects:
                if row[71 + k] != 64 or (row[86 + k], row[89 + k]) not in ((1, 0), (0, 0)) or k in visuals or k in phase_triggers:
                    continue
                nxt, seen, links = row[116 + k], set(), 0
                while nxt:
                    trow = all_spells.get(nxt)
                    if trow is None or nxt in factions.scripted_spells or nxt in seen or links >= 7:
                        links = 0
                        break
                    seen.add(nxt)
                    t_effects = [j for j in range(3) if trow[71 + j]]
                    t_summons = [j for j in t_effects if trow[71 + j] == 28 and trow[110 + j] == row[110 + sj] and
                                 trow[113 + j] == row[113 + sj] and (trow[86 + j], trow[89 + j]) == (row[86 + sj], row[89 + sj])]
                    t_next = [j for j in t_effects if trow[71 + j] == 64 and (trow[86 + j], trow[89 + j]) in ((1, 0), (0, 0))]
                    if len(t_summons) != 1 or len(t_next) > 1 or len(t_summons) + len(t_next) != len(t_effects):
                        links = 0
                        break
                    links += 1
                    nxt = trow[116 + t_next[0]] if t_next else 0
                if links:
                    chain_triggers.append(k)
                    chain_extra += links
        if not effects or len(sends) > 1 or len(objects) > 1 or len(summons) > 1 or len(phase_triggers) > 1 or len(chain_triggers) > 1 or \
                len(sends) + len(completes) + len(objects) + len(dummies) + len(nearby) + len(summons) + len(inert_sends) + \
                len(kill_credits) + len(any_target) + len(visuals) + len(teleports) + len(focus_hits) + len(phase_triggers) + len(chain_triggers) + \
                len(corpse_hits) != len(effects) or (inert_sends and not (len(effects) > len(inert_sends))) or \
                len(teleports) > 1:
            return None
        if sends or completes:
            k = sends[0] if sends else completes[0]
            target = (row[86 + k], row[89 + k]) if not send_places else (0, 0)  # 4.1437 the nearby creature's event
            # 4.1685 or a SEND_EVENT at TARGET_DEST_DB (17): Spell::EffectSendEvent starts the event with the caster as its
            # source and no target object (a destination is no unit), the same as at the caster - the Blessed Banner of the
            # Crusade's Plant Blessed Banner (58013 -> event 20082, the banner's summon at its own spot).
            # 4.1980 or a SEND_EVENT at TARGET_UNIT_NEARBY_ENTRY (38) with no implicit-target conditions and no spell focus:
            # Spell::SelectImplicitNearbyTargets' emergency case has nothing for a unit, so SearchNearbyTarget takes the nearest
            # unit CheckTarget passes within the range - the caster itself at distance 0 (WorldObjectSpellNearbyTargetCheck,
            # Spell.cpp:1139-1177 / 9161-9170 excludes nothing) - and EffectSendEvent starts the event at it, as at the caster:
            # the Elemental Displacer's Disrupt Summoning Ritual 37285 (event 13980, the Infernal Oversoul of 10585 / 10602).
            if target == (38, 0) and sends and not completes and not row[18] and not target_conditions.get(spell):
                target = (1, 0)
            if target not in ((1, 0), (0, 0), (18, 0)) and not (target == (17, 0) and sends and not completes):
                return None
        else:
            target = (0, 0)
        # 4.1192 the cast conditions, each negated on the caster: NEAR_GAMEOBJECT (30) beside a placed object,
        # NEAR_CREATURE (29; 4.1182), QUEST_COMPLETE (28: the quest not yet complete).
        kinds = [c['conditiontypeorreference'] for c in cast_conditions.get(spell, ())]
        # 4.1307 or one NEAR_CREATURE (29) not negated: a creature of the entry within the distance (dead for value3 1).
        near_present = [c for c in cast_conditions.get(spell, ()) if c['conditiontypeorreference'] == 29 and not c['negativecondition']]
        if corpse_near:  # 4.1657 the corpse's ElseGroups are the record's nearCreature (+ nearCreatureAlts)
            near_present = []
        if near_present and (len(near_present) > 1 or kinds.count(29) > 1 or near_present[0]['conditiontarget'] or near_present[0]['elsegroup'] or
                             not near_present[0]['conditionvalue1'] or not 0 < near_present[0]['conditionvalue2'] <= 200 or
                             near_present[0]['conditionvalue3'] > 1):
            return None
        # 4.1344 a CONDITION_ACTIVE_EVENT (12) cast condition: the use only while that world event runs (the Orphan Whistles).
        active_event = [c for c in cast_conditions.get(spell, ()) if c['conditiontypeorreference'] == 12 and not c['negativecondition']
                        and not c['conditiontarget'] and not c['elsegroup'] and 0 < c['conditionvalue1'] <= 65535]
        if len(active_event) > 1:
            return None
        # 4.1407 an any-target use's CONDITION_OBJECT_ENTRY_GUID (a creature) and negated CONDITION_ALIVE on the target: that
        # entry, dead (Druid of the Claw's Rageclaw).
        target_entry_conds = [c for c in cast_conditions.get(spell, ()) if any_target and c['conditiontarget'] == 1 and not c['elsegroup'] and
                              ((c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 3 and c['conditionvalue2'] and
                                not c['negativecondition'] and not c['conditionvalue3']) or
                               (c['conditiontypeorreference'] == 36 and c['negativecondition']))]
        # 4.1419 the ElseGroups of a target entry alone (each group one CONDITION_OBJECT_ENTRY_GUID): up to two further entries.
        grouped = defaultdict(list)
        for c in cast_conditions.get(spell, ()):
            grouped[c['elsegroup']].append(c)
        alt_entry_conds = []
        if any_target and len(grouped) in (2, 3) and all(len(v) == 1 and v[0]['conditiontarget'] == 1 and v[0]['conditiontypeorreference'] == 31 and
                                                          v[0]['conditionvalue1'] == 3 and v[0]['conditionvalue2'] and not v[0]['negativecondition'] and
                                                          not v[0]['conditionvalue3'] for v in grouped.values()) and 0 in grouped:
            alt_entry_conds = [grouped[g][0] for g in sorted(grouped) if g]
        # 4.1751 several negated NEAR_CREATURE (29) on the caster at one distance, each its own condition (all must hold): the
        # record's notNearCreature plus notNearCreatureMore - the Shake-n-Quake 5000's Deploy (46017) and the Bottle of
        # Earth's Crystallize (45942): no Lord Kryxix, Alluvius or Shake-n-Quake within 70 yd; Grimkor's Horn (60036): no
        # Grimkor nor his hound within 70 yd.
        near_absent = [c for c in cast_conditions.get(spell, ()) if c['conditiontypeorreference'] == 29 and c['negativecondition']]
        absent_many = len(near_absent) > 1 and len(near_absent) <= 4 and \
            all(not c['conditiontarget'] and not c['elsegroup'] and c['conditionvalue1'] and not c['conditionvalue3'] and
                c['conditionvalue2'] == near_absent[0]['conditionvalue2'] and 0 < c['conditionvalue2'] <= 200 for c in near_absent)
        # P15 or one CONDITION_NEAR_GAMEOBJECT (30) not negated: ConditionMgr's FindNearestGameObject(entry, range) takes the object's
        # spawn whether or not it stands (onlySpawned false) - the use is possible only within the range of a spawn of that entry
        # (the Forged Illidari-Bane Blade's Quench 37984: the lava pool's chest 185032, 15 yd; the chest itself is spawned by the
        # event). The spawns are the record's focus places.
        # GERATEN: the focus check (a place and a radius) stands for FindNearestGameObject's 3D range test around the spawn; whether the
        # runtime measures the radius in 2D or 3D is not verified here (the pool and the chest's trigger creature are 14 yd apart in z).
        near_object_places = []
        near_object_pos = [c for c in cast_conditions.get(spell, ()) if c['conditiontypeorreference'] == 30 and not c['negativecondition']]
        if len(near_object_pos) == 1 and kinds.count(30) == 1 and not near_object_pos[0]['conditiontarget'] and \
                not near_object_pos[0]['elsegroup'] and 0 < near_object_pos[0]['conditionvalue2'] <= 200:
            near_object_places = [{'mapId': s['map'], 'x': round(s['position_x'], 3), 'y': round(s['position_y'], 3),
                                   'z': round(s['position_z'], 3), 'radius': float(near_object_pos[0]['conditionvalue2']),
                                   **phase_of_place(s['phasemask'])}
                                  for s in tables['gameobject'] if s['id'] == near_object_pos[0]['conditionvalue1'] and s['map'] not in instance_maps and
                                  s['spawnmask'] & 1 and s['phasemask']]
            if not 0 < len(near_object_places) <= MAX_FOCUS_OBJECTS:
                near_object_places = []
        for c in cast_conditions.get(spell, ()):
            kind = c['conditiontypeorreference']
            if c in near_present or c in active_event or c in target_entry_conds or c in alt_entry_conds or corpse_near or \
                    (absent_many and c in near_absent) or (near_object_places and c in near_object_pos):
                continue
            if not c['negativecondition'] or c['conditiontarget'] or c['elsegroup'] or kinds.count(kind) > 1 or \
                    kind not in (28, 29, 30) or (kind == 30 and not objects) or \
                    (kind in (29, 30) and not 0 < c['conditionvalue2'] <= 200) or (kind == 28 and not c['conditionvalue1']):
                return None
        near_object = [c for c in cast_conditions.get(spell, ()) if c['conditiontypeorreference'] == 30]
        near_creature = [c for c in cast_conditions.get(spell, ()) if c['conditiontypeorreference'] == 29 and c['negativecondition']]
        quest_open = [c for c in cast_conditions.get(spell, ()) if c['conditiontypeorreference'] == 28]
        # 4.1178 an AreaGroupId (column 224) is the runtime's check (record areaGroupId).
        # 4.1407 a Totem (50 / 51) that is an item whose own use casts the spell (the Flying Machine's 5638): always carried.
        # 4.1694 any other Totem item: Spell::CheckItems' SPELL_FAILED_TOTEMS - the user must carry it (it is not taken); the
        # record's totems, the runtime's check - Putting Olakin Back Together Again's 58856 (the Spool of Thread and the
        # Doctor's Cleaver beside Crusader Olakin's Remains).
        totems = [t for t in (row[50], row[51]) if t and spell not in totem_self.get(t, ()) and 0 < t < 0x80000000]
        if row[16] or row[222] or row[223]:
            return None
        # 4.1192 the reagents (Spell::CheckItems / TakeReagents) - a created item's are its useCreate record's.
        reagents = [] if creates else [(row[52 + j], row[60 + j]) for j in range(8) if 0 < row[52 + j] < 0x80000000 and 0 < row[60 + j] < 0x80000000]
        if any(n >= 256 for _, n in reagents):
            return None
        cast = casts.get(row[28])
        cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
        # a channel (SPELL_ATTR1_IS_CHANNELED / _SELF_CHANNELED) is not carried - 4.1182 but a summon's: its effects land as the
        # channel starts (Spell::handle_immediate), the channel itself only holds the caster.
        # 4.1732 and a SEND_EVENT's channel alike: Spell::handle_immediate runs EffectSendEvent as the channel starts (the
        # Glyphs of Calling's Draw Ancient Glyphs 24815 -> event 9208, Emissary Roman'khan's summon for The Calling 8315).
        # NOT KEPT: the channel that holds the caster afterwards.
        if cast_ms > 60000 or (row[5] & 0x44 and not summons and not any_target and not sends):  # 4.1334 an aimed credit's channel alike
            return None
        cooldown = max(row[29], row[30], item_cooldown)
        record = {'spellId': spell, 'targetSelf': target == (1, 0), 'castMs': cast_ms,
                  'consume': charges < 0, 'cooldownMs': min(cooldown, 86400000)}
        if sends:
            record['eventId'] = row[110 + sends[0]]
        if reagents:
            record['reagents'] = [{'itemId': r, 'count': n} for r, n in reagents]
        if totems:
            record['totems'] = totems  # 4.1694
        if near_creature:
            record['notNearCreature'] = near_creature[0]['conditionvalue1']
            record['notNearCreatureDistance'] = float(near_creature[0]['conditionvalue2'])
            if absent_many:  # 4.1751
                record['notNearCreatureMore'] = [c['conditionvalue1'] for c in near_absent[1:]]
        if spell in CHECK_CAST_NOT_NEAR:  # 4.1657
            if near_creature:
                return None
            record['notNearCreature'], record['notNearCreatureDistance'] = CHECK_CAST_NOT_NEAR[spell]
        if near_present:
            record['nearCreature'] = near_present[0]['conditionvalue1']
            record['nearCreatureDistance'] = float(near_present[0]['conditionvalue2'])
            if near_present[0]['conditionvalue3']:
                record['nearCreatureDead'] = True
        if quest_open:
            record['notQuestComplete'] = quest_open[0]['conditionvalue1']
        if corpse_near:  # 4.1657
            record.update({'nearCreature': corpse_near['entries'][0], 'nearCreatureDistance': float(corpse_near['distance']), 'nearCreatureDead': True})
            if corpse_near['entries'][1:]:
                record['nearCreatureAlts'] = corpse_near['entries'][1:8]
        if row[224]:
            record['areaGroupId'] = row[224]
        if active_event:
            record['activeEvent'] = active_event[0]['conditionvalue1']  # 4.1344
        if spell in SCRIPTED_ITEM_TARGETS:
            if not summons:
                return None
            entries, record['targetDead'] = SCRIPTED_ITEM_TARGETS[spell]
            entries = entries if isinstance(entries, tuple) else (entries,)
            record['targetEntry'] = entries[0]
            if len(entries) > 1:
                record['targetEntryAlt'] = entries[1]  # 4.1259
        if completes:
            record['questComplete'] = [row[110 + j] for j in completes]
        if phase_triggers:  # 4.1451
            record['userAura'] = row[116 + phase_triggers[0]]
        if invisibility:  # 4.1421
            record['userInvisibility'] = 32612
        if reputations:  # 4.1420
            record['reputation'] = {'faction': row[110 + reputations[0]],
                                    'amount': struct.unpack('<i', struct.pack('<I', row[80 + reputations[0]]))[0] + row[74 + reputations[0]]}
        if teleports:  # 4.1395
            dest = teleport_rules[(spell, teleports[0])]
            record['teleport'] = {'mapId': dest[0], 'x': round(dest[1], 3), 'y': round(dest[2], 3), 'z': round(dest[3], 3), 'orientation': round(dest[4], 3)}
        if kill_credits:
            record['credits'] = [row[110 + j] for j in kill_credits]
        if any_target:
            if summons:
                return None
            rng = ranges.get(row[46])
            record['targetAny'] = True  # 4.1334
            if any_target_heard:
                record['targetHit'] = True  # 4.1444
            for c in target_entry_conds:  # 4.1407
                if c['conditiontypeorreference'] == 31:
                    record['targetEntry'] = c['conditionvalue2']
                else:
                    record['targetDead'] = True
            for name, c in zip(('targetEntryAlt', 'targetEntryAlt2'), alt_entry_conds):  # 4.1419
                record[name] = c['conditionvalue2']
            record['castRange'] = round(min(max(max(_float(rng[3]), _float(rng[4])) if rng else 5.0, 1.0), 100.0), 2)
        if summons:
            j = summons[0]
            duration = durations.get(row[40])
            duration_ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
            # 4.1182 a duration of -1 (SpellDuration 21): the summon stays until it dies (no timer).
            if row[40] and duration_ms == 0:
                return None
            duration_ms = max(0, duration_ms)
            base, dice = struct.unpack('<i', struct.pack('<I', row[80 + j]))[0], row[74 + j]
            count = 1
            if row[113 + j] in SUMMON_COUNT_PROPERTIES:
                count = max(1, base + max(1, dice)) if dice <= 1 else base + dice
            count += chain_extra  # 4.1576 the chained summons
            if not 1 <= count <= 8:
                return None
            radius = radii.get(row[92 + j])
            at_target = (row[86 + j], row[89 + j]) in TARGET_SUMMON_DESTS or (spell in SCRIPTED_ITEM_TARGETS and (row[86 + j], row[89 + j]) == (6, 46))  # 4.1259
            if at_target:
                rng = ranges.get(row[46])
                record['castRange'] = round(min(max(max(_float(rng[3]), _float(rng[4])) if rng else 5.0, 1.0), 100.0), 2)
            record.update({'creatureEntry': row[110 + j], 'creatureDest': 4 if at_target else OBJECT_DESTS[(row[86 + j], row[89 + j])],
                           'creatureDurationMs': min(max(0, duration_ms), 86400000), 'creatureCount': count,
                           'creatureRadius': round(min(max(_float(radius[1]), 0.0), 50.0), 2) if radius else 0.0})
            if companion:
                record['creatureCompanion'] = True
            if summon_props[row[113 + j]][1] == 4:
                record['creatureVehicle'] = True  # 4.1226 the user rides it
            if spell in SUMMON_DEST_OFFSETS:
                record['creatureOffset'] = list(SUMMON_DEST_OFFSETS[spell])
        if hit_entries:
            rng = ranges.get(row[46])
            record['hitEntries'] = hit_entries[:8]
            record['hitRange'] = round(min(max(max(_float(rng[3]), _float(rng[4])) if rng else 5.0, 1.0), 100.0), 2)
        if objects:
            j = objects[0]
            duration = durations.get(row[40])
            duration_ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
            radius = radii.get(row[92 + j])
            record.update({'objectEntry': row[110 + j], 'objectDest': OBJECT_DESTS.get((row[86 + j], row[89 + j]), 0),
                           'objectDurationMs': min(max(0, duration_ms), 86400000),
                           'objectRadius': round(min(max(_float(radius[1]), 0.0), 50.0), 2) if radius else 0.0})
            if near_object:
                record['notNearObject'] = near_object[0]['conditionvalue1']
                record['notNearDistance'] = float(near_object[0]['conditionvalue2'])
        if row[18]:
            places = focus_spawns.get(row[18], [])
            if not places or len(places) > MAX_FOCUS_OBJECTS:
                return None
            record['focus'] = places
        if send_places and not row[18]:
            record['focus'] = send_places  # 4.1437 (a spell focus of its own stays the use's place)
        elif near_object_places and not row[18]:
            record['focus'] = near_object_places  # P15 the near-object cast condition's spawns
        if not any(k in record for k in ('eventId', 'questComplete', 'objectEntry', 'hitEntries', 'creatureEntry', 'credits', 'userAura')) and \
                not (row[18] and effects and set(effects) <= set(focus_hits) and focus_nearby):  # 4.1451
            return None  # 4.1190 nothing the use does (4.1912 but a focus-only DUMMY at 38: the cast at its focus is the use)
        return record

    def possess_record(spell, charges, item_cooldown):
        """4.1428 the use record of a puppet summon the user possesses (POSSESS_SPELL_FIXES, POSSESS_FORCE_CASTS): the one
        SUMMON (28) of a SUMMON_CATEGORY_PUPPET property beside PHASE (261) / SCREEN_EFFECT (260) auras at the caster (the
        phase is the possession's), at the caster's summon spot, front or its spell_target_position; creaturePossess."""
        cast_spell = POSSESS_FORCE_CASTS.get(spell, spell)
        row = factions.spells.get(cast_spell)
        outer = factions.spells.get(spell)
        if row is None or outer is None or cast_conditions.get(spell) or (cast_spell != spell and (
                [(outer[71 + k], outer[86 + k], outer[116 + k]) for k in range(3) if outer[71 + k]] != [(140, 25, cast_spell)])):
            return None
        fix = POSSESS_SPELL_FIXES.get(cast_spell, {})
        effects = [k for k in range(3) if row[71 + k] and k not in fix.get('drop', ())]
        summons = [k for k in effects if row[71 + k] == 28 and row[110 + k] > 0]
        if len(summons) != 1 or cast_spell in factions.scripted_spells:
            return None
        k = summons[0]
        props = summon_props.get(fix.get('props', row[113 + k]))
        if props is None or (props[1] != 3 and not fix.get('puppet')):
            return None
        phase = 0
        for j in effects:
            if j == k:
                continue
            if row[71 + j] != 6 or (row[86 + j], row[89 + j]) != (1, 0) or row[95 + j] not in (260, 261):
                return None
            if row[95 + j] == 261:
                phase |= row[110 + j]
        target = fix.get('target', (row[86 + k], row[89 + k]))
        record = {}
        from generate_npc_spell_profiles import load_spell_rules
        if target == (17, 0):
            spot = load_spell_rules()['teleport'].get((cast_spell, k))
            if spot is None:
                return None
            record['creatureAt'] = [round(spot[1], 3), round(spot[2], 3), round(spot[3], 3)]
            dest = 0
        elif target == (1, 0):
            dest = 0
        elif target in OBJECT_DESTS:
            dest = OBJECT_DESTS[target]
        else:
            return None
        duration = durations.get(5 if cast_spell == 38544 else row[40])  # 38544: SpellInfoCorrections' DurationEntry 5 (300 s)
        duration_ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
        if row[40] and duration_ms == 0:
            return None
        duration_ms = min(max(0, duration_ms), 3600000)
        cast = casts.get(outer[28])
        cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
        reagents = [(outer[52 + j], outer[60 + j]) for j in range(8) if 0 < outer[52 + j] < 0x80000000 and 0 < outer[60 + j] < 0x80000000]
        if cast_ms > 60000 or outer[16] or outer[50] or outer[51] or outer[222] or outer[223] or any(n >= 256 for _, n in reagents):
            return None
        record.update({'spellId': spell, 'targetSelf': True, 'castMs': cast_ms, 'consume': charges < 0,
                       'cooldownMs': min(max(outer[29], outer[30], item_cooldown), 86400000),
                       'creatureEntry': row[110 + k], 'creatureDest': dest, 'creatureDurationMs': duration_ms, 'creatureCount': 1,
                       'creatureRadius': 0.0, 'creaturePossess': True, 'creaturePossessMs': duration_ms})
        if phase:
            record['creaturePossessPhase'] = phase
        if reagents:
            record['reagents'] = [{'itemId': r, 'count': n} for r, n in reagents]  # Spell::TakeReagents (That's Abominable's guts)
        if outer[224]:
            record['areaGroupId'] = outer[224]
        if outer[18]:
            places = focus_spawns.get(outer[18], [])
            if not places or len(places) > MAX_FOCUS_OBJECTS:
                return None
            record['focus'] = places
        return record

    def race_tribute(spell, charges, item_cooldown):
        """4.1434 a SCRIPT_EFFECT at the caster whose spell_scripts rows only cast (SCRIPT_COMMAND_CAST_SPELL 15, no delay)
        spells each gated by one CONDITION_RACE (17 / 16) - SUMMON_OBJECT_WILD at the caster and QUEST_COMPLETE of one
        quest: whichever race fits completes it (Honoring a Hero's Uther's / Grom's Tribute 24194 / 24195 at the tomb's
        spell focus). The tribute object (548 s) is presentation, not placed here."""
        row = factions.spells.get(spell)
        rows = factions.spell_script_rows.get(spell, ())
        if row is None or spell in factions.named_spells or cast_conditions.get(spell) or target_conditions.get(spell) or \
                [(row[71 + k], row[86 + k], row[89 + k]) for k in range(3) if row[71 + k]] != [(77, 1, 0)] or not rows or \
                any(r['command'] != 15 or r['delay'] or r['effindex'] for r in rows):
            return None
        quests, races = set(), 0
        for r in rows:
            inner = factions.spells.get(r['datalong'])
            conds = cast_conditions.get(r['datalong'], ())
            if inner is None or r['datalong'] in factions.scripted_spells or len(conds) != 1 or \
                    conds[0]['conditiontypeorreference'] != 16 or conds[0]['negativecondition'] or conds[0]['conditiontarget']:
                return None
            effects = sorted((inner[71 + k], inner[86 + k], inner[89 + k]) for k in range(3) if inner[71 + k])
            done = [inner[110 + k] for k in range(3) if inner[71 + k] == 16]
            if effects != [(16, 1, 0), (76, 18, 0)] or len(done) != 1:
                return None
            quests.add(done[0])
            races |= conds[0]['conditionvalue1']
        if len(quests) != 1 or row[16] or row[50] or row[51] or row[222] or row[223] or row[5] & 0x44 or \
                any(0 < row[52 + j] < 0x80000000 for j in range(8)):
            return None
        cast = casts.get(row[28])
        cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
        record = {'spellId': spell, 'targetSelf': True, 'castMs': min(cast_ms, 60000), 'consume': charges < 0,
                  'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000), 'questComplete': sorted(quests)}
        if row[18]:
            places = focus_spawns.get(row[18], [])
            if not places or len(places) > MAX_FOCUS_OBJECTS:
                return None
            record['focus'] = places
        return record

    def phase_aura_use(spell, charges, item_cooldown):
        """4.1451 an item whose on-use spell is a phase aura (player_phase_aura) at its user (the Incense Burners' Spirit
        Vision 42786 / 43466 at Nifflevar): the user's aura (userAura), with the spell's cast time, focus and area group."""
        row = factions.spells.get(spell)
        phase = player_phase_aura(row, durations) if spell not in factions.scripted_spells else None
        if not phase or cast_conditions.get(spell) or target_conditions.get(spell) or row[16] or row[50] or row[51] or \
                row[222] or row[223] or row[5] & 0x44 or any(0 < row[52 + j] < 0x80000000 for j in range(8)):
            return None
        cast = casts.get(row[28])
        cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
        if cast_ms > 60000:
            return None
        record = {'spellId': spell, 'targetSelf': True, 'castMs': cast_ms, 'consume': charges < 0,
                  'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000), 'userAura': spell}
        if row[224]:
            record['areaGroupId'] = row[224]
        if row[18]:
            places = focus_spawns.get(row[18], [])
            if not places or len(places) > MAX_FOCUS_OBJECTS:
                return None
            record['focus'] = places
        return record

    def delayed_complete(spell, charges, item_cooldown):
        """4.1420 a self aura set (MOD_STUN 12, MOD_SCALE 61) with a PERIODIC_TRIGGER_SPELL whose one tick is its expiry's
        (duration = amplitude) and whose triggered spell is QUEST_COMPLETE at the caster beside SEND_EVENTs nothing handles:
        the quest's event that long after the use (creditDelayMs; the stun and the scale are not kept) - the Tuskarr
        Ritual Object's Evanor's Test 45995 -> 45997 at its spell focus."""
        row = factions.spells.get(spell)
        if row is None or spell in factions.scripted_spells or cast_conditions.get(spell):
            return None
        effects = [k for k in range(3) if row[71 + k]]
        ticks = [k for k in effects if row[95 + k] == 23]
        # 4.1421 or the channel's one aura at TARGET_UNIT_NEARBY_ENTRY, a placed creature its one implicit-target condition
        # names (a trigger the catalog does not place: its spawns within the spell's range are the use's places) - the Rod of
        # Purification's 38736 at the Terokkar Quest Target; the triggered spell's ACTIVATE_OBJECT and unscripted
        # SCRIPT_EFFECT at their nearby entries change nothing the realm keeps (the Darkstone's loot state).
        at_entry = None
        if len(effects) == 1 and len(ticks) == 1 and row[71 + effects[0]] == 6 and (row[86 + effects[0]], row[89 + effects[0]]) == (38, 0):
            conds = target_conditions.get(spell, ())
            if len(conds) != 1 or conds[0]['conditiontypeorreference'] != 31 or conds[0]['conditionvalue1'] != 3 or conds[0]['negativecondition'] or \
                    conds[0]['conditionvalue3'] or row[18]:
                return None
            rng = ranges.get(row[46])
            reach = round(min(max(max(_float(rng[3]), _float(rng[4])) if rng else 5.0, 1.0), 100.0), 2)
            at_entry = [{'mapId': c['map'], 'x': round(c['position_x'], 3), 'y': round(c['position_y'], 3), 'z': round(c['position_z'], 3), 'radius': reach}
                        for c in tables['creature'] if c['id1'] == conds[0]['conditionvalue2'] and c['spawnmask'] & 1 and c['phasemask'] & 1]
            if not at_entry or len(at_entry) > MAX_FOCUS_OBJECTS:
                return None
        elif target_conditions.get(spell):
            return None
        elif len(ticks) != 1 or any(row[71 + k] != 6 or (row[86 + k], row[89 + k]) != (1, 0) or row[95 + k] not in (12, 61, 23) for k in effects):
            return None
        duration = durations.get(row[40])
        duration_ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
        inner = row[116 + ticks[0]]
        irow = factions.spells.get(inner)
        # spell_q11719_bloodspore_ruination_45997 (zone_borean_tundra.cpp) only hands the caster to Bloodmage Laurith, who
        # turns and speaks (not kept).
        from generate_npc_spell_profiles import spell_script_names
        talk_only = spell_script_names().get(inner) == frozenset({'spell_q11719_bloodspore_ruination_45997'})
        if irow is None or (inner in factions.scripted_spells and not talk_only) or not 0 < duration_ms <= 600000 or row[98 + ticks[0]] != duration_ms or \
                cast_conditions.get(inner) or (target_conditions.get(inner) and not at_entry) or irow[18] or irow[16]:
            return None
        if at_entry and any(c['conditiontypeorreference'] != 31 or c['negativecondition'] for c in target_conditions.get(inner, ())):
            return None
        inner_effects = [k for k in range(3) if irow[71 + k]]
        completes = [k for k in inner_effects if irow[71 + k] == 16 and irow[110 + k] > 0 and (irow[86 + k], irow[89 + k]) in ((1, 0), (0, 0))]
        if not completes or any(k not in completes and not (irow[71 + k] == 61 and irow[110 + k] not in handled_events and irow[110 + k] not in events) and
                                not (at_entry and ((irow[71 + k] == 86 and (irow[86 + k], irow[89 + k]) == (40, 0)) or
                                                   (irow[71 + k] == 77 and (irow[86 + k], irow[89 + k]) == (38, 0))))
                                for k in inner_effects):
            return None
        if row[16] or row[50] or row[51] or row[222] or row[223] or (row[5] & 0x44 and not at_entry) or any(0 < row[52 + j] < 0x80000000 for j in range(8)):
            return None
        cast = casts.get(row[28])
        cast_ms = max(0, struct.unpack('<i', struct.pack('<I', cast[1]))[0]) if cast else 0
        if cast_ms > 60000:
            return None
        record = {'spellId': spell, 'targetSelf': True, 'castMs': cast_ms, 'consume': charges < 0,
                  'cooldownMs': min(max(row[29], row[30], item_cooldown), 86400000),
                  'questComplete': [irow[110 + k] for k in completes], 'creditDelayMs': duration_ms}
        if row[224]:
            record['areaGroupId'] = row[224]
        if row[18]:
            places = focus_spawns.get(row[18], [])
            if not places or len(places) > MAX_FOCUS_OBJECTS:
                return None
            record['focus'] = places
        if at_entry:
            record['focus'] = at_entry
        return record

    out = {}
    for item in sorted(tables['item_template'], key=lambda r: r['entry']):
        slots = [k for k in range(1, 6) if item[f'spellid_{k}'] > 0 and item[f'spelltrigger_{k}'] == 0]
        if len(slots) != 1:
            continue
        spell, charges = item[f'spellid_{slots[0]}'], item[f'spellcharges_{slots[0]}']
        record = record_of(spell, charges, max(0, item[f'spellcooldown_{slots[0]}'], item[f'spellcategorycooldown_{slots[0]}']))
        # 4.1534 a scripted record marked 'mergePlain' adds its fields to the plain use (Place Tharnariun's Trap 9437: the trap
        # object summon stays, the scripted capture credit joins it).
        if record is not None and SCRIPTED_ITEM_RECORDS.get(spell, {}).get('mergePlain'):
            record = dict(record)
            record.update({k: v for k, v in SCRIPTED_ITEM_RECORDS[spell].items() if k not in ('mergePlain', 'spellId', 'castMs',
                                                                                              'consume', 'cooldownMs', 'targetSelf')})
        if record is None:  # 4.1428
            record = possess_record(spell, charges, max(0, item[f'spellcooldown_{slots[0]}'], item[f'spellcategorycooldown_{slots[0]}']))
        if record is None:  # 4.1420
            record = delayed_complete(spell, charges, max(0, item[f'spellcooldown_{slots[0]}'], item[f'spellcategorycooldown_{slots[0]}']))
        if record is None:  # 4.1434
            record = race_tribute(spell, charges, max(0, item[f'spellcooldown_{slots[0]}'], item[f'spellcategorycooldown_{slots[0]}']))
        if record is None:  # 4.1451
            record = phase_aura_use(spell, charges, max(0, item[f'spellcooldown_{slots[0]}'], item[f'spellcategorycooldown_{slots[0]}']))
        if record is None and spell in SCRIPTED_ITEM_RECORDS:  # 4.1235
            record = dict(SCRIPTED_ITEM_RECORDS[spell])
            if 'focusId' in record:  # 4.1260 the focus spawns of a spell focus id
                record['focus'] = focus_spawns.get(record.pop('focusId'), [])
                if not record['focus']:
                    record = None
            if record is not None and 'focusObject' in record:  # 4.1674 the spawns of an object entry, the spell's reach each
                rng = ranges.get(factions.spells[spell][46]) if spell in factions.spells else None
                reach = round(min(max(max(_float(rng[3]), _float(rng[4])) if rng else 5.0, 1.0), 50.0), 2)
                entry = record.pop('focusObject')
                record['focus'] = [{'mapId': o['map'], 'x': round(o['position_x'], 3), 'y': round(o['position_y'], 3),
                                    'z': round(o['position_z'], 3), 'radius': reach, **phase_of_place(o['phasemask'])}
                                   for o in sorted(tables['gameobject'], key=lambda r: r['guid'])
                                   if o['id'] == entry and o['map'] in maps and o['spawnmask'] & 1 and o['phasemask']]
                if not record['focus'] or len(record['focus']) > MAX_FOCUS_OBJECTS:
                    record = None
        if record is None and spell in QUEST_TAME_FINALS:  # 4.1297
            record = quest_tame_record(spell, charges)
        if record is None and spell in SCRIPTED_ITEM_CASTS:  # 4.1219
            inner, credits = SCRIPTED_ITEM_CASTS[spell]
            record = record_of(inner, charges, max(0, item[f'spellcooldown_{slots[0]}'], item[f'spellcategorycooldown_{slots[0]}']))
            if record is not None:
                record['credits'] = sorted(set(record.get('credits', [])) | set(credits))
        if record is not None:
            out[item['entry']] = record
        elif spell not in CREATE_SIDE_USES:
            side = untargeted_use(record_of(spell, charges, 0, creates_ok=True))
            if side is not None:
                CREATE_SIDE_USES[spell] = side
    # 4.1756 a goober's own spell (data10) whose effects aim at TARGET_UNIT_TARGET_ANY (25): GameObject::Use casts it at the
    # user (spellCaster->CastSpell(user, spellId, true) - the user is its explicit unit), so a KILL_CREDIT / KILL_CREDIT2 there
    # credits the user as one at the caster does (Player::KilledMonsterCredit), and an unscripted SCRIPT_EFFECT (77), DUMMY (3)
    # or SPELL_AURA_DUMMY (6 / 4) there that no SPELLHIT hears does nothing. The Taunka Artifacts (192541 / 192543 / 192544:
    # Examining 56796 -> credit 30395, Where Time Went Wrong 13048), the Abbey Bell Rope (188713: Ringing 48753 -> credit 27445).
    def goober_self_credit(spell):
        row = factions.spells.get(spell)
        if row is None or spell in factions.scripted_spells or factions.spell_script_rows.get(spell) or spell in hit_spells or \
                target_conditions.get(spell) or cast_conditions.get(spell) or row[18]:
            return None
        credits = []
        for k in range(3):
            if not row[71 + k]:
                continue
            if (row[86 + k], row[89 + k]) not in ((25, 0), (1, 0), (0, 0)):
                return None
            if row[71 + k] in (90, 134) and row[110 + k] > 0:
                credits.append(row[110 + k])
            elif not (row[71 + k] in (3, 77) or (row[71 + k] == 6 and row[95 + k] == 4 and not row[116 + k])):
                return None
        if not credits:
            return None
        return {'spellId': spell, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 0, 'credits': credits}

    # 4.1186 the goobers' own spells (data10: GameObject::Use, the user casts it at itself) by the same rules.
    for spell in sorted(goober_spells):
        record = None if spell in GOOBER_FORCE_CAST_RECORDS else record_of(spell, 0, 0)  # 4.1841 a hand record first
        if record is None:
            record = possess_record(spell, 0, 0)  # 4.1428
        if record is None:
            record = goober_self_credit(spell)  # 4.1756
        if record is None and spell in GOOBER_FORCE_CAST_RECORDS:  # 4.1666
            record = dict(GOOBER_FORCE_CAST_RECORDS[spell])
        # 4.1754 a KILL_CREDIT / KILL_CREDIT2 (90 / 134) at TARGET_UNIT_TARGET_ANY beside at most unscripted SCRIPT_EFFECTs
        # there: GameObject::Use casts data10 at the user itself (CastSpell(user, spellId, true)), so the explicit target is
        # the user and Spell::EffectKillCredit credits it - the Taunka Artifacts' 56796 (Where Time Went Wrong 13048: credit
        # 30395; the SCRIPT_EFFECT's spell_q13048_time_period - a newer database update - only has the user say a line, not
        # kept).
        if record is None:
            row = factions.spells.get(spell)
            effects = [k for k in range(3) if row and row[71 + k]] if row else []
            credits = [row[110 + k] for k in effects if row[71 + k] in (90, 134) and (row[86 + k], row[89 + k]) == (25, 0) and row[110 + k] > 0]
            if row is not None and credits and spell not in factions.scripted_spells and not factions.spell_script_rows.get(spell) and \
                    not row[18] and not row[224] and \
                    all(row[71 + k] in (90, 134) or (row[71 + k] == 77 and (row[86 + k], row[89 + k]) == (25, 0)) for k in effects) and \
                    not cast_conditions.get(spell) and not target_conditions.get(spell):
                record = {'spellId': spell, 'targetSelf': True, 'castMs': 0, 'consume': False, 'cooldownMs': 0, 'credits': sorted(set(credits))}
        if record is not None:
            GOOBER_SPELL_USES[spell] = record
        else:  # 4.1780
            row = factions.spells.get(spell)
            effects = [k for k in range(3) if row and row[71 + k]]
            if row is not None and len(effects) == 1 and row[71 + effects[0]] == 24 and row[107 + effects[0]] and \
                    (row[86 + effects[0]], row[89 + effects[0]]) in ((25, 0), (1, 0), (0, 0)) and \
                    spell not in factions.scripted_spells and not factions.spell_script_rows.get(spell) and spell not in hit_spells and \
                    not cast_conditions.get(spell) and not target_conditions.get(spell) and not row[18]:
                GOOBER_CREATE_SPELLS.add(spell)
    return out


# 4.1900 SpellScripts whose only work is a line the hit character says (Unit::Say of the effect's broadcast text) - the pin's
# database updates put them on goober spells (zone_grizzly_hills.cpp spell_q12058_the_runic_prophecies: the Rune Plates
# 47062-47064 of The Runic Prophecies; zone_storm_peaks.cpp spell_q13048_time_period: the Taunka Artifacts' 56796). The quest
# catalog reads their spells as unscripted. Not kept (deviation): the spoken line.
SAY_ONLY_SPELL_SCRIPTS = frozenset({'spell_q12058_the_runic_prophecies', 'spell_q13048_time_period'})


# 4.1154 the runes (local_runeforging.hpp kLocalRunes) whose spell_scripts the runtime runs.
RUNE_SCRIPT_SPELLS = (53341, 53343)


def rune_script_credits(factions):
    """4.1154 the quests a rune's spell_scripts SCRIPT_COMMAND_CAST_SPELL (15) completes: the cast
    spell's SPELL_EFFECT_QUEST_COMPLETE (16) - kLocalRuneScriptCredits."""
    out = set()
    with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'spell_script_source_sql.tar.gz') as tar:
        tar.extract('spell_scripts.sql', directory, filter='data')
        rows = list(sql_rows(Path(directory) / 'spell_scripts.sql', 'spell_scripts'))
    for r in rows:
        if r['id'] in RUNE_SCRIPT_SPELLS and r['command'] == 15:
            cast = factions.spells.get(r['datalong'])
            for k in range(3):
                if cast and cast[71 + k] == 16 and cast[110 + k] > 0:
                    out.add(cast[110 + k])
    return frozenset(out)


def nearby_entry_requirement(spell, row, tables, factions: Factions):
    """4.1330 {nearCreatures, nearCreatureDistance, nearCreatureDead?} of a TARGET_UNIT_NEARBY_ENTRY create, or None:
    the implicit-target rows (source 13) name creature entries alone (CONDITION_OBJECT_ENTRY_GUID 31, TYPEID_UNIT) and
    at most a CONDITION_ALIVE (36); the cast rows (source 17) only CONDITION_NEAR_CREATURE (29) of those entries."""
    target = [r for r in tables.get('conditions', ()) if r['sourcetypeorreferenceid'] == 13 and r['sourceentry'] == spell]
    cast = [r for r in tables.get('conditions', ()) if r['sourcetypeorreferenceid'] == 17 and r['sourceentry'] == spell]
    entries, dead = [], set()
    for r in target:
        kind = r['conditiontypeorreference']
        if kind == 31 and r['conditionvalue1'] == 3 and r['conditionvalue2'] and not r['negativecondition'] and not r['conditiontarget']:
            entries.append(r['conditionvalue2'])
        elif kind == 36 and not r['conditiontarget']:
            dead.add(bool(r['negativecondition']))
        else:
            return None
    if not entries or len(entries) > 4 or len(dead) > 1:
        return None
    distance = None
    for r in cast:
        if r['conditiontypeorreference'] != 29 or r['negativecondition'] or r['conditiontarget'] or r['conditionvalue1'] not in entries or \
                not 0 < r['conditionvalue2'] <= 100 or bool(r['conditionvalue3']) != (dead == {True}):
            return None
        distance = max(distance or 0, r['conditionvalue2'])
    if distance is None:
        rng = dbc_rows(factions.dbc / 'SpellRange.dbc').get(row[46])
        distance = min(100.0, max(_float(rng[3]), 1.0)) if rng else 5.0
    out = {'nearCreatures': sorted(set(entries)), 'nearCreatureDistance': float(distance)}
    if dead == {True}:
        out['nearCreatureDead'] = True
    return out


# 4.1520 item spells whose SpellScript casts a CREATE_ITEM spell at the caster (triggered) instead of the spell's own effects:
# spell -> {'create': the create spell, 'altCreate': the other outcome's create spell (roll_chance_i(chancePct) picks the
# first), the cast checks}. The record is the create spell's item with the outer spell's reagents and cooldowns.
#   spell_item_demon_broiled_surprise (Cooking Pot 33852, 43723): CheckCast wants Super Hot Stew (11379) incomplete and a
#     dead Abyssal Flamebringer (19973) within 10 yd (FindNearestCreature(entry, 10, false)); EFFECT_1's dummy casts
#     Create Demon Broiled Surprise 43753. NOT KEPT: 43753 is not triggered (its own 3 s cast); the use is instant.
#   spell_item_purify_helboar_meat (Purification Mixture 23268, 29200): Summon Purified Helboar Meat 29277 at 50 %, else
#     Summon Toxic Helboar Meat 29278.
#   spell_q1846_bending_shinbone (Dragonmaw Shinbone 7131, 8856): 8854 at 20 %, else 8855 (Bending Shinbone).
#   spell_q5206_test_fetid_skull (Mystic Crystal 13156, 17271): Create Resonating Skull 17269 at 50 %, else Create Bone
#     Dust 17270 (Marauders of Darrowshire).
SCRIPTED_ITEM_CREATES = {43723: {'create': 43753, 'nearCreatures': [19973], 'nearCreatureDistance': 10.0, 'nearCreatureDead': True,
                                 'questIncomplete': 11379},
                         29200: {'create': 29277, 'altCreate': 29278, 'chancePct': 50},
                         8856: {'create': 8854, 'altCreate': 8855, 'chancePct': 20},
                         17271: {'create': 17269, 'altCreate': 17270, 'chancePct': 50},
                         # 4.1545 spell_q9452_cast_net (spell_quest.cpp): the Draenei Fishing Net's Cast Net (29866) - CheckCast wants a
                         # School of Red Snapper (181616, the spell's focus 1369) within 3 yd; HandleDummy's roll_chance_i(66) AddItem of a
                         # Red Snapper (23614), else the caster's New Summon Test (49214: the Angry Murloc 17102, 15 s). NOT KEPT: the
                         # school's deactivation (HandleActiveObject: SetRespawnTime 2-3 min, GO_JUST_DEACTIVATED) - it stays usable, and
                         # CheckCast's refusal of a school waiting to respawn never applies.
                         29866: {'item': 23614, 'chancePct': 66, 'altSummonEntry': 17102, 'altSummonMs': 15000, 'focusRadius': 3.0},
                         # 4.1667 Bleeding Hollow Blood (30425): Boil Bleeding Hollow Blood 36546 - OPEN_LOCK at the aimed object, ACTIVATE_OBJECT
                         # at TARGET_GAMEOBJECT_NEARBY_ENTRY whose condition names the Cauldron Bug Summoner (184722, a trap: its Summon
                         # Cauldron Bug 36552 stands a Cauldron Bug 21308 up at it) within the spell's 10 yd, CREATE_ITEM Boiled Blood (30430)
                         # at the caster (Boiling Blood). Read as the create within 10 yd of the summoner ('focusEntry': its spawns stand for
                         # the nearby object). NOT KEPT: the lock's open animation and the trap's bug summon.
                         36546: {'item': 30430, 'focusEntry': 184722, 'focusRadius': 10.0},
                         # 4.1684 spell_gen_despawn_self's captures (spell_generic.cpp): its Load() wants a creature caster, so a
                         # character's cast runs no script - the DUMMY at the aimed or nearby creature (its implicit-target
                         # condition) and CREATE_ITEM at the caster. Capture Worg Pup 15998 (Empty Worg Pup Cage 12262: a Bloodaxe
                         # Worg Pup 10221 within 3 yd, CONDITION_NEAR_CREATURE) gives the Caged Worg Pup 12263 (Kibler's Exotic
                         # Pets); Capture Female Kaliri Hatchling 29435 (Empty Birdcage 23485: a Female Kaliri Hatchling 17034
                         # within the spell's 5 yd) gives the Caged Female Kaliri Hatchling 23486 (Birds of a Feather).
                         # NOT KEPT: the aimed target is read as a creature of the entry within the distance.
                         15998: {'item': 12263, 'nearCreatures': [10221], 'nearCreatureDistance': 3.0},
                         29435: {'item': 23486, 'nearCreatures': [17034], 'nearCreatureDistance': 5.0},
                         # 4.1686 spell_q4735_collect_rookery_egg (spell_quest.cpp): the Collectronic Module's Collect Rookery Egg
                         # (12287, 15958) - CheckQuest wants Egg Collection (4735) incomplete, the cast condition a Rookery Egg
                         # (175124) within 5 yd; HandleActiveObject's AddItem of a Collected Dragon Egg (12241). Read as the create
                         # within 5 yd of a Rookery Egg spawn (its AreaGroup 17, Blackrock Spire, holds every spawn). NOT KEPT:
                         # CheckCast's refusal of an egg not frozen (GO_STATE_ACTIVE_ALTERNATIVE: 4.1674 keeps no frozen state).
                         15958: {'item': 12241, 'focusEntry': 175124, 'focusRadius': 5.0, 'questIncomplete': 4735, 'areaInFocus': True},
                         # 4.1756 the Square of Imbued Netherweave's 38614 (31524, Becoming a Mooncloth Tailor 10831): CREATE_ITEM a Sample of Primal
                         # Mooncloth (31530) at the caster at a Moonwell (its spell focus 883, data1 10 yd) beside a TRIGGER_SPELL of
                         # 31462 at the caster, two regeneration auras (84 / 85); its area group 87. NOT KEPT: the regeneration.
                         38614: {'item': 31530, 'focusRadius': 10.0, 'areaInFocus': True},
                         # 4.1756 43214's 57908 (Head Games 13129): a DUMMY at the aimed dead Novos the Summoner
                         # (26631, its cast conditions: the target entry and CONDITION_ALIVE negated, 20 yd) whose spell_linked_spell
                         # cast (Spell::_cast: SPELL_LINK_CAST) is 57915, CREATE_ITEM the Ichor-Stained Cloth (43215) at the caster. Read as the create within
                         # 12 yd of Novos' corpse. NOT KEPT: the aimed corpse is read as a nearby one.
                         57908: {'create': 57915, 'nearCreatures': [26631], 'nearCreatureDistance': 12.0, 'nearCreatureDead': True},
                         # 4.1756 the Shimmering Vessel's 45351 (24157, Claiming the Light 9684): a SPELL_AURA_DUMMY at the nearest Blood Elf Magister
                         # (17845, its implicit-target condition, 20 yd) and a SPELL_AURA_PERIODIC_TRIGGER_SPELL on the caster whose tick
                         # casts 31210, CREATE_ITEM a Filled Shimmering Vessel (24156) at the caster. Read as one create per use within 20 yd of a magister. NOT
                         # KEPT: the aura's further ticks (the quest asks one).
                         45351: {'create': 31210, 'nearCreatures': [17845], 'nearCreatureDistance': 20.0}}


def scripted_item_create(spell, row, factions):
    """4.1520 the use-create record of a SCRIPTED_ITEM_CREATES spell, or None."""
    spec = SCRIPTED_ITEM_CREATES.get(spell)
    if spec is None:
        return None

    def made(create_id):
        create = factions.spells.get(create_id)
        if create is None or create[71] != 24 or create[72] or create[73] or create[86] not in (0, 1) or create[89] or not create[107]:
            return None
        bp = create[80] - (1 << 32) if create[80] & 0x80000000 else create[80]
        return create[107], min(max(1, bp + create[74]), 255)

    first = (spec['item'], 1) if 'item' in spec else made(spec['create'])  # 4.1545 a direct AddItem (no create spell)
    if first is None:
        return None
    reagents = [(row[52 + k], row[60 + k]) for k in range(8) if 0 < row[52 + k] < 0x80000000 and 0 < row[60 + k] < 0x80000000]
    record = {'spellId': spell, 'itemId': first[0], 'count': first[1], 'reagents': [{'itemId': r, 'count': n} for r, n in reagents],
              'consume': False, 'cooldownMs': min(max(row[29], row[30]), 86400000)}
    if 'altCreate' in spec:
        alt = made(spec['altCreate'])
        if alt is None:
            return None
        record.update({'chancePct': spec['chancePct'], 'altItemId': alt[0], 'altCount': alt[1]})
    elif 'altSummonEntry' in spec:  # 4.1545 the other outcome is a summon at the user
        record.update({'chancePct': spec['chancePct'], 'altSummonEntry': spec['altSummonEntry'], 'altSummonMs': spec['altSummonMs']})
    for key in ('nearCreatures', 'nearCreatureDistance', 'nearCreatureDead', 'questIncomplete'):
        if key in spec:
            record[key] = spec[key]
    return record


def item_use_creates(tables, factions: Factions, maps, instance_maps):
    """2.85: item -> the on-use spell (item_template spelltrigger 0) whose
    every effect is SPELL_EFFECT_CREATE_ITEM on the caster, as a record:
    {spellId, itemId (created), count (max(1, BasePoints + DieSides) as
    Spell::EffectCreateItem floors it), reagents (Spell.dbc Reagent[8], item
    ids and counts), consume (a negative charge count: the item is used up),
    focus (the GAMEOBJECT_TYPE_SPELL_FOCUS spawns of RequiresSpellFocus: map,
    position, radius data1)}. Refused: totems and tool categories, an area
    group, a target, a cooldown category the realm does not track."""
    focus_spawns = defaultdict(list)
    templates = {r['entry']: r for r in tables['gameobject_template']}
    hit_spells_creates = {r['event_param1'] for r in tables.get('smart_scripts', ()) if r['event_type'] in (8, 31)}  # 4.1576
    for spawn in sorted(tables['gameobject'], key=lambda r: r['guid']):
        t = templates.get(spawn['id'])
        # 4.1486 a focus in an instance map too (Spell::CheckCast's SearchSpellFocus looks on the caster's own map, every copy
        # of an instance carries the map's static spawns): Charger's Redeemed Soul at Scholomance's, the Fel Ember at the
        # Shattered Halls', Quel'Delar's reforging at the Forge of Souls'. NOT KEPT: a spawn only a harder mode carries (its
        # spawnMask without bit 0) is left out, and one of the normal mode is taken in every mode.
        if t and t['type'] == 8 and t['data0'] and spawn['map'] in maps and \
                spawn['spawnmask'] & 1 and spawn['phasemask']:  # 4.1451 a focus of another phase too (4.1462 its phaseMask)
            focus_spawns[t['data0']].append({'mapId': spawn['map'], 'x': round(spawn['position_x'], 3), 'y': round(spawn['position_y'], 3),
                                             'z': round(spawn['position_z'], 3), 'radius': float(max(1, min(t['data1'] or 10, 50))),
                                             **phase_of_place(spawn['phasemask'])})
    for focus, places in summoned_focus_places(tables).items():  # 4.1980 a summoned spell focus
        focus_spawns[focus] += places
    out = {}
    for item in sorted(tables['item_template'], key=lambda r: r['entry']):
        spells_k = [k for k in range(1, 6) if item[f'spellid_{k}'] > 0 and item[f'spelltrigger_{k}'] == 0]
        spells = [(item[f'spellid_{k}'], item[f'spellcharges_{k}']) for k in spells_k]
        if len(spells) != 1:
            continue
        spell, charges = spells[0]
        row = factions.spells.get(spell)
        if row is not None and spell in SCRIPTED_CHANNEL_CREATES:
            record = scripted_channel_create(spell, row, factions, tables, maps, instance_maps)
            if record:
                record['consume'] = charges < 0
                out[item['entry']] = record
            continue
        if row is not None and spell in SCRIPTED_ITEM_CREATES:  # 4.1520
            record = scripted_item_create(spell, row, factions)
            # 4.1545 a spell focus the script's CheckCast narrows (SCRIPTED_ITEM_CREATES 'focusRadius': the nearest such object
            # within that distance - spell_q9452_cast_net's School of Red Snapper within 3 yd).
            focus_radius = SCRIPTED_ITEM_CREATES[spell].get('focusRadius')
            focus_entry = SCRIPTED_ITEM_CREATES[spell].get('focusEntry')  # 4.1667 a nearby-entry object's spawns stand for the focus
            if record and focus_entry and focus_radius and not row[18] and (not row[224] or SCRIPTED_ITEM_CREATES[spell].get('areaInFocus')):  # 4.1686
                places = [{'mapId': g['map'], 'x': round(g['position_x'], 3), 'y': round(g['position_y'], 3), 'z': round(g['position_z'], 3),
                           'radius': focus_radius, **phase_of_place(g['phasemask'])}
                          for g in sorted(tables['gameobject'], key=lambda r: r['guid'])
                          if g['id'] == focus_entry and g['map'] in maps and g['spawnmask'] & 1 and g['phasemask']]
                if places and len(places) <= MAX_FOCUS_OBJECTS:
                    record['focus'] = places
                    record['consume'] = charges < 0
                    out[item['entry']] = record
            elif record and row[18] and focus_radius and (not row[224] or SCRIPTED_ITEM_CREATES[spell].get('areaInFocus')):
                places = focus_spawns.get(row[18], [])
                if places and len(places) <= MAX_FOCUS_OBJECTS:
                    record['focus'] = [dict(f, radius=focus_radius) for f in places]
                    if row[224]:
                        record['areaGroupId'] = row[224]  # 4.1756 the runtime's SpellInfo::CheckLocation (useCreate areaGroupId)
                    record['consume'] = charges < 0
                    out[item['entry']] = record
            elif record and not row[18] and not row[224]:
                record['consume'] = charges < 0
                out[item['entry']] = record
            continue
        if row is None or spell in factions.named_spells:
            continue
        # 4.1400 a SCRIPT_EFFECT at the caster (beside DUMMYs there) whose spell_scripts rows only cast one spell at once
        # (SCRIPT_COMMAND_CAST_SPELL, no delay) that creates an item at its caster: Map::ScriptsProcess's cast is the
        # create - the Flask of Vrykul Blood's 43375 -> Successful Mix 43377 (Balanced Concoction). The outer spell keeps
        # its reagents, focus, cooldowns and requirements.
        from generate_npc_spell_profiles import SCRIPT_EFFECT_CODED
        script_rows = factions.spell_script_rows.get(spell, ())
        if script_rows and all(row[71 + k] in (0, 3, 77) and (not row[71 + k] or (row[86 + k], row[89 + k]) in ((1, 0), (0, 0))) for k in range(3)) and \
                sum(row[71 + k] == 77 for k in range(3)) == 1 and spell not in SCRIPT_EFFECT_CODED and \
                len({r['datalong'] for r in script_rows}) == 1 and all(r['command'] == 15 and not r['delay'] for r in script_rows):
            inner = factions.spells.get(script_rows[0]['datalong'])
            if inner is not None and script_rows[0]['datalong'] not in factions.scripted_spells and \
                    all(inner[71 + k] in (0, 24) and (not inner[71 + k] or (inner[86 + k], inner[89 + k]) in ((1, 0), (0, 0))) for k in range(3)) and \
                    any(inner[71 + k] == 24 for k in range(3)):
                merged = list(inner)
                for col in [16, 18, 29, 30, 50, 51, 222, 223, 224] + list(range(52, 68)):
                    merged[col] = row[col]
                row = merged
                script_rows = None
        # 4.1732 or DUMMY / ACTIVATE_OBJECT effects at the caster or at TARGET_GAMEOBJECT_NEARBY_ENTRY (40) whose spell_scripts
        # rows only create one item (SCRIPT_COMMAND_CREATE_ITEM 17, no delay, on the DUMMY's hit): Map::ScriptsProcess hands
        # the item to the caster - the Salvage Kit's 42287 at a Shipwreck Debris (33041, Salvaging the Shipwreck 11140), its
        # spell focus 1458 the cast's place. NOT KEPT: the object's custom animation (ACTIVATE_OBJECT).
        if script_rows and spell not in factions.named_spells and spell not in SCRIPT_EFFECT_CODED and \
                all(row[71 + k] in (0, 3, 86) and (not row[71 + k] or (row[86 + k], row[89 + k]) in ((1, 0), (0, 0), (40, 0))) for k in range(3)) and \
                any(row[71 + k] == 3 for k in range(3)) and len({r['datalong'] for r in script_rows}) == 1 and \
                all(r['command'] == 17 and not r['delay'] and 0 < r['datalong2'] <= 255 for r in script_rows) and \
                len({r['datalong2'] for r in script_rows}) == 1 and row[18]:
            merged = list(row)
            merged[71], merged[86], merged[89], merged[107] = 24, 1, 0, script_rows[0]['datalong']
            merged[80], merged[74] = script_rows[0]['datalong2'] - 1, 1
            for k in (1, 2):
                merged[71 + k] = 0
            row = merged
            script_rows = None
        if script_rows is not None and spell in factions.scripted_spells:
            continue  # spell_scripts rows of another kind
        effects = [k for k in range(3) if row[71 + k]]
        # 4.1250 beside a SCRIPT_EFFECT (77) at the caster or its target that nothing handles (no SpellScript, no
        # spell_scripts row, not Spell::EffectScriptEffect's own switch): Break Curse of Ice's Winter's Edge.
        from generate_npc_spell_profiles import SCRIPT_EFFECT_CODED
        if any(row[71 + k] == 24 for k in effects) and spell not in factions.scripted_spells and spell not in SCRIPT_EFFECT_CODED:
            effects = [k for k in effects if not (row[71 + k] == 77 and (row[86 + k], row[89 + k]) in ((1, 0), (25, 0), (0, 0)))]
        # 4.1732 beside a create or change at the caster: an APPLY_AURA DUMMY (aura 4) at the caster that nothing hears (the
        # spell has no SpellScript - named_spells left above - and no spell_scripts row), a do-nothing aura - item 31124's
        # 38170 (SUMMON_CHANGE_ITEM to 31123 beside its dummy aura, for 10712).
        if any(row[71 + k] in (24, 34) for k in effects) and spell not in factions.scripted_spells:
            effects = [k for k in effects if not (row[71 + k] == 6 and row[95 + k] == 4 and (row[86 + k], row[89 + k]) in ((1, 0), (0, 0)))]
        # 4.1735 beside a create at the caster: a SEND_EVENT (61) whose event nothing runs (no event_scripts row, no
        # GO_EVENT_INFORM - handled_event_ids, as 4.1722's reward spells): Spell::EffectSendEvent's ScriptsStart finds nothing.
        # Apply Heat and Stir 11306's flasks at the Apothecary's cauldrons (34023 43973 -> 16129, 34024 43972 -> 16128,
        # 33614 43373 -> 16129).
        if any(row[71 + k] == 24 for k in effects) and spell not in factions.scripted_spells:
            effects = [k for k in effects if not (row[71 + k] == 61 and row[110 + k] not in handled_event_ids(tables))]
        # 4.1188 beside other effects item_use_events carries (CREATE_SIDE_USES): the record's 'side'.
        side = CREATE_SIDE_USES.get(spell)
        if side is not None:
            effects = [k for k in effects if row[71 + k] == 24 and row[86 + k] in (0, 1) and not row[89 + k] and row[107 + k]]
        # 4.1397 SPELL_EFFECT_SUMMON_CHANGE_ITEM (34) at the caster alone: Spell::EffectSummonChangeItem puts the new item
        # in the cast item's place (one of it) - a CREATE_ITEM that uses the item up (the Vekh'nir Crystal's 37172).
        changes = len(effects) == 1 and row[71 + effects[0]] == 34 and row[86 + effects[0]] in (0, 1) and not row[89 + effects[0]] and \
            row[107 + effects[0]] and side is None
        if changes:
            row = list(row)
            row[71 + effects[0]] = 24
            row[80 + effects[0]], row[74 + effects[0]] = 0, 1
            charges = -1
        # 4.1330 CREATE_ITEM at the caster beside TARGET_UNIT_NEARBY_ENTRY (A or B): the cast needs a creature its
        # implicit-target conditions name (CONDITION_OBJECT_ENTRY_GUID, with CONDITION_ALIVE negated: a corpse) within
        # the CONDITION_NEAR_CREATURE distance, else the spell's range (Empty Phial, Bael'Gar's Fiery Essence, Soul Claim).
        near = None
        # 4.1576 beside the creates at the caster (no 'side' record): a DUMMY at TARGET_UNIT_NEARBY_ENTRY that nothing hears
        # (no SpellScript, no spell_scripts row, no SmartAI SPELLHIT of the spell) is the cast's nearby creature requirement
        # alone (nearby_entry_requirement; Spell::SelectImplicitNearbyTargets fails the cast without it) - the Unfired Key
        # Mold's 38202 at a dead Fel Reaver, the Unfinished Headpiece's 38444 at Gul'dan; and an ACTIVATE_OBJECT (86) at
        # TARGET_GAMEOBJECT_NEARBY_ENTRY whose implicit-target conditions name only the spell focus objects the cast needs
        # (RequiresSpellFocus) is the focus check (its custom animation not kept) - the Fishing Net's 48794 at a School of
        # Northern Salmon.
        near_dummy = False
        if side is None and spell not in factions.scripted_spells and any(row[71 + k] == 24 for k in effects):
            focus_rows = [c for c in tables.get('conditions', ()) if c['sourcetypeorreferenceid'] == 13 and c['sourceentry'] == spell]
            dummies_38 = [k for k in effects if row[71 + k] == 3 and (row[86 + k], row[89 + k]) == (38, 0)]
            # 4.1735 or a DUMMY at TARGET_SRC_CASTER / TARGET_UNIT_SRC_AREA_ENTRY (22, 7) whose implicit-target conditions name
            # only those focus objects (an object is no unit: it hits nothing) and that no SmartAI SPELLHIT hears - the Ata'mal
            # Armament's 45149 at Hauthaa's Anvil Spell Focus (187331, focus 1485; Ata'mal Armaments 11544).
            focus_86 = [k for k in effects if ((row[71 + k] == 86 and (row[86 + k], row[89 + k]) == (40, 0)) or
                                                (row[71 + k] == 3 and (row[86 + k], row[89 + k]) == (22, 7) and spell not in hit_spells_creates)) and
                        row[18] and focus_rows and
                        all(c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 5 and not c['negativecondition'] and
                            templates.get(c['conditionvalue2'], {}).get('type') == 8 and templates[c['conditionvalue2']]['data0'] == row[18]
                            for c in focus_rows)]
            if len(dummies_38) == 1 and not focus_86 and spell not in hit_spells_creates:
                near = nearby_entry_requirement(spell, row, tables, factions)
                if near is None:
                    continue
                near_dummy = True
                effects = [k for k in effects if k not in dummies_38]
            elif focus_86 and not dummies_38:
                effects = [k for k in effects if k not in focus_86]
        if near_dummy:
            if not effects or any(row[71 + k] != 24 or row[86 + k] not in (0, 1) or row[89 + k] or not row[107 + k] for k in effects):
                continue
        elif effects and all(row[71 + k] == 24 and (row[86 + k], row[89 + k]) in ((1, 38), (38, 1)) and row[107 + k] for k in effects):
            near = nearby_entry_requirement(spell, row, tables, factions)
            if near is None:
                continue
        elif not effects or any(row[71 + k] != 24 or row[86 + k] not in (0, 1) or row[89 + k] or not row[107 + k] for k in effects):
            continue
        if len({row[107 + k] for k in effects}) != 1 or row[16] or row[50] or row[51] or row[222] or row[223]:
            continue
        # 4.1191 Spell::CheckItems / TakeReagents skip a slot whose item is not positive (the DBC's -1 / -2) or
        # whose count is 0.
        reagents = [(row[52 + k], row[60 + k]) for k in range(8) if 0 < row[52 + k] < 0x80000000 and 0 < row[60 + k] < 0x80000000]
        if any(n >= 256 for r, n in reagents):
            continue
        bp, die = row[80 + effects[0]], row[74 + effects[0]]
        bp = bp - (1 << 32) if bp & 0x80000000 else bp
        count = max(1, bp + die)
        cooldown = max(row[29], row[30], max(0, item[f'spellcooldown_{spells_k[0]}']), max(0, item[f'spellcategorycooldown_{spells_k[0]}']))
        record = {'spellId': spell, 'itemId': row[107 + effects[0]], 'count': min(count, 255),
                  'reagents': [{'itemId': r, 'count': n} for r, n in reagents], 'consume': charges < 0,
                  'cooldownMs': min(cooldown, 86400000)}
        if near:
            record.update(near)
        # 4.1486 an AreaGroupId (column 224) is the runtime's check (useCreate areaGroupId, SpellInfo::CheckLocation), as for
        # the use events (4.1178): the Square of Imbued Netherweave in Netherstorm, the Cooking Pot at Spirit Soup.
        if row[224]:
            record['areaGroupId'] = row[224]
        # 4.1423 a Cooking Fire (SpellFocusObject 4: some 4000 spawns, and every character's own Basic Campfire) is not
        # checked, as the realm's cooking recipes are not (LocalRecipeDefinition: focus rules are not represented).
        if row[18] and row[18] != COOKING_FIRE_FOCUS:
            places = focus_spawns.get(row[18], [])
            if not places or len(places) > MAX_FOCUS_OBJECTS:
                continue
            record['focus'] = places
        if side is not None:
            record['side'] = side
        out[item['entry']] = record
    return out


# 3.37 Spell 483 Learning (SPELL_EFFECT_LEARN_SPELL; Spell::EffectLearnSpell
# teaches its value, the item's second spell).
LEARNING_SPELL = 483
PLAYABLE_RACES = 0x6FF  # RACEMASK_ALL_PLAYABLE
ALLIANCE_RACES = 0x44D  # RACEMASK_ALLIANCE
ITEM_SPELLTRIGGER_LEARN_SPELL_ID = 6


def recipe_items(tables, factions: Factions):
    """3.37: item -> the recipe its use teaches (Player::CastItemUseSpell's
    special learning case; ObjectMgr::LoadItemTemplates' special format:
    spellid_1 Learning (483) on use, spellid_2 the taught spell with
    ITEM_SPELLTRIGGER_LEARN_SPELL_ID, spells 3-5 empty) as a record
    {spellId, learningSpellId, castTimeMs, interruptFlags (Learning's own
    Spell.dbc cast time and InterruptFlags), allowableRaces, allowableClasses
    (0: every one), team (ITEM_FLAG2_FACTION_HORDE 1 / ALLIANCE 2),
    requiredSkill, requiredSkillRank, requiredLevel} - Player::CanUseItem's
    gates. The taught spell is a profession recipe (SkillLineAbility) that
    creates an item from reagents, as the client's recipe import keeps it.
    Refused: a holiday item (HolidayId), a required spell (the
    specialisations the realm does not model), no playable race or class."""
    learning = factions.spells.get(LEARNING_SPELL)
    if learning is None:
        return {}
    cast_times = dbc_rows(factions.dbc / 'SpellCastTimes.dbc')
    cast_ms = max(0, cast_times.get(learning[28], (0, 0))[1])
    professions = {row[2] for row in dbc_rows(factions.dbc / 'SkillLineAbility.dbc').values() if row[1] in PROFESSION_SKILLS}
    out = {}
    for item in sorted(tables['item_template'], key=lambda r: r['entry']):
        if item['spellid_1'] != LEARNING_SPELL or item['spelltrigger_1'] != 0 or \
                item['spelltrigger_2'] != ITEM_SPELLTRIGGER_LEARN_SPELL_ID or item['spellid_2'] <= 0 or \
                any(item[f'spellid_{k}'] for k in range(3, 6)):
            continue
        spell = item['spellid_2']
        row = factions.spells.get(spell)
        if spell not in professions or row is None or item['holidayid'] or item['requiredspell']:
            continue
        if not any(row[71 + k] == 24 and row[107 + k] for k in range(3)) or \
                not any(row[52 + k] > 0 and row[60 + k] > 0 for k in range(8)):
            continue
        races = 0 if item['allowablerace'] == -1 else item['allowablerace'] & 0xFFFFFFFF
        classes = 0 if item['allowableclass'] == -1 else item['allowableclass'] & 0xFFFFFFFF
        if (races and not races & 0x7FF) or (classes and not classes & 0x7FF) or item['allowablerace'] == 0 or \
                item['allowableclass'] == 0:
            continue
        record = {'spellId': spell, 'learningSpellId': LEARNING_SPELL, 'castTimeMs': cast_ms, 'interruptFlags': learning[31]}
        for key, value in (('allowableRaces', races), ('allowableClasses', classes), ('team', item['flagsextra'] & 3),
                           ('requiredSkill', item['requiredskill']), ('requiredSkillRank', item['requiredskillrank']),
                           ('requiredLevel', item['requiredlevel'])):
            if value:
                record[key] = value
        if record.get('team') == 3:
            continue
        out[item['entry']] = record
    return out


def recipe_crafts(factions: Factions, recipes):
    """3.37: created item -> [(recipe item, reagents)] for the recipes a
    recipe item teaches whose every effect is the one SPELL_EFFECT_CREATE_ITEM
    (the crafts the client's recipe import can run)."""
    out = defaultdict(list)
    for book, record in sorted(recipes.items()):
        row = factions.spells[record['spellId']]
        effects = [k for k in range(3) if row[71 + k]]
        if len(effects) != 1 or row[71 + effects[0]] != 24:
            continue
        reagents = [(row[52 + k], row[60 + k]) for k in range(8) if row[52 + k] > 0 and row[60 + k] > 0]
        out[row[107 + effects[0]]].append((book, reagents))
    return out


POOLED_QUESTS = {}
# 2.87: quest reward letters (mail_loot_template, pinned) and MailTemplate.dbc.
QUEST_MAIL_ARCHIVE = Path(__file__).resolve().parent / 'quest_mail_source_sql.tar.gz'
QUEST_MAIL_SHA256 = 'b03c5a8fe53611dde413126f38a09b6a853b54437eed6ac44d59198fcb39c877'


# 2.88: containers (item_template flags ITEM_FLAG_HAS_LOOT 0x4, no lock) and
# their item_loot_template rows, pinned.
ITEM_LOOT_ARCHIVE = Path(__file__).resolve().parent / 'item_loot_source_sql.tar.gz'
ITEM_LOOT_SHA256 = '8e45014f0650fb1ce9ef792eb4a7c514b8ebd11c5a5a502a8982ff48388d41a1'


CONTAINER_KEYS = {}  # P15 locked container -> (its item key, the key spent: its OPEN_LOCK charges -1)
CONTAINER_REFS = {}  # P15 container -> {reference: rows} its native reference rows roll (openable_items.native)
# P15 the condition types a container row may carry: src/game/local_gameplay.cpp's player-condition evaluator
# (gossipConditionHolds: aura, item, equipped item, reputation rank, team, skill, quest rewarded / taken / not taken / complete,
# active event, class, race, gender, spell, level, quest state).
CONTAINER_CONDITION_TYPES = frozenset({1, 2, 3, 5, 6, 7, 8, 9, 12, 14, 15, 16, 20, 25, 27, 28, 47})


def openable_items(tables, items, locks=None):
    """2.88: catalog item -> the loot rows opening it yields (the
    compile_reviewed_original_content loot rules: no reference, loot mode 1,
    groups and chances kept); every row names a catalog item.
    P15 a locked container (Item lockid) opens when its Lock.dbc row takes a catalog item key (LOCK_KEY_ITEM 1) whose
    on-use spell is an OPEN_LOCK (33) at the item (TARGET_GAMEOBJECT_ITEM_TARGET 26) - Spell::EffectOpenLock unlocks the
    item (ITEM_FIELD_FLAG_UNLOCKED), then it loots like any container (CONTAINER_KEYS; Tazan's Satchel 7209 / Tazan's Key
    7208's Opening 8917, The Shattered Hand 1858; the key's one on-use spell is taken as that OPEN_LOCK). NOT KEPT: the other lock indices (a rogue's Pick Lock, LOCKTYPE_PICKLOCK)."""
    import hashlib
    from compile_reviewed_original_content import _loot_rows
    data = ITEM_LOOT_ARCHIVE.read_bytes()
    if hashlib.sha256(data).hexdigest() != ITEM_LOOT_SHA256:
        raise ValueError('Unexpected item loot archive')
    with tempfile.TemporaryDirectory() as directory, tarfile.open(ITEM_LOOT_ARCHIVE) as tar:
        tar.extract('item_loot_template.sql', directory, filter='data')
        rows = list(sql_rows(Path(directory) / 'item_loot_template.sql', 'item_loot_template'))
    by_entry = defaultdict(list)
    for r in rows:
        by_entry[r['entry']].append(r)
    # P15 a reference row LootTemplate::Process always takes (Chance >= 100: LootStoreItem::Roll returns true) runs the
    # referenced template MaxCount times (Referenced->Process(loot, rate, lootMode, item->groupid)); with GroupId 0 every
    # group and the ungrouped rows of reference_loot_template roll. Expanded in place: the ungrouped rows once per pass, each
    # referenced group a group of its own per pass (a fresh group id) - the same independent rolls. The Corrupt / Un'Goro
    # Tested Samples (15103 / 15102: their 40 % quest sample beside reference 44000's remnants). A reference that does not
    # always roll, a grouped reference row or a nested reference keeps the container out.
    references = defaultdict(list)
    for r in tables.get('reference_loot_template', ()):
        references[r['entry']].append(r)

    def expand(entry_rows):
        plain = [r for r in entry_rows if not r['reference']]
        used = {r['groupid'] for r in plain}
        for r in sorted((r for r in entry_rows if r['reference']), key=lambda r: r['item']):
            inner = references.get(r['reference'])
            if r['chance'] < 100 or r['groupid'] or r['lootmode'] != 1 or not 1 <= r['maxcount'] <= 3 or not inner or \
                    any(x['reference'] for x in inner):
                return None
            for _ in range(r['maxcount']):
                fresh = {}
                for x in sorted(inner, key=lambda x: (x['groupid'], x['item'])):
                    if x['groupid'] and x['groupid'] not in fresh:
                        fresh[x['groupid']] = max(used | {0}) + 1
                        used.add(fresh[x['groupid']])
                    plain.append({**x, 'entry': r['entry'], 'groupid': fresh.get(x['groupid'], 0)})
        return plain
    # P15 the conditions of a container's rows (ConditionMgr CONDITION_SOURCE_TYPE_ITEM_LOOT_TEMPLATE 5, by container and
    # item; _REFERENCE_LOOT_TEMPLATE 10, by reference and item): LootItem::AllowedForPlayer keeps a rolled row only for a
    # looter who meets them. Carried with the row (its player conditions; a type the realm's evaluator lacks keeps the
    # container out). The Bag of Fishing Treasures' Waterlogged Recipes (cooking 300; 48679 after 24431 rewarded) and its
    # reference 10016's Sealed Vial of Poison (13845 not rewarded).
    row_conditions = defaultdict(list)
    for c in tables.get('conditions', ()):
        if c['sourcetypeorreferenceid'] in (5, 10) and not c.get('sourceid'):
            row_conditions[(c['sourcetypeorreferenceid'], c['sourcegroup'], c['sourceentry'])].append(
                {'type': c['conditiontypeorreference'], 'negative': bool(c['negativecondition']), 'elseGroup': c['elsegroup'],
                 'value1': c['conditionvalue1'], 'value2': c['conditionvalue2'], 'value3': c['conditionvalue3']})

    def conditions_of(kind, owner, item):
        conds = row_conditions.get((kind, owner, item), [])
        if any(c['type'] not in CONTAINER_CONDITION_TYPES for c in conds):
            return None
        return sorted(conds, key=lambda c: (c['elseGroup'], c['type'], c['value1'], c['value2'], c['value3'], c['negative']))

    def native(entry, entry_rows):
        """P15 a container whose reference rows expand() cannot inline (a reference rolled below 100 %: the Bag of Fishing
        Treasures' 1 % Stormjewel reference 10019) keeps them: LootTemplate::Process rolls the row, then processes the whole
        referenced template MaxCount times (LootGroupInvalidSelector across the passes) - localRollCreatureLoot, as a creature's
        loot. (rows, {reference: rows}) or None (a nested or moded reference, a grouped reference row)."""
        refs = {}
        for r in entry_rows:
            if not r['reference']:
                continue
            inner = references.get(r['reference'])
            if r['groupid'] or r['lootmode'] != 1 or not 1 <= r['maxcount'] <= 255 or not inner or \
                    any(x['reference'] or x['lootmode'] != 1 for x in inner) or r['questrequired']:
                return None
            loot, reason = _loot_rows(r['reference'], {r['reference']: inner})
            if reason or not loot:
                return None
            for x in loot:
                conds = conditions_of(10, r['reference'], x['itemId'])
                if conds is None:
                    return None
                if conds:
                    x['conditions'] = conds
            refs[r['reference']] = loot
        plain = [r for r in entry_rows if not r['reference']]
        return plain, refs, [{'itemId': 0, 'reference': r['reference'], 'chance': r['chance'], 'group': 0, 'minCount': 1,
                              'maxCount': r['maxcount']} for r in sorted(entry_rows, key=lambda r: r['item']) if r['reference']]

    native_refs = {}
    for entry in list(by_entry):
        if any(r['reference'] for r in by_entry[entry]):
            expanded = expand(by_entry[entry])
            if expanded is not None:
                by_entry[entry] = expanded
            elif (kept := native(entry, by_entry[entry])) is not None:
                by_entry[entry], refs, ref_rows = kept
                native_refs[entry] = (refs, ref_rows)
    out = {}
    item_rows = {r['entry']: r for r in tables['item_template']}

    def item_key(item):
        row = (locks or {}).get(item['lockid'])
        for kind, key in zip(row['type'], row['index']) if row else ():
            k = item_rows.get(key) if kind == 1 else None
            spells = [(k[f'spellid_{s}'], k[f'spellcharges_{s}']) for s in range(1, 6) if k and k[f'spellid_{s}'] > 0 and k[f'spelltrigger_{s}'] == 0]
            if k and key in items and len(spells) == 1:
                return key, spells[0]
        return None
    for item in tables['item_template']:
        if not item['flags'] & 0x4 or item['entry'] not in items or item['entry'] not in by_entry:
            continue
        key = item_key(item) if item['lockid'] else None
        if item['lockid'] and key is None:
            continue
        refs, ref_rows = native_refs.get(item['entry'], ({}, []))
        loot, reason = _loot_rows(item['entry'], by_entry) if by_entry[item['entry']] else ([], None)
        if reason or not (loot or ref_rows) or any(r['itemId'] not in items for r in loot) or \
                any(r['itemId'] not in items for rows in refs.values() for r in rows):
            continue
        conds = [conditions_of(5, item['entry'], r['itemId']) for r in loot]
        if any(c is None for c in conds):
            continue
        for r, c in zip(loot, conds):
            if c:
                r['conditions'] = c
        out[item['entry']] = loot + ref_rows
        if refs:
            CONTAINER_REFS[item['entry']] = refs
        if key:
            CONTAINER_KEYS[item['entry']] = (key[0], key[1][1] < 0)
    return out


def reward_mails(dbc: Path):
    """2.87: mail template -> {subject, body, items}: MailTemplate.dbc's
    enUS subject and body and the mail_loot_template rows (every row sure,
    lootmode 1, no reference or group); None when a row is not sure."""
    import hashlib
    data = QUEST_MAIL_ARCHIVE.read_bytes()
    if hashlib.sha256(data).hexdigest() != QUEST_MAIL_SHA256:
        raise ValueError('Unexpected quest mail archive')
    with tempfile.TemporaryDirectory() as directory, tarfile.open(QUEST_MAIL_ARCHIVE) as tar:
        tar.extract('mail_loot_template.sql', directory, filter='data')
        rows = list(sql_rows(Path(directory) / 'mail_loot_template.sql', 'mail_loot_template'))
    raw = (dbc / 'MailTemplate.dbc').read_bytes()
    _, count, fields, size, _ = struct.unpack_from('<4s4I', raw)
    strings = 20 + count * size
    text = lambda offset: raw[strings + offset:raw.index(b'\0', strings + offset)].decode('utf-8', 'replace')
    out = {}
    for i in range(count):
        row = struct.unpack_from(f'<{fields}I', raw, 20 + i * size)
        # The text as the client stores it ($N stays for the recipient's
        # name, which the realm fills in), within the catalog's bounds.
        raw_text = lambda value, size: value.replace('\r\n', '\n').replace('\r', '\n').encode('utf-8')[:size].decode('utf-8', errors='ignore')
        out[row[0]] = {'subject': raw_text(text(row[1]), 64), 'body': raw_text(text(row[18]), 1024), 'items': []}
    for r in rows:
        mail = out.get(r['entry'])
        if mail is None:
            continue
        if r['reference'] or r['groupid'] or r['chance'] != 100 or not r['lootmode'] & 1 or r['item'] <= 0 or \
                not 0 < r['mincount'] <= r['maxcount'] or r['mincount'] != r['maxcount']:
            out[r['entry']] = None
            continue
        mail['items'].append({'itemId': r['item'], 'count': r['mincount']})
    return out


# 2.86 item-use spells on a creature: DUMMY (3) on the chosen unit and
# KILL_CREDIT (90) / KILL_CREDIT2 (134) on the caster.
UNIT_TARGETS = {6, 21, 25}


def _float(v):
    return struct.unpack('<f', struct.pack('<I', v))[0]


def target_rules(rows):
    """2.86: the creatures an item spell may be used on, from its conditions:
    CONDITION_SOURCE_TYPE_SPELL (17, on the explicit target) or else
    SPELL_IMPLICIT_TARGET (13, on the candidate): each else-group is one rule
    {entry (CONDITION_OBJECT_ENTRY_GUID of a creature; 0: any), aura
    (CONDITION_AURA on the target; 0: none), auraPresent (not negated)}. [] -
    any creature; None - a condition the realm does not evaluate."""
    groups = {13: defaultdict(list), 17: defaultdict(list)}
    for c in rows:
        groups[c['sourcetypeorreferenceid']][c['elsegroup']].append(c)

    def build(source):
        out = []
        for _, group in sorted(groups[source].items()):
            rule = {'entry': 0, 'aura': 0, 'auraPresent': True}
            for c in group:
                if c['conditiontarget'] != (0 if source == 13 else 1) or c['conditionvalue3']:
                    return None
                if c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 3 and c['conditionvalue2'] and \
                        not c['negativecondition'] and not rule['entry']:
                    rule['entry'] = c['conditionvalue2']
                elif c['conditiontypeorreference'] == 1 and c['conditionvalue1'] and not rule['aura']:
                    rule['aura'], rule['auraPresent'] = c['conditionvalue1'], not c['negativecondition']
                elif c['conditiontypeorreference'] == 36 and 'alive' not in rule:
                    rule['alive'] = not c['negativecondition']  # 4.1189 CONDITION_ALIVE (negated: a corpse)
                # 4.1838 CONDITION_AI_DATA (104) on the target: the creature AI's GetData(value1) == value2 (SmartAI::GetData,
                # aiDataSet) - the runtime reads the creature's stored SmartAI data (Ebon Blade Banner: not used on this body).
                elif c['conditiontypeorreference'] == 104 and c['conditionvalue1'] and 'dataId' not in rule:
                    rule['dataId'], rule['dataValue'] = c['conditionvalue1'], c['conditionvalue2']
                    rule['dataPresent'] = not c['negativecondition']
                else:
                    return None
            out.append(rule)
        return out

    explicit, implicit = build(17), build(13)
    if explicit is None or implicit is None:
        return None
    if explicit and implicit and not {r['entry'] for r in explicit} <= {r['entry'] for r in implicit}:
        return None
    rules = explicit or implicit
    return rules[:16]


# 4.1329 the reproduced SpellScripts that change the hit creature's entry: script -> [{entry, raceMask, newEntry, despawnMs}].
SCRIPTED_ENTRY_UPDATES = {'spell_q6124_6129_apply_salve': [
    {'entry': 12296, 'raceMask': 690, 'newEntry': 12297, 'despawnMs': 30000},    # Horde: Sickly Gazelle -> Cured Gazelle
    {'entry': 12298, 'raceMask': 1101, 'newEntry': 12299, 'despawnMs': 30000}],  # Alliance: Sickly Deer -> Cured Deer
    # 4.1444 spell_q12459_seeds_of_natures_wrath (spell_quest.cpp): the DUMMY's hit creature takes its weakened entry
    # (UpdateEntry; any team) and stays to be killed - attack: no credit at the use, no flight (the kill credits).
    'spell_q12459_seeds_of_natures_wrath': [
        {'entry': 26841, 'raceMask': 0, 'newEntry': 27821, 'despawnMs': 0, 'attack': True},   # Reanimated Frost Wyrm
        {'entry': 27808, 'raceMask': 0, 'newEntry': 27809, 'despawnMs': 0, 'attack': True},   # Turgid the Vile
        {'entry': 27122, 'raceMask': 0, 'newEntry': 27807, 'despawnMs': 0, 'attack': True}]}  # Overseer Deathgaze


# 4.1357 the auras an item spell may put on its creature target -> the hold (LocalNpcBuff selfControl: 1 stun, 2 root).
# 4.1557 an item spell at a creature whose AuraScript makes the item instead (OnEffectApply on the hit creature):
# spell_catch_the_wild_wolpertinger (brewfest.cpp) - the Wolpertinger Net's 41621 (its MOD_PACIFY_SILENCE at a Wild
# Wolpertinger, CONDITION_OBJECT_ENTRY_GUID 23487) has the caster AddItem a Stunned Wolpertinger (32906) and despawns the
# creature after 1 s (the creature's SmartAI SPELLHIT row despawns it as well). NOT KEPT: the aura itself (the creature
# leaves at once).
SCRIPTED_TARGET_CREATES = {41621: {'createItem': 32906, 'createCount': 1},
                           # 4.1762 spell_hawk_hunting (zone_howling_fjord.cpp): the Trained Rock Falcon's Hawk Hunting (44407, its
                           # DUMMY and SCRIPT_EFFECT at the aimed Fjord Hawk 24747, CONDITION_OBJECT_ENTRY_GUID) has the caster cast
                           # 44408 (CREATE_ITEM Fjord Hawk 34120 at the caster; Falcon Versus Hawk 11468) and DespawnOrUnsummon()s the
                           # hit hawk at once. 44408's second effect (a FORCE_CAST naming no spell) does nothing.
                           44407: {'createItem': 34120, 'createCount': 1, 'despawnTargetMs': 1},
                           # 4.1762 the Rod of Siphoning's Siphon Dark Matter (44433 -> 60528, 8 yd, 3 s channel): its PERIODIC_TRIGGER_SPELL
                           # at a dead Enslaved Minion 32260 (TARGET_UNIT_NEARBY_ENTRY, conditions: that entry, not alive) ticks once at
                           # 3 s, cast by the caster (the channel target as unit): 60531's CREATE_ITEM Dark Matter 44434 at the caster,
                           # whose DUMMY the minion's SmartAI SPELLHIT hears (FORCE_DESPAWN: the corpse goes). Here the aimed corpse,
                           # the item at once (the 3 s channel not kept).
                           60528: {'createItem': 44434, 'createCount': 1, 'despawnTargetMs': 1}}
# 4.1762 the scripted creates whose aura sits at TARGET_UNIT_NEARBY_ENTRY (38): the aimed unit stands for the nearby entry.
SCRIPTED_NEARBY_TARGET_CREATES = {60528}
# 4.1572 an item spell's DUMMY at the explicit creature whose SpellScript gives the caster a kill credit spell for the hit entry
# (its conditions name the entries): spell_q11730_ultrasonic_screwdriver (spell_quest.cpp) - the Ultrasonic Screwdriver's 46023
# at a dead Scavenge-bot / Sentry-bot / Defendo-tank / Collect-a-tron (CONDITION_OBJECT_ENTRY_GUID with negated CONDITION_ALIVE
# in five ElseGroups) casts Robot Kill Credit 46027 (KILL_CREDIT2 25815, Master and Servant) at the caster. NOT KEPT: the
# reprogrammed robot it summons for the caster (46063 / 46068 / 46058 / 46066 / 46034, a follower with no quest role) and the
# corpse's DespawnOrUnsummon (the corpse stays until its own despawn, as for the 4.1238 scripted credits).
# 4.1838 spell_item_greatmothers_soulcatcher (spell_item.cpp): the Soulcatcher's DUMMY 46485 at a Fizzcrank Mechagnome
# (whose SmartAI SPELLHIT row credits 26096) has the caster cast Force Cast Summon Gnome Soul 46486 -> 46488 (SUMMON Gnome
# Soul 26096 at the caster), whose JUST_SUMMONED row credits 26096 to its summoner again - a second 26096 per hit, given here
# at once. NOT KEPT: the Gnome Soul itself (it walks to the caster, a visual and despawns).
# P15 13110 The Restless Dead: the Holy Water's Sprinkle Holy Water 57806 (a DUMMY aura at the nearby dead Reanimated Crusader 30202,
# CONDITION_OBJECT_ENTRY_GUID and a negated CONDITION_ALIVE) - the crusader's SmartAI SPELLHIT row casts Freed Crusader Soul 57808 at the
# invoker (KILL_CREDIT2 30546, whose other effect summons the Released Soul 30736 at the crusader's spot) and despawns it. The generator
# cannot install that row (the credit and the summon at the caster are two shapes), so the use credits 30546 itself. NOT KEPT: the
# Released Soul's rise and its 10 s despawn, and the crusader's instant despawn (its corpse stays until its own despawn).
SCRIPTED_TARGET_CREDITS = {46023: (25815,), 46485: (26096,), 57806: (30546,)}
# 4.1572 SpellScripts that change nothing the realm keeps when a character casts the item spell at a creature:
# spell_gen_despawn_self (spell_generic.cpp) loads only for a creature caster (Load: GetCaster()->IsCreature()) - the Empty
# Worg Pup Cage 15998, the Empty Birdcage 29435; spell_item_muisek_vessel (spell_item.cpp) only despawns the hit creature
# when it is dead (DespawnOrUnsummon) - the Muisek Vessels 11885-11889 at their dead beasts (NOT KEPT: the corpse stays until
# its own despawn, as for the 4.1238 scripted credits).
INERT_PLAYER_ITEM_SCRIPTS = {'spell_gen_despawn_self', 'spell_item_muisek_vessel'}
# 4.1845 spell_q11670_it_was_the_orcs_honest's CheckTarget on the Warsong Banner (45742): the cast fails unless the caster
# holds the Warsong disguise of its gender (45760 male / 45762 female, SPELL_CUSTOM_ERROR_NEED_WARSONG_DISGUISE) - its only
# hook on 45742 (HandleScriptEffect returns for any spell but 45759). Spell -> (male aura, female aura): the record's
# casterAuraByGender, which the runtime checks before the use.
SCRIPTED_CASTER_GENDER_AURAS = {45742: (45760, 45762)}
ITEM_TARGET_AURAS = {12: 1, 26: 2, 56: 0, 61: 0, 226: 0, 1: 0}  # 4.1359 BIND_SIGHT (1): the user's view, not kept


def inert_hit_spell(spell, factions, channel=False):
    """4.1358 a triggered spell whose effects only reach their unit (DUMMY 3, SPELL_AURA_DUMMY, an unscripted
    SCRIPT_EFFECT 77) at the holder, the caster or the explicit target - its SpellHit is all it does.
    4.1837 channel: the tick of a channelled spell's aura on its target, where TARGET_UNIT_CHANNEL_TARGET (77) is that
    holder (Spell::SelectImplicitChannelTargets: the caster's channel object)."""
    spells = with_serverside(factions.spells)
    row = spells.get(spell)
    if row is None or spell in factions.scripted_spells:
        return False
    effects = [k for k in range(3) if row[71 + k]]
    return bool(effects) and all(
        (row[71 + k] == 3 or (row[71 + k] == 6 and row[95 + k] == 4) or
         (row[71 + k] == 77 and not factions.spell_script_rows.get(spell | k << 24) and spell not in SCRIPT_EFFECT_CODED_LOCAL())) and
        ((row[86 + k], row[89 + k]) in ((1, 0), (6, 0), (25, 0), (0, 0)) or (channel and (row[86 + k], row[89 + k]) == (77, 0)))
        for k in effects)


def periodic_harvest(spell, factions):
    """4.1415 a quest tool's periodic tick that harvests its holder (the Blood / Unholy / Frost Gem's 50252 / 47703 /
    47724, cast by the aura's caster at the holder - SpellInfo::NeedsToBeTriggeredByCaster): a SCRIPT_EFFECT at the
    caster whose one spell_scripts row is SCRIPT_COMMAND_CAST_SPELL (15) source to source of a CREATE_ITEM at the
    caster, and INSTAKILL at the unit. The created item, or 0."""
    row = factions.spells.get(spell)
    if row is None or spell in factions.named_spells:
        return 0
    kinds = sorted((row[71 + k], row[86 + k], row[89 + k]) for k in range(3) if row[71 + k])
    rows = factions.spell_script_rows.get(spell, ())
    if kinds != [(1, 25, 0), (77, 1, 0)] or len(rows) != 1 or rows[0]['command'] != 15 or rows[0]['datalong2'] != 1:
        return 0
    made = factions.spells.get(rows[0]['datalong'])
    if made is None or rows[0]['datalong'] in factions.named_spells:
        return 0
    creates = [(made[71 + k], made[86 + k], made[89 + k], made[107 + k]) for k in range(3) if made[71 + k]]
    if len(creates) != 1 or creates[0][:3] != (24, 1, 0) or not 0 < creates[0][3] < 0x80000000:
        return 0
    return creates[0][3]


def SCRIPT_EFFECT_CODED_LOCAL():
    """4.1355 Spell::EffectScriptEffect's own coded spells (generate_npc_spell_profiles.SCRIPT_EFFECT_CODED)."""
    from generate_npc_spell_profiles import SCRIPT_EFFECT_CODED
    return SCRIPT_EFFECT_CODED


def forced_self_aura(spell, factions, durations):
    """4.1449 (control, durationMs) of a spell whose every effect is an APPLY_AURA of ITEM_TARGET_AURAS at its caster
    (TARGET_UNIT_CASTER), unscripted, of a positive duration - else None."""
    row = factions.spells.get(spell)
    if row is None or spell in factions.scripted_spells or factions.spell_script_rows.get(spell):
        return None
    effects = [k for k in range(3) if row[71 + k]]
    if not effects or any(row[71 + k] != 6 or row[95 + k] not in ITEM_TARGET_AURAS or (row[86 + k], row[89 + k]) != (1, 0) for k in effects):
        return None
    duration = durations.get(row[40])
    ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
    if not row[40] or ms <= 0 or ms > 3600000:
        return None
    return max(ITEM_TARGET_AURAS[row[95 + k]] for k in effects), ms


_DECORATIVE_OBJECTS = {}


def decorative_object(entry, tables):
    """4.1838 a gameobject template of GAMEOBJECT_TYPE_GENERIC (5) with no AIName, no ScriptName and nothing that
    reads it (no SmartAI row of it or naming it as a target or action parameter, no condition, no quest relation)."""
    if entry in _DECORATIVE_OBJECTS:
        return _DECORATIVE_OBJECTS[entry]
    tpl = next((r for r in tables['gameobject_template'] if r['entry'] == entry), None)
    ok = bool(tpl) and tpl['type'] == 5 and not (tpl.get('ainame') or '') and not (tpl.get('scriptname') or '')
    if ok:
        ok = not any(r['entryorguid'] == entry and r['source_type'] == 1 for r in tables.get('smart_scripts', ())) and \
            not any(entry in (c['conditionvalue1'], c['conditionvalue2']) and c['conditiontypeorreference'] == 31 and
                    c['conditionvalue1'] == 5 for c in tables.get('conditions', ())) and \
            not any(r.get('id') == entry for r in tables.get('gameobject_queststarter', ())) and \
            not any(r.get('id') == entry for r in tables.get('gameobject_questender', ()))
    _DECORATIVE_OBJECTS[entry] = ok
    return ok


# P15 the Heavy Leaden Collection Phial's Radiation Poisoning (see item_use_targets): not kept.
INERT_PHIAL_AURAS = frozenset({11638})


def nested_item_create(spell, factions, conditions):
    """P15 (item, count) when `spell` is an unscripted spell of one CREATE_ITEM effect aimed at the nearby creature the spell's
    conditions name (TARGET_UNIT_NEARBY_ENTRY 38) with the caster as the second target (1): the item reaches the player."""
    row = factions.spells.get(spell)
    if row is None or spell in factions.scripted_spells or not conditions.get(spell):
        return None
    effects = [k for k in range(3) if row[71 + k]]
    if len(effects) != 1 or row[71 + effects[0]] != 24 or (row[86 + effects[0]], row[89 + effects[0]]) != (38, 1) or not row[107 + effects[0]]:
        return None
    k = effects[0]
    bp = row[80 + k] - (1 << 32) if row[80 + k] & 0x80000000 else row[80 + k]
    return row[107 + k], min(max(1, bp + row[74 + k]), 255)


def item_use_targets(tables, factions: Factions):
    """2.86: item -> the on-use spell cast at a creature, as a record:
    {spellId, schoolMask, range (SpellRange.dbc maximum), rules (the
    creatures its conditions allow, target_rules; none: any creature), dead
    (SPELL_ATTR2_CAN_TARGET_DEAD), credits (the entries
    KILL_CREDIT / KILL_CREDIT2 give the caster), consume, cooldownMs}. The
    realm fires the target's SmartAI SPELLHIT (SmartAI::SpellHit) as for any
    spell that reaches it; a spell a script handles is refused, as is any
    other effect, target, reagent, totem, tool or area requirement."""
    conditions = defaultdict(list)
    for r in tables.get('conditions', ()):
        if r['sourcetypeorreferenceid'] in (13, 17):
            conditions[r['sourceentry']].append(r)
    ranges = dbc_rows(factions.dbc / 'SpellRange.dbc')
    durations = dbc_rows(factions.dbc / 'SpellDuration.dbc')
    # 4.1910 Spell::CheckCast's RequiresSpellFocus (SPELL_FAILED_REQUIRES_SPELL_FOCUS): a GAMEOBJECT_TYPE_SPELL_FOCUS of the id
    # within its data1 radius - the spawns, as item_use_events places them (focus_spawns there).
    focus_spawns = defaultdict(list)
    go_templates = {r['entry']: r for r in tables['gameobject_template']}
    for spawn in sorted(tables['gameobject'], key=lambda r: r['guid']):
        t = go_templates.get(spawn['id'])
        if t and t['type'] == 8 and t['data0'] and spawn['spawnmask'] & 1 and spawn['phasemask']:
            focus_spawns[t['data0']].append({'mapId': spawn['map'], 'x': round(spawn['position_x'], 3), 'y': round(spawn['position_y'], 3),
                                             'z': round(spawn['position_z'], 3), 'radius': float(max(1, min(t['data1'] or 10, 50))),
                                             **phase_of_place(spawn['phasemask'])})
    for focus, places in summoned_focus_places(tables).items():  # 4.1980 a summoned spell focus
        focus_spawns[focus] += places
    out = {}
    for item in sorted(tables['item_template'], key=lambda r: r['entry']):
        slots = [k for k in range(1, 6) if item[f'spellid_{k}'] > 0 and item[f'spelltrigger_{k}'] == 0]
        if len(slots) != 1:
            continue
        spell, charges = item[f'spellid_{slots[0]}'], item[f'spellcharges_{slots[0]}']
        row = factions.spells.get(spell)
        target_aura = None  # 4.1357
        extra_hits = []  # 4.1359
        # 4.1238 or a spell whose spell_scripts rows only give a kill credit (SCRIPT_COMMAND_KILL_CREDIT 8:
        # Player::KilledMonsterCredit(datalong)) and despawn the hit creature (DESPAWN_SELF 18; its corpse stays here):
        # the Re-Cursive Transmatter Injection's Fizzcrank Survivor.
        script_rows = factions.spell_script_rows.get(spell, ())
        script_credits = [r['datalong'] for r in script_rows if r['command'] == 8 and r['datalong'] > 0]
        scripted_ok = spell not in factions.named_spells and script_rows and script_credits and \
            all(r['command'] in (8, 18) for r in script_rows)
        # 4.1329 spell_q6124_6129_apply_salve (spell_quest.cpp): a player's cast with the item turns a Sickly Gazelle
        # (Horde) or Sickly Deer (Alliance) into its cured entry (UpdateEntry), makes it flee, unattackable, gone in
        # 30 s, and credits the cured entry (KilledMonsterCredit) - entryUpdates, by the user's team (race mask).
        from generate_npc_spell_profiles import spell_script_names
        entry_updates = SCRIPTED_ENTRY_UPDATES.get(next(iter(spell_script_names().get(spell, {''}))), []) \
            if len(spell_script_names().get(spell, ())) == 1 else []
        scripted_create = SCRIPTED_TARGET_CREATES.get(spell)  # 4.1557
        scripted_credit = SCRIPTED_TARGET_CREDITS.get(spell, ())  # 4.1572
        inert_script = not script_rows and bool(spell_script_names().get(spell)) and \
            spell_script_names()[spell] <= INERT_PLAYER_ITEM_SCRIPTS  # 4.1572
        caster_gender_auras = SCRIPTED_CASTER_GENDER_AURAS.get(spell) if not script_rows else None  # 4.1845
        if row is None or (spell in factions.scripted_spells and not scripted_ok and not entry_updates and not scripted_create and not scripted_credit and
                           not inert_script and not caster_gender_auras):
            continue
        effects = [k for k in range(3) if row[71 + k]]
        unit, credits, creates = False, list(script_credits) if scripted_ok else list(scripted_credit), []
        nested_create = None  # P15 (spell, item, count) of a TRIGGER_SPELL whose triggered spell creates the item (Collecting Fallout)
        # 4.1837 TARGET_UNIT_NEARBY_ENTRY (38) alone: Spell::SelectImplicitNearbyTargets aims at the nearest creature the
        # spell's conditions (CONDITION_SOURCE_TYPE_SPELL_IMPLICIT_TARGET 13) name within its range, whatever the user has
        # selected - the record's `nearby` (the runtime picks that creature); the effect reads as at an explicit unit.
        threat = 0  # 4.1837
        school_damage = None  # 4.1857
        # P15 or TARGET_UNIT_DEST_AREA_ENTRY (8) of a spell cast at a ground destination (TARGET_FLAG_DEST_LOCATION): the units of the
        # conditions' entry around that destination - the Apothecary's Burning Water 48455 thrown at the Sinner's Folly's bunny (Fire
        # Upon the Waters 12243). GERATEN: read as the nearby creature of the entry within the spell's range of the caster (the
        # runtime has no ground-aimed item use; the bunnies stand on the ship the player aims at).
        nearby = any(row[86 + k] in (38, 8) for k in effects) and \
            all(row[86 + k] not in (38, 8) or row[89 + k] == 0 for k in effects) and bool(conditions.get(spell))
        dest_area = nearby and any(row[86 + k] == 8 for k in effects) and row[16] == 0x40
        for k in effects:
            effect, a, b = row[71 + k], row[86 + k], row[89 + k]
            if nearby and a in (38, 8):
                a = 25
            # 4.1557 the aura the script hooks (SCRIPTED_TARGET_CREATES): the item comes from the script, the aura is not kept.
            if scripted_create and effect == 6 and (a in UNIT_TARGETS or (a == 38 and spell in SCRIPTED_NEARBY_TARGET_CREATES)) and not b:  # 4.1762 or 38
                unit = True
                continue
            # 4.1762 or the SCRIPT_EFFECT the SpellScript handles at the aimed unit (spell_hawk_hunting's HandleScriptEffect).
            if scripted_create and effect == 77 and a in UNIT_TARGETS and not b:
                unit = True
                continue
            # 4.1178 or TARGET_UNIT_NEARBY_ENTRY with the explicit unit as B (the Sparking Nether Crystal 38762).
            if effect == 3 and ((a in UNIT_TARGETS and b in (0, 38)) or (a == 38 and b in UNIT_TARGETS)):
                unit = True
            elif effect in (90, 134) and a == 1 and not b and row[110 + k]:
                credits.append(row[110 + k])
            # 4.1196 an APPLY_AURA of SPELL_AURA_DUMMY (4) no script handles (the spell is unscripted): nothing.
            elif effect == 6 and row[95 + k] == 4 and (a in UNIT_TARGETS or a == 1) and b in (0, 1):
                unit = unit or a in UNIT_TARGETS
            # 4.1357 an APPLY_AURA on the explicit creature (Spell::EffectApplyAura, one aura of the spell's duration): a stun
            # (MOD_STUN 12) or root (MOD_ROOT 26) holds it; a TRANSFORM (56), MOD_SCALE (61) or PERIODIC_DUMMY (226, no
            # script) changes nothing the realm keeps but the aura itself - its presence, which CONDITION_AURA, the
            # SmartAI HAS_AURA rows and the rules' aura checks read (the transform's model and the scale are not shown).
            elif effect == 6 and row[95 + k] in ITEM_TARGET_AURAS and a in UNIT_TARGETS and not b and \
                    (target_aura is None or target_aura['control'] == 0 or ITEM_TARGET_AURAS[row[95 + k]] == 0):
                control = ITEM_TARGET_AURAS[row[95 + k]]
                duration = durations.get(row[40])
                ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
                if not row[40] or (ms <= 0 and ms != -1) or ms > 3600000:
                    break
                if target_aura is None:
                    target_aura = {'control': 0, 'durationMs': 0 if ms == -1 else ms}
                target_aura['control'] = max(target_aura['control'], control)
                unit = True
            # 4.1911 MOD_DAMAGE_PERCENT_DONE (79) on the creature, one die, of a school mask: its damage done changes by the
            # amount while the aura holds (the Attuned Dampener's -25 % of every school on Araj) - the aura's damagePct.
            elif effect == 6 and row[95 + k] == 79 and a in UNIT_TARGETS and not b and row[74 + k] <= 1 and \
                    0 < row[110 + k] <= 127 and (target_aura is None or 'damagePct' not in target_aura):
                amount = (row[80 + k] - (1 << 32) if row[80 + k] & 0x80000000 else row[80 + k]) + 1
                duration = durations.get(row[40])
                ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
                if not row[40] or ms <= 0 or ms > 3600000 or not -100 <= amount <= 1000 or not amount:
                    break
                if target_aura is None:
                    target_aura = {'control': 0, 'durationMs': ms}
                target_aura.update({'damagePct': amount, 'damageSchool': row[110 + k]})
                unit = True
            # 4.1911 PERIODIC_DAMAGE_PERCENT (89) on the creature: every amplitude it takes the percentage of its maximum
            # health (HandlePeriodicDamageAurasTick's PCT arm) while the aura holds (the Phase Disruptor's 1 % a second).
            elif effect == 6 and row[95 + k] == 89 and a in UNIT_TARGETS and not b and row[74 + k] <= 1 and \
                    100 <= row[98 + k] <= 600000 and (target_aura is None or 'holderPct' not in target_aura):
                amount = (row[80 + k] - (1 << 32) if row[80 + k] & 0x80000000 else row[80 + k]) + 1
                duration = durations.get(row[40])
                ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
                if not row[40] or ms <= 0 or ms > 3600000 or not 0 < amount <= 100:
                    break
                if target_aura is None:
                    target_aura = {'control': 0, 'durationMs': ms}
                target_aura.update({'holderPct': amount, 'holderMs': row[98 + k]})
                unit = True
            # P15 TRIGGER_SPELL (64) at the nearby creature whose triggered spell CREATE_ITEMs for the caster (TARGET_UNIT_NEARBY_ENTRY 38
            # with the caster as B, an unscripted spell: Spell::EffectCreateItem reaches the player among its targets): the Heavy Leaden
            # Collection Phial's Collecting Fallout 12709 -> Empty Heavy Phial 11637 makes High Potency Radioactive Fallout 9365 beside
            # an Irradiated Slime / Horror (The Only Cure is More Green Glow 2962).
            elif effect == 64 and a in UNIT_TARGETS and not b and nested_create is None and row[116 + k] != spell and \
                    nested_item_create(row[116 + k], factions, conditions) is not None:
                nested_create = (row[116 + k],) + nested_item_create(row[116 + k], factions, conditions)
                unit = True
            # P15 the Radiation Poisoning (11638) the same phial casts at its user: a PARTY area aura (APPLY_AREA_AURA_PARTY 35, an
            # attack-speed slow and a periodic damage, 15 yd) that nothing in a quest reads. GERATEN: NOT KEPT - the character takes
            # no radiation damage or slow from the phial (the AC aura's damage is not reproduced here).
            elif effect == 64 and a == 1 and not b and row[116 + k] in INERT_PHIAL_AURAS and \
                    any(row[71 + j] == 64 and row[86 + j] == 38 for j in effects):
                pass
            # 4.1359 TRIGGER_MISSILE / TRIGGER_SPELL (32 / 64) at the explicit unit whose triggered spell only reaches it
            # (inert_hit_spell): Spell::EffectTriggerMissileSpell casts it at the hit unit, which hears it as well (SGM-3).
            elif effect in (32, 64) and a in UNIT_TARGETS and not b and row[116 + k] and row[116 + k] != spell and \
                    inert_hit_spell(row[116 + k], factions) and len(extra_hits) < 2:
                extra_hits.append(row[116 + k])
                unit = True
            # 4.1358 PERIODIC_TRIGGER_SPELL (23) on the creature whose triggered spell does nothing but reach it (a DUMMY,
            # an aura dummy or an unscripted SCRIPT_EFFECT at the holder): every tick the holder hears it (SpellHit,
            # AuraEffect::HandlePeriodicTriggerSpellAuraTick) - the Tangled Skein Thrower's 51173 on the Plagued Sprayer.
            elif effect == 6 and row[95 + k] == 23 and a in UNIT_TARGETS and not b and row[98 + k] and \
                    (inert_hit_spell(row[116 + k], factions, channel=bool(row[5] & 0x44)) or periodic_harvest(row[116 + k], factions)) and \
                    (target_aura is None or 'periodicSpellId' not in target_aura):
                duration = durations.get(row[40])
                ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
                if not row[40] or (ms <= 0 and ms != -1) or ms > 3600000 or not 100 <= row[98 + k] <= 600000:
                    break
                if target_aura is None:
                    target_aura = {'control': 0, 'durationMs': 0 if ms == -1 else ms}
                target_aura.update({'periodicSpellId': row[116 + k], 'periodicMs': row[98 + k]})
                harvest = periodic_harvest(row[116 + k], factions)
                if harvest:  # 4.1415
                    target_aura.update({'periodicCreateItem': harvest, 'periodicKill': True})
                unit = True
            # 4.1837 SPELL_EFFECT_THREAT (63) at the explicit unit (Spell::EffectThreat: the creature adds the caster to its
            # threat list by the effect's amount) - the Orb of Illusion's 5513 beside its dummy.
            elif effect == 63 and a in UNIT_TARGETS and not b and spell not in factions.scripted_spells:
                bp = row[80 + k] - (1 << 32) if row[80 + k] & 0x80000000 else row[80 + k]
                threat = max(1, bp + max(1, row[74 + k]))
                unit = True
            # 4.1857 SPELL_EFFECT_SCHOOL_DAMAGE (2) at the explicit unit of an unscripted spell (Spell::EffectSchoolDmg: no
            # hard-coded case for these ids; CalculateSpellDamage rolls basePoints + 1 .. basePoints + dieSides, no points per
            # level here): the hit creature takes that damage before it hears the spell (Spell::DoAllEffectOnTarget deals the
            # damage, then calls AI()->SpellHit) - the Soul Gem's Yenniku's Release 3607. Deviation: the caster's spell power
            # (SpellDamageBonusDone) and the target's resistances and absorbs (CalcAbsorbResist) are not applied.
            elif effect == 2 and a in UNIT_TARGETS and not b and spell not in factions.scripted_spells and \
                    school_damage is None and not row[77 + k]:
                bp = row[80 + k] - (1 << 32) if row[80 + k] & 0x80000000 else row[80 + k]
                low = bp + (1 if row[74 + k] else 0)
                high = bp + max(row[74 + k], 0)
                if low < 1 or high > 1000000:
                    break
                school_damage = (low, max(low, high))
                unit = True
            # 4.1355 a SCRIPT_EFFECT (77) at the explicit unit that nothing handles (no SpellScript, no spell_scripts row, not
            # Spell::EffectScriptEffect's own switch): nothing beside the dummy the target hears (the Booterang 40742).
            elif effect == 77 and a in UNIT_TARGETS and not b and spell not in factions.scripted_spells and \
                    not factions.spell_script_rows.get(spell | k << 24) and spell not in SCRIPT_EFFECT_CODED_LOCAL():
                unit = True
            # 4.1189 CREATE_ITEM for the caster (Spell::EffectCreateItem: a player target only) - at the caster, or
            # at the explicit unit with the caster as B (the unit then the spell's aimed target).
            elif effect == 24 and row[107 + k] and ((a in (0, 1) and not b) or (a in UNIT_TARGETS and b == 1)):
                creates.append(k)
                unit = unit or a in UNIT_TARGETS
            # 4.1449 FORCE_CAST (140) at the explicit unit of a spell whose every effect is one of the target auras above
            # at its own caster (Spell::EffectForceCast: the hit unit casts it on itself) - the aura lands on the target as
            # if applied there, of the triggered spell's duration (the Sage's Lightning Rod's 46432 -> 46441, a stun).
            elif effect == 140 and a in UNIT_TARGETS and not b and row[116 + k] and row[116 + k] != spell and \
                    forced_self_aura(row[116 + k], factions, durations) is not None and \
                    (target_aura is None or target_aura['control'] == 0):
                control, ms = forced_self_aura(row[116 + k], factions, durations)
                if target_aura is None:
                    target_aura = {'control': 0, 'durationMs': ms}
                target_aura['control'] = max(target_aura['control'], control)
                if not target_aura['durationMs'] or (ms and ms < target_aura['durationMs']):
                    target_aura['durationMs'] = ms
                unit = True
            # 4.1735 TRIGGER_MISSILE / TRIGGER_SPELL (32 / 64) at the caster whose triggered spell only reaches its unit
            # (inert_hit_spell) and that nothing hears (no condition, no SmartAI SPELLHIT or HAS_AURA row names it): the
            # caster's own marker, nothing the realm keeps - Incapacitate Maloric 63124 -> 63146 (an unscripted dummy aura on
            # the user; There's Something About the Squire 13654).
            # 4.1838 SUMMON_OBJECT_WILD (76) of a plain generic object (GAMEOBJECT_TYPE_GENERIC 5: no AI, no script, nothing
            # names it) at the target's spot: a banner the realm does not keep (Ebon Blade Banner 23301 -> 192180).
            elif effect == 76 and decorative_object(row[110 + k], tables):
                # 4.1845 at the explicit unit's random point (TARGET_UNIT_TARGET_ANY 25 / TARGET_DEST_TARGET_RANDOM 74): the
                # spell aims at that unit, which hears it (SmartAI::SpellHit) - the Warsong Banner 45742 at the dead Magmothregar.
                unit = unit or (a in UNIT_TARGETS and b == 74)
            elif effect in (32, 64) and a == 1 and not b and row[116 + k] and row[116 + k] != spell and \
                    inert_hit_spell(row[116 + k], factions) and row[116 + k] not in conditions and \
                    not any(r['event_type'] in (8, 23, 24) and r['event_param1'] == row[116 + k] for r in tables.get('smart_scripts', ())):
                pass
            else:
                break
        else:
            # 4.1305 the reagents (Spell::CheckItems / TakeReagents), as item_use_creates reads them.
            reagents = [(row[52 + k], row[60 + k]) for k in range(8) if 0 < row[52 + k] < 0x80000000 and 0 < row[60 + k] < 0x80000000]
            # 4.1329 Spell::CheckItems' Totem: the item in use itself is held (the Curative Animal Salve's 19512).
            totems = [t for t in (row[50], row[51]) if t and t != item['entry']]
            # 4.1355 an AreaGroupId (column 224) is the runtime's check (record areaGroupId), as for the use events.
            # 4.1910 a spell focus is the record's focus (its spawns), as for the use events; none placed (or too many): refused.
            focus = focus_spawns.get(row[18], []) if row[18] else []
            if not unit or (row[16] and not dest_area) or totems or row[222] or row[223] or \
                    any(n >= 256 for _, n in reagents) or (row[18] and (not focus or len(focus) > MAX_FOCUS_OBJECTS)):
                continue
            crows = conditions.get(spell, ())
            if nearby:
                # 4.1837 a CONDITION_NEAR_CREATURE (29) on the caster for an entry the nearby target names, at least the
                # spell's range: the nearby target in range is that creature in reach (The Inventor's Disk's Databank).
                rng0 = ranges.get(row[46])
                reach0 = max(_float(rng0[3]), _float(rng0[4])) if rng0 else 5.0
                named = {c['conditionvalue2'] for c in crows if c['sourcetypeorreferenceid'] == 13 and
                         c['conditiontypeorreference'] == 31 and c['conditionvalue1'] == 3 and not c['negativecondition']}
                crows = [c for c in crows if not (c['sourcetypeorreferenceid'] == 17 and c['conditiontypeorreference'] == 29 and
                                                  not c['negativecondition'] and c['conditiontarget'] == 0 and
                                                  not c['conditionvalue3'] and c['conditionvalue1'] in named and
                                                  c['conditionvalue2'] >= reach0)]
            rules = target_rules(crows)
            if rules is not None and nested_create:
                # P15 the triggered spell finds its own nearby creature (its own conditions): only the entries both name can make
                # the item. GERATEN: the triggered spell's nearby search is taken at the use spell's range from the caster.
                inner = target_rules(conditions.get(nested_create[0], ()))
                names = {r['entry'] for r in inner or () if r.get('entry')}
                rules = [r for r in rules if r.get('entry') in names] if names else None
            if rules is None or (row[17] and not rules):
                continue
            if nearby and not any(r['entry'] for r in rules):
                continue  # 4.1837 a nearby target the conditions do not name by entry
            # 4.1357 an aura only on the creatures the conditions name (a quest tool): an unrestricted item spell with an
            # aura is a combat spell the character's spell path casts (Large Rope Net, Tidal Charm).
            if target_aura is not None and not any(r['entry'] for r in rules):
                continue
            # 4.1857 likewise a school damage only on the creatures the conditions name (a quest tool's hit).
            if school_damage is not None and not any(r['entry'] for r in rules):
                continue
            # 4.1189 a CONDITION_ALIVE on the target: every rule the same state, the attribute's dead target agreeing.
            some = sum('alive' in r for r in rules)
            alive = {r.pop('alive') for r in rules if 'alive' in r}
            if len(alive) > 1 or 0 < some < len(rules):
                continue
            dead = bool(row[6] & 1)  # SPELL_ATTR2_CAN_TARGET_DEAD
            if alive and next(iter(alive)) == dead:
                continue  # a corpse the spell cannot aim at
            # 4.1189 SPELL_ATTR2_CAN_TARGET_DEAD lets the spell aim at a corpse or a living unit; the condition names one.
            either = dead and not alive
            dead = dead and not (alive and next(iter(alive)))
            if len({row[107 + k] for k in creates}) > 1:
                continue
            rng = ranges.get(row[46])
            reach = max(_float(rng[3]), _float(rng[4])) if rng else 5.0
            cooldown = max(row[29], row[30], max(0, item[f'spellcooldown_{slots[0]}']), max(0, item[f'spellcategorycooldown_{slots[0]}']))
            out[item['entry']] = {'spellId': spell, 'schoolMask': row[225] & 0x7f or 1, 'range': round(min(max(reach, 1.0), 100.0), 2),
                                  'rules': rules, 'dead': dead, 'credits': credits[:2], **({'eitherState': True} if either else {}),
                                  'consume': charges < 0, 'cooldownMs': min(cooldown, 86400000)}
            if reagents:
                out[item['entry']]['reagents'] = [{'itemId': r, 'count': n} for r, n in reagents]
            if row[224]:
                out[item['entry']]['areaGroupId'] = row[224]  # 4.1355
            if nearby:
                out[item['entry']]['nearby'] = True  # 4.1837
            if focus:
                out[item['entry']]['focus'] = focus  # 4.1910
            if threat:
                out[item['entry']]['threat'] = min(threat, 100000)  # 4.1837
            if school_damage:
                out[item['entry']]['damage'] = {'low': school_damage[0], 'high': school_damage[1]}  # 4.1857
            if target_aura is not None:
                out[item['entry']]['targetAura'] = target_aura  # 4.1357
            if extra_hits:
                out[item['entry']]['hitSpells'] = extra_hits  # 4.1359
            if entry_updates:
                out[item['entry']]['entryUpdates'] = [dict(u) for u in entry_updates]
            if caster_gender_auras:
                out[item['entry']]['casterAuraByGender'] = list(caster_gender_auras)  # 4.1845
            if creates:
                bp, die = row[80 + creates[0]], row[74 + creates[0]]
                bp = bp - (1 << 32) if bp & 0x80000000 else bp
                out[item['entry']].update({'createItem': row[107 + creates[0]], 'createCount': min(max(1, bp + die), 255)})
            elif nested_create:
                out[item['entry']].update({'createItem': nested_create[1], 'createCount': nested_create[2]})  # P15
            elif scripted_create:
                out[item['entry']].update(scripted_create)  # 4.1557
    return out


def recipe_kill_credits(factions: Factions):
    """4.1222: the entries a recipe's KILL_CREDIT / KILL_CREDIT2 at the caster gives (Spell::EffectKillCredit),
    for a recipe of CREATE_ITEM and that credit alone - the shape include/game/local_spell_import.hpp imports."""
    abilities = {row[2] for row in dbc_rows(factions.dbc / 'SkillLineAbility.dbc').values()}
    out = set()
    for sid in abilities:
        row = factions.spells.get(sid)
        if row is None:
            continue
        kinds = [(row[71 + k], row[86 + k], row[89 + k], row[110 + k]) for k in range(3) if row[71 + k]]
        credit = [m for e, a, b, m in kinds if e in (90, 134) and a == 1 and not b and 0 < m < 0x80000000]
        if len(credit) == 1 and len(kinds) == 2 and any(e == 24 for e, _, _, _ in kinds):
            out.add(credit[0])
    return out


def reward_sources(tables, quest_ids):
    """2.94: item -> the AllowableRaces masks of the given quests that reward
    it (RewardItem[4] / RewardChoiceItemId[6]; Player::RewardQuest stores it)."""
    out = defaultdict(set)
    for q in tables['quest_template']:
        if q['id'] not in quest_ids:
            continue
        # 4.1182 and its source item (StartItem: Player::GiveQuestSourceItem at the acceptance; only abandoning
        # takes it back, TakeQuestSourceItem) - Mea Culpa's Brazier for Return to Bodley.
        for column in [f'rewarditem{i}' for i in range(1, 5)] + [f'rewardchoiceitemid{i}' for i in range(1, 7)] + ['startitem']:
            if q.get(column, 0) > 0:
                out[q[column]].add(max(0, q['allowableraces']))
    # P15 and its reward letter's items (quest_template_addon RewardMailTemplateId: Player::RewardQuest's MailDraft of the
    # template, mail_loot_template; the realm sends it, reward_mails / mail_ok) - Urgent Delivery's (9671) letter 180 with
    # The Bloodcurse Legacy's (9672) starting item 24132.
    letters = mail_letter_items()
    for a in tables['quest_template_addon']:
        if a['id'] in quest_ids and a.get('rewardmailtemplateid', 0) in letters:
            race = next((max(0, q['allowableraces']) for q in tables['quest_template'] if q['id'] == a['id']), 0)
            for item in letters[a['rewardmailtemplateid']]:
                out[item].add(race)
    return {item: frozenset(races) for item, races in out.items()}


_MAIL_LETTER_ITEMS = {}


def mail_letter_items():
    """P15 mail template -> the items of its mail_loot_template rows when every row is sure (reward_mails' rule)."""
    if not _MAIL_LETTER_ITEMS:
        import hashlib
        data = QUEST_MAIL_ARCHIVE.read_bytes()
        if hashlib.sha256(data).hexdigest() != QUEST_MAIL_SHA256:
            raise ValueError('Unexpected quest mail archive')
        with tempfile.TemporaryDirectory() as directory, tarfile.open(QUEST_MAIL_ARCHIVE) as tar:
            tar.extract('mail_loot_template.sql', directory, filter='data')
            rows = list(sql_rows(Path(directory) / 'mail_loot_template.sql', 'mail_loot_template'))
        bad = set()
        for r in rows:
            if r['reference'] or r['groupid'] or r['chance'] != 100 or not r['lootmode'] & 1 or r['item'] <= 0 or \
                    not 0 < r['mincount'] <= r['maxcount'] or r['mincount'] != r['maxcount']:
                bad.add(r['entry'])
            _MAIL_LETTER_ITEMS.setdefault(r['entry'], []).append(r['item'])
        for entry in bad:
            _MAIL_LETTER_ITEMS.pop(entry, None)
        _MAIL_LETTER_ITEMS.setdefault(0, [])
    return _MAIL_LETTER_ITEMS


def previous_closure(records, kept_quests):
    """The candidates whose previous quest (either sign) is kept or itself
    kept - the rule patch() applies (2.94: also the reward fixpoint's)."""
    added = set(records)
    while True:
        remove = {qid for qid in added if records[qid][2] and records[qid][2] not in kept_quests and records[qid][2] not in added}
        if not remove:
            return added
        added -= remove


def contact_gap(tables):
    """2.95: why a quest has no starter or ender the realm places - the
    per-quest refusal detail (the plan's "exclusions justified one by one"):
    (quest id, 'starter' | 'ender') -> reason. A creature contact is
    classified by its spawns (none: a script summons it; instance maps only;
    only world-event spawns - an event the reference calendar never starts
    (start = end, or ended before 2026) or one the realm does not run), an
    object contact by its template (a C++ script, SmartGameObjectAI) or its
    placement."""
    instances = {r['map'] for r in tables.get('instance_template', ())}
    events = {r['evententry']: r for r in tables.get('game_event', ())}
    guid_events = defaultdict(set)
    for r in tables.get('game_event_creature', ()):
        guid_events[r['guid']].add(r['evententry'])
    spawns = defaultdict(list)
    for c in tables.get('creature', ()):
        spawns[c['id1']].append(c)
    objects = {r['entry']: r for r in tables['gameobject_template']}
    placed_objects = defaultdict(list)
    for g in tables['gameobject']:
        placed_objects[g['id']].append(g)

    def disabled(event):
        row = events.get(abs(event))
        if not row:
            return True
        start, end = str(row.get('start_time') or ''), str(row.get('end_time') or '')
        return bool(start) and (start == end or bool(end and end < '2026'))

    def creature(entry):
        rows = spawns.get(entry, [])
        if not rows:
            return 'never spawned (a script summons it)'
        world = [r for r in rows if r['map'] not in instances]
        if not world:
            return 'only in instances'
        tied = [guid_events.get(r['guid'], set()) for r in world]
        if all(tied):
            if all(disabled(e) for t in tied for e in t):
                return 'only in a world event the reference calendar never starts'
            return 'only in a world event the realm does not run'
        return 'spawned, but not a creature the catalog places'

    def game_object(entry):
        t = objects.get(entry)
        if not t:
            return 'object without a template'
        if (t['scriptname'] and t['scriptname'] not in PORTED_QUESTGIVER_OBJECTS) or (t['ainame'] and t['ainame'] != 'SmartGameObjectAI'):
            return 'object with a C++ script'
        if t['ainame'] == 'SmartGameObjectAI':
            return 'object with SmartGameObjectAI rows (object scripts: package 16)'
        rows = placed_objects.get(entry, [])
        if not rows:
            return 'object never placed'
        if all(r['map'] in instances for r in rows):
            return 'object only in instances'
        return 'object outside the baseline phase, calendar or pool'

    contacts = {'starter': defaultdict(set), 'ender': defaultdict(set)}
    for side, table, kind in (('starter', 'creature_queststarter', 'c'), ('ender', 'creature_questender', 'c'),
                              ('starter', 'gameobject_queststarter', 'o'), ('ender', 'gameobject_questender', 'o')):
        for r in tables[table]:
            contacts[side][r['quest']].add((kind, r['id']))

    # 3.32: the event quest starters (GameEventMgr::UpdateEventQuests).
    event_contacts = defaultdict(set)
    for table, kind in (('game_event_creature_quest', 'c'), ('game_event_gameobject_quest', 'o')):
        for r in tables.get(table, ()):
            event_contacts[r['quest']].add((kind, r['id'], r['evententry']))

    def gap(qid, side):
        found = contacts[side].get(qid)
        if not found and side == 'starter' and event_contacts.get(qid):
            rows = event_contacts[qid]
            if all(disabled(e) for _, _, e in rows):
                return 'starter only in a world event the reference calendar never starts'
            if not any(e in SCHEDULED_EVENTS for _, _, e in rows):
                return 'starter only in a world event the realm does not run'
            found = {(kind, e) for kind, e, event in rows if event in SCHEDULED_EVENTS}
        if not found:
            return 'no starter (a script or spell offers it)' if side == 'starter' else 'no ender (a script completes it)'
        return side + ' ' + sorted(creature(e) if kind == 'c' else game_object(e) for kind, e in found)[0]
    return gap


def area_quest_completes(include: Path):
    """4.1647 the quests a spell_area QUEST_COMPLETE spell completes when its autocast row fits the character
    (include/game/local_area_quest_completes_generated.inc, generate_area_auras.py; the runtime's updateAreaAuras)."""
    path = include / 'local_area_quest_completes_generated.inc'
    if not path.exists():
        return frozenset()
    return frozenset(int(m.group(2)) for m in re.finditer(r'^\{(\d+)u,(\d+)u\}', path.read_text(), re.M))


def candidates(catalog: Path, tables, factions: Factions, credited=frozenset(), event_credited=frozenset()):
    global POOLED_QUESTS
    POOLED_QUESTS = _pooled_quests()
    hostile_ports = port_hostile()  # 4.1263
    quests = read_pack(catalog / 'quests.pack')
    npcs = read_pack(catalog / 'npcs.pack')
    items = read_pack(catalog / 'items.pack')
    spawned = {row[1] for rows in read_spawns(catalog).values() for row in rows}
    # 4.1418 and the alternates the placed spawns roll (Creature::GetRandomId over id1, id2, id3;
    # patch_alternate_spawns.py's local_spawn_alternates_generated.inc).
    alternates = HERE.parent.parent / 'include/game/local_spawn_alternates_generated.inc'
    if alternates.exists():
        for line in alternates.read_text().splitlines():
            if line.startswith('{'):
                spawned |= {int(v.rstrip('u')) for v in line.strip('{},').split(',')[1:]} - {0}
    # 4.1442 and the spawns only a heroic / 25-player mode has (the runtime places them in that mode, 4.1054).
    from patch_instance_catalog import harder_mode_spawn_entries
    spawned |= harder_mode_spawn_entries(HERE.parent.parent / 'include/game')
    live = {e for e, v in npcs.items() if e in spawned and not v.get('summonOnly')}
    live |= {e for e in wintergrasp_creatures() if e in npcs}  # 4.1265 BattlefieldWG's keep and camp creatures
    # 4.1068 the creatures an installed script summons (the generator report's summonEntries, defined by
    # patch_summon_catalog.py): their
    # creature_loot_template drops at their death (4.1057 Creature::generateLoot) and their kills count.
    npc_report = HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    summon_entries = set(json.loads(npc_report.read_text()).get('summonEntries', ())) if npc_report.exists() else set()
    # 4.1271 or a defined creature no spawn places that an installed script summons (the Manaforge control consoles).
    summoned = {e for e, v in npcs.items() if (v.get('summonOnly') or e not in spawned) and e in summon_entries}
    summoned |= {e for e in WIND_STONE_SUMMONS if e in npcs}  # 4.1408 the Wind Stones' summons
    summoned |= {e for e in GO_SCRIPT_SUMMONS if e in npcs}  # 4.1444 the ported goobers' summons
    summoned |= {e for e in TRIGGER_SCRIPT_SUMMONS if e in npcs}  # 4.1629
    summoned |= {e for e in SKIN_SCRIPT_SUMMONS if e in npcs}  # 4.1841
    summoned |= {e for e in INSTANCE_PORT_SUMMONS if e in npcs}  # P15
    summoned |= {e for e in VEHICLE_ABILITY_SUMMONS if e in npcs}  # 4.1430 the ported vehicle abilities' summons
    # 4.1730 and the summons of the scripted vehicle bar's summon table (local_vehicle_scenes.inc kLocalVehicleSummons, 4.1614:
    # the Eidolon Watcher's Bloody Meat 31119, the Scarlet Cannon's Skeletal Gryphon 28864) - read from the runtime table.
    vehicle_scenes = HERE.parent.parent / 'include/game/local_vehicle_scenes.inc'
    if vehicle_scenes.exists():
        table = re.search(r'kLocalVehicleSummons\[\]\s*=\s*\{(.*?)\n\};', vehicle_scenes.read_text(), re.S)
        if table:
            summoned |= {int(m.group(1)) for m in re.finditer(r'\{\d+u,\s*\d+u,\s*(\d+)u,', table.group(1))} & set(npcs)
    # 4.1436 and the accessories the placed vehicles carry (Vehicle::InstallAllAccessories; the runtime's
    # local_vehicle_accessories.inc): the Hyldsmeet Drakeriders on their proto-drakes.
    accessories = HERE.parent.parent / 'include/game/local_vehicle_accessories_generated.inc'
    if accessories.exists():
        for line in accessories.read_text().splitlines():
            if line.startswith('{'):
                entry = int(line.strip('{},').split(',')[1].rstrip('u'))
                if entry in npcs:
                    summoned.add(entry)
    # 4.1162 the events a catalog item's use runs (item_use_events): their summons are in the
    # world, their kill credits and quest events reach the user.
    manifest_maps_early = json.loads((catalog / 'manifest.json').read_text()).get('maps', [])
    events_info = event_report()
    # 4.1186 with the goobers' own spells (data10), goober_objects' useSpell.
    goober_spells = {t['data10'] for t in tables['gameobject_template'] if t['type'] == 10 and t['data10'] > 0}
    goober_spells |= set(smart_state_cast_buttons(tables).values())  # 4.1814 the SmartAI buttons' casts at the user
    use_events = item_use_events(tables, factions, set(events_info), {m['id'] for m in manifest_maps_early},
                                 {m['id'] for m in manifest_maps_early if m.get('instanceMap')}, goober_spells)
    event_summons, event_credits, event_quests = set(), set(), set()
    # 4.1188 and a created item's side effects (item_use_creates 'side').
    for item, record in item_use_creates(tables, factions, {m['id'] for m in manifest_maps_early},
                                         {m['id'] for m in manifest_maps_early if m.get('instanceMap')}).items():
        if 'side' in record:
            use_events.setdefault(item, record['side'])
    use_events = {item: record for item, record in use_events.items()
                  if all(r['itemId'] in items for r in record.get('reagents', ())) and
                  all(t in items for t in record.get('totems', ()))}  # 4.1192 its reagents catalog items (4.1694 and its totems)
    used_events = {record['eventId'] for item, record in use_events.items() if item in items and 'eventId' in record}
    event_quests |= {q for item, record in use_events.items() if item in items for q in record.get('questComplete', ())}
    event_quests |= {record['tameQuest'] for item, record in use_events.items() if item in items and 'tameQuest' in record}  # 4.1297
    # 4.1164 the goobers' and chests' events (their use / looting runs them).
    manifest = json.loads((catalog / 'manifest.json').read_text())
    instance_maps = {m['id'] for m in manifest.get('maps', []) if m.get('instanceMap')}
    chests, chest_items = quest_chests(tables, items, instance_maps, factions.locks, set(events_info), chest_trap_summons(factions))
    goobers = goober_objects(tables, instance_maps, factions.locks, set(events_info), chest_trap_summons(factions))  # 4.1431
    # 4.1407 a key whose on-use spell is OPEN_LOCK at the object and QUEST_COMPLETE at the caster (beside an unhandled or
    # handled SEND_EVENT): the use with the key completes that quest (Spell::EffectQuestComplete) and spends a key of
    # negative charges. Without such a spell the key only opens.
    item_rows = {r['entry']: r for r in tables['item_template']}
    for entry in list(goobers):
        for record in goobers[entry]:
            key = record.pop('keySpellCheck', 0)
            it = item_rows.get(key)
            if not it or it['spelltrigger_1'] != 0 or it['spellid_1'] <= 0:
                continue
            row = factions.spells.get(it['spellid_1'])
            if row is None or it['spellid_1'] in factions.scripted_spells or row[18] or row[50] or row[51]:
                continue
            effects = [k for k in range(3) if row[71 + k]]
            opens = [k for k in effects if row[71 + k] == 33 and (row[86 + k], row[89 + k]) == (23, 0)]
            completes = [k for k in effects if row[71 + k] == 16 and (row[86 + k], row[89 + k]) in ((1, 0), (0, 0)) and row[110 + k] > 0]
            events_ = [k for k in effects if row[71 + k] == 61]
            if len(opens) == 1 and len(completes) == 1 and len(opens) + len(completes) + len(events_) == len(effects):
                record['keyQuest'] = row[110 + completes[0]]
                if it['spellcharges_1'] < 0:
                    record['keyConsume'] = True
    # 4.1403 a ported OnGossipHello's create spell: its one CREATE_ITEM at the user (TARGET_UNIT_TARGET_ANY / CASTER).
    for entry in list(goobers):
        for record in goobers[entry]:
            spell = record.pop('createSpell', 0)
            if not spell:
                continue
            row = factions.spells.get(spell)
            creates = [k for k in range(3) if row and row[71 + k] == 24 and (row[86 + k], row[89 + k]) in ((25, 0), (1, 0), (0, 0)) and row[107 + k]]
            # 4.1742 an ACTIVATE_OBJECT (86) at the used object beside it (TARGET_UNIT_CASTER_AREA... / GAMEOBJECT_SRC_AREA 51):
            # the forge's animation, nothing kept.
            animations = [k for k in range(3) if row and row[71 + k] == 86 and row[89 + k] == 51]
            reagents = [(row[52 + i], row[60 + i]) for i in range(8) if row and row[52 + i] > 0 and row[60 + i] > 0] if row else []
            if row is None or spell in factions.scripted_spells or len(creates) != 1 or \
                    any(row[71 + k] and k not in creates and k not in animations for k in range(3)) or len(reagents) > 1 or \
                    (reagents and reagents[0][0] not in items):
                goobers[entry] = [r for r in goobers[entry] if r is not record]
                continue
            count = max(1, struct.unpack('<i', struct.pack('<I', row[80 + creates[0]]))[0] + row[74 + creates[0]])
            record['createItem'] = {'itemId': row[107 + creates[0]], 'count': min(count, 20)}
            if reagents:
                record['createItem'].update({'costItem': reagents[0][0], 'costCount': min(reagents[0][1], 250)})  # 4.1742
        if not goobers[entry]:
            del goobers[entry]
    # 4.1403 item -> the goober entries whose use creates it (an item source like a quest chest).
    goober_created = defaultdict(list)
    for entry, records in goobers.items():
        for record in records:
            if record.get('createItem'):
                goober_created[record['createItem']['itemId']].append(entry)
    # 4.1422 and the world events' item goobers (event_item_goobers, placed by the writer while their event runs): the
    # capitals' Midsummer flames.
    event_goober_items = {r['createItem']['itemId'] for r in event_item_goobers(tables, instance_maps, factions, items, factions.locks)}
    # 4.1173 the goobers installed SmartAI rows summon (the generator report's objects): entry -> name.
    placed_objects = set(json.loads(npc_report.read_text()).get('objects', ())) if npc_report.exists() else set()
    summoned_goobers = {t['entry']: clean(t['name'])[:96] or 'Object' for t in tables['gameobject_template']
                        if t['entry'] in placed_objects and t['type'] == 10 and t['displayid']}
    # 4.1174 and an open-world goober the instance catalog carries as a usable world script object (its
    # SmartGameObjectAI installed, its lock open): the instance object path's KillCreditGO.
    # 4.1700 the objects a catalog item's ACTIVATE_OBJECT reaches (item use hitObjects): EffectActivateObject's GameObject::Use
    # by the caster gives a goober's KillCreditGO (the Plagued Proto-Drake Eggs of Aberrations 12925 / 13425).
    hit_objects = {o for item, record in use_events.items() if item in items for o in record.get('hitObjects', ())}
    if (catalog / 'iobjects.pack').exists():
        for r in read_pack(catalog / 'iobjects.pack').values():
            if r.get('kind') == 'goober' and r.get('world') and r['entry'] in hit_objects:
                summoned_goobers.setdefault(r['entry'], r['name'])  # 4.1700
            elif r.get('kind') == 'goober' and r.get('world') and r.get('usable'):
                summoned_goobers.setdefault(r['entry'], r['name'])
            # 4.1602 or an instance goober the instance catalog carries as usable (its SmartGameObjectAI installed or inert):
            # GameObject::Use GOOBER gives KillCreditGO after the script's GossipHello, which SmartGameObjectAI answers false -
            # the runtime's instance object use (local_gameplay.cpp: the quest gate, then objectiveCredit Object). The
            # Remains of Eva / Lucien Sarkhoff (Doctor Theolen Krastinov, the Butcher 5382), the Scarlet Archive (5251).
            elif r.get('kind') == 'goober' and r.get('usable') and r.get('questId', 0) >= 0:
                summoned_goobers.setdefault(r['entry'], r['name'])
    used_events |= {r['useEvent'] for r in chests.values() if 'useEvent' in r}
    used_events |= {r['useEvent'] for v in goobers.values() for r in v if 'useEvent' in r}
    goober_uses = [r['useSpell'] for v in goobers.values() for r in v if 'useSpell' in r]  # 4.1186
    used_events |= {u['eventId'] for u in goober_uses if 'eventId' in u}
    event_quests |= {q for u in goober_uses for q in u.get('questComplete', ())}
    # 4.1402 the location branches' group events and summons of a catalog item's use.
    for item, record in use_events.items():
        if item in items:
            event_quests |= {b['quest'] for b in record.get('branches', ()) if b['quest']}
            event_summons |= {b['summon'] for b in record.get('branches', ()) if b['summon']}
    used_events |= instance_object_events(catalog) & set(events_info)
    # 4.1963 and the TaxiPathNode events of the paths a catalog item's use flies (Spell::EffectSendTaxi at the user, the
    # runtime's itemSendTaxiPath; FlightPathMovementGenerator::DoEventIfAny runs each waypoint's arrival and departure
    # event) - the Stormcrow Amulet's As the Crow Flies (9718), Toalu'u's Spiritual Incense's Spiritual Insight (12028).
    used_events |= item_taxi_events(tables, factions, items) & set(events_info)
    for event in used_events:
        if event not in events_info:  # 4.1695 an event only an instance script answers (Urok's 4845, startEventScript): no event_scripts rows
            continue
        summons_, credits_, quests_ = events_info[event]
        event_summons |= summons_
        event_credits |= credits_
        event_quests |= quests_
    # 4.1175 and the creatures a catalog item's use summons (item_use_events creatureEntry).
    event_summons |= {record['creatureEntry'] for item, record in use_events.items() if item in items and record.get('creatureEntry')}
    event_summons |= {e for item, record in use_events.items() if item in items for e in record.get('creatureChoices', ())}  # 4.1780
    event_summons |= {u['creatureEntry'] for u in goober_uses if u.get('creatureEntry')}
    event_summons |= instance_object_summons(catalog)  # 4.1774 the usable instance goobers' data10 summons
    # 4.1431 and the creatures a goober's linked trap stands up as it is used (the Cursed Eggs' Malevolent Hatchlings).
    event_summons |= {r['trapSummon']['entry'] for v in goobers.values() for r in v if r.get('trapSummon')}
    # 4.1190 the kill credits a use spell gives its user.
    event_credits |= {e for item, record in use_events.items() if item in items for e in record.get('credits', ())}
    event_credits |= {record['expireEntry'] for item, record in use_events.items() if item in items and record.get('expireEntry')}  # 4.1398
    event_credits |= {e for u in goober_uses for e in u.get('credits', ())}
    # 4.1428 the possessed creatures' ported bar spells credit their possessor (POSSESS_PORT_CREDITS).
    event_credits |= {e for item, record in use_events.items() if item in items and record.get('creaturePossess')
                      for e in POSSESS_PORT_CREDITS.get(record.get('creatureEntry') or record.get('targetEntry') or
                                                        record.get('hitEntries', [0])[0], ())}  # 4.1629 or the possessed aimed creature (4.1993 or the nearest)
    event_credits |= {e for u in goober_uses if u.get('creaturePossess')
                      for e in POSSESS_PORT_CREDITS.get(u.get('creatureEntry') or u.get('hitEntries', [0])[0], ())}  # 4.1762 or the nearest possessed
    event_credits |= instance_object_credits(catalog)  # 4.1760 the usable instance goobers' data10 credits
    # 4.1760 and the items those bar spells create at the possessor (POSSESS_PORT_ITEMS).
    possess_items = {i for item, record in use_events.items() if item in items and record.get('creaturePossess')
                     for i in POSSESS_PORT_ITEMS.get(record.get('creatureEntry') or record.get('targetEntry'), ())}
    # 4.1333 and the vehicles a spell click summons and boards (patch_vehicle_catalog.py's summon clicks: Frostbite).
    clicks = HERE.parent.parent / 'include/game/local_vehicle_summon_clicks_generated.inc'
    if clicks.exists():
        event_summons |= {int(m) for m in re.findall(r'^\{\d+u,\d+u,(\d+)u,', clicks.read_text(), re.M)}
    # 4.1611 the items a spell click creates at the clicker (patch_vehicle_catalog.py's item clicks: the Ice Giant's Ice
    # Shard, the Primordial Hatchling) - a source while the clicked creature is placed.
    click_items = defaultdict(set)
    item_clicks = HERE.parent.parent / 'include/game/local_vehicle_item_clicks_generated.inc'
    if item_clicks.exists():
        for m in re.finditer(r'^\{(\d+)u,\d+u,(\d+)u,', item_clicks.read_text(), re.M):
            click_items[int(m.group(2))].add(int(m.group(1)))
    # 4.1333 a defined creature no spawn places counts as well (the Frosthound an item summons).
    summoned |= {e for e, v in npcs.items() if (v.get('summonOnly') or e not in spawned) and e in event_summons}
    event_quests |= {r['keyQuest'] for v in goobers.values() for r in v if r.get('keyQuest')}  # 4.1407
    # 4.1410 a quest its own SourceSpellID completes (QUEST_COMPLETE of the quest at the accepting character).
    for addon in tables['quest_template_addon']:
        srow = factions.spells.get(addon.get('sourcespellid', 0)) if addon.get('sourcespellid', 0) > 0 else None
        if srow is not None and addon['sourcespellid'] not in factions.scripted_spells and \
                any(srow[71 + k] == 16 and srow[110 + k] == addon['id'] and (srow[86 + k], srow[89 + k]) in ((1, 0), (0, 0), (22, 7), (22, 8)) for k in range(3)):
            event_quests.add(addon['id'])
    # 4.1459 the quests a ported instance quest-giver object's GossipHello completes (the Tablet of Theka's Spider God).
    from patch_instance_catalog import PORTED_QUESTGIVER_SCRIPTS
    event_quests |= set(PORTED_QUESTGIVER_SCRIPTS.values())
    event_quests |= port_event_quests()  # P15 an admitted area trigger port's AreaExploredOrEventHappens
    # P15 COMPANION_PROXIMITY_CREDITS: the listener spawned and the quest's own SourceSpellID force-casts the companion's summon.
    for listener, (companion, _, quest) in COMPANION_PROXIMITY_CREDITS.items():
        source = next((a.get('sourcespellid', 0) for a in tables['quest_template_addon'] if a['id'] == quest), 0)
        srow = factions.spells.get(source) if source > 0 else None
        forced = [factions.spells.get(srow[116 + k]) for k in range(3) if srow and srow[71 + k] == 140] if srow else []
        if listener in spawned and any(f is not None and any(f[71 + j] == 28 and f[110 + j] == companion for j in range(3)) for f in forced):
            event_quests.add(quest)
    event_credited = frozenset(event_credited) | event_quests
    templates = {r['entry']: r for r in tables['creature_template']}
    # 2.84: creature_template KillCredit1/2 - killing such a creature also
    # credits those entries (Player::KilledMonster).
    creditors = defaultdict(set)
    for t in templates.values():
        for credit in (t.get('killcredit1', 0), t.get('killcredit2', 0)):
            if credit:
                creditors[credit].add(t['entry'])
    addons = {r['id']: r for r in tables['quest_template_addon']}
    item_rows = {r['entry']: r for r in tables['item_template']}
    starters, enders = {}, {}
    # 4.1070 a quest giver an installed script summons offers and takes its quests too (its spawned ones first).
    for r in sorted(tables['creature_queststarter'], key=lambda r: (r['id'] not in live, r['quest'], r['id'])):
        if r['id'] in live or r['id'] in summoned:
            starters.setdefault(r['quest'], r['id'])
    for r in sorted(tables['creature_questender'], key=lambda r: (r['id'] not in live, r['quest'], r['id'])):
        if r['id'] in live or r['id'] in summoned:
            enders.setdefault(r['quest'], r['id'])
    # 2.70: item_template.StartQuest - the item that begins a quest.
    item_starters = {}
    # 4.1437 of several items that start one quest, one a loot table carries first (The Corrupter's Flayed Demon Skin 20310
    # drops; the older 6766 nothing does).
    looted_items = {r['item'] for name in ('creature_loot_template', 'gameobject_loot_template', 'reference_loot_template')
                    for r in tables.get(name, ())}
    for r in sorted(tables['item_template'], key=lambda r: (r['entry'] not in looted_items, r['entry'])):
        if r['startquest'] > 0 and r['entry'] in items:
            item_starters.setdefault(r['startquest'], r['entry'])
    # P14 r5 a quest a starting item begins whose creature giver only a script summons (the hostile Heart of Hakkar 15069
    # Molthor's list summons, faction 14, beside item 19802): the item stays the starter. GERATEN: AC offers both.
    for qid in [q for q, e in starters.items() if e not in live and q in item_starters]:
        del starters[qid]
    instance_chests =instance_chest_items(catalog)  # 3.33
    givers = quest_giver_objects(tables, instance_maps, factions.spells, installed_world_object_scripts(),
                                 installed_world_object_scripts(key='installed'))
    # 4.1729 and the open-world quest-giver objects the instance catalog places as script objects (iobjects.pack kind
    # 'questgiver', world: the Netherstorm manaforge consoles 183770 / 183956 / 184311 / 184312, whose SmartGameObjectAI the
    # generator installed - the gossip option starts the shutdown). Their one record stays in iobjects.pack, which carries the
    # quests the reference starts and ends there; marked like the instance givers so qobjects.pack gets no second copy.
    for entry in world_script_questgivers(catalog, installed_world_object_scripts(key='installed')):
        if entry not in givers:
            givers[entry].append({'instance': True, 'entry': entry})
    # 4.1730 and every quest-giver object the instance catalog places that stands from the start (instance_catalog_questgivers).
    for entry in instance_catalog_questgivers(catalog, tables):
        if entry not in givers:
            givers[entry].append({'instance': True, 'entry': entry})
    explore = factions.explore
    object_starters, object_enders = {}, {}
    # 4.1242 or a quest-giver object an installed row or cast summons (the generator report's objects; the runtime's
    # transientQuestgiver offers and takes the entry's quests): Artruis's Phylactery, the Suntara Stones.
    summoned_givers = summoned_questgiver_objects(tables)
    # 4.1730 or a quest-giver object a catalog item's use places (item_use_events objectEntry - LocalGameplay::placeObject, a
    # transient object the runtime's transientQuestgiver offers and takes; patch_object_catalog.item_object_entries carries its
    # template), when that item is the source item of a quest a placed creature starts (QUEST_TEMPLATE StartItem, given at the
    # acceptance): the Phial of Scrying's Scrying Bowl (5251 -> 10076, The Master's Glaive / The Twilight Camp 944 / 949).
    started_items = {r['startitem'] for r in tables['quest_template'] if r['startitem'] and r['id'] in starters}
    object_types = {t['entry']: t['type'] for t in tables['gameobject_template']}
    summoned_givers = summoned_givers | {record['objectEntry'] for item, record in use_events.items()
                                         if item in items and item in started_items and record.get('objectEntry') and
                                         object_types.get(record['objectEntry']) == 2}
    for r in sorted(tables['gameobject_queststarter'], key=lambda r: (r['id'] not in givers, r['quest'], r['id'])):
        if r['id'] in givers or r['id'] in summoned_givers:
            object_starters.setdefault(r['quest'], r['id'])
    for r in sorted(tables['gameobject_questender'], key=lambda r: (r['id'] not in givers, r['quest'], r['id'])):
        if r['id'] in givers or r['id'] in summoned_givers:
            object_enders.setdefault(r['quest'], r['id'])
    # 4.1437 (reverted) Player::GetNextQuest offers RewardNextQuest only when the ender also starts it (its own
    # creature_queststarter / gameobject_queststarter rows): a quest no creature, object or item starts is not offered by
    # the previous quest's ender - CHAIN_NEXT_PREVIOUS stays empty.
    CHAIN_NEXT_PREVIOUS.clear()
    # 3.32 GameEventMgr::UpdateEventQuests: while a world event runs, its
    # game_event_creature_quest / game_event_gameobject_quest rows join the
    # quest starters. A quest no permanent creature, item or object starts
    # takes the first starter of an event the reviewed content schedules:
    # ('c' | 'o', entry, event), offered only while that event runs.
    # 4.1338 the quests whose one availability condition of type CONDITION_ACTIVE_EVENT names a scheduled event.
    active_event_quests = {}
    by_quest = defaultdict(list)
    for r in tables.get('conditions', ()):
        if r['sourcetypeorreferenceid'] == 19 and r['conditiontypeorreference'] == 12:
            by_quest[r['sourceentry']].append(r)
    for quest_id, rows_ in by_quest.items():
        if len(rows_) == 1 and not rows_[0]['negativecondition'] and not rows_[0]['conditionvalue2'] and \
                rows_[0]['conditionvalue1'] in SCHEDULED_EVENTS:
            active_event_quests[quest_id] = rows_[0]['conditionvalue1']
    event_starters = {}
    # 4.1345 and the questgiver companions a catalog item's use summons (the Orphan Whistles' orphans): the event's
    # game_event_creature_quest rows are theirs (GameEventMgr::UpdateEventQuests).
    companions = {record['creatureEntry'] for item, record in use_events.items()
                  if item in items and record.get('creatureCompanion') and record['creatureEntry'] in npcs}
    # 4.1786 and an installed script's summoned quest giver (4.1070's summoned): GameEventMgr::UpdateEventQuests adds the
    # relation to the entry, spawned or summoned (the Earthen Ring Guide 25324 the Totemic Beacon's SmartAI summons).
    for kind, table, pool in (('c', 'game_event_creature_quest', live | companions | summoned), ('o', 'game_event_gameobject_quest', givers)):
        for r in sorted(tables.get(table, ()), key=lambda r: (r['quest'], r['id'], r['evententry'])):
            if r['evententry'] in SCHEDULED_EVENTS and r['id'] in pool:
                event_starters.setdefault(r['quest'], (kind, r['id'], r['evententry']))
    # 4.1316 a creature an installed SmartAI row turns hostile itself (SMART_ACTION_SET_FACTION on SELF: the Harbinger of the
    # Raven's 954 after its line) is attackable with that faction too.
    # 4.1317 and a timed list's SELF row (its owner the list id / 100), a creature guid's (its spawn's entry) or a
    # creature-range / -distance / closest-creature target's entry.
    script_factions = defaultdict(set)
    guid_entries = {r['guid']: r['id1'] for r in tables.get('creature', ())}
    for name in ('local_npc_spell_profiles_generated.inc', 'local_npc_spell_lists_generated.inc'):
        path = HERE.parent.parent / 'include/game' / name
        lists = name.endswith('lists_generated.inc')
        if path.exists():
            for line in path.read_text().splitlines():
                if line.startswith('{'):
                    f = [int(v.strip().rstrip('uf').split('.')[0]) for v in line[1:].split(',')[:23]]
                    if f[14] != 2 or not f[15]:
                        continue
                    if f[21] == 1:
                        script_factions[f[0] // 100 if lists else f[2]].add(f[15])
                    elif f[21] == 10 and f[22] in guid_entries:
                        script_factions[guid_entries[f[22]]].add(f[15])
                    elif f[21] in (9, 11, 19) and f[22]:
                        script_factions[f[22]].add(f[15])

    def attackable_entry(e, races):
        if factions.attackable(npcs[e], races):
            return True
        if catalog_worn_attackable(e):  # 4.1684
            return True
        # 4.1693 an admitted port that turns itself (or its summons) hostile (port_hostile, "turnsHostile" / "hostileSummons") is
        # attackable for its loot too, not only as a kill objective: Sergeant Bly's FACTION_MONSTER after his gossip (the
        # Divino-matic Rod, 2768).
        if e in hostile_ports:
            return True
        return any(factions.attackable({**npcs[e], 'faction': fac}, races) for fac in script_factions.get(e, ()))

    # P15 a kill target of the reputation faction the quest caps (quest_template_addon RequiredMaxRepFaction / Value: Player::
    # SatisfyQuestReputation keeps the character below that standing): Unit::GetFactionReactionTo gives a faction with reputation
    # the character's rank, hostile only while at war with it (ReputationMgr::SetAtWar - the reputation pane's toggle, refused
    # for a FACTION_FLAG_PEACE_FORCED / hidden / invisible-forced faction; automatic at HOSTILE and below), and
    # Unit::_IsValidAttackTarget lets the character attack it then - a quest giver too (LocalGameplay::npcDisposition 4.1001).
    # Avast Ye, Admiral! (4621): Baron Revilgaz and Fleet Master Seahorn (Booty Bay, faction template 120) below 1 Booty Bay.
    faction_dbc = dbc_rows(factions.dbc / 'Faction.dbc')

    def war_attackable(e, races, cap_faction):
        t = factions.templates.get(npcs[e].get('faction', 0)) if e in npcs else None
        f = faction_dbc.get(t[1]) if t and cap_faction and t[1] == cap_faction else None
        if f is None or f[1] == 0xffffffff:
            return False
        for race, template in factions.race_templates.items():
            if races and not races & (1 << (race - 1)):
                continue
            flags = next((f[14 + i] for i in range(4) if f[2 + i] & (1 << (race - 1))), 0)
            if flags & (0x10 | 0x04 | 0x08):  # FACTION_FLAG_PEACE_FORCED, HIDDEN, INVISIBLE_FORCED: no war
                continue
            if (factions.relation(template, npcs[e]['faction']) or 0) >= 0:
                return True
        return False

    # 4.1460 a quest's own starting item that summons and boards a creature vehicle (SUMMONED_VEHICLES: the Reins of the
    # Warbear Matriarch): its rider attacks with the vehicle's faction template (Unit::GetReactionTo past the owner's
    # forced and reputation ranks - LocalGameplay::localControlledVehicleFaction), so a creature of a faction without
    # reputation the vehicle may attack is a kill target of that quest (Into the Pit's Hyldsmeet Warbears).
    faction_rows = dbc_rows(factions.dbc / 'Faction.dbc')
    item_vehicle_factions = {}
    for item in tables['item_template']:
        uses = [item[f'spellid_{k}'] for k in range(1, 6) if item[f'spellid_{k}'] > 0 and item[f'spelltrigger_{k}'] == 0]
        vrow = factions.spells.get(uses[0]) if len(uses) == 1 else None
        if vrow is None or uses[0] in factions.scripted_spells:
            continue
        rides = {vrow[110 + k] for k in range(3) if vrow[71 + k] == 28 and vrow[110 + k] in SUMMONED_VEHICLES and vrow[110 + k] in templates}
        if len(rides) == 1:
            item_vehicle_factions[item['entry']] = templates[rides.pop()]['faction']

    # 4.1667 a quest's own starting item worn (ITEM_SPELLTRIGGER_ON_EQUIP) whose equip spell's FORCE_REACTION gives the creature's
    # faction a rank below FRIENDLY (ReputationMgr::ApplyForceReaction; Player::GetReactionTo - localPlayerForcedRank, local_item_equip_spells.hpp
    # kLocalItemEquipReactions): the Spectrecles' 37468 (faction 1013 at NEUTRAL) at the Shadowmoon Zealots and Harbingers.
    item_worn_reactions = {}
    for item in tables['item_template']:
        for k in range(1, 6):
            spell = item[f'spellid_{k}']
            row = factions.spells.get(spell) if spell > 0 and item[f'spelltrigger_{k}'] == 1 and spell not in factions.scripted_spells else None
            used = [j for j in range(3) if row and row[71 + j]]
            if not used or not all(row[71 + j] == 6 and row[95 + j] in (19, 139) and (row[86 + j], row[89 + j]) == (1, 0) for j in used):
                continue
            force = [j for j in used if row[95 + j] == 139]
            if len(force) == 1 and len(used) - len(force) <= 1:
                rank = struct.unpack('<i', struct.pack('<I', row[80 + force[0]]))[0] + row[74 + force[0]]
                if 0 <= rank <= 7 and 0 < row[110 + force[0]] <= 0xffff:
                    item_worn_reactions.setdefault(item['entry'], {})[row[110 + force[0]]] = rank

    # 4.1684 and such a worn item another catalog quest hands out (its source item or a reward): a character who wears it
    # attacks the creatures of the forced faction anywhere (Player::GetReactionTo past the forced rank; the runtime's
    # kLocalItemEquipReactions) - the Spectrecles of 10633 / 10644 (faction 1014 at HOSTILE) make the Ghostriders,
    # Clerics of Karabor and Vhel'kur attackable for the Gorefiend's Armor, Cloak and Truncheon quests.
    catalog_worn = {}
    for rq in tables['quest_template']:
        if rq['id'] not in quests:
            continue
        for it in [rq['startitem']] + [rq[f'rewarditem{i}'] for i in range(1, 5)] + [rq[f'rewardchoiceitemid{i}'] for i in range(1, 7)]:
            for fac, rank in item_worn_reactions.get(it, {}).items():
                if rank < 4:
                    catalog_worn[fac] = min(rank, catalog_worn.get(fac, 7))

    # 4.1850 and the same for an item a catalog quest hands out (start, source or reward) whose on-use spell the realm
    # carries (local_item_use_spells_generated.inc) and puts a FORCE_REACTION below FRIENDLY on its user, every effect at the
    # caster (ReputationMgr::ApplyForceReaction through the aura; LocalGameplay::npcDisposition's localPlayerForcedRank):
    # the Elixir of Shadows 32446 of World of Shadows (11004 / 11006) - its 37678 holds Skettis (1034) at HOSTILE, so the
    # Skettis arakkoa (Talonpriest Ishaal and his Almanac, 11021) may be attacked while it lasts.
    # spell_item_elixir_of_shadows only adds 37678 to the caster's pet as well (OnEffectHitTarget AddAura on the pet);
    # the caster's own effects are the spell's.
    PET_MIRROR_SCRIPT_SPELLS = {37678}
    use_table = {}
    for line in (HERE.parent.parent / 'include/game/local_item_use_spells_generated.inc').read_text().splitlines():
        if line.startswith('{'):
            fields = line.strip('{},').split(',')
            use_table.setdefault(int(fields[0].rstrip('u')), int(fields[1].rstrip('u')))
    for rq in tables['quest_template']:
        if rq['id'] not in quests:
            continue
        for it in [rq['startitem']] + [rq[f'rewarditem{i}'] for i in range(1, 5)] + [rq[f'rewardchoiceitemid{i}'] for i in range(1, 7)] + \
                [rq.get(f'itemdrop{i}', 0) for i in range(1, 5)]:
            spell = use_table.get(it)
            row = factions.spells.get(spell) if spell and (spell not in factions.scripted_spells or spell in PET_MIRROR_SCRIPT_SPELLS) else None
            used = [j for j in range(3) if row and row[71 + j]]
            if not used or not all(row[71 + j] == 6 and (row[86 + j], row[89 + j]) == (1, 0) for j in used):
                continue
            for j in used:
                if row[95 + j] == 139 and 0 < row[110 + j] <= 0xffff:
                    rank = struct.unpack('<i', struct.pack('<I', row[80 + j]))[0] + row[74 + j]
                    if 0 <= rank < 4:
                        catalog_worn[row[110 + j]] = min(rank, catalog_worn.get(row[110 + j], 7))

    def catalog_worn_attackable(e):
        target = factions.templates.get(npcs[e].get('faction', 0))
        return target is not None and target[1] in catalog_worn and not npcs[e].get('questGiver')

    def worn_attackable(e, item):
        target = factions.templates.get(npcs[e].get('faction', 0))
        rank = item_worn_reactions.get(item, {}).get(target[1]) if target is not None else None
        return rank is not None and rank < 4 and not npcs[e].get('questGiver')

    def vehicle_attackable(e, item):
        vehicle_faction = item_vehicle_factions.get(item)
        target = factions.templates.get(npcs[e].get('faction', 0))
        if not vehicle_faction or target is None or npcs[e].get('questGiver'):
            return False
        reputation = faction_rows.get(target[1])
        if reputation is None or reputation[1] != 0xffffffff:
            return False
        forward = factions.relation(npcs[e].get('faction', 0), vehicle_faction)
        return forward is not None and (forward > 0 or (forward == 0 and factions.relation(vehicle_faction, npcs[e].get('faction', 0)) >= 0))

    loot = loot_items(tables, port_loot_modes(tables))
    sources = defaultdict(set)
    for entry in live | summoned:
        t = templates.get(entry)
        if t and t['lootid']:
            for item in loot.get(t['lootid'], ()):
                sources[item].add(entry)
    # 4.1231 the items a placed creature drops as its heroic / raid-mode template (Creature::InitEntry's
    # difficulty_entry_1-3; the runtime rolls that template's creature_loot_template, localCreatureLoot): the
    # heroic dailies' Wanted trophies. They come from the instance's own loot, not the catalog definition's.
    heroic_items = set()
    # 4.1642 also a summoned creature's heroic template (a ported boss or event summon in a heroic instance: Nazan, the
    # Epoch Hunter, Aeonus, Harbinger Skyriss) - Creature::InitEntry picks the difficulty entry for every creature the map makes.
    for entry in live | summoned:
        t = templates.get(entry)
        for column in ('difficulty_entry_1', 'difficulty_entry_2', 'difficulty_entry_3'):
            h = templates.get(t.get(column, 0)) if t else None
            if h and h['lootid']:
                heroic_items |= set(loot.get(h['lootid'], ()))

    # 2.85: the merchants (npc_vendor as local_vendor_stock_generated.inc
    # sells it) and the trainer-taught recipes that yield an item.
    vendors = vendor_sources(HERE.parent.parent / 'include/game/local_vendor_stock_generated.inc')
    crafted = factions.crafted_items(HERE.parent.parent / 'include/game', sold_recipe_spells(items, vendors, live) | port_taught_recipes())
    fished = fishing_items(HERE.parent.parent / 'include/game/local_salvage_loot_generated.inc')  # 4.1156
    fished |= fishing_hole_items(HERE.parent.parent / 'include/game')  # 4.1684 the placed fishing holes' loot
    smart_given = smart_created_items(HERE.parent.parent / 'include/game', factions.spells,  # 4.1157
                                      summoned_goober_creates(HERE.parent.parent / 'include/game', tables, factions.spells,
                                                              factions.scripted_spells | factions.named_spells))  # 4.1732
    summoned_chests = summoned_chest_items(tables)  # 4.1170
    disenchanted = fishing_items(HERE.parent.parent / 'include/game/local_salvage_loot_generated.inc', (0,))  # 4.1171
    # 4.1642 skinning a placed or summoned creature's looted corpse (the runtime's LOOT_SKINNING, 4.966) - a skinner's source,
    # as the gathering nodes (3.34) are a herbalist's or miner's.
    skinned = skinning_items(HERE.parent.parent / 'include/game/local_skinning_loot_generated.inc', live | summoned)
    pickpocketed = pickpocket_items(HERE.parent.parent / 'include/game/local_pickpocket_loot_generated.inc', live | summoned)  # 4.1680
    death_items = class_death_items(HERE.parent.parent / 'include/game', factions.spells)  # 4.1991

    # 2.87: a reward letter the realm can send - its template, sure items
    # in the catalog, at most twelve.
    mails = reward_mails(factions.dbc)

    source_escorts = port_escorts()
    # 4.1737 or an installed SmartAI owner: the runtime's source summon fires its JUST_SUMMONED rows with the summoner as
    # invoker, so the creature's own script leads, talks or fights (Arconus the Insatiable's Reflection of Ya-six 20603).
    smart_profile_inc = HERE.parent.parent / 'include/game/local_npc_spell_profiles_generated.inc'
    if smart_profile_inc.exists():
        source_escorts |= {int(line[1:line.index(',')].rstrip('u')) for line in smart_profile_inc.read_text().splitlines()
                           if line.startswith('{') and not line.startswith('{-')}
    source_props = dbc_rows(factions.dbc / 'SummonProperties.dbc')
    source_durations = dbc_rows(factions.dbc / 'SpellDuration.dbc')

    source_hit_spells = {r['event_param1'] for r in tables.get('smart_scripts', ()) if r['event_type'] in (8, 31)}

    def inert_periodic(trigger):
        """4.1411 a periodic aura's triggered spell that only reaches units with DUMMY / SPELL_AURA_DUMMY (no script, no
        creature's SPELLHIT hears it): its ticks do nothing the realm keeps."""
        trow = factions.spells.get(trigger)
        if trow is None or trigger in factions.scripted_spells or trigger in source_hit_spells or factions.spell_script_rows.get(trigger):
            return False
        effects = [k for k in range(3) if trow[71 + k]]
        return bool(effects) and all((trow[71 + k] == 3 or (trow[71 + k] == 6 and trow[95 + k] == 4)) and
                                     (trow[86 + k], trow[89 + k]) in ((1, 0), (38, 0), (22, 7), (22, 8), (25, 0)) for k in effects)

    def gender_costume_reaction(spell, row):
        """4.1460 a FORCE_CAST (140) at the accepting character of a gender costume script (GENDER_COSTUME_SOURCES:
        A Fall From Grace's 48774 -> 48762, spell_q12274_a_fall_from_grace_costume, whose hit has the character cast
        Scarlet Raven Priest Image 48763 male / 48761 female): both images an endless TRANSFORM beside one FORCE_REACTION
        of the same faction and rank at the caster - the model is presentation, the reaction is kept (sourceForcedReactions,
        as 4.1228's disguises)."""
        if row is None or spell not in GENDER_COSTUME_SOURCES:
            return None
        from generate_npc_spell_profiles import spell_script_names
        trigger, images = GENDER_COSTUME_SOURCES[spell]
        if [row[71 + k] for k in range(3)] != [140, 0, 0] or (row[86], row[89]) != (25, 0) or row[116] != trigger or \
                spell_script_names().get(trigger) != frozenset({GENDER_COSTUME_SCRIPTS[trigger]}):
            return None
        reactions = set()
        for image in images:
            irow = factions.spells.get(image)
            if irow is None or image in factions.scripted_spells:
                return None
            duration = source_durations.get(irow[40])
            if not duration or struct.unpack('<i', struct.pack('<I', duration[1]))[0] != -1:
                return None
            kinds = sorted((irow[71 + k], irow[95 + k], irow[86 + k], irow[89 + k]) for k in range(3) if irow[71 + k])
            if kinds != [(6, 56, 1, 0), (6, 139, 1, 0)]:
                return None
            k = next(k for k in range(3) if irow[95 + k] == 139)
            rank = struct.unpack('<i', struct.pack('<I', irow[80 + k]))[0]
            if not 0 < irow[110 + k] <= 0xffff or not 0 <= rank <= 7 or irow[74 + k] > 1:
                return None
            reactions.add((irow[110 + k], rank))
        if len(reactions) != 1:
            return None
        faction, rank = reactions.pop()
        return {'sourceForcedReactions': [{'faction': faction, 'rank': rank}]}

    def source_spell_effects(spell):
        """4.1204 Player::AddQuest's CastSpell(this, SourceSpellID, true) of a spell whose every effect the runtime
        repeats at the acceptance: SEND_TAXI (123, the path) and LEARN_SPELL (36, the spell it teaches), 4.1206 an
        escort port's SUMMON (28) - else None."""
        row = factions.spells.get(spell)
        # 4.1334 the Crown Parcel Service Uniform's spell_gen_aura_service_uniform (its goblin models) is the realm's own.
        if row is not None and spell in QUEST_SOURCE_AURAS and spell in SCRIPTED_SOURCE_AURAS:
            return {'sourceSelfAura': spell}
        if row is not None and spell in TORCH_TRAINING_SOURCES:  # 4.1434 (spell_torch_tossing_training)
            return {'sourceInertCasts': [spell]}
        if row is not None and spell == BREWFEST_RENTAL_RAM:
            # 4.1549 Rental Racing Ram: the realm's Brewfest ram state (local_creature_ports_quests.inc; its credits are
            # the ports' and RUNTIME_KILL_CREDITS).
            return {'sourceBrewfestRam': True}
        if row is None or spell in factions.scripted_spells:
            return None
        # 4.1332 a timed self aura of TRANSFORM, MOD_INCREASE_SPEED and general MOD_INVISIBILITY alone at the accepting
        # character (TARGET_UNIT_TARGET_ALLY / CASTER: the cast's own target) - Totem of Vark's Shadow of the Forest
        # 30448; the realm imports the shape (kLocalQuestSourceAuras) and applies it at the acceptance.
        if spell in QUEST_SOURCE_AURAS:
            return {'sourceSelfAura': spell}
        # 4.1970 a mount: MOUNTED and MOD_INCREASE_MOUNTED_SPEED alone at the cast's target (the accepting character).
        if spell in QUEST_SOURCE_MOUNTS and sorted((row[71 + k], row[95 + k]) for k in range(3) if row[71 + k]) == [(6, 32), (6, 78)] and \
                all((row[86 + k], row[89 + k]) in ((25, 0), (1, 0)) for k in range(3) if row[71 + k]):
            return {'sourceSelfAura': spell}
        # 4.1451 a phase aura (player_phase_aura): Player::AddQuest's cast puts the character in its phase.
        if spell not in factions.scripted_spells and player_phase_aura(row, source_durations):
            return {'sourceSelfAura': spell}
        if spell in QUEST_SOURCE_DELAYED_TELEPORTS:
            return delayed_source_teleport(spell, row)
        costume = gender_costume_reaction(spell, row)
        if costume is not None:
            return costume
        forced = FORCED_SOURCE_AURAS.get(spell)
        if forced and [row[71 + k] for k in range(3)] == [140, 0, 0] and (row[86], row[89]) == (25, 0) and row[116] == forced and \
                forced not in factions.scripted_spells:
            return {'sourceSelfAura': forced}
        out = {}
        for k in range(3):
            effect, target = row[71 + k], (row[86 + k], row[89 + k])
            if not effect:
                continue
            if effect == 123 and target in ((1, 0), (0, 0)) and row[110 + k] > 0 and 'sourceTaxiPath' not in out:
                out['sourceTaxiPath'] = row[110 + k]
            elif effect == 24 and target in ((25, 0), (1, 0), (0, 0)) and row[107 + k] in items and len(out.get('sourceItems', [])) < 3 and \
                    0 < struct.unpack('<i', struct.pack('<I', row[80 + k]))[0] + max(1, row[74 + k]) <= 20:
                # 4.1429 CREATE_ITEM for the accepting character (Spell::EffectCreateItem at the cast's target): the Sholazar
                # companions' items (Goregek's Shackles 52542, Lafoo's Bug Bag 52547, Jaloot's Favorite Crystal 52548,
                # Moodle's Stress Ball 52549), whose use summons the companion (spell_item_summon_or_dismiss).
                out.setdefault('sourceItems', []).append(
                    {'itemId': row[107 + k], 'count': struct.unpack('<i', struct.pack('<I', row[80 + k]))[0] + max(1, row[74 + k])})
            elif effect == 77 and target in ((25, 0), (1, 0), (0, 0)) and not factions.spell_script_rows.get(spell) and \
                    spell not in SCRIPT_EFFECT_CODED_LOCAL() and any(row[71 + j] == 24 for j in range(3)):
                # 4.1429 an unscripted SCRIPT_EFFECT beside that CREATE_ITEM (no spell_scripts row, no SpellScript, not
                # Spell::EffectScriptEffect's own switch): nothing.
                out.setdefault('sourceInertCasts', []).append(spell)
            elif effect == 36 and target in ((1, 0), (0, 0)) and row[116 + k] > 0:
                out.setdefault('sourceLearnSpells', []).append(row[116 + k])
            elif effect == 6 and row[95 + k] == 23 and target in ((1, 0), (25, 0)) and inert_periodic(row[116 + k]):
                # 4.1411 a PERIODIC_TRIGGER_SPELL whose ticks are inert (inert_periodic): nothing kept.
                out.setdefault('sourceInertCasts', []).append(spell)
            elif effect == 6 and row[95 + k] == 56 and target == (1, 0) and any(row[71 + j] == 6 and row[95 + j] == 139 for j in range(3)):
                # 4.1411 a disguise's TRANSFORM beside its FORCE_REACTION (the Scarlet Courier's): the model is presentation,
                # the reaction is kept.
                out.setdefault('sourceInertCasts', []).append(spell)
            elif effect == 16 and target in ((1, 0), (0, 0), (22, 7), (22, 8), (25, 0)) and row[110 + k] > 0 and 'sourceComplete' not in out:
                # 4.1724 and TARGET_UNIT_TARGET_ANY: Player::AddQuest's CastSpell(this, ...) aims at the character itself (the
                # Midsummer Summer Incense quests 11964 / 11966: 46825 / 46826 complete their own quest at the acceptance).
                # 4.1410 QUEST_COMPLETE (Spell::EffectQuestComplete: AreaExploredOrEventHappens) at the accepting character -
                # the quest its own SourceSpellID completes on accept (Long Forgotten Memories 25201).
                out['sourceComplete'] = row[110 + k]
            elif effect == 61 and target in ((1, 0), (0, 0), (25, 0)) and row[110 + k] not in handled_event_ids(tables):
                # 4.1722 a SEND_EVENT whose event nothing runs (no event_scripts row, no GO_EVENT_INFORM): Spell::EffectSendEvent
                # does nothing (Empowerment's / Kill the Shadow Council's 72411 -> event 23542).
                out.setdefault('sourceInertCasts', []).append(spell)
            elif effect == 6 and row[95 + k] == 4 and target in ((1, 0), (0, 0), (25, 0)) and not row[116 + k]:
                # 4.1236 an unscripted SPELL_AURA_DUMMY at the accepting character (Troll Patrol's On Patrol, Clear Troll
                # Patrol Quests): a marker only conditions read - not kept here, so a quest whose availability
                # condition names it stays refused by its own gate.
                out.setdefault('sourceMarkerAuras', []).append(spell)
            elif effect == 140 and target in ((18, 7), (18, 8), (1, 7), (1, 8)) and spell in INERT_SOURCE_FORCE_CASTS and \
                    row[116 + k] == INERT_SOURCE_FORCE_CASTS[spell]:
                # 4.1334 a FORCE_CAST (140) at the creatures around the caster of a self DUMMY aura nothing reads but its
                # own cast condition and a linked removal (Something Stinks' heavy perfume pulse: the guards' Heavily
                # Perfumed 71507, which Fragrant Air Analysis 70192 removes) - nothing the realm keeps.
                out.setdefault('sourceInertCasts', []).append(spell)
            elif effect == 140 and target in ((25, 0), (1, 0)) and INERT_SOURCE_MARKER_FORCES.get(spell) == row[116 + k]:
                # 4.1449 a FORCE_CAST at the accepting character of its own self DUMMY aura that nothing reads (no
                # condition, no SmartAI aura check; Weakness to Lightning's Power of the Storm 46424, which only the Sage's
                # quest-end row and Weakness to Lightning's reward script remove) - nothing the realm keeps.
                out.setdefault('sourceInertCasts', []).append(spell)
            elif effect == 6 and row[95 + k] == 139 and target in ((1, 0), (0, 0)) and 0 < row[110 + k] <= 0xffff and \
                    0 <= struct.unpack('<i', struct.pack('<I', row[80 + k]))[0] <= 7 and row[74 + k] <= 1 and \
                    len(out.get('sourceForcedReactions', [])) < 3:
                # 4.1228 AuraEffect::HandleForceReaction at the caster (the disguises, Northsea Force Reaction): the
                # aura, endless, stays until the quest is abandoned (WorldSession::HandleQuestLogRemoveQuest).
                duration = source_durations.get(row[40])
                if row[40] and (not duration or struct.unpack('<i', struct.pack('<I', duration[1]))[0] != -1):
                    return None
                out.setdefault('sourceForcedReactions', []).append(
                    {'faction': row[110 + k], 'rank': struct.unpack('<i', struct.pack('<I', row[80 + k]))[0]})
            elif effect == 28 and target in ((32, 0), (50, 0)) and row[110 + k] in source_escorts and 'sourceSummon' not in out and \
                    source_props.get(row[113 + k]) is not None and source_props[row[113 + k]][1:4:2] in ((1, 2), (0, 0)) and \
                    not source_props[row[113 + k]][5] & 0x10:
                # 4.1206 SUMMON (28) of an escort port's ally guardian at the caster's front left: the port leads it.
                # 4.1262 also a wild summon (SUMMON_CATEGORY_WILD: no control, no title - To The Master's Lair's Custodian).
                # 4.1737 also at the caster's left (TARGET_DEST_CASTER_LEFT 50, Across Transborea's 46657): the runtime places it
                # at the front left (2 yd) instead of beside the caster at the effect radius.
                duration = source_durations.get(row[40])
                duration_ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
                if row[40] and duration_ms == 0:
                    return None
                out['sourceSummon'] = {'entry': row[110 + k], 'durationMs': min(max(0, duration_ms), 86400000)}
            elif effect == 140 and target == (25, 0) and len([j for j in range(3) if row[71 + j]]) == 1 and 'sourceVehicleSummon' not in out and \
                    source_vehicle_summon(row[116 + k]) is not None:
                # 4.1744 a FORCE_CAST at the accepting character of a spell whose one SUMMON (28) of SummonProperties category
                # SUMMON_CATEGORY_VEHICLE places a vehicle vehicles.idx boards by its summoning (SUMMONED_VEHICLES) at its
                # spell_target_position (TARGET_DEST_DB): Spell::EffectSummonType has the original caster ride it - Pushed Too
                # Far's 57049 -> 55942, the Stormcrest Eagle 30108 at Frosthold. The runtime summons it there and boards the
                # character in the driver's seat (pendingVehicleBoards).
                out['sourceVehicleSummon'] = source_vehicle_summon(row[116 + k])
            elif effect == 140 and target == (25, 0) and len([j for j in range(3) if row[71 + j]]) == 1 and 'sourceCompanion' not in out and \
                    source_companion_summon(row[116 + k], row[0]) is not None:
                # P15 a FORCE_CAST at the accepting character of a spell whose SUMMON (28) of SummonProperties category
                # SUMMON_CATEGORY_ALLY, type SUMMON_TYPE_MINIPET places a companion that follows its owner (Spell::
                # EffectSummonType's MINIPET case) at TARGET_DEST_DB - Khu'nok Will Know's 46232 -> 46233, the Orphaned Mammoth
                # Calf 25861 (source_companion_summon).
                out['sourceCompanion'] = source_companion_summon(row[116 + k], row[0])
            else:
                return None
        return out or None

    def source_vehicle_summon(spell):
        """4.1744 the forced spell's SUMMON of a boardable summoned vehicle at its spell_target_position, no script:
        {entry, mapId, x, y, z, orientation, durationMs} or None."""
        frow = factions.spells.get(spell)
        if frow is None or spell in factions.scripted_spells:
            return None
        effects = [j for j in range(3) if frow[71 + j]]
        if len(effects) != 1 or frow[71 + effects[0]] != 28 or (frow[86 + effects[0]], frow[89 + effects[0]]) != (17, 0):
            return None
        j = effects[0]
        props = source_props.get(frow[113 + j])
        entry = frow[110 + j]
        if props is None or props[1] != 4 or entry not in SUMMONED_VEHICLES:
            return None
        from generate_npc_spell_profiles import load_spell_rules
        dest = load_spell_rules()['teleport'].get((spell, j))
        if dest is None:
            return None
        duration = source_durations.get(frow[40])
        duration_ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
        return {'entry': entry, 'mapId': dest[0], 'x': round(dest[1], 3), 'y': round(dest[2], 3), 'z': round(dest[3], 3),
                'orientation': round(dest[4], 3), 'durationMs': min(max(0, duration_ms), 86400000)}

    def source_companion_summon(spell, source):
        """P15 the forced spell's SUMMON (28) of SummonProperties category 1 (SUMMON_CATEGORY_ALLY), type 5 (SUMMON_TYPE_MINIPET)
        at TARGET_DEST_DB, beside at most one unscripted DUMMY aura (4) at the caster that no condition reads, no script.
        Spell::EffectSummonType's MINIPET case: Unit::SummonCreature at the destination, a companion following its owner
        (Minion::InitStats; MoveFollow at PET_FOLLOW_DIST). TARGET_DEST_DB is the spell_target_position on the caster's map,
        else (no row) the cast's object target - the force's target, the accepting character itself (Spell.cpp:1402-1416).
        {entry, mapId (0xffff: at the character), x, y, z, orientation, durationMs} or None."""
        frow = factions.spells.get(spell)
        if frow is None or spell in factions.scripted_spells or source in factions.scripted_spells:
            return None
        summon, other = None, []
        for j in range(3):
            if not frow[71 + j]:
                continue
            if frow[71 + j] == 28 and (frow[86 + j], frow[89 + j]) == (17, 0) and summon is None:
                summon = j
            else:
                other.append(j)
        if summon is None or len(other) > 1:
            return None
        # 4.1994 a gossip option's CONDITION_AURA (SOURCE_TYPE 15) does not count as a reader: the option shows while the
        # companion follows (Warden Nork Bloodfrenzy's "my deserter has gone missing", 9184, reads Call Alliance Deserter 45963's
        # aura - Coward Delivery... 11711). DEVIATION: the reference hides that option while the aura holds.
        read = {r['sourceentry'] for r in tables.get('conditions', ())} | {r['conditionvalue1'] for r in tables.get('conditions', ())
                                                                          if r['conditiontypeorreference'] == 1 and
                                                                          r['sourcetypeorreferenceid'] != 15}
        if other and not (frow[71 + other[0]] == 6 and frow[95 + other[0]] == 4 and (frow[86 + other[0]], frow[89 + other[0]]) == (1, 0) and
                          not frow[116 + other[0]] and spell not in read):
            return None
        props = source_props.get(frow[113 + summon])
        if props is None or props[1] != 1 or props[3] != 5:
            return None
        from generate_npc_spell_profiles import load_spell_rules
        dest = load_spell_rules()['teleport'].get((spell, summon))
        duration = source_durations.get(frow[40])
        duration_ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
        if frow[40] and duration_ms == 0:
            return None
        out = {'entry': frow[110 + summon], 'mapId': 0xffff, 'x': 0.0, 'y': 0.0, 'z': 0.0, 'orientation': 0.0,
               'durationMs': min(max(0, duration_ms), 86400000)}
        if dest is not None:
            out.update({'mapId': dest[0], 'x': round(dest[1], 3), 'y': round(dest[2], 3), 'z': round(dest[3], 3), 'orientation': round(dest[4], 3)})
        return out

    def reward_teleport(spell, depth=0):
        """4.1400 a reward spell of one TELEPORT_UNITS (5) of the rewarded character (the quest giver's cast at it:
        TARGET_UNIT_TARGET_ANY, or the character's own) to its spell_target_position, no script: Player::RewardQuest's
        cast takes the character there (Magecraft's 12510, to Azshara on map 1) - {mapId, x, y, z, orientation}."""
        row = factions.spells.get(spell)
        # 4.1694 also the teleport aimed at its spell_target_position alone (TARGET_DEST_DB as target A) with one inert
        # APPLY_AURA DUMMY (4) on the character beside it - The Battle For The Undercity's Teleport to Orgrimmar 60699
        # (npc_thrall_bfu's OnQuestReward casts it too); the dummy aura has no reader and is not kept.
        effects = [row[71 + k] for k in range(3) if row[71 + k]] if row is not None else []
        # 4.1722 a ROOT (26) on the character holding it a few seconds before a periodic trigger's single tick casts the
        # teleport (the Teleport to Azshara / Thousand Needles rewards 12521 -> 12520, 12242 -> 12241: ROOT beside
        # PERIODIC_TRIGGER_SPELL at the rewarded character, amplitude = duration): the teleport is the reward; the root and
        # the 3 s delay are not kept.
        if row is not None and spell not in factions.scripted_spells and effects == [6, 6] and depth == 0 and \
                sorted((row[95], row[96])) == [23, 26] and (row[86], row[87]) in ((25, 25), (1, 1)):
            k = 0 if row[95] == 23 else 1
            dur = reward_durations.get(row[40])
            if row[116 + k] and dur and 0 < row[98 + k] <= dur[1]:
                return reward_teleport(row[116 + k], depth + 1)
        inert_dummy = effects == [5, 6] and row[96] == 4 and row[87] in (0, 1) and not row[90] and not row[117]
        # 4.1722 or beside a ROOT (26) on the caster itself (the triggered teleport's own 4 s hold): not kept.
        inert_dummy = inert_dummy or (depth and effects == [5, 6] and row[96] == 26 and row[87] == 1 and not row[90])
        if row is None or spell in factions.scripted_spells or (effects != [5] and not inert_dummy) or \
                (row[86], row[89]) not in ((25, 17), (1, 17), (17, 0)):
            return None
        from generate_npc_spell_profiles import load_spell_rules
        dest = load_spell_rules()['teleport'].get((spell, 0))
        if dest is None:
            return None
        return {'mapId': dest[0], 'x': round(dest[1], 3), 'y': round(dest[2], 3), 'z': round(dest[3], 3), 'orientation': round(dest[4], 3)}

    def learn_bind_reward(spell):
        """4.1400 a reward spell of LEARN_SPELL (36) effects and one BIND (11) at its spell_target_position (TARGET_DEST_DB),
        no script: the spells taught and Spell::EffectBind's home there (The Light of Dawn's 53821: Death Gate, Acherus) -
        ([learned], {mapId, x, y, z, orientation}) or None."""
        row = factions.spells.get(spell)
        if row is None or spell in factions.scripted_spells:
            return None
        learn, bind = [], None
        from generate_npc_spell_profiles import load_spell_rules
        for k in range(3):
            effect = row[71 + k]
            if not effect:
                continue
            if effect == 36 and row[116 + k]:
                learn.append(row[116 + k])
            elif effect == 11 and row[89 + k] == 17 and row[86 + k] in (1, 25) and bind is None:
                dest = load_spell_rules()['teleport'].get((spell, k))
                if dest is None:
                    return None
                bind = {'mapId': dest[0], 'x': round(dest[1], 3), 'y': round(dest[2], 3), 'z': round(dest[3], 3), 'orientation': round(dest[4], 3)}
            else:
                return None
        return (learn[:3], bind) if learn and bind and len(learn) <= 3 else None

    def delayed_source_teleport(spell, row):
        """4.1384 a source spell of a ROOT (26) and a PERIODIC_TRIGGER_SPELL (23) at the accepting character whose one
        tick (the aura's duration its amplitude) casts a TELEPORT_UNITS of the caster to its spell_target_position (with
        a ROOT of its own): Test of Faith's 6716 -> 6714 three seconds after the acceptance. The realm teleports the
        character after the delay (sourceTeleport); the roots of the wait are not kept."""
        effects = [(row[71 + k], row[95 + k], (row[86 + k], row[89 + k])) for k in range(3) if row[71 + k]]
        if sorted(effects) != [(6, 23, (25, 0)), (6, 26, (25, 0))]:
            return None
        k = next(k for k in range(3) if row[71 + k] == 6 and row[95 + k] == 23)
        trigger, amplitude = row[116 + k], row[98 + k]
        duration = source_durations.get(row[40])
        duration_ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
        trow = factions.spells.get(trigger)
        if trow is None or trigger in factions.scripted_spells or not 0 < amplitude <= 60000 or duration_ms != amplitude:
            return None
        if any(trow[71 + j] and not ((trow[71 + j], (trow[86 + j], trow[89 + j])) == (5, (1, 17)) or
                                     (trow[71 + j] == 6 and trow[95 + j] == 26 and (trow[86 + j], trow[89 + j]) == (1, 0))) for j in range(3)):
            return None
        from generate_npc_spell_profiles import load_spell_rules
        dest = load_spell_rules()['teleport'].get((trigger, next(j for j in range(3) if trow[71 + j] == 5)))
        if dest is None:
            return None
        return {'sourceTeleport': {'mapId': dest[0], 'x': round(dest[1], 3), 'y': round(dest[2], 3), 'z': round(dest[3], 3),
                                   'orientation': round(dest[4], 3), 'delayMs': amplitude}}

    def mail_ok(template):
        if not template:
            return True
        mail = mails.get(template)
        return bool(mail) and len(mail['items']) <= 12 and all(i['itemId'] in items for i in mail['items'])

    ported_items = port_items()  # 4.1249
    level_letters = level_mail_items()  # 4.1545
    # 4.1340 item -> the catalog items whose contents (item_loot_template) hold it.
    containers = defaultdict(list)
    for box, record in sorted(items.items()):
        for row in record.get('contents', ()):
            containers[row['itemId']].append(box)
    def other_source(item, races, reward=True):
        if any(v in live and factions.friendly(npcs[v], races) for v in vendors.get(item, ())):
            return True
        # 4.1968 or a vendor its installed SmartAI turns friendly itself (SET_FACTION on SELF, script_factions): the runtime's
        # merchant check reads the creature's current faction (npcReactionRank) - "Silvermoon" Harry 24539, Northsea Pirates
        # (hostile) until his Give Up Fight list sets 1080 for a minute and gives back his vendor flag (the Shiny Knife 35813).
        if any(v in live and any(factions.friendly({**npcs[v], 'faction': fac}, races) for fac in script_factions.get(v, ()))
               for v in vendors.get(item, ())):
            return True
        # 4.1545 a level letter's item for one of the quest's races (the riding trainers' Riding Training Pamphlet at 20).
        if any(not races or races < 0 or races & mask for mask in level_letters.get(item, ())):
            return True
        if item in fished:  # 4.1156 fishing
            return True
        if skinned.get(item):  # 4.1642 skinning
            return True
        # 4.1157 a SmartAI row gives it (4.1381 a placed object's too, or a creature an installed row or spell summons)
        if any(isinstance(o, tuple) or o in live or o in summoned for o in smart_given.get(item, ())):
            return True
        if item in summoned_chests:  # 4.1170 a chest an installed row summons
            return True
        if item in ported_items:  # 4.1249 a creature port gives it
            return True
        if item in disenchanted:  # 4.1171 disenchanting (an enchanter's Disenchant of a catalog item)
            return True
        if any(all(r in items for r, _ in reagents) for _, reagents in crafted.get(item, ())):
            return True
        return reward and reward_source(item, races)

    def reward_source(item, races):
        """2.94: a catalog quest one of the races may take rewards the item."""
        return item in items and any(not races or not r or races & r for r in rewarded.get(item, ()))

    # 2.85: an item made by using another (item_use_creates), when the used
    # item and every reagent can be had: the quest's source item, or an item
    # with a source of its own.
    manifest_maps = json.loads((catalog / 'manifest.json').read_text()).get('maps', [])
    use_creates = item_use_creates(tables, factions, {m['id'] for m in manifest_maps},
                                   {m['id'] for m in manifest_maps if m.get('instanceMap')})
    made_by = defaultdict(list)
    for used, record in use_creates.items():
        made_by[record['itemId']].append((used, record))
    # 4.1735 or by using the goober an item's use places (useEvent objectEntry, 4.1171): its own spell's create at the user
    # (goober_spell_create; the runtime's summoned-goober use, summoned_goober_creates' item-placed entries) - Sturdy Crates'
    # Captured Jormungar Spawn (190510 -> 36772, Worm Wrangler 12078), when the creature the use aims at is in the world.
    go_templates = {t['entry']: t for t in tables['gameobject_template']}
    for used, record in use_events.items():
        t = go_templates.get(record.get('objectEntry', 0))
        made = goober_spell_create(t, factions.spells, factions.scripted_spells | factions.named_spells) if t else None
        aim = record.get('targetEntry')
        if made and (not aim or aim in live or aim in summoned):
            made_by[made[0]].append((used, {'itemId': made[0], 'reagents': record.get('reagents', [])}))
    # P15 or by using another item whose event respawns a chest (SCRIPT_COMMAND_RESPAWN_GAMEOBJECT of generate_event_scripts, its
    # respawnObjects): the Forged Illidari-Bane Blade's Quench 37984 (SEND_EVENT 14143 -> the Forged Illidari Bane Blade chest 185032
    # for 60 s, loot 21583: the Quenched Illidari-Bane Blade 30876 - Quenching the Blade 10679).
    event_chests = event_respawn_chest_items(tables)
    for used, record in use_events.items():
        for loot_item in event_chests.get(record.get('eventId', 0), ()):
            if loot_item in items and loot_item != used:
                made_by[loot_item].append((used, {'itemId': loot_item, 'reagents': record.get('reagents', [])}))
    # 2.86: the entries an item's use credits to its user.
    # 4.1236 the entries another quest's RewardSpell credits (SPELL_EFFECT_KILL_CREDIT at the rewarded character:
    # the Troll Patrol dailies' captain credits): Player::RewardQuest casts it; the 2.94 fixpoint keeps the crediting
    # quest in the catalog (CREDIT_USED).
    reward_credit_quests = defaultdict(set)
    for rq in tables['quest_template']:
        row = (factions.spells.get(rq['rewardspell']) or __import__("generate_npc_spell_profiles").serverside_spells().get(rq['rewardspell'])) if rq.get('rewardspell', 0) > 0 else None
        if row is not None and rq['rewardspell'] not in factions.scripted_spells:
            for k in range(3):
                if row[71 + k] in (90, 134) and (row[86 + k], row[89 + k]) in ((25, 0), (1, 0), (0, 0)) and row[110 + k] > 0:
                    reward_credit_quests[row[110 + k]].add(rq['id'])
    REWARD_CREDIT_QUESTS.clear()
    REWARD_CREDIT_QUESTS.update(reward_credit_quests)
    # 4.1486 a profession recipe another quest's reward teaches: Player::RewardQuest casts RewardSpell (else
    # RewardDisplaySpell) at the character, and its SPELL_EFFECT_LEARN_SPELL (36) at the caster - directly or through the
    # learned spell's own LEARN_SPELL (an armorsmith's specialization) - teaches a trade-skill spell (SkillLineAbility.dbc
    # of a profession) whose CREATE_ITEM makes the item; every reagent is a catalog item. Sharing the Knowledge's Smoked
    # Desert Dumplings (Kitchen Assistance, Desert Survival Kits), The Art of the Armorsmith's Ornate Mithril Helm and
    # Boots. The 2.94 fixpoint keeps the crafting quest only while a teaching quest is kept (RECIPE_USED). NOT KEPT: the
    # character's own profession and skill rank are not checked, as for the trainer recipes (crafted_items).
    professions_ = {row[2] for row in dbc_rows(factions.dbc / 'SkillLineAbility.dbc').values() if row[1] in PROFESSION_SKILLS}

    def learned_recipes(spell, depth=0):
        row = factions.spells.get(spell) if spell > 0 else None
        if row is None or spell in factions.scripted_spells or depth > 2:
            return set()
        out_ = {spell} if spell in professions_ else set()
        for k in range(3):
            if row[71 + k] == 36 and (row[86 + k], row[89 + k]) in ((1, 0), (0, 0), (25, 0)) and row[116 + k]:
                out_ |= learned_recipes(row[116 + k], depth + 1)
        return out_
    reward_recipe_quests = defaultdict(dict)
    for rq in tables['quest_template']:
        cast = rq.get('rewardspell', 0) or rq.get('rewarddisplayspell', 0)
        for recipe in learned_recipes(cast):
            row = factions.spells[recipe]
            reagents = [row[52 + k] for k in range(8) if 0 < row[52 + k] < 0x80000000 and 0 < row[60 + k] < 0x80000000]
            if not all(r in items for r in reagents):
                continue
            for k in range(3):
                if row[71 + k] == 24 and row[107 + k] in items:
                    reward_recipe_quests[row[107 + k]][rq['id']] = max(0, rq['allowableraces'])
    REWARD_RECIPE_QUESTS.clear()
    REWARD_RECIPE_QUESTS.update(reward_recipe_quests)
    # 4.1222 the trade-skill recipes (SkillLineAbility.dbc) whose CREATE_ITEM comes with a KILL_CREDIT at the
    # crafter (the Pilgrim's Bounty dishes): the realm credits the entry at each craft (LocalRecipe::killCredit).
    recipe_credits = recipe_kill_credits(factions)
    use_credits = defaultdict(set)
    for held, entry in HAVE_ITEM_CREDITS.items():  # 4.1405 a carried item's aura credit
        use_credits[entry].add(held)
    # 4.1977 a worn item's death mark (worn_death_credits): the item had and a creature it can mark in the world where the
    # mark holds - spawned (not a summon), no critter (CREATURE_TYPE_CRITTER 8), attackable - or one of its exception entries.
    spawn_maps = defaultdict(set)
    for r in tables['creature']:
        spawn_maps[r['id1'] if 'id1' in r else r['id']].add(r['map'])
    for held, (entry, maps, exceptions) in worn_death_credits(tables, factions.dbc).items():
        if any((e in live and templates.get(e, {}).get('type') != 8 and (maps is None or spawn_maps.get(e, set()) & maps) or
                e in exceptions and (e in live or e in summoned)) and attackable_entry(e, 0) for e in npcs):
            use_credits[entry].add(held)
            WORN_DEATH_CREDIT_USED[entry] = held
    for used, record in item_use_targets(tables, factions).items():
        for entry in record['credits'] + [u['newEntry'] for u in record.get('entryUpdates', ())]:  # 4.1329
            use_credits[entry].add(used)
        # 4.1189 an item made by using another on a creature: one of its rules' creatures in the world.
        if record.get('createItem') and record['rules'] and any(r['entry'] in live or r['entry'] in summoned for r in record['rules']):
            made_by[record['createItem']].append((used, {'itemId': record['createItem'], 'reagents': record.get('reagents', [])}))
        # 4.1415 or by its aura's harvest tick on such a creature (the Blood Gem's Filled Blood Gem).
        harvest = record.get('targetAura', {}).get('periodicCreateItem')
        if harvest and record['rules'] and any(r['entry'] in live or r['entry'] in summoned for r in record['rules']):
            made_by[harvest].append((used, {'itemId': harvest, 'reagents': record.get('reagents', [])}))

    # 4.1849 item -> its on-use spell the realm carries (local_item_use_spells_generated.inc).
    use_spell_of = {}
    for line in (HERE.parent.parent / 'include/game/local_item_use_spells_generated.inc').read_text().splitlines():
        if line.startswith('{'):
            fields = line.strip('{},').split(',')
            use_spell_of.setdefault(int(fields[0].rstrip('u')), int(fields[1].rstrip('u')))

    def disguise_vendor(item, q):
        """4.1849 a merchant the quest's own start item makes friendly: the item's on-use spell carries an APPLY_AURA
        FORCE_REACTION (139) at the caster to the merchant's faction at FRIENDLY or above (ReputationMgr::ApplyForceReaction;
        LocalGameplay::npcDisposition reads it through localPlayerForcedRank) - the Ensorcelled Choker's Scourge Disguise
        51966 before Gristlegut's Bitter Plasma (Dressing Down / Suit Up!)."""
        spell = use_spell_of.get(q.get('startitem') or 0)
        row = factions.spells.get(spell) if spell else None
        if row is None:
            return False
        friendly = {row[110 + k] for k in range(3) if row[71 + k] == 6 and row[95 + k] == 139 and row[86 + k] == 1 and
                    row[74 + k] <= 1 and 4 <= row[80 + k] + row[74 + k] <= 7}
        return any(v in live and npcs[v].get('faction', 0) in factions.templates and
                   factions.templates[npcs[v]['faction']][1] in friendly for v in vendors.get(item, ()))

    def key_had(box, q):
        """P15 a locked container's item key (CONTAINER_KEYS) can be had: a source of its own, or a rogue's quest (AllowableClasses
        CLASSMASK_ROGUE alone) picks it from an attackable creature's pockets (Tazan's Key 7208 from Gamon, The Shattered Hand)."""
        key = CONTAINER_KEYS.get(box, (0,))[0]
        return not key or obtainable(key, q, 3) is not None or \
            (addons.get(q['id'], {}).get('allowableclasses', 0) == 8 and any(attackable_entry(e, q['allowableraces']) for e in pickpocketed.get(key, ())))

    def obtainable(item, q, depth=0):
        """None, or the attackable creatures whose loot must carry the item."""
        if item not in items:
            return None
        if disguise_vendor(item, q):  # 4.1849
            return []
        # 4.1154 or a quest chest (world or instance) that holds it, as for a collected item itself.
        if item == q['startitem'] or other_source(item, q['allowableraces'], reward=False) or chest_items.get(item) or instance_chests.get(item) or \
                item in heroic_items:  # 4.1231
            return []
        # 4.1354 an item a held item's kill proc creates (KILL_PROC_ITEMS): the holder item must be had - the quest's own
        # source item (the Lovely Charm Collector's Kit of the Love is in the Air gifts) or one with a source of its own.
        if item in KILL_PROC_ITEMS and depth < 3:
            holder = KILL_PROC_ITEMS[item][0]
            if holder == q['startitem'] or obtainable(holder, q, depth + 1) is not None:
                return []
        from_npcs = sorted(e for e in sources.get(item, ()) if attackable_entry(e, q['allowableraces']))
        if from_npcs:
            return from_npcs
        if depth < 3:
            # 4.1229 a used item or reagent found in a container that can be had (the quest's own Box of Empty Vials).
            for box in sorted(in_container.get(item, ())):
                from_box = obtainable(box, q, depth + 1)
                if from_box is not None and key_had(box, q):
                    return from_box
            # 4.1437 or made by using another item that can be had, with its reagents (a two-step use: Rejek's Vial at the
            # Suntouched Pillar makes the Suntouched Water, which the Matriarch's Heartblood turns into the quest item).
            for used, record in made_by.get(item, ()):
                inputs = [obtainable(used, q, depth + 1)] + [obtainable(r['itemId'], q, depth + 1) for r in record['reagents']]
                if all(v is not None for v in inputs):
                    return sorted({e for v in inputs for e in v})
            # 4.1229 or another catalog quest's reward or source item (Field Duty's Hive'Regal Paper Order): the
            # reward fixpoint (2.94) keeps the quest only while that quest is kept.
            if reward_source(item, q['allowableraces']):
                reward_used.setdefault(q['id'], set()).add(item)
                return []
            # 4.1680 or another offered quest's source item, handed out at its acceptance (Field Duty's Unsigned Field
            # Duty Papers 21143, whose use makes the Prepared Field Duty Papers of Field Duty Papers).
            if accept_source(item, q):
                return []
        return None

    # 3.37: the recipes recipe items teach.
    recipes = recipe_items(tables, factions)
    taught_crafts = recipe_crafts(factions, recipes)

    def book_usable(record, races):
        allowed = record.get('allowableRaces', 0) or PLAYABLE_RACES
        if record.get('team') == 1:
            allowed &= ~ALLIANCE_RACES
        elif record.get('team') == 2:
            allowed &= ALLIANCE_RACES
        return bool(allowed & (races if races > 0 else PLAYABLE_RACES))

    # 2.88: an item found in a container that opens.
    in_container = defaultdict(set)
    for box, loot in openable_items(tables, items, factions.locks).items():
        for r in loot:
            if (r['chance'] > 0 or r['group']) and r['itemId']:
                in_container[r['itemId']].add(box)
        for rows in CONTAINER_REFS.get(box, {}).values():  # P15 a native reference's rows
            for r in rows:
                if r['chance'] > 0 or r['group']:
                    in_container[r['itemId']].add(box)

    def made(item, q):
        """None, or the drops the used item and the reagents need (or the
        container's own drops)."""
        for used, record in made_by.get(item, ()):
            inputs = {used: obtainable(used, q)}
            inputs.update({r['itemId']: obtainable(r['itemId'], q) for r in record['reagents']})
            if all(v is not None for v in inputs.values()):
                return {i: v for i, v in inputs.items() if v}
        for box in sorted(in_container.get(item, ())):
            from_box = obtainable(box, q)
            if from_box is not None and key_had(box, q):
                return {box: from_box} if from_box else {}
        # 3.37: a recipe a recipe item teaches, like a trainer's (its reagents
        # catalog items), when one of the quest's races may use the recipe
        # item and it can be had (a merchant, a drop).
        for book, reagents in taught_crafts.get(item, ()):
            if not all(r in items for r, _ in reagents) or not book_usable(recipes[book], q['allowableraces']):
                continue
            from_book = obtainable(book, q)
            if from_book is not None:
                return {book: from_book} if from_book else {}
        return None

    def stacks(q, id_pattern, count_pattern, limit):
        out = []
        for i in range(1, limit + 1):
            item, count = q.get(id_pattern.format(i), 0), q.get(count_pattern.format(i), 0)
            if not item and not count:
                continue
            if item not in items or not 0 < count <= 65535:
                raise ValueError('invalid reward item/count')
            out.append({'itemId': item, 'count': count})
        return out

    # 2.94: a collected item another catalog quest rewards (RewardItem /
    # RewardChoiceItemId) has a source when that quest is in the catalog -
    # the least fixpoint from the base quests, so two quests never source
    # each other; the previous-quest closure is the one patch() applies.
    base_ids = {qid for qid, q in quests.items() if not q.get('expanded')}
    rewarded = reward_sources(tables, base_ids)
    # 4.1680 the source items quests hand out at their acceptance (ACCEPT_GIVERS): a quest the realm can offer (a starter
    # and an ender it places) gives its StartItem while it is in the catalog, whether or not it can be completed yet.
    ACCEPT_GIVERS.clear()
    prev_of = {qid: abs(r.get('prevquestid', 0)) for qid, r in addons.items() if r.get('prevquestid', 0)}
    def ancestors(qid):
        out, cur = set(), prev_of.get(qid, 0)
        while cur and cur not in out and len(out) < 64:
            out.add(cur)
            cur = prev_of.get(cur, 0)
        return frozenset(out)
    for gq in tables['quest_template']:
        gid, gitem = gq['id'], gq.get('startitem', 0)
        if gitem > 0 and gitem in items and (gid in starters or gid in item_starters or gid in object_starters or gid in event_starters) and \
                (gid in enders or gid in object_enders):
            ACCEPT_GIVERS.setdefault(gitem, []).append((gid, max(0, gq['allowableraces']), ancestors(gid)))

    def accept_source(item, q):
        """4.1680 another offered quest's source item, when its acceptance does not wait for this quest."""
        if item not in items:
            return False
        races = q['allowableraces']
        if any(g != q['id'] and q['id'] not in anc and (not races or races < 0 or not r or races & r)
               for g, r, anc in ACCEPT_GIVERS.get(item, ())):
            ACCEPT_USED.setdefault(q['id'], set()).add(item)
            return True
        return False
    # 2.95: the refusal detail of a quest without a starter or ender.
    gaps = contact_gap(tables)
    any_contact = {r['quest'] for name in ('creature_queststarter', 'creature_questender', 'gameobject_queststarter',
                                           'gameobject_questender') for r in tables[name]}
    any_contact |= set(item_starters)

    def gaps_any(qid):
        return qid in any_contact

    # 3.31 Player::RewardQuest casts RewardSpell at the player after marking the
    # quest rewarded: the quest giver casts it when it teaches, creates and
    # self-casts nothing (SpellInfo::IsSelfCast: every effect at TARGET_UNIT_CASTER),
    # else the player itself. An effect reaches the player at TARGET_UNIT_TARGET_ANY
    # (25) or with no target (the effect's explicit target), or at the caster
    # when the whole spell is self-cast; FORCE_CAST (140) makes the player cast
    # its spell with the first caster as the target, so only that spell's
    # effects at the caster reach the player. Those effects:
    # SPELL_EFFECT_QUEST_COMPLETE (16: the quest in the log gets
    # AreaExploredOrEventHappens, else CanTakeQuest makes it rewarded - a quest
    # outside the catalog whose gates are its race, class and level only),
    # KILL_CREDIT (90: KilledMonsterCredit) and QUEST_CLEAR (139); PLAY_MUSIC
    # (132, the realm plays no music), a SCRIPT_EFFECT without code or script
    # (77) and a DUMMY on the caster (3) do nothing locally. Any other effect
    # refuses.
    quest_rows = {r['id']: r for r in tables['quest_template']}
    availability_conditions = {r['sourceentry'] for r in tables.get('conditions', ()) if r['sourcetypeorreferenceid'] in (19, 20)}
    next_in_chain = {r['rewardnextquest'] for r in tables['quest_template'] if r.get('rewardnextquest')}
    from generate_npc_spell_profiles import SCRIPT_EFFECT_CODED, serverside_spells

    def take_gates(x):
        """Player::CanTakeQuest of a quest outside the catalog reduced to its race,
        class and level: [races, classes, minLevel, maxLevel], or None when any
        other gate (previous, next, exclusive, breadcrumb, skill, reputation,
        conditions, timer, daily / weekly / seasonal, a chain) applies."""
        t, a = quest_rows.get(x), addons.get(x, {})
        if t is None or x in quests or x in availability_conditions or x in next_in_chain or t.get('rewardnextquest') or t['timeallowed']:
            return None
        if any(a.get(f, 0) for f in ('prevquestid', 'nextquestid', 'exclusivegroup', 'breadcrumbforquestid', 'requiredskillid',
                                      'requiredminrepfaction', 'requiredmaxrepfaction')):
            return None
        if t['flags'] & (QUEST_FLAGS_DAILY | QUEST_FLAGS_WEEKLY) or a.get('specialflags', 0) & ~QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT:
            return None
        return [t['allowableraces'] & 0xffffffff, a.get('allowableclasses', 0) & 0xffffffff, max(0, min(80, t['minlevel'])), max(0, min(80, a.get('maxlevel', 0)))]

    # 4.1069 a RewardSpell that only buffs the character (Player::RewardQuest casts it on her, triggered): every
    # effect an aura of the stat / resistance / power / speed kinds at the caster or its target, the client spell
    # the runtime casts (a definition it cannot decode is skipped there, the quest still completes).
    STAMP_OUT_BONFIRE = 45437
    # 4.1240 and the quest-invisibility detections (MOD_INVISIBILITY_DETECT 19: the See ... Invisibility rewards the
    # runtime's buffInvisDetect keeps) and the unscripted DUMMY auras (4) nothing hears; a FORCE_CAST (140) at the
    # character of such a buff (Forcecast: See Quest Invis 1 59187 -> 57745).
    # 4.1657 and DAMAGE_SHIELD (15: Razorhide 16610), MOD_HEALING_PCT (136) and MOD_FACTION_REPUTATION_GAIN (190: A'dal's Song
    # of Battle 39953, Kael'thas and the Verdant Sphere).
    BUFF_AURAS = {29, 22, 101, 99, 124, 137, 85, 143, 13, 79, 31, 34, 133, 189, 8, 20, 161, 19, 4, 15, 136, 190,
                  9}  # 4.1722 MOD_ATTACKSPEED (9): Call of Air's 8385 beside its MOD_INCREASE_SPEED
    reward_durations = dbc_rows(factions.dbc / 'SpellDuration.dbc')  # 4.1451
    def buff_reward(spell, depth=0):
        row = factions.spells.get(spell)
        if row is None or (spell in factions.scripted_spells and spell not in PORTED_REWARD_SPELL_SCRIPTS) or depth > 1:
            return False
        # 4.1451 or a phase aura (player_phase_aura): RewardQuest's cast puts the character in its phase (Where Dragons
        # Fell's Wyrmrest Temple vision 61043; its ROOT is not kept).
        if spell not in factions.scripted_spells and player_phase_aura(row, reward_durations):
            return True
        effects = [k for k in range(3) if row[71 + k]]
        return bool(effects) and all((row[71 + k] in (6, 35, 65) and row[95 + k] in BUFF_AURAS and
                                      (row[95 + k] != 4 or not factions.spell_script_rows.get(spell)) and
                                      row[86 + k] in (1, 21, 22, 25, 0) and row[89 + k] in (0, 30, 31)) or
                                     (row[71 + k] == 140 and row[86 + k] in (1, 25) and row[116 + k] and buff_reward(row[116 + k], depth + 1)) or
                                     # 4.1722 beside a SEND_EVENT nothing runs (Spell::EffectSendEvent does nothing)
                                     (row[71 + k] == 61 and row[110 + k] not in handled_event_ids(tables))
                                     for k in effects) and any(row[71 + k] != 61 for k in effects)
    reward_hit_spells = {r['event_param1'] for r in tables.get('smart_scripts', ()) if r['event_type'] in (8, 31)}  # 4.1722

    def reward_effects(spell, depth=0):
        """[kind, value, races, classes, minLevel, maxLevel] per effect that
        reaches the player, or None. 3.32: a serverside spell (spell_dbc, which
        DBCStorage::LoadFromDB adds to sSpellStore) counts as well - the quests'
        placeholder reward spells carry no effect at all."""
        # 4.1095 npc_midsummer_bonfire::SpellHit (midsummer.cpp): Stamp Out Bonfire 45437,
        # the Desecrate this Fire! quests' reward, puts out the other team's bonfire
        # and SetPvP(true) on its caster - the runtime's kind 5.
        if spell == STAMP_OUT_BONFIRE and not depth:
            return [[5, spell, 0, 0, 0, 0]]
        row = factions.spells.get(spell) or serverside_spells().get(spell)
        if row is None or depth > 1:
            return None
        # 4.1417 spell_gen_oracle_wolvar_reputation (spell_generic.cpp, the Frenzyheart / Oracles choice): EFFECT_0's
        # value names the faction, EFFECT_1's the standing ReputationMgr::SetReputation sets unless the character's is
        # higher already - kind 7 [7, faction, standing].
        from generate_npc_spell_profiles import spell_script_names
        if spell_script_names().get(spell) == frozenset({'spell_gen_oracle_wolvar_reputation'}):
            signed = lambda v: v - (1 << 32) if v & 0x80000000 else v
            faction, standing = signed(row[80]) + row[74], signed(row[81]) + row[75]
            if [row[71 + k] for k in range(3)] != [3, 3, 3] or not 0 < faction < 0x10000 or not 0 < standing <= 42999:
                return None
            return [[7, faction, standing, 0, 0, 0]]
        out = []
        for k in range(3):
            effect = row[71 + k]
            if not effect:
                continue
            target = (row[86 + k], row[89 + k])
            misc = row[110 + k]
            # 4.1070 a DUMMY of no target (Attunement to the Core 22877, Arcane Cloaking 28006): nothing reaches anyone.
            # 4.1096 a REMOVE_AURA at TARGET_DEST_CASTER alone (Bombing Run: On Quest Complete 40198 ->
            # 40200): the effect has no unit target (Spell::EffectRemoveAura returns), nothing reaches anyone.
            if effect == 164 and target == (18, 0):
                continue
            # 4.1196 a SCRIPT_EFFECT at the caster whose spell_scripts rows (effect 0, no delay) only REMOVE_AURA (14):
            # Map::ScriptsProcess's RemoveAurasDueToSpell on the character - kind 6.
            removes = factions.spell_script_rows.get(spell, ())
            # 4.1417 or at the reward cast's own target, the character (TARGET_UNIT_TARGET_ANY: Weakness to Lightning 46550).
            if effect == 77 and (target == (1, 0) or (not depth and target == (25, 0))) and k == 0 and spell not in factions.named_spells and removes and \
                    all(r['command'] == 14 and not r['delay'] and not r['effindex'] and r['datalong'] > 0 for r in removes):
                out += [[6, r['datalong'], 0, 0, 0, 0] for r in removes]
                continue
            # 4.1722 a SEND_EVENT whose event nothing runs (no event_scripts row, no GO_EVENT_INFORM, no C++ ProcessEvent):
            # Spell::EffectSendEvent does nothing (Kill the Shadow Council's 72411 -> event 23542, Cleansing Witch Hill's
            # 42169 -> 15298).
            if effect == 61 and misc not in handled_event_ids(tables):
                continue
            # 4.1722 or a DUMMY at a nearby entry (TARGET_UNIT_NEARBY_ENTRY 38) no SpellScript and no SmartAI SPELLHIT hears:
            # the creature it finds takes nothing (Hurley Blackbreath's / Lost Thunderbrew Recipe's 47107 -> 47104).
            if effect == 3 and target == (38, 0) and spell not in factions.scripted_spells and spell not in reward_hit_spells:
                continue
            # 4.1196 or a DUMMY at the caster's pet (TARGET_UNIT_PET) no script hears.
            if effect == 132 or (effect == 3 and target in ((1, 0), (1, 1), (0, 0), (5, 0))) or \
                    (effect == 77 and spell not in factions.scripted_spells and spell not in SCRIPT_EFFECT_CODED):
                if effect != 132 and spell in factions.scripted_spells:
                    return None
                continue
            self_cast = all(row[86 + e] == 1 for e in range(3) if row[71 + e])
            if not (target == (1, 0) and (depth or self_cast) or (not depth and target in ((25, 0), (0, 0)))):
                return None
            if effect == 140 and row[116 + k]:
                inner = reward_effects(row[116 + k], depth + 1)
                if inner is None:
                    return None
                out += inner
            elif effect == 16 and misc in quests and quests[misc].get('id') == misc:
                # P15 a catalog quest: the runtime reads its own CanTakeQuest gate (kind 9) - Nether Gas In a Fel Fire Engine
                # 10850's serverside 38758 completes Fel Reavers, No Thanks! 10855.
                out.append([9, misc, 0, 0, 0, 0])
            elif effect == 16:
                gates = take_gates(misc)
                if gates is None:
                    return None
                out.append([2, misc] + gates)
            elif effect == 90 and misc > 0:
                out.append([3, misc, 0, 0, 0, 0])
            elif effect == 139 and misc in quest_rows:
                out.append([4, misc, 0, 0, 0, 0])
            # 4.1722 DISCOVER_TAXI (154): Spell::EffectDiscoverTaxi's taxi node joins the character's known nodes - kind 8
            # (the reward 64090 of 12523, taxi node 308).
            elif effect == 154 and 0 < misc < 0x10000:
                out.append([8, misc, 0, 0, 0, 0])
            else:
                return None
        return out if len(out) <= 6 else None
    negative_prev = {r['id']: -r['prevquestid'] for r in tables['quest_template_addon'] if r.get('prevquestid', 0) < 0}  # 4.1244
    while True:
        reward_used = {}
        CREDIT_USED.clear()  # 4.1236
        RECIPE_USED.clear()  # 4.1486
        ACCEPT_USED.clear()  # 4.1680
        records, refused, detail = {}, {}, {}
        for q in sorted(tables['quest_template'], key=lambda r: r['id']):
            qid = q['id']
            if qid in quests and not quests[qid].get('expanded'):
                continue
            # P15 a negative RewardSpell casts nothing: Player::RewardQuest casts GetRewSpellCast() only when > 0 (else the
            # RewardDisplaySpell when > 0; PlayerQuest.cpp:855-876) - Blood Is Thicker 13833's -1 is no reward spell.
            if q['rewardspell'] < 0:
                q = dict(q, rewardspell=0)
            a = addons.get(qid, {})
            why = None
            starter_item = item_starters.get(qid) if qid not in starters else None
            # 2.71: a quest-giver object starts or ends the quest when no creature
            # (or starting item) does.
            starter_object = object_starters.get(qid) if qid not in starters and not starter_item else None
            ender_object = object_enders.get(qid) if qid not in enders else None
            event_giver = event_starters.get(qid) if qid not in starters and not starter_item and not starter_object else None
            if (qid not in starters and not starter_item and not starter_object and not event_giver) or (qid not in enders and not ender_object):
                why = 'no spawned catalog creature starter/ender'
                # 2.95: the per-quest detail.
                if not gaps_any(qid):
                    detail[qid] = 'no starter or ender in the reference data'
                else:
                    detail[qid] = gaps(qid, 'starter' if qid not in starters and not starter_item and not starter_object and not event_giver else 'ender')
            elif q['requiredplayerkills'] and not (q['questsortid'] > 0 and q['requiredplayerkills'] <= 65535):
                # 4.1056 a TimeAllowed quest runs its timer at runtime (local_quest_extra_rewards.hpp, 4.1050).
                # P15 a RequiredPlayerKills quest of a zone (ObjectMgr's QUEST_SPECIAL_FLAGS_PLAYER_KILL, Player::KilledPlayerCredit
                # in the quest's own zone: GetZoneOrSort >= 0) is a 'pvp' objective; one without a zone has no credit path.
                why = 'timed/PvP objective'
            elif q['rewardspell'] and not factions.learned_spells(q['rewardspell']) and not factions.specialization_reward(q['rewardspell']) and not factions.inert_reward_spell(q['rewardspell']) and \
                    not factions.riding_reward(q['rewardspell']) and \
                    reward_effects(q['rewardspell']) is None and not buff_reward(q['rewardspell']) and not reward_teleport(q['rewardspell']) and \
                    not learn_bind_reward(q['rewardspell']):
                # 4.1056 the title, talents, honor and arena points are paid at runtime (4.1050).
                why = 'reward spell/title/talents/honor'
            elif a.get('specialflags', 0) & QUEST_SPECIAL_FLAGS_DB_ALLOWED & ~(ALLOWED_SPECIAL_FLAGS | (QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT if qid in explore or qid in event_credited or
                    # 4.1724 or the quest's own SourceSpellID completes it at the acceptance (sourceComplete)
                    (a.get('sourcespellid', 0) and (source_spell_effects(a['sourcespellid']) or {}).get('sourceComplete') == qid) else 0)):
                why = 'event/exploration/monthly special flag'
            elif qid in POOLED_QUESTS and POOLED_QUESTS[qid] is None:
                # 2.87: a pool the realm's daily choice does not model.
                why = 'daily or weekly quest pool'
            elif (a.get('sourcespellid', 0) and source_spell_effects(a['sourcespellid']) is None) or not mail_ok(a.get('rewardmailtemplateid', 0)) or \
                    (a.get('requiredskillid', 0) and a['requiredskillid'] not in PROFESSION_SKILLS and a['requiredskillid'] != SKILL_RIDING):
                why = 'source spell/skill/mail'
            # 4.1565 RequiredItemId5/6 are ordinary item objectives (QUEST_ITEM_OBJECTIVES_COUNT 6), no longer refused.
            elif q['rewardmoney'] < -1000000000:
                why = 'money payment out of range'
            elif q['startitem'] and q['startitem'] not in items:
                why = 'source item outside the catalog'
            objectives, drops = [], {}
            if why is None:
                for i in range(1, 5):
                    entry, count = q[f'requirednpcorgo{i}'], q[f'requirednpcorgocount{i}']
                    if entry < 0:
                        # 2.72: a gameobject a character uses (GOOBER, KillCreditGO).
                        # 4.1173 or a goober an installed row summons (useTransientObject: KillCreditGO).
                        if (-entry not in goobers and -entry not in summoned_goobers) or not count:
                            why = 'gameobject objective'
                            break
                        objectives.append({'type': 'object', 'entry': -entry, 'count': count,
                                           'text': goobers[-entry][0]['name'] if -entry in goobers else summoned_goobers[-entry]})
                        continue
                    if entry and count:
                        killable = (entry in live or entry in summoned) and (attackable_entry(entry, q['allowableraces']) or entry in hostile_ports)
                        killable = killable or ((entry in live or entry in summoned) and vehicle_attackable(entry, q['startitem']))  # 4.1460
                        killable = killable or ((entry in live or entry in summoned) and worn_attackable(entry, q['startitem']))  # 4.1667
                        killable = killable or ((entry in live or entry in summoned) and  # P15 at war with the capped faction
                                                war_attackable(entry, q['allowableraces'], a.get('requiredmaxrepfaction', 0)))
                        killable = killable or any((e in live or e in summoned) and attackable_entry(e, q['allowableraces'])
                                                   for e in creditors.get(entry, ()))
                        # 2.86: a script's credit (KilledMonsterCredit) needs no
                        # spawned creature; patch_summon_catalog.py adds the
                        # definition of an entry the catalog lacks.
                        # 4.1171 or a creature a script summons (High Justice Grimstone, summoned at the Ring of Law).
                        by_script = any(o in live or o in summoned or isinstance(o, tuple) for o in credited.get(entry, ())) if isinstance(credited, dict) else entry in credited
                        by_script = by_script or entry in RUNTIME_KILL_CREDITS  # 4.1097
                        by_script = by_script or entry in recipe_credits  # 4.1222 a recipe's KILL_CREDIT at the crafter
                        by_script = by_script or entry in VEHICLE_CREDITS  # 4.1227 a vehicle's quest ability
                        if not killable and not by_script and reward_credit_quests.get(entry, set()) - {qid}:  # 4.1236
                            by_script = True
                            CREDIT_USED.setdefault(qid, set()).add(entry)
                        by_script = by_script or entry in event_credits  # 4.1162 an item's event
                        if not killable and not by_script and not any(
                                obtainable(i, q) is not None for i in use_credits.get(entry, ())):
                            why = 'kill target not attackable or not spawned'
                            KILL_BLOCKERS[qid] = entry
                            break
                        objectives.append({'type': 'kill', 'entry': entry, 'count': count})
                for i in range(1, 7):  # 4.1565 all six item objectives
                    if why:
                        break
                    item, count = q[f'requireditemid{i}'], q[f'requireditemcount{i}']
                    if item and count:
                        # 2.70: the quest's own source item (given at acceptance)
                        # or a kept starting item satisfies the objective.
                        if item in items and ((item == q['startitem'] and count <= max(1, a.get('provideditemcount', 0))) or
                                              (item == starter_item and count == 1 and item_rows.get(item, {}).get('maxcount', 0) > 0)):
                            objectives.append({'type': 'collect', 'entry': item, 'count': count})
                            continue
                        from_npcs = sorted(e for e in sources.get(item, ()) if attackable_entry(e, q['allowableraces']))
                        plain = from_npcs or chest_items.get(item) or instance_chests.get(item) or goober_created.get(item) or item in event_goober_items or \
                            other_source(item, q['allowableraces'], reward=False) or item in heroic_items or \
                            any(e in spawned for e in click_items.get(item, ())) or item in possess_items or item in VEHICLE_ITEMS or item in TRANSIENT_HOLE_ITEMS or \
                            disguise_vendor(item, q)  # 4.1231, 4.1611, 4.1760, 4.1762, 4.1849
                        # 4.1680 or a rogue's quest (AllowableClasses CLASSMASK_ROGUE alone) picks it from the pockets of an
                        # attackable creature (Pick Pocket, LOOT_PICKPOCKETING: Mathias and the Defias 2242, The Kirin Tor 2478).
                        plain = plain or (a.get('allowableclasses', 0) == 8 and
                                          any(attackable_entry(e, q['allowableraces']) for e in pickpocketed.get(item, ())))
                        # 4.1991 or a quest only one class takes (AllowableClasses) whose trainer spell's CHANNEL_DEATH_ITEM makes it
                        # (Drain Soul's Soul Shard: Components for the Enchanted Gold Bloodrobe 4784, a warlock's).
                        plain = plain or any(a.get('allowableclasses', 0) and not a['allowableclasses'] & ~mask
                                             for mask in death_items.get(item, ()))
                        # 4.1340 or inside an openable item (item_loot_template: the Brightly Colored Egg's shell fragments)
                        # that a creature drops, a chest holds or another plain source gives.
                        if not plain:
                            for box in containers.get(item, ()):
                                if not key_had(box, q):  # P15 a locked container's key
                                    continue
                                if any(attackable_entry(e, q['allowableraces']) for e in sources.get(box, ())) or chest_items.get(box) or \
                                        instance_chests.get(box) or other_source(box, q['allowableraces'], reward=False):
                                    plain = True
                                    CONTAINER_USED.setdefault(qid, set()).add(box)
                                    break
                        via_use = None if plain else made(item, q)
                        # 2.94: another catalog quest's reward, when nothing else gives it.
                        by_reward = not plain and via_use is None and reward_source(item, q['allowableraces'])
                        if by_reward:
                            reward_used.setdefault(qid, set()).add(item)
                        # 4.1486 or crafted with a recipe another catalog quest's reward spell teaches (REWARD_RECIPE_QUESTS).
                        by_recipe = not plain and via_use is None and not by_reward and any(
                            t != qid and (not races_ or not q['allowableraces'] or races_ & q['allowableraces'])
                            for t, races_ in REWARD_RECIPE_QUESTS.get(item, {}).items())
                        if by_recipe:
                            RECIPE_USED.setdefault(qid, set()).add(item)
                        # 4.1680 or another offered quest's source item (ACCEPT_GIVERS: Field Duty's Signed Field Duty Papers).
                        by_accept = not plain and via_use is None and not by_reward and not by_recipe and accept_source(item, q)
                        if item not in items or not (plain or via_use is not None or by_reward or by_recipe or by_accept):
                            why = 'item without an attackable catalog source'
                            ITEM_BLOCKERS[qid] = item  # 4.1191 the report's refusedItems
                            break
                        objectives.append({'type': 'collect', 'entry': item, 'count': count})
                        # 4.1799 the route that admitted the item (the report's collectRoutes, test_added_quests).
                        COLLECT_ROUTES.setdefault(item, 'loot' if from_npcs else
                                                  'chest' if chest_items.get(item) or instance_chests.get(item) else
                                                  'plain' if plain else 'use' if via_use is not None else
                                                  'reward' if by_reward else 'recipe' if by_recipe else 'accept')
                        if from_npcs:
                            drops[item] = from_npcs
                        for used, from_used in (via_use or {}).items():
                            drops.setdefault(used, from_used)
            if why is None and starter_item:
                # 2.70: the item that begins the quest drops from attackable
                # catalog creatures; it joins their loot like a collected item.
                from_npcs = sorted(e for e in sources.get(starter_item, ()) if attackable_entry(e, q['allowableraces']))
                # 2.87: or a quest chest, a merchant or a trainer recipe; 3.33:
                # or an instance chest.
                in_chest = chest_items.get(starter_item) or instance_chests.get(starter_item) or starter_item in event_goober_items  # 4.1422
                # 4.1545 or a placed creature's heroic / raid-mode template drops it (4.1231's heroic_items, as for a
                # collected item): the Battered Hilt of the Quel'Delar chain, in the Frozen Halls' heroic trash loot.
                in_chest = in_chest or starter_item in heroic_items
                if not from_npcs and not in_chest and not other_source(starter_item, q['allowableraces'], reward=False) and \
                        reward_source(starter_item, q['allowableraces']):
                    reward_used.setdefault(qid, set()).add(starter_item)  # 2.94
                elif not from_npcs and not in_chest and not other_source(starter_item, q['allowableraces']):
                    # 4.1230 or made by using an item, or found in a container, that can be had (as a collected item).
                    via_start = made(starter_item, q)
                    if via_start is None:
                        why = 'quest-starting item without an attackable catalog source'
                    else:
                        for used, from_used in via_start.items():
                            drops.setdefault(used, from_used)
                elif from_npcs:
                    drops[starter_item] = from_npcs
            if why is None and q['requiredplayerkills']:
                # P15 Player::KilledPlayerCredit -> KilledPlayerCreditForQuest: PlayerCount up to RequiredPlayerKills; the quest
                # completes when it is reached (CanCompleteQuest, PlayerQuest.cpp:343). entry is the quest's zone (ZoneOrSort).
                objectives.append({'type': 'pvp', 'entry': q['questsortid'], 'count': q['requiredplayerkills'], 'text': 'Players slain'})
            if why is None and a.get('specialflags', 0) & QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT:
                # 2.72: the explored area is one more objective.
                objectives.append({'type': 'event', 'entry': 0, 'count': 1,
                                   'text': (clean(q.get('areadescription') or '') or clean(q['logtitle']) or 'Explore')[:128]})
            if why is None and len(objectives) > MAX_OBJECTIVES:
                why = 'more than four objectives'
            if why is None:
                try:
                    fixed = stacks(q, 'rewarditem{}', 'rewardamount{}', 4)
                    choices = stacks(q, 'rewardchoiceitemid{}', 'rewardchoiceitemquantity{}', 6)
                    reps = []
                    for i in range(1, 6):
                        faction = q.get(f'rewardfactionid{i}', 0)
                        if faction:
                            value = q.get(f'rewardfactionvalue{i}', 0)
                            if not -9 <= value <= 9:
                                raise ValueError('reward faction value id out of range')
                            reps.append({'factionId': faction, 'valueId': value, 'overrideValue': q.get(f'rewardfactionoverride{i}', 0)})
                    drop_rows = []
                    for i in range(1, 5):
                        item, count = q[f'itemdrop{i}'], q[f'itemdropquantity{i}']
                        if item and count > 0:
                            if item not in items:
                                raise ValueError('item drop outside the catalog')
                            # Player::RewardQuest: a quest-bound item of a
                            # non-repeatable quest goes whole (9999), else the quantity.
                            whole = item_rows.get(item, {}).get('bonding') == BIND_QUEST_ITEM and \
                                not a.get('specialflags', 0) & QUEST_SPECIAL_FLAGS_REPEATABLE
                            drop_rows.append({'itemId': item, 'count': 65535 if whole else min(count, 65535)})
                except ValueError:
                    why = 'invalid reward'
            if why is None and not objectives:
                # 2.73: an object ender needs no text (Candy Bucket: accept and hand in).
                # 2.84: nor does a QUEST_TYPE_AUTOCOMPLETE (0) quest - the reference
                # completes it at acceptance (the Lunar Festival elders).
                if not q['logdescription'] and not q['questdescription'] and not ender_object and q['questtype'] != 0:
                    why = 'empty definition'
                else:
                    # An object ender needs no objective (the quest is complete at once).
                    objectives = [] if ender_object else [{'type': 'talk', 'entry': enders[qid], 'count': 1}]
            if why is not None:
                refused[qid] = why
                continue
            first = fixed[0] if fixed else {'itemId': 0, 'count': 0}
            record = {'id': qid, 'expanded': True, 'title': clean(q['logtitle']) or f'Quest {qid}',
                      'description': clean(q['logdescription'] or q['questdescription'], 1024) or clean(q['logtitle']),
                      'giverEntry': starters.get(qid, 0), 'turnInEntry': enders.get(qid, 0), 'minLevel': max(1, min(80, q['minlevel'])),
                      'allowableRaces': max(0, q['allowableraces']), 'allowableClasses': max(0, a.get('allowableclasses', 0)),
                      'prerequisite': max(0, a.get('prevquestid', 0)) or CHAIN_NEXT_PREVIOUS.get(qid, 0),  # 4.1437 the chain's previous quest
                      'requiredMinRepFaction': max(0, a.get('requiredminrepfaction', 0)),
                      'requiredMinRepValue': a.get('requiredminrepvalue', 0),
                      'requiredMaxRepFaction': max(0, a.get('requiredmaxrepfaction', 0)),
                      'requiredMaxRepValue': a.get('requiredmaxrepvalue', 0),
                      'reputationRequirements': [{'factionId': q[f'requiredfactionid{i}'], 'value': q[f'requiredfactionvalue{i}']}
                                                 for i in (1, 2) if q[f'requiredfactionid{i}']],
                      'xp': max(50, q['questlevel'] * 80), 'money': max(0, q['rewardmoney']),
                      'rewardItem': first['itemId'], 'rewardCount': first['count'], 'additionalRewards': fixed[1:],
                      'rewardChoices': choices, 'reputationRewards': reps, 'objectives': objectives}
            if q['startitem']:
                item = q['startitem']
                # TakeQuestSourceItem keeps an item that starts this quest and is
                # also one of its required items.
                keep = item_rows.get(item, {}).get('startquest') == qid and \
                    any(q[f'requireditemid{i}'] == item for i in range(1, 7))
                record['startItem'] = {'itemId': item, 'count': max(1, a.get('provideditemcount', 0)), 'keep': keep}
            if drop_rows:
                record['itemDrops'] = drop_rows
            if a.get('specialflags', 0) & QUEST_SPECIAL_FLAGS_EXPLORATION_OR_EVENT and qid in explore:
                record['exploreTriggers'] = explore[qid][:4]
            if starter_object:
                record['giverObject'] = starter_object
            if event_giver:  # 3.32
                record['giverEntry' if event_giver[0] == 'c' else 'giverObject'] = event_giver[1]
                record['giverEvent'] = event_giver[2]
            elif qid in active_event_quests and not starter_item and 'giverEvent' not in record:
                # 4.1338 a lone CONDITION_ACTIVE_EVENT (12) availability row of a scheduled event: offered only while
                # it runs (ConditionMgr's IsGameEventActive; the host's giverEvent check).
                record['giverEvent'] = active_event_quests[qid]
            if a.get('specialflags', 0) & QUEST_SPECIAL_FLAGS_NO_REP_SPILLOVER:
                record['noRepSpillover'] = True  # 3.35
            if ender_object:
                record['turnInObject'] = ender_object
            if q['rewardspell'] and factions.specialization_reward(q['rewardspell']):
                # 4.1120 a profession specialization: LEARN_SPELL of a TRADE_SKILL spell, UNLEARN_SPECIALIZATION of the others.
                learn, unlearn = factions.specialization_reward(q['rewardspell'])
                record['rewardSpecialization'] = learn
                if unlearn:
                    record['rewardUnlearnSpecializations'] = unlearn[:3]
            elif q['rewardspell'] and factions.learned_spells(q['rewardspell']):
                # 2.74 Player::RewardQuest casts RewardSpell: a LEARN_SPELL teaches
                # its spells (the class quests' forms, totems, demons, stances).
                record['rewardLearnSpells'] = factions.learned_spells(q['rewardspell'])[:3]
            elif q['rewardspell'] and factions.riding_reward(q['rewardspell']):
                # 4.1211 the class mount: the mount spell taught, the riding skill raised to the rank.
                learn, riding = factions.riding_reward(q['rewardspell'])
                record['rewardLearnSpells'] = learn[:3]
                record['rewardRidingSkill'] = riding
            elif q['rewardspell'] and not factions.inert_reward_spell(q['rewardspell']) and reward_effects(q['rewardspell']):
                record['rewardSpellEffects'] = reward_effects(q['rewardspell'])
            elif q['rewardspell'] and learn_bind_reward(q['rewardspell']):
                record['rewardLearnSpells'], record['rewardBind'] = learn_bind_reward(q['rewardspell'])  # 4.1400
            elif q['rewardspell'] and reward_teleport(q['rewardspell']):
                record['rewardTeleport'] = reward_teleport(q['rewardspell'])  # 4.1400
            elif q['rewardspell'] and buff_reward(q['rewardspell']):
                cast = q['rewardspell']
                row = factions.spells.get(cast)
                if row and row[71] == 140 and not row[72] and not row[73]:
                    cast = row[116]  # 4.1240 the forced spell the character casts on herself
                record['rewardCastSpell'] = cast  # 4.1069
            if a.get('sourcespellid', 0):
                record.update(source_spell_effects(a['sourcespellid']))  # 4.1204
            if a.get('requiredskillid', 0):
                # 2.74 Player::SatisfyQuestSkill: the skill at RequiredSkillPoints.
                record['requiredSkill'] = a['requiredskillid']
                record['requiredSkillValue'] = min(450, max(0, a.get('requiredskillpoints', 0)))
            if q['rewardmoney'] < 0:
                # 2.70 Player::CanCompleteQuest / RewardQuest: a negative
                # RewardMoney is a payment taken with the reward.
                record['moneyCost'] = -q['rewardmoney']
            if a.get('specialflags', 0) & QUEST_SPECIAL_FLAGS_REPEATABLE:
                # 2.70 SatisfyQuestStatus: a repeatable quest is taken again after its reward.
                record['repeatable'] = True
                # 2.85 SatisfyQuestDay / SatisfyQuestWeek: a daily quest once per
                # day, a weekly once per week (World::ResetDailyQuests at 06:00,
                # ResetWeeklyQuests on Thursday 06:00).
                if q['flags'] & QUEST_FLAGS_DAILY:
                    record['reset'] = 'daily'
                elif q['flags'] & QUEST_FLAGS_WEEKLY:
                    record['reset'] = 'weekly'
                elif a.get('specialflags', 0) & QUEST_SPECIAL_FLAGS_MONTHLY:
                    # 4.1726 SatisfyQuestMonth: once per month (World::ResetMonthlyQuests, the 1st at 06:00).
                    record['reset'] = 'monthly'
            if a.get('rewardmailtemplateid', 0):
                # 2.87 Player::RewardQuest: MailDraft(RewardMailTemplateId) from the
                # quest ender after RewardMailDelay; the realm sends it at once.
                mail = mails[a['rewardmailtemplateid']]
                record['rewardMail'] = {'template': a['rewardmailtemplateid'], 'delaySeconds': max(0, a.get('rewardmaildelay', 0)),
                                        'subject': mail['subject'], 'body': mail['body'], 'items': mail['items']}
            if POOLED_QUESTS.get(qid):
                # 2.87 PoolMgr::ChangeDailyQuests: max_limit of the pool's quests
                # are offered in each reset period.
                pool, limit, members = POOLED_QUESTS[qid]
                record['pool'] = {'id': pool, 'max': limit, 'members': members}
            if starter_item:
                # AddQuestAndCheckCompletion: the starting item is destroyed unless
                # the quest requires it and it has a MaxCount.
                keep = any(q[f'requireditemid{i}'] == starter_item for i in range(1, 7)) and \
                    item_rows.get(starter_item, {}).get('maxcount', 0) > 0
                record['starterItem'] = {'itemId': starter_item, 'keep': keep}
            records[qid] = (record, drops, abs(a.get('prevquestid', 0)) or CHAIN_NEXT_PREVIOUS.get(qid, 0))  # 4.1437
        kept = previous_closure(records, base_ids)
        # 4.1244 a quest whose negative PrevQuestId (that quest active, SatisfyQuestPreviousQuest) is the one its
        # reward serves (Chapter I's Green Hills of Stranglethorn - Chapter I for The Green Hills of Stranglethorn):
        # its reward counts while the parent is a candidate; patch()'s stale-reward pass drops both if it is not.
        parents = set(negative_prev.values())
        tentative = {qid for qid in previous_closure(records, base_ids | parents) - kept if qid in negative_prev}
        grown = reward_sources(tables, base_ids | kept | tentative)
        if grown == rewarded:
            break
        rewarded = grown
    GOOBER_CREATED.clear()
    GOOBER_CREATED.update(goober_created)  # 4.1403
    if os.environ.get('QUEST_GAP_TRACE'):  # 4.1730 probe aid (off by default): the sets a refusal was judged against
        Path(os.environ['QUEST_GAP_TRACE']).write_text(json.dumps({
            'kill': KILL_BLOCKERS, 'item': ITEM_BLOCKERS, 'detail': {str(k): v for k, v in detail.items()},
            'npcs': sorted(npcs), 'spawned': sorted(spawned), 'live': sorted(live), 'summoned': sorted(summoned),
            'summonEntries': sorted(summon_entries), 'items': sorted(items), 'givers': sorted(givers),
            'killAttackable': {str(e): [attackable_entry(e, 0) if e in npcs else None] for e in set(KILL_BLOCKERS.values())},
        }, default=list))
    return records, refused, chests, chest_items, givers, goobers, reward_used, detail


def object_quest_contacts(contacts, npcs, starts, ends):
    """Rebuild template contacts independently of the presence of GO spawns."""
    if any(entry >= 0x80000000 for entry in npcs):
        raise ValueError('Creature entry collides with object contact namespace')
    result = {entry: rows for entry, rows in contacts.items() if entry < 0x80000000}
    for entry in sorted(set(starts) | set(ends)):
        if not 0 < entry < 0x80000000:
            raise ValueError('Invalid object quest contact entry')
        rows = sorted(set(starts.get(entry, ())) | set(ends.get(entry, ())))
        if len(rows) > 512:
            raise ValueError('Object quest contact bound exceeded')
        result[entry | 0x80000000] = rows
    return result


def patch(catalog: Path, tables, factions: Factions, credited=frozenset(), event_credited=frozenset()):
    load_summoned_vehicles(catalog)  # 4.1226
    load_inert_dummy_spells(tables, factions)  # 4.1243
    CREDIT_USED.clear()  # 4.1236
    RECIPE_USED.clear()  # 4.1486
    records, refused, chests, chest_items, givers, goobers, reward_used, detail = candidates(catalog, tables, factions, credited, event_credited)
    quests = read_pack(catalog / 'quests.pack')
    npcs = read_pack(catalog / 'npcs.pack')
    contacts = read_pack(catalog / 'contacts.pack')
    # A second run recomputes the quests the first added ('expanded').
    previous = {qid for qid, q in quests.items() if q.get('expanded')}
    for qid in previous:
        del quests[qid]
    for entry in list(contacts):
        rows = [qid for qid in contacts[entry] if qid not in previous]
        if len(rows) != len(contacts[entry]):
            contacts[entry] = rows
    added = dict(records)
    # The previous quest (either sign) must be obtainable locally.
    while True:
        remove = [qid for qid, (_, _, prev) in added.items() if prev and prev not in quests and prev not in added]
        if not remove:
            break
        for qid in remove:
            detail[qid] = f'previous quest {added[qid][2]} outside the catalog'
            del added[qid]
            refused[qid] = 'previous quest outside the catalog'
    # The collected items join their sources' loot; ordinary loot gives way.
    needed = {o['entry'] for q in quests.values() for o in q['objectives'] if o['type'] == 'collect'}
    needed |= {item for _, drops, _ in added.values() for item in drops}
    while True:
        dropped = []
        for qid, (record, drops, _) in sorted(added.items()):
            for item, from_npcs in drops.items():
                ok = False
                for entry in from_npcs:
                    loot = npcs[entry].setdefault('loot', [])
                    if any(s['itemId'] == item for s in loot):
                        ok = True
                        continue
                    # 4.1569 Loot::FillLoot keeps quest items (quest_items, MAX_NR_QUEST_ITEMS) apart from the
                    # ordinary ones (MAX_NR_LOOT_ITEMS): a quest item only gives way to the quest-item cap, and
                    # ordinary loot no longer makes room for it.
                    quest_count = sum(1 for s in loot if s['itemId'] in needed)
                    while len(loot) >= MAX_LOOT and quest_count < MAX_QUEST_LOOT:
                        ordinary = [s for s in loot if s['itemId'] not in needed]
                        if not ordinary:
                            break
                        loot.remove(ordinary[-1])
                    if len(loot) < MAX_LOOT and quest_count < MAX_QUEST_LOOT:
                        loot.append({'itemId': item, 'count': 1})
                        ok = True
                if not ok:
                    dropped.append(qid)
                    break
        if not dropped:
            break
        for qid in dropped:
            del added[qid]
            refused[qid] = 'item sources carry thirty-two quest items already'
        while True:
            remove = [qid for qid, (_, _, prev) in added.items() if prev and prev not in quests and prev not in added]
            if not remove:
                break
            for qid in remove:
                detail[qid] = f'previous quest {added[qid][2]} outside the catalog'
                del added[qid]
                refused[qid] = 'previous quest outside the catalog'
    # 2.94: an item a quest collects from another quest's reward keeps a
    # rewarding quest in the catalog (the loot rule above may drop one).
    while True:
        final = reward_sources(tables, set(quests) | set(added))
        races = {q['id']: max(0, q['allowableraces']) for q in tables['quest_template'] if q['id'] in reward_used or q['id'] in ACCEPT_USED}  # 4.1680
        kept = set(quests) | set(added)
        stale = [qid for qid in added if any(
            not any(not races.get(qid) or not r or races[qid] & r for r in final.get(item, ())) for item in reward_used.get(qid, ())) or
            any(not (REWARD_CREDIT_QUESTS.get(entry, set()) - {qid}) & kept for entry in CREDIT_USED.get(qid, ())) or  # 4.1236
            any(not any(t != qid and t in kept for t in REWARD_RECIPE_QUESTS.get(item, {})) for item in RECIPE_USED.get(qid, ())) or  # 4.1486
            any(not any(g != qid and g in kept and qid not in anc and (not races.get(qid) or not r or races[qid] & r)
                        for g, r, anc in ACCEPT_GIVERS.get(item, ())) for item in ACCEPT_USED.get(qid, ()))]  # 4.1680
        if not stale:
            break
        for qid in stale:
            del added[qid]
            refused[qid] = 'rewarding quest outside the catalog'
        while True:
            remove = [qid for qid, (_, _, prev) in added.items() if prev and prev not in quests and prev not in added]
            if not remove:
                break
            for qid in remove:
                detail[qid] = f'previous quest {added[qid][2]} outside the catalog'
                del added[qid]
                refused[qid] = 'previous quest outside the catalog'
    # 4.1852 Player::GetNPCIfCanInteractWith: a quest giver or ender of a faction with reputation talks to a character
    # whose rank with it is above REP_UNFRIENDLY (Unit::GetFactionReactionTo). A quest stays when some race / class it
    # allows reaches that rank with the catalog's quests and kills (reputation_reach.py; a repeatable quest as often as
    # needed, kills up to their cap, the forced reactions a taken quest applies); the rest leave with their chains.
    rep = getattr(factions, 'reputation', None)
    if rep is not None:
        from reputation_reach import catalog_entries, reach_all
        killable = {}
        def killable_for(race):
            if race not in killable:
                killable[race] = [e for e, n in npcs.items() if factions.attackable(n, 1 << (race - 1))]
            return killable[race]
        while True:
            entries = catalog_entries({**quests, **{qid: rec for qid, (rec, _, _) in added.items()}}, npcs)
            reached = reach_all(rep, entries, killable_for)
            unreachable = [q['id'] for i, (q, _, _) in enumerate(entries) if q['id'] in added and
                           not any(i in reached[c][1] for c in rep.allowed(q.get('allowableRaces', 0), q.get('allowableClasses', 0))
                                   if c in reached)]
            if not unreachable:
                break
            for qid in unreachable:
                detail[qid] = 'a quest contact of a reputation faction stays unfriendly or worse for every race / class'
                del added[qid]
                refused[qid] = 'quest contact unfriendly by reputation'
            while True:
                remove = [qid for qid, (_, _, prev) in added.items() if prev and prev not in quests and prev not in added]
                if not remove:
                    break
                for qid in remove:
                    detail[qid] = f'previous quest {added[qid][2]} outside the catalog'
                    del added[qid]
                    refused[qid] = 'previous quest outside the catalog'
    items = read_pack(catalog / 'items.pack')
    items_before = {k: (v.get('startQuest'), v.get('useCreate'), v.get('useTarget'), v.get('contents'), v.get('teachRecipe'), v.get('useEvent'))
                    for k, v in items.items()
                    if v.get('startQuest') or v.get('useCreate') or v.get('useTarget') or v.get('contents') or v.get('teachRecipe') or v.get('useEvent')}
    use_targets = item_use_targets(tables, factions)
    # 2.85: the catalog items whose use creates another catalog item.
    manifest_maps = json.loads((catalog / 'manifest.json').read_text()).get('maps', [])
    use_creates = item_use_creates(tables, factions, {m['id'] for m in manifest_maps},
                                   {m['id'] for m in manifest_maps if m.get('instanceMap')})

    for item in items.values():
        if item.get('startQuest') in previous:
            del item['startQuest']
    for qid, (record, _, _) in added.items():
        quests[qid] = record
        if 'starterItem' in record:
            items[record['starterItem']['itemId']]['startQuest'] = qid
        for entry in {record['giverEntry'], record['turnInEntry']} - {0}:
            rows = contacts.setdefault(entry, [])
            if qid not in rows:
                rows.append(qid)
                rows.sort()
            npcs[entry]['questGiver'] = True
    # 2.84: every catalog creature carries its template's KillCredit entries.
    templates = {r['entry']: r for r in tables['creature_template']}
    credits_changed = False
    for entry, npc in npcs.items():
        t = templates.get(entry, {})
        credit = [c for c in (t.get('killcredit1', 0), t.get('killcredit2', 0)) if c]
        if credit != npc.get('killCredit', []):
            if credit:
                npc['killCredit'] = credit
            else:
                npc.pop('killCredit', None)
            credits_changed = True
    # 2.85: an item whose use creates a collected item of a catalog quest.
    collected_now = {o['entry'] for q in quests.values() for o in q['objectives'] if o['type'] == 'collect'}
    collected_now |= instance_key_items(catalog)  # 3.09
    # 4.1735 and the steps before them: an item another needed use create takes (the used item or a reagent) is needed as
    # well, so its own use create is carried - Apply Heat and Stir 11306's flask chain at the two cauldrons (34023 -> 34024 ->
    # 33614 -> 33615 -> the Balanced Concoction 33617). obtainable() walks the same chain for the quest (4.1437).
    for _ in range(4):
        steps = {i for e, r in use_creates.items() if r['itemId'] in collected_now
                 for i in [e] + [g['itemId'] for g in r.get('reagents', ())]} - collected_now
        if not steps:
            break
        collected_now |= steps
    for entry, item in items.items():
        record = use_creates.get(entry)
        if record and record['itemId'] in collected_now and all(r['itemId'] in items for r in record['reagents']):
            item['useCreate'] = {k: v for k, v in record.items() if k != 'side'}
        else:
            item.pop('useCreate', None)
    # 4.1162 an item whose use runs a carried event.
    manifest = json.loads((catalog / 'manifest.json').read_text()).get('maps', [])
    use_events = item_use_events(tables, factions, set(event_report()), {m['id'] for m in manifest}, {m['id'] for m in manifest if m.get('instanceMap')})
    for entry, item in items.items():
        if entry in use_events and all(r['itemId'] in items for r in use_events[entry].get('reagents', ())) and \
                all(t in items for t in use_events[entry].get('totems', ())):  # 4.1192 (4.1694 the totems alike)
            item['useEvent'] = use_events[entry]
        elif 'useCreate' in item and 'side' in use_creates.get(entry, {}):
            item['useEvent'] = use_creates[entry]['side']  # 4.1188 the created item's side effects
        else:
            item.pop('useEvent', None)
    # 2.88: the catalog containers that open.
    contents = openable_items(tables, items, factions.locks)
    for entry, item in items.items():
        item.pop('lockKey', None)
        item.pop('lockKeyConsumed', None)
        item.pop('contentRefs', None)
        if entry in contents:
            item['contents'] = contents[entry]
            if entry in CONTAINER_REFS:  # P15 its native reference tables
                item['contentRefs'] = {str(ref): rows for ref, rows in sorted(CONTAINER_REFS[entry].items())}
            if entry in CONTAINER_KEYS:  # P15 an item-key lock
                item['lockKey'], spent = CONTAINER_KEYS[entry]
                if spent:
                    item['lockKeyConsumed'] = True
        else:
            item.pop('contents', None)
    # 2.86: the catalog items used on a creature.
    for entry, item in items.items():
        record = use_targets.get(entry)
        if record and record.get('createItem', 0) not in items and 'createItem' in record:
            record = None  # 4.1189 the made item a catalog item
        if record and any(r['itemId'] not in items for r in record.get('reagents', ())):
            record = None  # 4.1305 its reagents catalog items
        if record:
            item['useTarget'] = record
        else:
            item.pop('useTarget', None)
    # 3.37: the catalog recipes that teach (Learning).
    recipes = recipe_items(tables, factions)
    for entry, item in items.items():
        if entry in recipes:
            item['teachRecipe'] = recipes[entry]
        else:
            item.pop('teachRecipe', None)
    if items_before != {k: (v.get('startQuest'), v.get('useCreate'), v.get('useTarget'), v.get('contents'), v.get('teachRecipe'), v.get('useEvent'))
                        for k, v in items.items()
                        if v.get('startQuest') or v.get('useCreate') or v.get('useTarget') or v.get('contents') or v.get('teachRecipe') or v.get('useEvent')}:
        write_pack(catalog / 'items.pack', items)
    if added or previous:
        write_pack(catalog / 'quests.pack', quests)
        write_pack(catalog / 'contacts.pack', contacts)
    if added or previous or credits_changed:
        write_pack(catalog / 'npcs.pack', npcs)
    # 4.1213 the reward buffs the runtime casts (rewardCastSpell): the client spell import decodes each as a
    # character's triggered spell (local_quest_reward_spells_generated.inc) - most are no class ability.
    reward_casts = sorted({q['rewardCastSpell'] for q in quests.values() if q.get('rewardCastSpell')} |
                          # 4.1215 and the spells a reward or source spell teaches (a profession's passive marker).
                          {s for q in quests.values() for s in q.get('rewardLearnSpells', []) + q.get('sourceLearnSpells', [])})
    (HERE.parent.parent / 'include/game/local_quest_reward_spells_generated.inc').write_text(
        '// The catalog quests\' reward buffs (rewardCastSpell) and taught spells (reward/sourceLearnSpells); generated by tools/local_realm/patch_quest_catalog.py.\n' +
        ''.join('%du,\n' % spell for spell in reward_casts))
    # 4.1228 the quests' source FORCE_REACTION auras (localPlayerForcedRank: while the quest is in the log or rewarded).
    (HERE.parent.parent / 'include/game/local_quest_forced_reactions_generated.inc').write_text(
        '// The catalog quests\' SourceSpellID FORCE_REACTION auras {quest, faction, rank}; generated by tools/local_realm/patch_quest_catalog.py.\n' +
        ''.join('{%du,%du,%du},\n' % (qid, r['faction'], r['rank']) for qid, q in sorted(quests.items())
                for r in q.get('sourceForcedReactions', [])))
    # 2.71: the chests that hold a collected item of a catalog quest.
    collected = {o['entry'] for q in quests.values() for o in q['objectives'] if o['type'] == 'collect'}
    collected |= {q['starterItem']['itemId'] for q in quests.values() if q.get('starterItem')}  # 2.87
    # 4.1340 and the containers a catalog quest's items come out of.
    collected |= {box for qid in quests for box in CONTAINER_USED.get(int(qid), ())}
    # 4.1405 and the ingredients a catalog quest's ported object takes (PORTED_GO_QUEST_ITEMS).
    collected |= {item for qid, held in PORTED_GO_QUEST_ITEMS.items() if qid in quests or str(qid) in quests for item in held}
    # 4.1405 and the items whose carried aura credits a catalog quest's objective (HAVE_ITEM_CREDITS).
    collected |= {held for held, entry in HAVE_ITEM_CREDITS.items()
                  if any(o['type'] == 'kill' and o['entry'] == entry for q in quests.values() for o in q['objectives'])}
    # 4.1830 and the reagents whose use creates a collected item (items.pack useCreate: the Battle-worn Sword 38607 of the
    # Ebon Hold's sword chests 190584, forged at a runeforge into the Runebladed Sword 38631 of The Emblazoned Runeblade 12619).
    collected |= {i for i, v in items.items() if isinstance(v, dict) and (v.get('useCreate') or {}).get('itemId') in collected}
    placed = sorted({guid for item in collected for guid in chest_items.get(item, ()) if guid in chests})
    # 4.1342 and every chest of a scheduled world event (GameEventMgr::GameEventSpawn): it stands while the event runs,
    # whatever it holds (Hallow's End's Apple Bob, Winter Veil's Holiday Snow, Pilgrim's Bounty's Harvest Nectar).
    placed = sorted(set(placed) | {guid for guid, record in chests.items() if record.get('event')})
    # 2.71: the quest-giver objects of the catalog's object quests.
    starts, ends = defaultdict(list), defaultdict(list)
    for qid, q in sorted(quests.items()):
        if q.get('giverObject'):
            starts[q['giverObject']].append(qid)
        if q.get('turnInObject'):
            ends[q['turnInObject']].append(qid)
    # Template relations also serve objects summoned without a static spawn.
    # Bit 31 is reserved for this namespace; never alias a creature contact.
    contacts = object_quest_contacts(contacts, npcs, starts, ends)
    write_pack(catalog / 'contacts.pack', contacts)
    giver_records = [dict(r, questStarts=starts[e][:64], questEnds=ends[e][:64])
                     for e in sorted(set(starts) | set(ends)) for r in givers[e] if not r.get('instance')]  # 3.09: iobjects.pack has the instance ones
    # 4.1408 and the ported gossip objects (no quests of their own: the Wind Stones).
    giver_records += [dict(r, questStarts=[], questEnds=[]) for e in sorted(givers) if e not in starts and e not in ends
                      for r in givers[e] if r.get('gossipMenuId') and not r.get('instance')]
    # 2.72: the goobers the catalog's object objectives name.
    used = sorted({o['entry'] for q in quests.values() for o in q['objectives'] if o['type'] == 'object'})
    # 4.1403 and the goobers whose use creates a catalog quest's collected item.
    needed = {o['entry'] for q in quests.values() for o in q['objectives'] if o['type'] == 'collect'}
    used = sorted(set(used) | {e for item in needed for e in GOOBER_CREATED.get(item, ())})
    # 4.1405 and the ported objects a catalog quest's script uses (PORTED_GO_QUEST_USES).
    ported_quest = {**PORTED_GO_QUEST_USES, **PORTED_GO_SCRIPT_QUESTS}
    ported_uses = {t['entry'] for t in tables['gameobject_template'] if t['scriptname'] in ported_quest and
                   (ported_quest[t['scriptname']] in quests or str(ported_quest[t['scriptname']]) in quests)}
    used = sorted(set(used) | ported_uses)
    # P15 and the ported SmartAI doors / buttons whose summon serves a catalog quest (the Serpent Statue: Book of the Ancients).
    used = sorted(set(used) | {e for e, q in PORTED_SMART_DOOR_QUESTS.items() if q in quests or str(q) in quests})
    # 4.1407 and the goobers whose key completes a catalog quest (keyQuest).
    used = sorted(set(used) | {e for e, v in goobers.items() for r in v if r.get('keyQuest') in quests or str(r.get('keyQuest')) in quests})
    # 4.1428 and the goobers whose possession credits a catalog quest's kill objective (the Eye of Acherus Control
    # Mechanism: POSSESS_PORT_CREDITS).
    killed = {o['entry'] for q in quests.values() for o in q['objectives'] if o['type'] == 'kill'}
    used = sorted(set(used) | {e for e, v in goobers.items() for r in v if r.get('useSpell', {}).get('creaturePossess') and
                               set(POSSESS_PORT_CREDITS.get(r['useSpell'].get('creatureEntry') or r['useSpell'].get('hitEntries', [0])[0], ())) & killed})  # 4.1762 or the nearest possessed
    # 4.1762 and the SPELLCASTER objects whose spell credits a catalog quest's kill objective (SPELLCASTER_QUEST_USES).
    used = sorted(set(used) | {e for e, v in goobers.items() for r in v if r.get('useNeedItem') and
                               set(r.get('useSpell', {}).get('credits', ())) & killed})
    # 4.1960 and those whose summon and event serve a catalog quest (SPELLCASTER_SUMMON_USES).
    used = sorted(set(used) | {e for e in goobers if e in SPELLCASTER_SUMMON_USES and
                               any(q in quests or str(q) in quests for q in SPELLCASTER_SUMMON_USES[e]['quests'])})
    # 4.1780 and the goobers whose use brings what a catalog quest needs: their data10 summon (useSpell.creatureEntry), or the
    # item they create whose own use summons (the item's useEvent creatureEntry / creatureChoices), a creature that is a kill
    # objective or whose loot holds a collected item - the Water Plants' Northern Barbfish (I'll Try Anything! 11329), the
    # Buckets of Fresh Chum's sharks (What Do You Feed a Yeti, Anyway? 14112 / 14145).
    goober_loot = loot_items(tables)

    def serves(entry):
        t = templates.get(entry)
        return entry in killed or bool(t and t['lootid'] and goober_loot.get(t['lootid'], set()) & needed)

    def item_summons(item):
        use = use_events.get(item) or {}
        return [use['creatureEntry']] if use.get('creatureEntry') else list(use.get('creatureChoices', ()))
    used = sorted(set(used) | {e for e, v in goobers.items() for r in v
                               if serves((r.get('useSpell') or {}).get('creatureEntry', 0)) or
                               any(serves(c) for c in item_summons((r.get('createItem') or {}).get('itemId', 0)))})
    # P15 and the goobers whose data10 summons a chest (useSpell objectEntry / objectChoices) holding a catalog quest's collected
    # item: the Sturdy Vines' fruit (Some Make Lemonade, Some Make Liquor 12634).
    object_templates = {t['entry']: t for t in tables['gameobject_template']}
    chest_loot = defaultdict(set)
    for r in tables['gameobject_loot_template']:
        if r['item'] > 0:
            chest_loot[r['entry']].add(r['item'])

    def chest_serves(entry):
        t = object_templates.get(entry)
        return bool(t and t['type'] == 3 and t['data1'] > 0 and chest_loot[t['data1']] & needed)
    used = sorted(set(used) | {e for e, v in goobers.items() for r in v
                               if any(chest_serves(o) for o in [(r.get('useSpell') or {}).get('objectEntry', 0)] +
                                      list((r.get('useSpell') or {}).get('objectChoices', ())))})
    # 4.1830 and the goobers whose linked trap summons a catalog quest's kill objective (trapSummon): the Cursed Eggs 185210,
    # whose trap 185212 (38865) summons the Malevolent Hatchlings 22337 that Teribus the Cursed 10861 counts (185211, the
    # objective egg, summons the Redeemed Hatchling 22339).
    used = sorted(set(used) | {e for e, v in goobers.items() for r in v if (r.get('trapSummon') or {}).get('entry') in killed})
    # 4.1833 and the goobers whose use event (GameObject::Use: ScriptsStart of data2, an event the realm runs) summons a catalog
    # quest's kill objective, credits one or completes a catalog quest: the gate counts those events' summons, credits and
    # quests from every kept goober (used_events above), so the goober must stand - the Altar of Tidal Mastery 181157
    # (Vanquish the Invaders! 9174: event 9980 summons Aquantion 16292), the Ever-burning Pyre 181988 (9689), the General's
    # Weapon Racks 191778/191779 (12896/12897), the Battlescar Signal Fire 193024 (13137), the War Horn of Jotunheim 193028 (13142).
    events_run = event_report()

    def event_serves(event):
        summons_, credits_, quests_ = events_run.get(event, (set(), set(), set()))
        # 4.1835 or summons a creature whose loot holds a catalog quest's collected item (serves): the Altar of the Tides 2576
        # (event 364: Gazban - Gazban's Gizmo 4034), the Harpy Foodstuffs 20447 (747: Grenka Bloodscreech), the Jewel of the
        # Southsea 123462 (2153: Polly), the Altar of the Defiler 153205 (3301: Razelikh), the Loose Dirt Mound 177240 (5759:
        # Mercutio Filthgorger). The gate counts those summons' loot as a source; without the goober nothing summons them.
        return bool((summons_ | credits_) & killed) or any(q in quests or str(q) in quests for q in quests_) or \
            any(serves(s) for s in summons_)
    used = sorted(set(used) | {e for e, v in goobers.items() for r in v if r.get('useEvent') and event_serves(r['useEvent'])})
    # 4.1800 and the Ribbon Poles (no quest: their use is the dance, ribbonPoleTick).
    used = sorted(set(used) | {e for e, v in goobers.items() for r in v if r.get('ribbonPole')})
    # 4.1819 and the Blastenheimer cannons (no quest: their use is the launch).
    used = sorted(set(used) | {e for e, v in goobers.items() for r in v if r.get('cannon')})
    # 4.1814 and a world event's SmartAI buttons that cast at their user (no quest: the Tonk Control Consoles' possession).
    state_entries = set(smart_state_cast_buttons(tables))
    used = sorted(set(used) | {e for e, v in goobers.items() if e in state_entries for r in v if r.get('event')})
    goober_records =[r for e in used for r in goobers.get(e, [])]
    # 4.1339 and the world events' decorations of the open world.
    decor_maps = {m['id'] for m in json.loads((catalog / 'manifest.json').read_text()).get('maps', []) if m.get('instanceMap')}
    taken = {r['id'] for r in [chests[guid] for guid in placed] + giver_records + goober_records}
    decorations = [r for r in event_decorations(tables, decor_maps) if r['id'] not in taken]
    decorations += [r for r in event_item_goobers(tables, decor_maps, factions, items, lock_rows(factions.dbc)) if r['id'] not in taken]  # 4.1347
    write_quest_objects(catalog, [chests[guid] for guid in placed] + giver_records + goober_records + decorations)
    # 4.1119 the shared tables the placed chests name.
    shared_ids = {chests[guid]['lootId'] for guid in placed if 'lootId' in chests[guid]}
    shared_tables = {i: SHARED_CHEST_LOOT[i] for i in shared_ids}
    # P16 and the ones the instance chests name (patch_instance_catalog wrote them into the pack; iobjects.pack lootId).
    if (catalog / 'oloot.pack').exists() and (catalog / 'iobjects.pack').exists():
        previous = read_pack(catalog / 'oloot.pack')
        for o in read_pack(catalog / 'iobjects.pack').values():
            if 'lootId' in o and o['lootId'] in previous and o['lootId'] not in shared_tables:
                shared_tables[o['lootId']] = previous[o['lootId']]
    write_pack(catalog / 'oloot.pack', {i: shared_tables[i] for i in sorted(shared_tables)})
    fingerprint = refresh_manifest(catalog)
    reasons = defaultdict(int)
    for why in refused.values():
        reasons[why] += 1
    return {'added': sorted(added), 'addedCount': len(added), 'quests': len(quests),
            # 4.1780 every placed goober's data10 summon, whether or not its object is written: patch_summon_catalog.py defines
            # them, so the next pass can judge the quest the summon serves (the object is written only once the quest is kept).
            'gooberSummons': sorted({r['useSpell']['creatureEntry'] for v in goobers.values() for r in v
                                     if (r.get('useSpell') or {}).get('creatureEntry')}),
            'withSourceItem': sum('startItem' in r for r, _, _ in added.values()),
            'startedByItem': sum('starterItem' in r for r, _, _ in added.values()),
            'repeatable': sum(bool(r.get('repeatable')) for r, _, _ in added.values()),
            'withPayment': sum('moneyCost' in r for r, _, _ in added.values()),
            'questChests': len(placed), 'questChestEntries': len({chests[g]['entry'] for g in placed}),
            'questGiverObjects': len(giver_records), 'gooberObjects': len(goober_records),
            'exploration': sum('exploreTriggers' in r for r, _, _ in added.values()),
            'objectObjectives': sum(any(o['type'] == 'object' for o in r['objectives']) for r, _, _ in added.values()),
            'objectStarted': sum(bool(r.get('giverObject')) for r, _, _ in added.values()),
            'objectEnded': sum(bool(r.get('turnInObject')) for r, _, _ in added.values()),
            'refusedReasons': dict(sorted(reasons.items())), 'fingerprint': fingerprint, 'gameplayVerified': 0,
            # 2.95: every refused original quest with its reason (and the
            # contact detail of one without a placed starter or ender).
            'refusedQuests': {str(qid): detail.get(qid, why) for qid, why in sorted(refused.items())},
            'refusedItems': {str(qid): ITEM_BLOCKERS[qid] for qid in sorted(refused) if qid in ITEM_BLOCKERS},
            'refusedContacts': dict(sorted(Counter(detail[qid] for qid, why in refused.items()
                                                   if why == 'no spawned catalog creature starter/ender').items())),
            'rewardSourced': sum(qid in reward_used for qid in added),  # 2.94
            'eventCredited': sum(qid in event_credited for qid in added),  # 2.94
            'otherSourceItems': other_source_items(catalog, tables, factions, quests, npcs, chest_items, items, use_creates, contents,
                                                   reward_sources(tables, set(quests)), recipe_crafts(factions, recipes)),
            'teachingRecipes': len(recipes),  # 3.37
            # 4.1799 the gate route of every collected item of a catalog quest (not its own source item).
            'collectRoutes': {str(i): COLLECT_ROUTES[i] for i in sorted({o['entry'] for q in quests.values()
                                                                         for o in q['objectives'] if o['type'] == 'collect'})
                              if i in COLLECT_ROUTES}}


def ac_blocked_summary(report, path: Path, catalog: Path = None):
    """4.1679 the package 15 measuring rule: each refused quest AzerothCore 4e80596 itself cannot run (acBlocked, its
    reason from classify_ac_quests.py, which reads AzerothCore's data and C++ alone), the accepted quests it names
    (acBlockedAccepted: the catalog takes them, AzerothCore disables them), and the quests AzerothCore can run
    (acCompletable) with the catalog's share of them (acCompletableAccepted)."""
    if not path.exists():
        return {}
    blocked = json.loads(path.read_text())['acBlocked']
    refused = report['refusedQuests']
    total = report['quests'] + len(refused)
    accepted_blocked = sorted(int(q) for q in blocked if q not in refused)
    # 4.1826 the accepted quests whose credit path the shipped runtime does not carry (quest_runtime_audit.py: a giver, ender,
    # kill or event that only rows of an object or creature the realm never holds summon or credit) are not completable:
    # they leave the measure (acCompletableAcceptedGate keeps the gate's own count).
    from quest_runtime_audit import runtime_suspects
    suspect = sorted(q for q in runtime_suspects() if q not in set(accepted_blocked))
    # P15 a catalog quest whose admission gate import_quest_chains.py cannot compile fails closed at runtime
    # (localQuestAcceptanceError: "This quest chain requires unsupported realm behavior") - no character can take it, so it
    # leaves the measure as well (chainGateBlocked). The gates are compiled here from the quests.pack just written, with the
    # importer's own rules (its output, quest_chains.json, is written later in the chain).
    gate_blocked = sorted(q for q in chain_gate_blocked(catalog) if q not in set(accepted_blocked) and q not in set(suspect)) \
        if catalog is not None else []
    return {'acBlocked': {q: blocked[q] for q in sorted(refused, key=int) if q in blocked},
            'acBlockedAccepted': accepted_blocked,
            'acCompletable': total - len(blocked),
            'acCompletableAcceptedGate': report['quests'] - len(accepted_blocked),
            'runtimeSuspect': suspect,
            'chainGateBlocked': gate_blocked,
            'acCompletableAccepted': report['quests'] - len(accepted_blocked) - len(suspect) - len(gate_blocked)}


def chain_gate_blocked(catalog: Path):
    """P15 the catalog quests whose import_quest_chains.compile_rules gate is unsupported (status blocked)."""
    import import_quest_chains as chains
    source, _ = chains.archive_rows(HERE / 'world_source_sql.tar.gz', ['quest_template', 'quest_template_addon'])
    conditions, _ = chains.archive_rows(HERE / 'vendor_source_sql.tar.gz', ['conditions'])
    _, details = chains.compile_rules(chains.read_pack(catalog / 'quests.pack'), chains.indexed(source['quest_template']),
                                      chains.indexed(source['quest_template_addon']), conditions['conditions'])
    return {d['questId'] for d in details if d['status'] == 'blocked'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--script-archive', type=Path, default=HERE / 'world_script_source_sql.tar.gz')
    parser.add_argument('--catalog', type=Path, default=HERE.parent.parent / 'assets/local_realm/catalog')
    parser.add_argument('--dbc', type=Path, required=True, help='client DBFilesClient (FactionTemplate.dbc, ChrRaces.dbc)')
    parser.add_argument('--include', type=Path, default=HERE.parent.parent / 'include/game',
                        help='the generated SmartAI rows (kill credits)')
    parser.add_argument('--output-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/QUEST_EXPANSION_REPORT.json')
    parser.add_argument('--ac-blocked', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/QUEST_AC_BLOCKED_REPORT.json',
                        help='4.1679 classify_ac_quests.py: the quests AzerothCore itself cannot run')
    parser.add_argument('--npc-report', type=Path, default=HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json',
                        help='the generator report; its eventQuests are the quests installed SmartAI rows credit')
    args = parser.parse_args()
    factions = Factions(args.dbc)
    factions.prepare_reputation(args.catalog)  # 4.1852
    # 2.94: the event quests an installed SmartAI row credits
    # (CALL_AREAEXPLOREDOREVENTHAPPENS / CALL_GROUPEVENTHAPPENS; the generator
    # report's eventQuests).
    event_credited = frozenset(json.loads(args.npc_report.read_text()).get('eventQuests', [])) if args.npc_report.exists() else frozenset()
    # 4.1154 the quests the runes' spell_scripts complete (local_runeforging.hpp kLocalRuneScriptCredits).
    event_credited |= rune_script_credits(factions)
    event_credited |= port_quest_events()  # 4.1197
    event_credited |= frozenset(SPELL_SCRIPT_QUEST_EVENTS)  # 4.1233
    event_credited |= frozenset(RUNTIME_QUEST_EVENTS)  # 4.1265
    event_credited |= area_quest_completes(args.include)  # 4.1647
    event_credited |= cast_quest_events(args.include, factions.spells)  # 4.1167
    tables = load_tables(args.world_archive, args.script_archive)
    # 4.1859 the items installed SmartAI rows hand out (ADD_ITEM, a cast of a create-item spell): a loot condition's item can
    # rest on them (the Vitreous Focuser 13370 Alchemist Arbington's gossip cast 17529 makes).
    prime_loot_condition_items(args.include, tables, factions)
    report = patch(args.catalog, tables, factions, credited_kills(args.include, factions.spells), event_credited)
    # 4.1732 the runtime's table of the summoned goobers whose use creates an item (summoned_goober_creates).
    creates = summoned_goober_creates(args.include, tables, factions.spells, factions.scripted_spells | factions.named_spells,
                                      item_placed_objects(args.catalog))  # 4.1735 the item-placed goobers too
    (args.include / 'local_summoned_goober_creates_generated.inc').write_text(
        '// Generated by tools/local_realm/patch_quest_catalog.py (4.1732): summoned goober entry, created item, count.\n' +
        ''.join('{%du,%du,%du},\n' % (e, i, n) for e, (i, n) in sorted(creates.items())))
    report.update(ac_blocked_summary(report, args.ac_blocked, args.catalog))  # 4.1679
    args.output_report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    print(json.dumps({k: (len(v) if isinstance(v, (list, dict)) else v) for k, v in report.items()}))


if __name__ == '__main__':
    main()
