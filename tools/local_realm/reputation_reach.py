"""4.1852 How a creature reacts to a character, and which reputation ranks a character can reach, as AzerothCore 4e80596.

Unit::GetReactionTo (creature -> character) ends in Unit::GetFactionReactionTo: past the forced reactions and the contested
guards, a creature whose Faction.dbc faction has a reputation list entry (FactionEntry::CanHaveReputation) reacts with the
character's rank with that faction, at most neutral while the character is at war with it; only the other factions use the
FactionTemplate relations (IsHostileTo / IsFriendlyTo either way / FACTION_TEMPLATE_FLAG_HATES_ALL_EXCEPT_FRIENDS).
Player::GetNPCIfCanInteractWith refuses a creature whose reaction is REP_UNFRIENDLY or worse: a quest giver, ender or
merchant then does not talk to or trade with the character.

A new character's standing is the faction's base reputation for its race and class (ReputationMgr::GetBaseReputation, the
first Faction.dbc BaseRep entry the race / class masks match) and its flags the matching ReputationFlags
(GetDefaultStateFlags; FACTION_FLAG_AT_WAR 0x2). `reach` is the standing a character of one race and class can get to with
the content given: the reputation of every quest it can take and hand in (Player::RewardReputation: QuestFactionReward.dbc
row 1 / 2 by the value id's sign, or the override / 100; a repeatable, daily, weekly or monthly quest as often as needed),
the spillover of those gains (ReputationMgr::SetReputation: reputation_spillover_template up to each sister's rank cap, else
the Faction.dbc team's sister factions up to spilloverMaxRankIn) and the kill reputation of the creatures it can kill
(creature_onkill_reputation, at most the top of ReputationMaxCap, the team-dependent columns by team). Reputation losses are
left out: doing a quest is the character's choice. The racial reputation bonus is left out too (lower bound)."""
from __future__ import annotations

import struct
import tarfile
import tempfile
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
ARCHIVE = HERE / 'reputation_source_sql.tar.gz'
CAP, BOTTOM = 42999, -42000
POINTS_IN_RANK = (36000, 3000, 3000, 3000, 6000, 12000, 21000, 1000)
FACTION_FLAG_AT_WAR, FACTION_FLAG_SPECIAL = 0x2, 0x80
TEMPLATE_HATES_ALL_EXCEPT_FRIENDS = 0x2000
REP_UNFRIENDLY, REP_NEUTRAL = 2, 3
ALLIANCE_RACES = 0x44D  # Human, Dwarf, Night Elf, Gnome, Draenei
QUEST_SPECIAL_FLAGS_REPEATABLE = 0x1
QUEST_FLAGS_DAILY, QUEST_FLAGS_WEEKLY = 0x1000, 0x8000


def s32(v):
    return struct.unpack('<i', struct.pack('<I', v))[0]


def f32(v):
    return struct.unpack('<f', struct.pack('<I', v))[0]


def to_rank(standing):
    limit = CAP + 1
    for rank in range(7, -1, -1):
        limit -= POINTS_IN_RANK[rank]
        if standing >= limit:
            return rank
    return 0


def rank_top(rank):
    """ReputationMgr::ReputationRankToStanding."""
    return max(BOTTOM + sum(POINTS_IN_RANK[:rank + 1]) - 1, BOTTOM)


def race_class_combos(dbc: Path):
    """CharBaseInfo.dbc: the race / class pairs a character can be."""
    data = (dbc / 'CharBaseInfo.dbc').read_bytes()
    count, _fields, size = struct.unpack_from('<III', data, 4)
    return sorted({(data[20 + i * size], data[20 + i * size + 1]) for i in range(count)})


class Reputation:
    def __init__(self, dbc: Path, templates, race_templates):
        from patch_quest_catalog import dbc_rows  # loaded by the caller
        from import_azerothcore import sql_rows
        self.templates = templates  # FactionTemplate.dbc rows
        self.race_templates = race_templates  # race -> its FactionTemplate
        self.factions = dbc_rows(dbc / 'Faction.dbc')
        rows = dbc_rows(dbc / 'QuestFactionReward.dbc')
        self.quest_values = {k: [s32(v) for v in row[1:11]] for k, row in rows.items()}
        self.combos = race_class_combos(dbc)
        tables = {}
        with tempfile.TemporaryDirectory() as directory, tarfile.open(ARCHIVE) as tar:
            for table in ('reputation_spillover_template', 'reputation_reward_rate', 'creature_onkill_reputation'):
                tar.extract(table + '.sql', directory, filter='data')
                tables[table] = list(sql_rows(Path(directory) / (table + '.sql'), table))
        self.spill_template = {}
        for r in tables['reputation_spillover_template']:
            entry = self.factions.get(r['faction'])
            spill = [(r[f'faction{i}'], float(r[f'rate_{i}']), r[f'rank_{i}']) for i in range(1, 7)]
            if entry is None or entry[18] == 0 or any(f and f not in self.factions for f, _, _ in spill[:4]):
                continue  # ObjectMgr::LoadReputationSpilloverTemplate
            self.spill_template[r['faction']] = [s for s in spill if s[0]]
        keys = ('quest_rate', 'quest_daily_rate', 'quest_weekly_rate', 'quest_monthly_rate', 'quest_repeatable_rate', 'creature_rate')
        self.rates = {r['faction']: [float(r[k]) for k in keys] for r in tables['reputation_reward_rate']
                      if r['faction'] in self.factions and all(float(r[k]) >= 0 for k in keys)}
        self.onkill = defaultdict(list)  # creature -> (faction, value, max rank, team: 0 any / 1 alliance / 2 horde)
        for r in tables['creature_onkill_reputation']:
            for n, team in ((1, 1), (2, 2)):
                f, v = r[f'rewonkillrepfaction{n}'], float(r[f'rewonkillrepvalue{n}'])
                if f in self.factions and v > 0:
                    self.onkill[r['creature_id']].append((f, v, r[f'maxstanding{n}'], team if r['teamdependent'] else 0))
        self.team_lists = defaultdict(list)  # Faction.dbc team -> its sub-factions (GetFactionTeamList)
        for fid, row in self.factions.items():
            if row[18] and s32(row[1]) >= 0:
                self.team_lists[row[18]].append(fid)

    def has_reputation(self, faction):
        row = self.factions.get(faction)
        return row is not None and s32(row[1]) >= 0

    def _entry(self, faction, race, cls):
        row = self.factions[faction]
        race_mask, class_mask = 1 << (race - 1), 1 << (cls - 1)
        for i in range(4):
            rm, cm = row[2 + i], row[6 + i]
            if ((rm & race_mask) or (rm == 0 and cm != 0)) and ((cm & class_mask) or cm == 0):
                return s32(row[10 + i]), row[14 + i]
        return 0, 0

    def base(self, faction, race, cls):
        return self._entry(faction, race, cls)[0]

    def flags(self, faction, race, cls):
        return self._entry(faction, race, cls)[1]

    def relation(self, a, b):
        """1 hostile, -1 friendly, 0 neutral (FactionTemplateEntry::IsHostileTo / IsFriendlyTo), None without a row."""
        A, B = self.templates.get(a), self.templates.get(b)
        if A is None or B is None:
            return None
        if A[1] == B[1]:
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

    def reaction(self, template, race, cls, standing=None, forced=None):
        """Unit::GetFactionReactionTo of a creature with `template` toward a character (0 hated .. 7 exalted).
        standing: faction -> the character's standing (else its base); forced: faction -> forced rank."""
        T = self.templates.get(template)
        P = self.templates.get(self.race_templates.get(race))
        if T is None or P is None:
            return REP_NEUTRAL
        if forced and T[1] in forced:
            return forced[T[1]]
        if self.has_reputation(T[1]):
            value = standing.get(T[1]) if standing is not None and T[1] in standing else self.base(T[1], race, cls)
            rank = to_rank(value)
            if self.flags(T[1], race, cls) & FACTION_FLAG_AT_WAR:
                rank = min(rank, REP_NEUTRAL)
            return rank
        player = self.race_templates[race]
        if self.relation(template, player) == 1:
            return 1
        if self.relation(template, player) == -1 or self.relation(player, template) == -1:
            return 4
        if T[2] & TEMPLATE_HATES_ALL_EXCEPT_FRIENDS:
            return 1
        return REP_NEUTRAL

    def interacts(self, template, race, cls, standing=None, forced=None):
        """Player::GetNPCIfCanInteractWith's reaction test (above REP_UNFRIENDLY)."""
        return self.reaction(template, race, cls, standing, forced) > REP_UNFRIENDLY

    def quest_value(self, value_id, override):
        if override:
            return override / 100.0
        row = self.quest_values.get(2 if value_id < 0 else 1)
        return float(row[abs(value_id)]) if row and abs(value_id) < len(row) else 0.0

    def _rate(self, faction, source):
        rates = self.rates.get(faction)
        return 1.0 if rates is None else rates[source]

    def _gain(self, standing, faction, value, race, cls, repeat, cap=None, spill=True):
        """ReputationMgr::SetReputation of a gain (spillover first, then the faction; repeat: as often as needed)."""
        def add(f, amount, limit=None):
            if not self.has_reputation(f) or amount <= 0:
                return False
            old = standing.get(f, self.base(f, race, cls))
            top = CAP if limit is None else rank_top(limit)
            new = top if repeat else min(old + amount, top)
            new = max(old, min(new, CAP))
            if new != old:
                standing[f] = new
                return True
            return False
        changed = False
        entry = self.factions.get(faction)
        if entry is None:
            return False
        if not spill:
            pass
        elif faction in self.spill_template:
            for sister, rate, rank in self.spill_template[faction]:
                if rate > 0 and to_rank(standing.get(sister, self.base(sister, race, cls) if self.has_reputation(sister) else 0)) <= rank:
                    changed |= add(sister, value * rate, rank if repeat else None)
        else:
            out, sisters = value, self.team_lists.get(faction)
            if not sisters and entry[18] and f32(entry[20]) != 0.0:
                out *= f32(entry[20])
                parent = self.factions.get(entry[18])
                if parent is not None and self.has_reputation(entry[18]) and \
                        self.flags(entry[18], race, cls) & FACTION_FLAG_SPECIAL:
                    changed |= add(entry[18], out)
                else:
                    sisters = self.team_lists.get(entry[18])
            for sister in sisters or ():
                row = self.factions[sister]
                if sister == faction or to_rank(standing.get(sister, self.base(sister, race, cls))) > row[21]:
                    continue
                changed |= add(sister, out * f32(row[19]), row[21] if repeat else None)
        if cap is None or to_rank(standing.get(faction, self.base(faction, race, cls) if self.has_reputation(faction) else 0)) <= cap:
            changed |= add(faction, value, cap)
        return changed

    def reputation_template(self, template):
        T = self.templates.get(template)
        return T is not None and self.has_reputation(T[1])

    def reach(self, race, cls, quests, killable=(), forced=None, reputation_only=True, quest_forced=None):
        """The standing a character of race / class reaches. quests: (quest record, [starter templates or None],
        [ender templates or None]) - None where a contact is not a creature (an object, an item, a script: no reaction);
        a role with an empty list cannot be met. reputation_only: only a contact of a reputation faction can refuse
        (the template relations of the others are left to the existing gates). A taken quest's forced reactions
        ('sourceForcedReactions', the aura its acceptance applies) count from then on. Returns (standing, the indices
        of the quests it can take)."""
        standing = {}
        forced = dict(forced or {})

        def meets(t):
            if t is None or (reputation_only and not self.reputation_template(t)):
                return True
            return self.interacts(t, race, cls, standing, forced)
        team = 1 if (1 << (race - 1)) & ALLIANCE_RACES else 2
        for entry in killable:
            for f, v, cap, side in self.onkill.get(entry, ()):
                if (not side or side == team) and self._rate(f, 5) > 0:
                    self._gain(standing, f, v * self._rate(f, 5), race, cls, True, cap)
        done, taken = set(), set()
        changed = True
        while changed:
            changed = False
            for i, (q, starters, enders) in enumerate(quests):
                if i in done:
                    continue
                # 4.1854 a quest is taken once its starter talks to the character - its forced reactions hold from then
                # on (the aura its acceptance applies, a spell_area aura on its status) - and done once its ender does.
                if i not in taken:
                    if not any(meets(t) for t in starters):
                        continue
                    taken.add(i)
                    changed = True
                    for row in q.get('sourceForcedReactions', ()):
                        forced[row['faction']] = max(forced.get(row['faction'], 0), row['rank'])
                    for faction, rank, races in (quest_forced or {}).get(q['id'], ()):
                        if not races or races & (1 << (race - 1)):
                            forced[faction] = max(forced.get(faction, 0), rank)
                if not any(meets(t) for t in enders):
                    continue
                done.add(i)
                # the catalog record ('repeatable', 'reset': daily / weekly / monthly) or quest_template's flags
                reset = q.get('reset') or ''
                special, flags = q.get('specialFlags', 0), q.get('flags', 0)
                daily = 'daily' in str(reset).lower() or flags & QUEST_FLAGS_DAILY
                weekly = 'weekly' in str(reset).lower() or flags & QUEST_FLAGS_WEEKLY
                monthly = 'monthly' in str(reset).lower()
                repeat = bool(q.get('repeatable') or reset or special & QUEST_SPECIAL_FLAGS_REPEATABLE or daily or weekly)
                source = 1 if daily else 2 if weekly else 3 if monthly else 4 if repeat else 0
                for rep in q.get('reputationRewards', ()):
                    value = self.quest_value(rep.get('valueId', 0), rep.get('overrideValue', 0))
                    if value > 0 and self._rate(rep['factionId'], source) > 0:
                        changed |= self._gain(standing, rep['factionId'], value * self._rate(rep['factionId'], source),
                                              race, cls, repeat, spill=not q.get('noRepSpillover'))
                changed = True
        self.last_forced = forced
        return standing, done

    def allowed(self, races, classes):
        return [(r, c) for r, c in self.combos if r in self.race_templates and
                (not races or races & (1 << (r - 1))) and (not classes or classes & (1 << (c - 1)))]


def catalog_entries(quests, npcs):
    """(record, starter templates, ender templates) of catalog quests: the creature contact's faction template, None
    for an object / item / event / script contact."""
    def role(q, entry, others):
        if entry and entry in npcs:
            return [npcs[entry].get('faction', 0)] + ([None] if others else [])
        return [None]
    return [(q, role(q, q.get('giverEntry'), q.get('giverObject') or q.get('starterItem') or q.get('giverEvent')),
             role(q, q.get('turnInEntry'), q.get('turnInObject'))) for _, q in sorted(quests.items())]


def reach_all(rep, entries, killable_for, reputation_only=True, quest_forced=None, always_forced=None):
    """race / class -> (standing, the indices of `entries` it can take, forced reactions); killable_for(race) gives
    the creature entries a character of the race can kill. 4.1854 reputation_only=False: a contact of any faction must
    react above REP_UNFRIENDLY (template relations for one without reputation); quest_forced / always_forced: the forced
    reactions a taken quest / any character (faction, rank, race mask) holds."""
    out = {}
    killable = {}
    for race, cls in rep.combos:
        if race not in rep.race_templates:
            continue
        if race not in killable:
            killable[race] = list(killable_for(race))
        allowed = [(q, s, e) if (not q.get('allowableRaces') or q['allowableRaces'] & (1 << (race - 1))) and
                   (not q.get('allowableClasses') or q['allowableClasses'] & (1 << (cls - 1))) else (q, [], [])
                   for q, s, e in entries]
        forced = {f: r for f, r, races in (always_forced or ()) if not races or races & (1 << (race - 1))}
        standing, done = rep.reach(race, cls, allowed, killable[race], forced=forced, reputation_only=reputation_only,
                                   quest_forced=quest_forced)
        out[(race, cls)] = (standing, done, rep.last_forced)
    return out
