#!/usr/bin/env python3
"""Compile pinned quest admission rules into bounded, fail-closed local gates.

Uses the exact SQL archives already shipped with this project. It never invents
quests, objectives, rewards, script actions or missing prerequisite quests.
The existing catalog is read-only; only the requested companion/report are written.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
from pathlib import Path
import struct
import tarfile
import tempfile

from import_azerothcore import PINNED_COMMIT, REPOSITORY, sql_rows

NONE, ACTIVE, COMPLETE, REWARDED, ALL = 1, 2, 4, 8, 15
MAX_ALTERNATIVES, MAX_PREDICATES, MAX_PLAYER_CONDITIONS, MAX_PREVIOUS_RULES = 16, 16, 16, 16
PINNED_SQL_HASHES = {
    "quest_template.sql": "d39e2c6007385dd15ebd276bb3177050cfe76a49b7161c4210e0a15ec2bea898",
    "quest_template_addon.sql": "b718e045ef4109d8775a448f512b19feef48d31dd2fec154a6226eba16152dc5",
    "conditions.sql": "b17d2e2af268c87d49504d228166f431cfde2ccbf63be86cad8e8497692695a9",
}
SOURCE_BASE = f"{REPOSITORY}/blob/{PINNED_COMMIT}/"
SEMANTIC_SOURCES = [SOURCE_BASE + p for p in (
    "src/server/game/Entities/Player/PlayerQuest.cpp",
    "src/server/game/Globals/ObjectMgr.cpp",
    "src/server/game/Globals/ObjectMgr.h",
    "src/server/game/Conditions/ConditionMgr.cpp",
    "src/server/game/Quests/QuestDef.h",
    "src/server/shared/SharedDefines.h")]


class Unsupported(ValueError):
    """A valid upstream rule cannot be represented faithfully by this runtime."""



_POOLS = None


def pooled_quests():
    """2.87: patch_quest_catalog's quest pools (quest -> (pool, max, members))."""
    global _POOLS
    if _POOLS is None:
        import sys as _sys
        _sys.path.insert(0, str(Path(__file__).resolve().parent))
        from patch_quest_catalog import _pooled_quests
        _POOLS = {q: v for q, v in _pooled_quests().items() if v}
    return _POOLS


def read_pack(path):
    data = path.read_bytes()
    if len(data) < 16:
        raise ValueError("Truncated quest pack")
    magic, count, stride = struct.unpack_from("<8sII", data)
    if magic != b"WPCAT01\0" or stride != 16 or count > 100000:
        raise ValueError("Invalid quest pack header")
    end = 16 + 16 * count
    if end > len(data):
        raise ValueError("Truncated quest pack index")
    out, previous = {}, 0
    for index in range(count):
        key, offset, size = struct.unpack_from("<IQI", data, 16 + index * 16)
        if key <= previous or offset != end or not 0 < size <= 16384 or offset + size > len(data):
            raise ValueError("Invalid quest pack record")
        row = json.loads(data[offset:offset + size])
        if not isinstance(row, dict) or type(row.get("id")) is not int or row["id"] != key:
            raise ValueError("Quest pack record ID mismatch")
        out[key], previous, end = row, key, offset + size
    if end != len(data):
        raise ValueError("Trailing quest pack bytes")
    return out


def archive_rows(archive, tables):
    result, hashes = {}, {}
    with tarfile.open(archive) as tar, tempfile.TemporaryDirectory(prefix="wowps-chain-sql-") as temp:
        for table in tables:
            name = table + ".sql"
            matches = [m for m in tar.getmembers() if m.name == name]
            if len(matches) != 1 or not matches[0].isfile() or matches[0].size > 16000000:
                raise ValueError(f"Missing or invalid source table: {name}")
            data = tar.extractfile(matches[0]).read()
            hashes[name] = hashlib.sha256(data).hexdigest()
            path = Path(temp) / name
            path.write_bytes(data)
            result[table] = list(sql_rows(path, table))
            if not result[table]:
                raise ValueError(f"Empty source table: {name}")
    return result, hashes


def indexed(rows, key="id"):
    result = {}
    for row in rows:
        value = row.get(key)
        if type(value) is not int or not 0 < value <= 0xffffffff or value in result:
            raise ValueError(f"Invalid or duplicate source ID: {value}")
        result[value] = row
    return result


def canonical(alternatives):
    """Intersect repeated predicates, remove false branches and redundant ORs."""
    unique = set()
    for predicates in alternatives:
        merged, player = {}, set()
        for predicate in predicates:
            if len(predicate) == 5:
                kind, identifier, value, bank, negative = predicate
                if kind not in ("item", "reputation", "spell", "zone", "class", "achievement", "spawnmask", "area", "dailydone", "rewardedrepeatable", "timeddone", "aura", "worldstate") or type(identifier) is not int or \
                        not 0 < identifier <= 0xffffffff \
                        or type(value) is not int or not 0 <= value <= 0xffffffff or type(bank) is not bool or type(negative) is not bool \
                        or (kind == "item" and not value) or (kind == "timeddone" and (not 1 <= value <= 3 or bank)) or (kind == "reputation" and (not 0 < value <= 255 or bank)) \
                        or (kind == "aura" and (value > 2 or bank)) or (kind == "worldstate" and bank) \
                        or (kind in ("spell", "zone", "class", "achievement", "spawnmask", "area", "dailydone", "rewardedrepeatable") and (value or bank)):
                    raise ValueError("Invalid normalized player predicate")
                player.add(predicate)
                continue
            quest, mask = predicate
            if type(quest) is not int or not 0 < quest <= 0xffffffff or not 0 <= mask <= ALL:
                raise ValueError("Invalid normalized quest predicate")
            merged[quest] = merged.get(quest, ALL) & mask
        if any(mask == 0 for mask in merged.values()) or any(p[:-1] + (not p[-1],) in player for p in player):
            continue
        branch = tuple(sorted((quest, mask) for quest, mask in merged.items() if mask != ALL)) + tuple(sorted(player))
        unique.add(branch)
    # A weaker branch absorbs a stronger one; this also makes [()] unconditional.
    ordered = sorted(unique, key=lambda row: (len(row), repr(row)))
    kept = []
    for branch in ordered:
        values = dict(p for p in branch if len(p) == 2)
        if any(all((p[0] in values and values[p[0]] & p[1] == values[p[0]]) if len(p) == 2 else p in branch
                   for p in prior) for prior in kept):
            continue
        kept.append(branch)
    if len(kept) > MAX_ALTERNATIVES or any(sum(len(p) == 2 for p in row) > MAX_PREDICATES or
                                         sum(len(p) == 5 for p in row) > MAX_PLAYER_CONDITIONS for row in kept):
        raise Unsupported("quest rule exceeds the 16 by 16 runtime bound")
    return kept


def conjunction(left, right):
    return canonical(a + b for a in left for b in right)


def serialize_predicate(predicate):
    if len(predicate) == 2:
        return {"questId": predicate[0], "statusMask": predicate[1]}
    kind, identifier, value, bank, negative = predicate
    if kind == "item":
        return {"itemId": identifier, "count": value, "includeBank": bank, "negated": negative}
    if kind == "reputation":
        return {"factionId": identifier, "rankMask": value, "negated": negative}
    if kind == "zone":
        return {"zoneId": identifier, "negated": negative}  # 4.1337
    if kind == "class":
        return {"classMask": identifier, "negated": negative}  # 4.1337
    if kind == "timeddone":
        return {"timedQuestDone": identifier, "resetKind": value, "negated": negative}  # P15
    if kind == "rewardedrepeatable":
        return {"rewardedRepeatable": identifier, "negated": negative}  # P15
    if kind == "area":
        return {"areaId": identifier, "negated": negative}  # P15
    if kind == "dailydone":
        return {"dailyQuestDone": identifier, "negated": negative}  # P15
    if kind == "spawnmask":
        return {"spawnMask": identifier, "negated": negative}  # P15
    if kind == "achievement":
        return {"achievementId": identifier, "negated": negative}  # 4.1337
    if kind == "aura":
        return {"auraSpell": identifier, "effectIndex": value, "negated": negative}  # P15
    if kind == "worldstate":
        return {"worldState": identifier, "value": value, "negated": negative}  # P15
    return {"spellId": identifier, "negated": negative}


# P15 libstdc++'s _Prime_rehash_policy bucket counts (hashtable-aux.cc __prime_list from 17 on; its __fast_bkt below 14).
_LIBSTDCXX_PRIMES = (17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61, 67, 71, 73, 79, 83, 89, 97, 103, 109, 113, 127, 137, 139,
                     149, 157, 167, 179, 193, 199, 211, 227, 241, 257, 277, 293, 313, 337, 359, 383, 409, 439, 467, 503, 541,
                     577, 619, 661, 709, 761, 823, 887, 953, 1031, 1109, 1193, 1289, 1381, 1493, 1613, 1741, 1879, 2029, 2179,
                     2357, 2549, 2753, 2971, 3209, 3469, 3739, 4027, 4349, 4703, 5087, 5503, 5953, 6427, 6949, 7517, 8123, 8783,
                     9497, 10273, 11113, 12011, 12983, 14033, 15173, 16411, 17749, 19183, 20753, 22447, 24281, 26267, 28411,
                     30727, 33223, 35933, 38873, 42043, 45481, 49201, 53201, 57557, 62233, 67307, 72817, 78779, 85229, 92203,
                     99733, 107897, 116731, 126271, 136607, 147793, 159871, 172933, 187091, 202409, 218971, 236897, 256279)
_LIBSTDCXX_FAST_BUCKETS = (2, 2, 2, 3, 5, 5, 7, 7, 11, 11, 11, 11, 13, 13)


def libstdcxx_iteration_order(keys):
    """P15 the iteration order of a std::unordered_map<uint32, T> (libstdc++, unique keys, max_load_factor 1, std::hash the
    identity) after inserting `keys` in that order: _M_insert_unique_node / _M_insert_bucket_begin, _M_rehash_aux (unique)
    and _Prime_rehash_policy::_M_need_rehash / _M_next_bkt (at least 11 buckets on the first insert, growth factor 2).
    ObjectMgr::LoadQuests fills its QuestMap from `SELECT ... FROM quest_template` (InnoDB: primary key order) and walks it
    to push Quest::prevQuests, so this order decides SatisfyQuestPreviousQuest's early returns on a libstdc++ build."""
    state = {'resize': 0}

    def next_bkt(n):
        if n < len(_LIBSTDCXX_FAST_BUCKETS):
            if n == 0:
                return 1
            state['resize'] = _LIBSTDCXX_FAST_BUCKETS[n]
            return _LIBSTDCXX_FAST_BUCKETS[n]
        for prime in _LIBSTDCXX_PRIMES:
            if prime >= n:
                state['resize'] = prime
                return prime
        raise ValueError("unordered_map simulation exceeds its prime table")

    head, nxt, count, nbkt, buckets = None, {}, 0, 1, [None]
    BEFORE = object()  # _M_before_begin

    def follow(before):
        return head if before is BEFORE else nxt[before]

    def link(before, node):
        nonlocal head
        if before is BEFORE:
            head = node
        else:
            nxt[before] = node

    for key in keys:
        if key in nxt:
            continue
        if count + 1 > state['resize']:
            minimum = max(count + 1, 0 if state['resize'] else 11)
            if minimum >= nbkt:
                n = next_bkt(max(minimum + 1, nbkt * 2))
                fresh, p, head, first = [None] * n, head, None, 0
                while p is not None:
                    after, b = nxt[p], p % n
                    if fresh[b] is None:
                        nxt[p], head, fresh[b] = head, p, BEFORE
                        if nxt[p] is not None:
                            fresh[first] = p
                        first = b
                    else:
                        nxt[p] = follow(fresh[b])
                        link(fresh[b], p)
                    p = after
                buckets, nbkt = fresh, n
            else:
                state['resize'] = nbkt
        b = key % nbkt
        if buckets[b] is not None:
            nxt[key] = follow(buckets[b])
            link(buckets[b], key)
        else:
            nxt[key], head = head, key
            if nxt[key] is not None:
                buckets[nxt[key] % nbkt] = key
            buckets[b] = BEFORE
        count += 1
    order, p = [], head
    while p is not None:
        order.append(p)
        p = nxt[p]
    return order


def compile_rules(catalog, templates, addons, conditions):
    incoming, breadcrumbs, chains, exclusive = (collections.defaultdict(set) for _ in range(4))
    for quest, addon in addons.items():
        if addon.get("nextquestid"):
            incoming[addon["nextquestid"]].add(quest)
        if addon.get("breadcrumbforquestid"):
            breadcrumbs[addon["breadcrumbforquestid"]].add(quest)
        if addon.get("exclusivegroup"):
            exclusive[addon["exclusivegroup"]].add(quest)
    for quest, template in templates.items():
        if template.get("rewardnextquest"):
            chains[template["rewardnextquest"]].add(quest)
    availability = collections.defaultdict(list)
    for row in conditions:
        if row["sourcetypeorreferenceid"] == 19:
            availability[row["sourceentry"]].append(row)

    def ref(quest):
        if quest not in templates or quest not in addons:
            raise Unsupported(f"source prerequisite {quest} is missing")
        return addons[quest]

    def ordinary(quest):
        a = ref(quest)
        # This gate runtime has no daily/weekly/monthly reward history. 2.73:
        # a seasonal quest (IsSeasonal's holiday sorts) is done once per
        # character locally, so its rules are ordinary ones.
        if a.get("specialflags", 0) & (1 | 16) or templates[quest].get("flags", 0) & (0x1000 | 0x8000):
            raise Unsupported(f"repeatable or seasonal prerequisite {quest}")
        return a

    def repeatable(quest):
        a = ref(quest)
        return bool(a.get("specialflags", 0) & (1 | 16) or templates[quest].get("flags", 0) & (0x1000 | 0x8000))

    def timed_kind(quest):
        # the runtime's resetKind: 1 daily (QUEST_FLAGS_DAILY), 2 weekly (QUEST_FLAGS_WEEKLY), 3 monthly (SpecialFlags 16)
        flags, special = templates[quest].get("flags", 0), ref(quest).get("specialflags", 0)
        return 1 if flags & 0x1000 else 2 if flags & 0x8000 else 3 if special & 16 else 0

    def previous_ref(source):
        # P15 Player::SatisfyQuestPreviousQuest: a repeatable previous quest (ObjectMgr::LoadQuests makes every daily,
        # weekly and monthly one repeatable; Quest::IsSeasonal excludes repeatables) is read by IsQuestRewarded - rewarded
        # at least once (the runtime's rewardedRepeatableQuests) - when positive, and by GetQuestStatus (the log alone, no
        # reward status for a repeatable) when negative. Its own each-from-all exclusive group (< 0) stays unsupported.
        quest = abs(source)
        if repeatable(quest):
            if ref(quest).get("exclusivegroup", 0) < 0:
                raise Unsupported(f"repeatable or seasonal prerequisite {quest}")
            return ref(quest)
        return ordinary(quest)

    def own(quest):
        # 2.70: the runtime takes a plain repeatable quest again after its
        # reward (no history entry); daily, weekly and monthly quests, and
        # any repeatable or seasonal quest another rule names, stay closed.
        # 2.73: a seasonal quest (a holiday sort) has its own gate; locally it
        # is done once per character (no per-year history).
        # 2.85: a repeatable daily or weekly quest has its own reset records
        # (timedQuestRewards; SatisfyQuestDay / SatisfyQuestWeek).
        a = ref(quest)
        timed = templates[quest].get("flags", 0) & (0x1000 | 0x8000)
        # P15 a repeatable monthly quest (SpecialFlags 16 | 1) has its own reset records too (4.1726, timedQuestRewards kind 3:
        # SatisfyQuestMonth).
        if (a.get("specialflags", 0) & 16 and not a.get("specialflags", 0) & 1) or (timed and not a.get("specialflags", 0) & 1):
            raise Unsupported(f"repeatable or seasonal prerequisite {quest}")
        return a

    def condition(row):
        if any(row.get(key, 0) for key in ("sourcegroup", "sourceid", "conditiontarget")) \
                or row.get("scriptname", ""):
            raise Unsupported("non-player or scripted quest availability condition")
        kind, quest, extra = (row["conditiontypeorreference"], row["conditionvalue1"], row["conditionvalue2"])
        value3 = row.get("conditionvalue3", 0)
        if any(type(value) is not int or not 0 <= value <= 0xffffffff for value in (quest, extra, value3)) or not quest:
            raise Unsupported("invalid quest condition parameter")
        if type(row["negativecondition"]) is not int or row["negativecondition"] not in (0, 1):
            raise Unsupported("invalid negative quest condition")
        negative = bool(row["negativecondition"])
        if kind == 2:
            if not extra:
                raise Unsupported("zero item quest condition count")
            return "item", quest, extra, bool(value3), negative
        if value3:
            raise Unsupported("unexpected quest condition parameter")
        # P15 ConditionMgr::Meets CONDITION_AURA (1): Unit::HasAuraEffect(ConditionValue1, ConditionValue2) of the character
        # (Congratulations! 12604: On Patrol 51573 and On Patrol Heartbeat Script 53707); CONDITION_WORLD_STATE (11):
        # ConditionValue2 == sWorldState->getWorldState(ConditionValue1) (Apprentice Angler 8194: the Fishing Extravaganza's
        # winner, 198).
        if kind == 1:
            if extra > 2:
                raise Unsupported("invalid aura effect index")
            return "aura", quest, extra, False, negative
        if kind == 11:
            return "worldstate", quest, extra, False, negative
        if kind == 5:
            if not 0 < extra <= 255:
                raise Unsupported("invalid reputation rank mask")
            return "reputation", quest, extra, False, negative
        # 4.1338 CONDITION_ACTIVE_EVENT (12): the catalog quest's giverEvent holds it (patch_quest_catalog.py
        # ACTIVE_EVENT_QUESTS - the host offers the quest only while the event runs); nothing for the gate.
        if kind == 12:
            if negative or extra or catalog.get(row["sourceentry"], {}).get("giverEvent") != quest:
                raise Unsupported(f"unsupported quest availability condition {kind}")
            return None
        if kind == 25:
            if extra:
                raise Unsupported("unexpected spell quest condition parameter")
            return "spell", quest, 0, False, negative
        # 4.1337 ConditionMgr: CONDITION_ZONEID (4) the character's zone, CONDITION_CLASS (15) its class in the mask,
        # CONDITION_ACHIEVEMENT (17) Player::HasAchieved.
        # P15 CONDITION_SPAWNMASK (19): (1 << the character's map's spawn mode) & value1 (at most SPAWNMASK_RAID_ALL 15).
        # P15 CONDITION_AREAID (23): the character's area; CONDITION_DAILY_QUEST_DONE (43): Player::IsDailyQuestDone(value1).
        if kind in (23, 43):
            if extra:
                raise Unsupported("unexpected quest condition parameter")
            return {23: "area", 43: "dailydone"}[kind], quest, 0, False, negative
        if kind == 19:
            if extra or quest > 15:
                raise Unsupported("invalid spawn mask quest condition")
            return "spawnmask", quest, 0, False, negative
        if kind in (4, 15, 17):
            if extra:
                raise Unsupported("unexpected quest condition parameter")
            if kind == 15 and quest & ~0x7ff:
                raise Unsupported("invalid class mask")
            return {4: "zone", 15: "class", 17: "achievement"}[kind], quest, 0, False, negative
        ordinary(quest) if kind in (8, 9, 14, 28, 47) else None
        if kind in (8, 9, 14, 28) and extra:
            raise Unsupported("unexpected quest condition parameter")
        # CONDITION_QUESTTAKEN is INCOMPLETE only in the pinned ConditionMgr.
        if kind in (8, 9, 14, 28):
            mask = {8: REWARDED, 9: ACTIVE, 14: NONE, 28: COMPLETE}[kind]
        elif kind == 47:
            if not extra or extra & ~(1 | 2 | 8 | 64):
                raise Unsupported("unsupported upstream quest status mask")
            mask = ((NONE if extra & 1 else 0) | (COMPLETE if extra & 2 else 0) |
                    (ACTIVE if extra & 8 else 0) | (REWARDED if extra & 64 else 0))
        else:
            raise Unsupported(f"unsupported quest availability condition {kind}")
        if negative:
            mask ^= ALL
        return quest, mask

    output, details = [], []
    for quest in sorted(catalog):
        meta = {"questId": quest, "title": catalog[quest].get("title", ""), "features": []}
        row = {"id": quest, "maxLevel": 0, "alternatives": [], "unsupportedReason": ""}
        try:
            a = own(quest)
            maximum = a.get("maxlevel", 0)
            if not 0 <= maximum <= 80:
                raise Unsupported("maximum quest level exceeds the local level cap")
            row["maxLevel"] = maximum
            if maximum:
                meta["features"].append("maxLevel")
            previous = set(incoming[quest])
            if a.get("prevquestid"):
                previous.add(a["prevquestid"])
                meta["features"].append("PrevQuestID")
            if incoming[quest]:
                meta["features"].append("incomingNextQuestID")
            alternatives = [()]
            if previous:
                alternatives = []
                groups = {previous_ref(source).get("exclusivegroup", 0) for source in previous}
                ordered = any(group < 0 for group in groups)
                traversal = sorted(previous)
                if ordered and len(previous) > 1 and not (len(groups) == 1 and all(source > 0 for source in previous)):
                    # QuestMap is unordered_map in the pinned core: SatisfyQuestPreviousQuest's early returns follow the order
                    # ObjectMgr::LoadQuests pushed Quest::prevQuests while walking it - the quest's own PrevQuestId at its own
                    # place, each NextQuestId at the naming quest's place (ObjectMgr.cpp:5253, 5791, 5803). P15 that walk is
                    # libstdc++'s iteration order of the map filled in primary-key order (libstdcxx_iteration_order) - the
                    # Wild Leather Boots / Leggings 2851 / 2852: 2847 is pushed first (2851 / 2852 come before 2848-2850), so
                    # their gate is 2847 rewarded. (None of the pushing quests is in the reference's disables.)
                    place = {q: i for i, q in enumerate(libstdcxx_iteration_order(sorted(templates)))}
                    pusher = {source: min([place[quest]] * (source == a.get("prevquestid")) +
                                          [place[s] for s in incoming[quest] if s == source]) for source in previous}
                    traversal = sorted(previous, key=lambda source: (pusher[source], source))
                    meta["features"].append("libstdcxxTraversal")
                if ordered and len(previous) > MAX_PREVIOUS_RULES:
                    raise Unsupported("ordered previous rules exceed the runtime bound")
                ordered_rules = []
                for source in traversal:
                    prior = previous_ref(source)
                    group = prior.get("exclusivegroup", 0)
                    members = exclusive[group] if group < 0 else {abs(source)}
                    for member in members:
                        if member != abs(source):
                            ordinary(member)
                    if ordered:
                        requirements = [(member, REWARDED if source > 0 else NONE)
                                        for member in sorted(members - {abs(source)})]
                        if len(requirements) > MAX_PREDICATES:
                            raise Unsupported("ordered previous group exceeds the runtime bound")
                        ordered_rules.append({"when": serialize_predicate((abs(source), REWARDED if source > 0 else ALL ^ NONE)),
                                              "require": [serialize_predicate(p) for p in requirements]})
                    elif source > 0 and repeatable(abs(source)):
                        alternatives.append((("rewardedrepeatable", abs(source), 0, False, False),))  # P15
                    else:
                        alternatives.append(((abs(source), REWARDED if source > 0 else ALL ^ NONE),))
                if ordered:
                    row["orderedPrevious"] = ordered_rules
                    meta["features"].append("orderedPrevious")
                    alternatives = [()]
                else:
                    alternatives = canonical(alternatives)
            checks, player_checks = [], []
            group = a.get("exclusivegroup", 0)
            if group:
                meta["features"].append("ExclusiveGroup")
            # 2.87: the exclusive group of a daily pool's members - the pool
            # offers one of them per day, so the group adds nothing locally
            # (a member left in the log from an earlier day does not block).
            pooled = pooled_quests().get(quest)
            if group > 0 and not (pooled and exclusive[group] <= set(pooled[2])):
                for member in sorted(exclusive[group] - {quest}):
                    if repeatable(member):
                        # P15 Player::SatisfyQuestExclusiveGroup with a repeatable member: not done this day / week / month
                        # (SatisfyQuestDay / Week; the runtime's timedQuestRewards of its reset kind), not in the log
                        # (GetQuestStatus: no reward status for a repeatable), and - unless both are repeatable - never
                        # rewarded (IsQuestRewarded: rewardedRepeatableQuests). SatisfyQuestSeasonal holds (never seasonal).
                        kind = timed_kind(member)
                        if kind:
                            player_checks.append(("timeddone", member, kind, False, True))
                        if not repeatable(quest):
                            player_checks.append(("rewardedrepeatable", member, 0, False, True))
                    else:
                        ordinary(member)
                    checks.append((member, NONE))
            target = a.get("breadcrumbforquestid", 0)
            if target:
                ordinary(target)
                checks.append((target, NONE))
                meta["features"].append("BreadcrumbForQuestId")
            for source in sorted(breadcrumbs[quest]):
                ordinary(source)
                checks.append((source, NONE | REWARDED))
            if breadcrumbs[quest]:
                meta["features"].append("incomingBreadcrumb")
            target = templates[quest].get("rewardnextquest", 0)
            # P15 SatisfyQuestNextChain (GetQuestStatus(next) == NONE) and SatisfyQuestPrevChain (m_QuestStatus of each quest
            # leading here not active) read the quest log alone for a repeatable quest - its reward leaves no status
            # (RemoveActiveQuest; GetQuestRewardStatus is false for a repeatable), as the runtime's status of a repeatable.
            if target:
                ref(target) if repeatable(target) else ordinary(target)
                checks.append((target, NONE))
                meta["features"].append("RewardNextQuest")
            for source in sorted(chains[quest]):
                ref(source) if repeatable(source) else ordinary(source)
                checks.append((source, NONE | REWARDED))
            if chains[quest]:
                meta["features"].append("incomingRewardNextQuest")
            alternatives = conjunction(alternatives, [tuple(checks) + tuple(player_checks)])
            if availability[quest]:
                groups = collections.defaultdict(list)
                for source in availability[quest]:
                    compiled = condition(source)
                    groups[source["elsegroup"]]
                    if compiled is not None:
                        groups[source["elsegroup"]].append(compiled)
                alternatives = conjunction(alternatives, canonical(tuple(group) for group in groups.values()))
                meta["features"].append("questAvailabilityConditions")
            if not alternatives:
                raise Unsupported("contradictory upstream quest admission rules")
            row["alternatives"] = [[serialize_predicate(predicate) for predicate in branch]
                                   for branch in alternatives]
            meta["status"] = "compiled"
            dependencies = [p for branch in row["alternatives"] for p in branch]
            dependencies += [p for rule in row.get("orderedPrevious", []) for p in [rule["when"], *rule["require"]]]
            missing = sorted({p["questId"] for p in dependencies if "questId" in p and
                              p["questId"] not in catalog and not p["statusMask"] & NONE})
            if missing:
                # Preserve the actual rule for historical saves that rewarded an
                # absent quest. Runtime denies a fresh character naturally.
                meta["unavailablePositiveDependencies"] = missing
        except Unsupported as error:
            row["alternatives"] = []
            row.pop("orderedPrevious", None)
            row["unsupportedReason"] = str(error)[:192]
            meta["status"], meta["reason"] = "blocked", row["unsupportedReason"]
        meta["legacyPrerequisite"] = catalog[quest].get("prerequisite", 0)
        output.append(row)
        details.append(meta)

    # Prove which quests have at least one possible positive dependency path
    # from a fresh character. This is an over-approximation, not playability:
    # negative/state relationships and all objectives still need runtime checks.
    reachable = set()
    while True:
        added = {row["id"] for row in output if row["id"] not in reachable and row["alternatives"] and
                 any(all("questId" not in p or p["statusMask"] & NONE or p["questId"] in reachable for p in branch)
                     for branch in row["alternatives"]) and
                 (not row.get("orderedPrevious") or any(all(p["statusMask"] & NONE or p["questId"] in reachable
                    for p in [rule["when"], *rule["require"]]) for rule in row["orderedPrevious"]))}
        if not added:
            break
        reachable.update(added)
    for meta in details:
        meta["positiveDependencyReachableFromFreshSave"] = meta["questId"] in reachable
        meta["gameplayVerified"] = False
    return output, details


def convert(root, output, report):
    catalog_path = root / "assets/local_realm/catalog/quests.pack"
    manifest_path = catalog_path.parent / "manifest.json"
    manifest = json.loads(manifest_path.read_text())
    if manifest.get("sourceCommit") != PINNED_COMMIT:
        raise ValueError("Catalog source commit differs from the pinned source")
    digest = hashlib.sha256(catalog_path.read_bytes()).hexdigest()
    if manifest.get("files", {}).get("quests.pack", {}).get("sha256") != digest:
        raise ValueError("Catalog quest pack hash differs from its manifest")
    catalog = read_pack(catalog_path)
    source, hashes = archive_rows(root / "tools/local_realm/world_source_sql.tar.gz",
                                 ["quest_template", "quest_template_addon"])
    condition_source, condition_hashes = archive_rows(root / "tools/local_realm/vendor_source_sql.tar.gz", ["conditions"])
    hashes.update(condition_hashes)
    if hashes != PINNED_SQL_HASHES:
        raise ValueError("SQL source hashes differ from the pinned archives")
    hashes["input_quests.pack"] = digest
    rules, details = compile_rules(catalog, indexed(source["quest_template"]), indexed(source["quest_template_addon"]),
                                   condition_source["conditions"])
    companion = {"schemaVersion": 2, "sourceCommit": PINNED_COMMIT, "sourceHashes": hashes, "quests": rules}
    counts = {"inputCatalogQuests": len(catalog), "compiledGates": sum(not row["unsupportedReason"] for row in rules),
              "blockedGates": sum(bool(row["unsupportedReason"]) for row in rules),
              "gatesWithPredicates": sum(bool(any(row["alternatives"]) or row.get("orderedPrevious")) for row in rules),
              "orderedPreviousGates": sum(bool(row.get("orderedPrevious")) for row in rules),
              "gatesWithPlayerConditions": sum(any("questId" not in p for branch in row["alternatives"] for p in branch) for row in rules),
              "positiveDependencyReachableFromFreshSave": sum(row["positiveDependencyReachableFromFreshSave"] for row in details),
              "gameplayVerified": 0}
    provenance = {"schemaVersion": 1, "sourceCommit": PINNED_COMMIT, "sourceHashes": hashes,
                  "semanticSources": SEMANTIC_SOURCES, "counts": counts,
                  "blockedReasons": dict(sorted(collections.Counter(row["unsupportedReason"] for row in rules if row["unsupportedReason"]).items())),
                  "limitations": ["Admission rules only; no new quests, rewards, objectives, scripts or retail parity.",
                                  "Missing positive dependencies stay required, including for historical saves; they are never deleted from an OR branch.",
                                  "Fresh-save dependency reachability is an over-approximation, not a gameplay completion claim.",
                                  "Repeatable/seasonal rules, failed quest states, unsupported conditions and reference templates fail closed.",
                                  "An order-dependent predecessor mixture follows libstdc++'s unordered_map iteration order of the primary-key-ordered quest load (P15); other imported ordered rules are proven order-independent.",
                                  "A companion gate replaces only the legacy scalar prerequisite, preserving all other runtime admission gates."],
                  "quests": details}
    if output.resolve() == report.resolve():
        raise ValueError("Companion and report must have distinct paths")
    for path, value in ((output, companion), (report, provenance)):
        path.parent.mkdir(parents=True, exist_ok=True)
        data = json.dumps(value, ensure_ascii=False, sort_keys=True, indent=2) + "\n"
        temporary = path.with_name(path.name + ".tmp")
        temporary.write_text(data)
        temporary.replace(path)
    return counts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    print(json.dumps(convert(args.root, args.output, args.report), sort_keys=True))


if __name__ == "__main__":
    main()
