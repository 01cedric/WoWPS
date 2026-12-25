#!/usr/bin/env python3
"""Compile original SmartAI creature speech and flight into a runtime companion.

Only SMART_ACTION_TALK (1) and SMART_ACTION_FLEE_FOR_ASSIST (25) rows whose
complete meaning the local authority reproduces are installed:

* events UPDATE_IC (0), UPDATE_OOC (1), HEALTH_PCT (2), AGGRO (4), KILL (5,
  player victims), DEATH (6), ACCEPTED_QUEST (19) and REWARD_QUEST (20);
  timed events need a bounded repeat or NOT_REPEATABLE;
* no link, no event phase, no attached SMART_EVENT conditions, event flags
  limited to NOT_REPEATABLE / DONT_RESET;
* the owner talks (target none/self/invoker), no talk-target redirection;
* every creature_text line of the group is say/yell/emote/whisper/boss emote
  and uses only the $n/$N/$r/$c/$g placeholders.
* WHILE_CHARMED is accepted because local creatures are never charmed.

Since 2.37 the companion also carries `textGroups`: every creature_text group
a SMART_ACTION_TALK row of a spawned creature script or a timed action list can
name, keyed by (entry, group), for the generated SmartAI family's own TALK
action (tools/local_realm/generate_npc_spell_profiles.py installs those rows
and refuses a talker whose group is missing here). Since 2.38 the entries a
SMART_ACTION_SUMMON_CREATURE row or an installed summon spell brings into the
world count as reachable talkers too (the spell-summoned ones come from the
generator's report, so the two tools converge in two passes).

Guid-specific scripts (negative entryorguid) replace the entry script of that
spawn, as SmartScript does. Everything else stays blocked with a reason.

The production companion is compiled from the full pinned SQL archives in this
directory (every spawned creature); --captured compiles the regional capture.
"""
from __future__ import annotations

import argparse
import gzip
import hashlib
import json
import re
from collections import Counter, defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent.parent

EVENTS = {0: "updateIc", 1: "updateOoc", 2: "healthPct", 4: "aggro", 5: "kill", 6: "death",
          19: "questAccept", 20: "questReward"}
ACTIONS = {1: "talk", 25: "fleeForAssist"}
MAX_TIMER_MS = 3600000
TEXT_TYPES = {12: "say", 14: "yell", 16: "emote", 15: "whisper", 41: "bossEmote", 42: "bossWhisper",  # 2.75: RAID_BOSS_WHISPER
              11: "textEmote"}  # P14 CHAT_MSG_TEXT_EMOTE (CreatureTextMgr sends it at the say range; Khanok 32511)
MAX_TEXT_BYTES = 1020  # 2.75: kLocalMaxCreatureTextBytes, sent as up to four chat messages
FLAG_NOT_REPEATABLE, FLAG_DONT_RESET, FLAG_WHILE_CHARMED = 0x1, 0x100, 0x200
TOKEN = re.compile(r"\$(\w)")
GENDER = re.compile(r"\$[gG]\s*([^:;]*):([^;]*);")


def canonical(value):
    return (json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(",", ":"), allow_nan=False) + "\n").encode()


def atomic_json(path, value):
    data = canonical(value)
    staged = path.with_name(path.name + ".tmp")
    try:
        staged.write_bytes(data)
        staged.replace(path)
    finally:
        staged.unlink(missing_ok=True)


def _text_blocker(text):
    # 2.75: an empty line (no text, no broadcast text) is sent empty by
    # CreatureTextMgr and shows nothing; the client prints a placeholder it does
    # not expand ($s, $T, a gender token without ';') as written, and so does
    # localExpandCreatureText; $B is a line break.
    if text is None or len(text.encode()) > MAX_TEXT_BYTES or "\0" in text:
        return "unsupported text length"
    return None


PINNED_SQL = {
    "creature": "world_source_sql.tar.gz",
    "smart_scripts": "world_script_source_sql.tar.gz",
    "creature_text": "world_script_source_sql.tar.gz",
    "conditions": "vendor_source_sql.tar.gz",
}


def load_pinned_sql_tables():
    """Full pinned AzerothCore tables from the repository's SQL archives.

    Returns (tables, digest) where digest binds the exact archive bytes."""
    import sys
    import tarfile
    import tempfile
    sys.path.insert(0, str(HERE))
    from import_azerothcore import sql_rows
    digest = hashlib.sha256()
    tables = {}
    with tempfile.TemporaryDirectory() as directory:
        for table, archive in sorted(PINNED_SQL.items()):
            path = HERE / archive
            digest.update(table.encode() + b"\0" + hashlib.sha256(path.read_bytes()).digest())
            with tarfile.open(path) as tar:
                tar.extract(table + ".sql", directory, filter="data")
            tables[table] = list(sql_rows(Path(directory) / (table + ".sql"), table))
    # 2.99: the translated C++ boss scripts' SmartAI rows (translate_boss_scripts.py).
    from translate_boss_scripts import inject, OUTPUT
    if OUTPUT.exists():
        digest.update(b"boss_script_translations\0" + hashlib.sha256(OUTPUT.read_bytes()).digest())
    ports = HERE / "creature_ports.json"
    if ports.exists():
        digest.update(b"creature_ports\0" + hashlib.sha256(ports.read_bytes()).digest())
    # 3.04: CREATURE_FLAG_EXTRA_DONT_OVERRIDE_ENTRY_SAI - a guid script runs
    # with its entry script (smart_owner_merge.py).
    import smart_owner_merge
    with tempfile.TemporaryDirectory() as directory:
        path = HERE / "world_source_sql.tar.gz"
        with tarfile.open(path) as tar:
            tar.extract("creature_template.sql", directory, filter="data")
        flagged = {r["entry"] for r in sql_rows(Path(directory) / "creature_template.sql", "creature_template")
                   if r["flags_extra"] & smart_owner_merge.DONT_OVERRIDE_ENTRY_SAI}
    tables, _ = smart_owner_merge.merge(inject(tables), flagged)
    return tables, digest.hexdigest()


def compile_talk(source_bytes, expected_commit):
    """Compile from the captured regional source companion (used by tests)."""
    source = json.loads(gzip.decompress(source_bytes))
    if source.get("schemaVersion") != 1 or source.get("kind") != "original-world-source-rows":
        raise ValueError("Unsupported original source companion")
    if source.get("runtimeInstalled") is not False or source.get("commit") != expected_commit:
        raise ValueError("Original source provenance mismatch")
    return compile_talk_tables(source["tables"], expected_commit, hashlib.sha256(source_bytes).hexdigest())


def compile_talk_tables(tables, expected_commit, digest, summoned_entries=frozenset()):
    spawns = {row["guid"]: row for row in tables["creature"]}
    spawned_entries = {row["id1"] for row in tables["creature"]}
    # 2.38: creatures a script summons are reachable talkers as well.
    reachable_entries = set(spawned_entries) | set(summoned_entries) | \
        {row["action_param1"] for row in tables["smart_scripts"] if row["action_type"] == 12 and row["action_param1"]}
    # 2.78: a creature with its own SmartAI script is a talker whenever it
    # exists - also one the world table does not spawn (summoned by a quest,
    # a spell script or an event), whose TALK rows the SmartAI family carries.
    reachable_entries |= {row["entryorguid"] for row in tables["smart_scripts"] if row["source_type"] == 0 and row["entryorguid"] > 0}
    texts = defaultdict(list)
    for row in tables["creature_text"]:
        texts[(row["creatureid"], row["groupid"])].append(row)
    conditions = {(row["sourceentry"], row["sourcegroup"]) for row in tables["conditions"]
                  if row["sourcetypeorreferenceid"] == 22 and row["sourceid"] == 0}
    scripts = defaultdict(list)
    for row in tables["smart_scripts"]:
        if row["source_type"] == 0:
            scripts[row["entryorguid"]].append(row)

    rules, blocked = [], []
    for owner in sorted(scripts):
        rows = sorted(scripts[owner], key=lambda r: r["id"])
        linked = {r["link"] for r in rows if r["link"]}
        if owner < 0:
            spawn = spawns.get(-owner)
            entry = spawn["id1"] if spawn else None
        else:
            entry = owner if owner in spawned_entries else None
        for row in rows:
            if row["action_type"] not in ACTIONS:
                continue
            action = ACTIONS[row["action_type"]]
            reasons = []
            if row["event_type"] not in EVENTS:
                reasons.append("unsupported event")
            if entry is None:
                reasons.append("owner has no spawn")
            if row["link"] or row["id"] in linked:
                reasons.append("linked row")
            if row["event_phase_mask"]:
                reasons.append("event phase")
            # WHILE_CHARMED only widens when the event may run; local creatures are
            # never charmed, so it does not change behaviour here.
            if row["event_flags"] & ~(FLAG_NOT_REPEATABLE | FLAG_DONT_RESET | FLAG_WHILE_CHARMED):
                reasons.append("unsupported event flags")
            if not 1 <= row["event_chance"] <= 100:
                reasons.append("unsupported event chance")
            if (owner, row["id"] + 1) in conditions:
                reasons.append("SmartAI condition")
            if action == "talk" and (row["target_type"] not in (0, 1, 7) or row["action_param3"]):
                reasons.append("talk target redirection")
            if action == "fleeForAssist" and (row["action_param1"] not in (0, 1) or any(row["action_param%d" % i] for i in range(2, 7))):
                reasons.append("unsupported flee parameters")
            event = EVENTS.get(row["event_type"])
            params = [row["event_param%d" % i] for i in range(1, 7)]
            if event == "kill" and (params[3] or params[0] > params[1] or params[1] > 3600000):
                reasons.append("unsupported kill filter")
            if event in ("questAccept", "questReward") and any(params[1:]):
                reasons.append("unsupported quest filter")
            if event in ("aggro", "death") and any(params):
                reasons.append("unsupported event parameters")
            if event in ("updateIc", "updateOoc", "healthPct"):
                if any(params[4:]) or params[2] > params[3] or params[3] > MAX_TIMER_MS:
                    reasons.append("unsupported timer parameters")
                if event != "healthPct" and (params[0] > params[1] or params[1] > MAX_TIMER_MS):
                    reasons.append("unsupported timer parameters")
                if event == "healthPct" and not (0 <= params[0] <= params[1] <= 100):
                    reasons.append("unsupported health range")
                if not params[3] and not row["event_flags"] & FLAG_NOT_REPEATABLE:
                    reasons.append("unbounded timed repeat")
            group = texts.get((entry, row["action_param1"]), []) if entry is not None and action == "talk" else []
            if action == "talk" and not group:
                reasons.append("missing creature_text group")
            lines = []
            for text in sorted(group, key=lambda r: r["id"]):
                if text["type"] not in TEXT_TYPES:
                    reasons.append("unsupported text type")
                    break
                problem = _text_blocker(text["text"])
                if problem:
                    reasons.append(problem)
                    break
                lines.append({"text": text["text"], "type": TEXT_TYPES[text["type"]], "weight": max(0.0, float(text["probability"]))})
                if text.get("sound"):  # 4.1084 CreatureTextMgr::SendSound: the line's SoundEntries.dbc id
                    lines[-1]["sound"] = int(text["sound"])
                if text.get("emote"):  # 4.1085 CreatureTextMgr::SendEmote: the line's Emotes.dbc id
                    lines[-1]["emote"] = int(text["emote"])
            if reasons:
                blocked.append({"owner": owner, "id": row["id"], "event": row["event_type"], "reasons": sorted(set(reasons))})
                continue
            rule = {"owner": owner, "row": row["id"], "entry": entry, "event": event, "action": action,
                    "chance": row["event_chance"]}
            if action == "talk":
                rule["texts"] = lines
            elif row["action_param1"]:
                rule["withEmote"] = True
            if event in ("updateIc", "updateOoc"):
                rule.update({"initialMinMs": params[0], "initialMaxMs": params[1], "repeatMinMs": params[2], "repeatMaxMs": params[3]})
            if event == "healthPct":
                rule.update({"minPct": params[0], "maxPct": params[1], "repeatMinMs": params[2], "repeatMaxMs": params[3]})
            if row["event_flags"] & FLAG_NOT_REPEATABLE:
                rule["once"] = True
                if row["event_flags"] & FLAG_DONT_RESET:
                    rule["keepOnEvade"] = True
            if event == "kill":
                rule["cooldownMinMs"], rule["cooldownMaxMs"] = params[0], params[1]
            if event in ("questAccept", "questReward") and params[0]:
                rule["questId"] = params[0]
            if action == "talk" and row["target_type"] == 7:
                rule["invokerTarget"] = True
            rules.append(rule)

    # SmartScript runs a spawn's guid script *instead of* its entry script.
    guid_scripted = sorted(-owner for owner in scripts if owner < 0 and -owner in spawns)
    text_groups, blocked_groups = compile_text_groups(tables, texts, spawns, reachable_entries)
    content = {"schemaVersion": 3, "kind": "original-creature-talk", "sourceCommit": expected_commit,
               "sourceSha256": digest, "rules": rules, "guidScriptedSpawns": guid_scripted, "textGroups": text_groups}
    talk_rows = sum(1 for rows in scripts.values() for r in rows if r["action_type"] in ACTIONS)
    report = {
        "schemaVersion": 1, "status": "reviewed-subset-installed", "sourceCommit": expected_commit, "sourceSha256": digest,
        "counts": {"smartRows": talk_rows, "installedRules": len(rules), "blockedRows": len(blocked),
                   "installedOwners": len({r["owner"] for r in rules}), "gameplayVerified": 0},
        "installedByEvent": dict(sorted(Counter(r["event"] for r in rules).items())),
        "installedByAction": dict(sorted(Counter(r["action"] for r in rules).items())),
        "blockerCounts": dict(sorted(Counter(reason for row in blocked for reason in row["reasons"]).items())),
        "blocked": blocked,
        "textGroups": {"installed": len(text_groups), "blocked": len(blocked_groups),
                       "blockerCounts": dict(sorted(Counter(reason for g in blocked_groups for reason in g["reasons"]).items()))},
    }
    return content, report


def compile_text_groups(tables, texts, spawns, spawned_entries):
    """Every creature_text group a SMART_ACTION_TALK row of a spawned creature
    script or a timed action list can name, as (entry, group) with its lines,
    for the generated SmartAI family's TALK action (2.37). The talker of a row
    is its owner's entry, a creature target's entry, or a guid target's spawn
    entry; a list row's talker is unknown here, so every spawned entry whose
    text the list names is carried. Lines follow the same text blockers as the
    companion rules."""
    wanted = set()
    # 4.1247 SMART_ACTION_UPDATE_TEMPLATE (36) of a creature itself: Creature::UpdateEntry makes the new entry
    # the talker (CreatureTextMgr reads the current entry), so the new entries speak the owner's and the lists' groups.
    # 4.1682 or of another creature target (Thassarian's stored Talbot becomes Prince Valanar): the target speaks the new
    # entry's groups, which the owner's and the lists' TALK rows at it name.
    updated = {}
    for row in tables["smart_scripts"]:
        if row["action_type"] == 36 and row["target_type"] and row["source_type"] in (0, 9):
            updated.setdefault((row["source_type"], row["entryorguid"]), set()).add(row["action_param1"])
    list_targets = {e for (source, _), entries in updated.items() if source == 9 for e in entries}
    for row in tables["smart_scripts"]:
        # 2.66: SMART_ACTION_SIMPLE_TALK (84) names groups the same way.
        if row["action_type"] not in (1, 84):
            continue
        group = row["action_param1"]
        if row["source_type"] == 0:
            owner = row["entryorguid"]
            if owner < 0:
                spawn = spawns.get(-owner)
                entry = spawn["id1"] if spawn else None
            else:
                entry = owner if owner in spawned_entries else None
            talkers = {entry} | updated.get((0, owner), set())
            if row["target_type"] in (9, 11, 19):
                talkers.add(row["target_param1"])
            elif row["target_type"] == 10:
                spawn = spawns.get(row["target_param1"])
                talkers.add(spawn["id1"] if spawn else None)
        elif row["source_type"] == 9:
            talkers = {entry for (entry, g) in texts if g == group and (entry in spawned_entries or entry in list_targets)}
            # 4.1677 a list row's creature target speaks the group itself (SmartScript TALK: the talker is the target
            # creature) - also one no world spawn places (summoned by a script or a spell): 9539 in 9520's list,
            # 28065 in 28061's, 30388 in The North Wind 30474's.
            if row["target_type"] in (9, 11, 19):
                talkers.add(row["target_param1"])
            elif row["target_type"] == 10:
                spawn = spawns.get(row["target_param1"])
                talkers.add(spawn["id1"] if spawn else None)
        else:
            continue
        for talker in talkers:
            if talker is not None and (talker, group) in texts:
                wanted.add((talker, group))
    # 3.03: the groups the hand-ported C++ creature scripts say
    # (creature_ports.json, include/game/local_creature_ports.inc).
    ports = Path(__file__).resolve().parent / "creature_ports.json"
    if ports.exists():
        registry = json.loads(ports.read_text())
        # 3.05: the creatures a ported InstanceScript part summons (the High
        # Priestess of Thaurissan in Moira's place) are reachable talkers too.
        reachable = set(spawned_entries)
        for inst in registry.get("instances", []):
            reachable.update(inst.get("summons", []))
        # 4.1083 and the creatures a port summons (the Warden's waves, Skyriss, Millhouse).
        for port in registry["ports"]:
            reachable.update(port.get("summons", []))
            # 4.1206 and a port a character's spell summons (the totem's spirit wolf, Khadgar's Servant).
            if port.get("playerSummoned"):
                reachable.add(port["entry"])
            # 4.1468 and a port the battleground runtime spawns (local_alterac_valley_generated.inc's creatures: the Alterac
            # Valley generals and captains are no world.json spawn).
            if port.get("battlegroundSpawned"):
                reachable.add(port["entry"])
        for port in registry["ports"]:
            for group in port.get("talk", []):
                if (port["entry"], group) in texts and port["entry"] in reachable:
                    wanted.add((port["entry"], group))
            # 3.19: the creatures a port speaks through (O'mrogg's heads, the
            # instance's stored DATA_OMROGG_LEFT/RIGHT_HEAD).
            for talker in port.get("talkers", []):
                # 4.1249 or the entry the port itself speaks as after Creature::SetEntry ("asEntry": the Lake Frog's maiden).
                speaks = talker["entry"] in reachable or (talker.get("asEntry") and port["entry"] in reachable)
                for group in talker["talk"]:
                    if (talker["entry"], group) in texts and speaks:
                        wanted.add((talker["entry"], group))
    installed, blocked = [], []
    for entry, group in sorted(wanted):
        reasons, lines = [], []
        for text in sorted(texts[(entry, group)], key=lambda r: r["id"]):
            if text["type"] not in TEXT_TYPES:
                reasons.append("unsupported text type")
                break
            problem = _text_blocker(text["text"])
            if problem:
                reasons.append(problem)
                break
            lines.append({"text": text["text"], "type": TEXT_TYPES[text["type"]], "weight": max(0.0, float(text["probability"]))})
            if text.get("sound"):  # 4.1084 CreatureTextMgr::SendSound: the line's SoundEntries.dbc id
                lines[-1]["sound"] = int(text["sound"])
            if text.get("emote"):  # 4.1085 CreatureTextMgr::SendEmote: the line's Emotes.dbc id
                lines[-1]["emote"] = int(text["emote"])
        if not lines:
            reasons.append("empty creature_text group")
        if group > 255:
            reasons.append("unsupported text group id")
        if reasons:
            blocked.append({"entry": entry, "group": group, "reasons": sorted(set(reasons))})
            continue
        installed.append({"entry": entry, "group": group, "texts": lines})
    return installed, blocked


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=PROJECT / "assets/local_realm/original_script_sources.json.gz")
    parser.add_argument("--captured", action="store_true",
                        help="compile only the captured regional rows instead of the full pinned SQL archives")
    parser.add_argument("--world", type=Path, default=PROJECT / "assets/local_realm/world.json")
    parser.add_argument("--output", type=Path, default=PROJECT / "assets/local_realm/creature_talk.json")
    parser.add_argument("--report", type=Path, default=PROJECT / "tools/tests/fixtures/CREATURE_TALK_REPORT.json")
    parser.add_argument("--summon-report", type=Path, default=PROJECT / "tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json",
                        help="the SmartAI family report whose summonEntries are reachable talkers (2.38)")
    args = parser.parse_args()
    commit = json.loads(args.world.read_text())["provenance"]["commit"]
    if args.captured:
        content, report = compile_talk(args.source.read_bytes(), commit)
    else:
        tables, digest = load_pinned_sql_tables()
        summoned = set()
        if args.summon_report.exists():
            summoned = set(json.loads(args.summon_report.read_text()).get("summonEntries", []))
        content, report = compile_talk_tables(tables, commit, digest, summoned)
    atomic_json(args.output, content)
    atomic_json(args.report, report)
    print(json.dumps(report["counts"], sort_keys=True), json.dumps(report["installedByEvent"]))


if __name__ == "__main__":
    main()
