#!/usr/bin/env python3
"""4.1705 package 16's instance-system share, measured mechanically against AzerothCore 4e80596.

The completion plan weighs package 16 as 0.7 x reachable boss ports + 0.3 x instance systems. Until 4.1705
the instance-system share was a hand estimate per category (4.1634: states 98, doors 87, ...). This tool counts
each category as (what the realm carries) / (what AzerothCore has), from the generated tables and catalog
reports on one side and the pinned AzerothCore checkout (C++ instance scripts, db_world base dumps, client DBC)
on the other. The share is the plain mean of the categories.

4.1900 not applicable: an achievement criteria row or a heroic branch that cannot run even in AzerothCore at the pin is
listed under "notApplicable" with its file:line evidence and left out of its category's denominator - never dropped
silently. Every entry is re-checked on each run against the checkout; one whose check fails is counted as usual and
listed under "notApplicableRejected". Kinds:
  * unregisteredScript - a SCRIPT (11) achievement_criteria_data row whose ScriptName no AchievementCriteriaScript
                         registers: ScriptMgr::OnCriteriaCheck finds no script and answers false, so the row never passes.
  * untypedCriteria    - an Achievement_Criteria.dbc row whose type AchievementCriteriaTypes (DBCEnums.h) does not
                         define: no UpdateAchievementCriteria call can name it.
  * mismatchedUpdate   - the only update that names the criteria's asset uses another criteria type (the cited line),
                         and no other source names the asset: AchievementMgr matches criteria by type, so it never moves.
  * neverRuns          - a heroic branch whose code path no caller reaches (none listed at present).
A heroic branch the ports do not carry but whose file's port calls would otherwise cover it (the per-file count) is
listed in heroic_branch_map.json "uncarried" and lowers that file's credit cap: it can never count.

Usage: instance_systems_census.py <client dbc directory> --azerothcore <checkout> [--report tools/tests/fixtures/INSTANCE_SYSTEMS_REPORT.json]
"""
from __future__ import annotations
import argparse, json, re, struct, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows as _sql_rows  # noqa: E402
from build_updated_source_archives import PinnedWorld  # 4.1900 the AzerothCore side as the pinned database (updates applied)


def sql_rows(path, table):
    return list(_sql_rows(path, table))

INC = ROOT / 'include/game'
DOCS = ROOT / 'tools/tests/fixtures'


def inc_rows(name: str, section: str | None = None):
    """The {…} rows of a generated include (optionally only inside #ifdef section)."""
    rows, inside = [], section is None
    for line in (INC / name).read_text().splitlines():
        s = line.strip()
        if section is not None:
            if s == '#ifdef ' + section:
                inside = True
                continue
            if s.startswith('#endif'):
                inside = False
                continue
        if inside and s.startswith('{'):
            rows.append([v.strip().rstrip('uf').strip('"') for v in s.strip('{},').split(',')])
    return rows


def dbc(directory: Path, name: str):
    blob = (directory / f'{name}.dbc').read_bytes()
    magic, count, fields, size, strings = struct.unpack_from('<4s4I', blob)
    if magic != b'WDBC':
        raise ValueError(name)
    rows = [struct.unpack_from(f'<{fields}I', blob, 20 + i * size) for i in range(count)]
    table = blob[20 + count * size:]
    return rows, (lambda off: table[off:table.index(b'\0', off)].decode('utf-8', 'replace'))


def cpp_arrays(text: str, kind: str):
    """The non-terminator rows of every `kind const name[] = { {...}, ... };` array."""
    out = []
    for body in re.findall(r'\b' + kind + r'\s+const\s+\w+\s*\[\s*\w*\s*\]\s*=\s*\{(.*?)\};', text, re.S):
        for row in re.findall(r'\{([^{}]*)\}', body):
            first = row.split(',')[0].strip()
            if first not in ('0', '0u', ''):
                out.append(row)
    return out


# 4.1900 criteria / branches that cannot run in AzerothCore 4e80596 (see the module docstring); re-verified each run.
NOT_APPLICABLE_CRITERIA = {
    10074: ('unregisteredScript', 'data/sql/base/db_world/achievement_criteria_data.sql:1702', 'achievement_xt002_nerf_engineering',
            'Nerf Engineering (10): AzerothCore registers achievement_nerf_engineering (boss_xt002.cpp), not this name'),
    10075: ('unregisteredScript', 'data/sql/base/db_world/achievement_criteria_data.sql:1704', 'achievement_xt002_nerf_engineering',
            'Nerf Engineering (25): as 10074'),
    10077: ('unregisteredScript', 'data/sql/base/db_world/achievement_criteria_data.sql:1706', 'achievement_xt002_nerf_gravity_bombs',
            'Nerf Gravity Bombs (10): AzerothCore registers achievement_nerf_gravity_bombs, not this name'),
    10079: ('unregisteredScript', 'data/sql/base/db_world/achievement_criteria_data.sql:1708', 'achievement_xt002_nerf_gravity_bombs',
            'Nerf Gravity Bombs (25): as 10077'),
    5619: ('untypedCriteria', 'src/server/shared/DataStores/DBCEnums.h:183', 73,
           "Mal'Ganis defeated (Culling of Stratholme): criteria type 73, between FISH_IN_GAMEOBJECT 72 and ON_LOGIN 74"),
    5620: ('untypedCriteria', 'src/server/shared/DataStores/DBCEnums.h:183', 73,
           "Mal'Ganis defeated (Heroic Culling of Stratholme): as 5619"),
    10394: ('mismatchedUpdate', 'src/server/scripts/Northrend/Ulduar/Ulduar/boss_freya.cpp:467', ('SPELL_DEFORESTATION_CREDIT', 65015, 29),
            'Deforestation (25): boss_freya updates BE_SPELL_TARGET (28) with 65015; the criteria is CAST_SPELL (29) and nothing casts 65015'),
    10396: ('mismatchedUpdate', 'src/server/scripts/Northrend/Ulduar/Ulduar/boss_freya.cpp:467', ('SPELL_DEFORESTATION_CREDIT', 65015, 29),
            'Deforestation (10): as 10394'),
}
NOT_APPLICABLE_BRANCHES: dict = {}
# P16 placed instance chests no character can use in AzerothCore 4e80596: gameobject_template_addon GO_FLAG_INTERACT_COND,
# which only GameObject::ActivateToQuest lifts (GO_DYNFLAG_LO_ACTIVATE, GameObject.cpp:2804) - for a chest only with its
# questId (data8) incomplete, quest loot for the player (GameObject.cpp:1332) or a quest objective naming the object
# (Player::HasQuestForGO) - none of which this chest has. The loot is the copy a script summons with its flags cleared
# (the cited line). kind 'interactCondUnreachable'; each spawn is re-checked on every run and only left out of the instanceChests
# denominator while patch_instance_catalog refuses it (instanceChestsRefusedSpawns).
NOT_APPLICABLE_CHESTS = {
    65564: (190586, 'src/server/scripts/Northrend/Ulduar/HallsOfStone/brann_bronzebeard.cpp:742',
            'Tribunal Chest (Halls of Stone): the event end summons its own 190586 at the spawn\'s place and ReplaceAllGameObjectFlags(0)'),
    151790: (193996, 'src/server/scripts/Northrend/Ulduar/HallsOfStone/brann_bronzebeard.cpp:742',
             'Tribunal Chest (heroic Halls of Stone): as 65564, the IsHeroic() pick 193996'),
}
GO_FLAG_INTERACT_COND = 0x4
# P16 instance game objects that do nothing in AzerothCore 4e80596 (kind 'lootlessUnopenable'): a GAMEOBJECT_TYPE_CHEST without
# any loot (Player::SendLoot fills nothing, Player.cpp:8035 `if (lootid)`), linked trap, event, AI or script name, which no
# SmartAI row owns or targets and no script source names - and whose Lock.dbc entry asks only a key skill no character
# reaches (the cited Spell::CanOpenLock line fails SPELL_FAILED_LOW_CASTLEVEL below it). Each spawn is re-checked on every run
# and left out of the instanceObjects denominator only while patch_instance_catalog refuses it (instanceObjectsRefusedSpawns).
NOT_APPLICABLE_OBJECTS = {
    15066: (184304, 'src/server/game/Spells/Spell.cpp:8528',
            'Locked Chest (Old Hillsbrad Foothills): lock 1620 asks lockpicking 5000, and it holds nothing'),
}
UNREACHABLE_SKILL = 1000  # far above any skill value (450 plus every bonus) a character can have
# P16 instance_encounters kill-credit rows no kill can credit in AzerothCore 4e80596 (kind 'unkillableCredit'): a kill encounter
# is credited only by KillRewarder::Reward of a player's kill (KillRewarder.cpp:310-313, Map::UpdateEncounterState
# ENCOUNTER_CREDIT_KILL_CREATURE) or by a script naming the creature in UpdateEncounterState; this creature is
# UNIT_FLAG_NOT_SELECTABLE (no spawn override), which Unit::_IsValidAttackTarget refuses to every attack (the cited line), it has
# no AI or script name, no script source names its entry, and no SmartAI row owns or targets it. Each row is re-checked on every
# run and left out of the encounterCredit denominator only while every check holds.
NOT_APPLICABLE_ENCOUNTERS = {
    660: (22520, 'src/server/game/Entities/Unit/Unit.cpp:10775',
          'Chess Event (Karazhan): the credit names Chess Piece: Status Bar, an unselectable trigger nothing kills'),
}
UNIT_FLAG_NOT_SELECTABLE = 0x02000000


def verify_not_applicable_encounters(ac: Path, base, scripts):
    ok, rejected = {}, {}
    if not NOT_APPLICABLE_ENCOUNTERS:
        return ok, rejected
    rows = {r['entry']: r for r in sql_rows(base / 'instance_encounters.sql', 'instance_encounters')}
    templates = {r['entry']: r for r in sql_rows(base / 'creature_template.sql', 'creature_template')}
    spawns = list(sql_rows(base / 'creature.sql', 'creature'))
    smart = list(sql_rows(base / 'smart_scripts.sql', 'smart_scripts'))
    sources = [strip_cpp_comments(t) for t in scripts]
    for encounter, (entry, cite, note) in NOT_APPLICABLE_ENCOUNTERS.items():
        path, line = cite.rsplit(':', 1)
        cited = (ac / path).read_text(errors='replace').splitlines()[int(line) - 1]
        r, t = rows.get(encounter), templates.get(entry)
        own = [g for g in spawns if entry in (g['id1'], g['id2'], g['id3'])]
        guids = {g['guid'] for g in own}
        if not r or r['credittype'] != 0 or r['creditentry'] != entry or not t:
            rejected[encounter] = 'the row is no kill credit of this creature'
            continue
        if not t['unit_flags'] & UNIT_FLAG_NOT_SELECTABLE or any(g['unit_flags'] for g in own) or t['scriptname'] or t['ainame']:
            rejected[encounter] = 'the creature is selectable, has a spawn flag override, or an AI'
            continue
        if 'UNIT_FLAG_NOT_SELECTABLE' not in cited:
            rejected[encounter] = 'the cited line does not refuse an unselectable target'
            continue
        if any(re.search(r'\b%d\b' % entry, src) for src in sources):
            rejected[encounter] = 'a script source names the entry'
            continue
        owners = {entry} | {-g for g in guids}
        if any((x['source_type'] == 0 and x['entryorguid'] in owners) or
               (x['target_type'] in (9, 11, 19) and x['target_param1'] == entry) or (x['target_type'] == 10 and x['target_param1'] in guids)
               for x in smart):
            rejected[encounter] = 'a SmartAI row owns or targets the creature'
            continue
        ok[encounter] = {'kind': 'unkillableCredit', 'entry': entry, 'citation': 'AzerothCore 4e80596 ' + cite, 'note': note}
    return ok, rejected


def verify_not_applicable_chests(ac: Path, base, refused_spawns):
    ok, rejected = {}, {}
    refused = {(g, e) for g, e in refused_spawns}
    if not NOT_APPLICABLE_CHESTS:
        return ok, rejected
    spawns = {r['guid']: r for r in sql_rows(base / 'gameobject.sql', 'gameobject')}
    templates = {r['entry']: r for r in sql_rows(base / 'gameobject_template.sql', 'gameobject_template')}
    addons = {r['entry']: r for r in sql_rows(base / 'gameobject_template_addon.sql', 'gameobject_template_addon')}
    loot = {}
    for r in sql_rows(base / 'gameobject_loot_template.sql', 'gameobject_loot_template'):
        loot.setdefault(r['entry'], []).append(r)
    quest_gos = {-r['requirednpcorgo%d' % i] for r in sql_rows(base / 'quest_template.sql', 'quest_template') for i in (1, 2, 3, 4)
                 if r['requirednpcorgo%d' % i] < 0}
    for guid, (entry, cite, note) in NOT_APPLICABLE_CHESTS.items():
        path, line = cite.rsplit(':', 1)
        lines = (ac / path).read_text(errors='replace').splitlines()
        near = '\n'.join(lines[int(line) - 2:int(line) + 6])
        t, g = templates.get(entry), spawns.get(guid)
        if not g or g['id'] != entry or not t or t['type'] != 3:
            rejected[guid] = 'the spawn is not a chest of this entry'; continue
        if not addons.get(entry, {}).get('flags', 0) & GO_FLAG_INTERACT_COND or t['data8'] or entry in quest_gos:
            rejected[guid] = 'the chest has no INTERACT_COND, or a quest that activates it'; continue
        if any(r['questrequired'] for r in loot.get(t['data1'], ())) or any(r['reference'] for r in loot.get(t['data1'], ())):
            rejected[guid] = 'the chest has quest (or referenced) loot'; continue
        if 'SummonGameObject' not in near or 'ReplaceAllGameObjectFlags' not in near:
            rejected[guid] = 'the cited line does not summon the cleared copy'; continue
        if (guid, entry) not in refused:
            continue  # carried after all: counted as usual
        ok[guid] = {'kind': 'interactCondUnreachable', 'entry': entry, 'citation': 'AzerothCore 4e80596 ' + cite, 'note': note}
    return ok, rejected


def verify_not_applicable_objects(ac: Path, base, dbc_dir: Path, refused_spawns, scripts):
    ok, rejected = {}, {}
    refused = {(r[0], r[1]) for r in refused_spawns}
    if not NOT_APPLICABLE_OBJECTS:
        return ok, rejected
    spawns = {r['guid']: r for r in sql_rows(base / 'gameobject.sql', 'gameobject')}
    templates = {r['entry']: r for r in sql_rows(base / 'gameobject_template.sql', 'gameobject_template')}
    loot = {r['entry'] for r in sql_rows(base / 'gameobject_loot_template.sql', 'gameobject_loot_template')}
    smart = list(sql_rows(base / 'smart_scripts.sql', 'smart_scripts'))
    locks = {r[0]: r for r in dbc(dbc_dir, 'Lock')[0]}
    sources = [strip_cpp_comments(t) for t in scripts]
    for guid, (entry, cite, note) in NOT_APPLICABLE_OBJECTS.items():
        path, line = cite.rsplit(':', 1)
        cited = (ac / path).read_text(errors='replace').splitlines()[int(line) - 1]
        t, g = templates.get(entry), spawns.get(guid)
        if not g or g['id'] != entry or not t or t['type'] != 3:
            rejected[guid] = 'the spawn is not a chest of this entry'; continue
        if (t['data1'] and t['data1'] in loot) or t['data6'] or t['data7'] or t['ainame'] or t['scriptname'] or g['scriptname']:
            rejected[guid] = 'the chest has loot, an event, a linked trap or an AI'; continue
        lock = locks.get(t['data0'])
        cases = [(lock[1 + j], lock[9 + j], lock[17 + j]) for j in range(8) if lock[1 + j]] if lock else []
        if not cases or any(kind != 2 or skill < UNREACHABLE_SKILL for kind, _, skill in cases):
            rejected[guid] = 'the lock opens without an unreachable key skill'; continue
        if 'skillValue < reqSkillValue' not in cited:
            rejected[guid] = 'the cited line does not refuse a lower skill'; continue
        if any(re.search(r'\b%d\b' % entry, src) for src in sources):
            rejected[guid] = 'a script source names the entry'; continue
        if any((x['source_type'] == 1 and x['entryorguid'] in (entry, -guid)) or
               (x['target_type'] in (14, 15, 20) and x['target_param1'] in (guid, entry)) for x in smart):
            rejected[guid] = 'a SmartAI row owns or targets the object'; continue
        if (guid, entry) not in refused:
            continue  # carried after all: counted as usual
        ok[guid] = {'kind': 'lootlessUnopenable', 'entry': entry, 'citation': 'AzerothCore 4e80596 ' + cite, 'note': note}
    return ok, rejected


def verify_not_applicable(ac: Path, criteria_types: dict):
    ok, rejected = {}, {}
    registered = None
    for cid, (kind, cite, token, note) in NOT_APPLICABLE_CRITERIA.items():
        path, line = cite.rsplit(':', 1)
        try:
            lines = (ac / path).read_text(errors='replace').splitlines()
        except OSError:
            rejected[cid] = 'cited file missing'; continue
        cited = lines[int(line) - 1] if int(line) <= len(lines) else ''
        if kind == 'unregisteredScript':
            if f'({cid},11,' not in cited.replace(' ', '') or f"'{token}'" not in cited:
                rejected[cid] = 'cited line is not the criteria\'s SCRIPT row'; continue
            if registered is None:
                registered = set()
                for f in (ac / 'src/server/scripts').rglob('*.cpp'):
                    registered |= set(re.findall(r'AchievementCriteriaScript\s*\(\s*"(\w+)"', f.read_text(errors='replace')))
                    registered |= set(re.findall(r'\bnew\s+\w+\s*\(\s*"(achievement_\w+)"', f.read_text(errors='replace')))
            if token in registered:
                rejected[cid] = f'{token} is registered'; continue
        elif kind == 'mismatchedUpdate':
            name, spell, ctype = token
            if criteria_types.get(cid) != ctype or name not in cited or 'ACHIEVEMENT_CRITERIA_TYPE_BE_SPELL_TARGET,' not in cited.replace(' ', ''):
                rejected[cid] = 'cited line is not the other-type update, or the criteria type changed'; continue
            others = []
            for f in (ac / 'src/server').rglob('*.cpp'):
                text = f.read_text(errors='replace')
                if name not in text and str(spell) not in text:
                    continue
                for i, code in enumerate(text.splitlines(), 1):
                    code = code.split('//', 1)[0]
                    if (re.search(r'\b' + name + r'\b', code) or re.search(r'\b' + str(spell) + r'\b', code)) and \
                            f'{f.relative_to(ac)}:{i}' != path + ':' + line and not re.search(name + r'\s*=\s*' + str(spell), code):
                        others.append(f'{f.relative_to(ac)}:{i}')
            if others:
                rejected[cid] = 'the asset is also named at ' + ', '.join(others[:3]); continue
        else:
            enum = re.search(r'enum AchievementCriteriaTypes\s*\{(.*?)\};', '\n'.join(lines), re.S)
            if criteria_types.get(cid) != token or not enum or re.search(r'=\s*' + str(token) + r'\s*,', enum.group(1)):
                rejected[cid] = f'type {token} is defined or the criteria has another type'; continue
            if not re.search(r'=\s*' + str(token - 1) + r'\s*,', cited):
                rejected[cid] = 'cited line is not the type before the gap'; continue
        ok[cid] = {'kind': kind, 'citation': 'AzerothCore 4e80596 ' + cite, 'note': note}
    return ok, rejected


# P16 instance scripts whose saved data AzerothCore 4e80596 never writes, re-checked each run: {script: (the stored index's
# name, the one file allowed to name it besides the header, note)}.
NOT_APPLICABLE_SAVING = {
    'instance_magisters_terrace': ('DATA_KAEL_INTRO', 'EasternKingdoms/MagistersTerrace/boss_felblood_kaelthas.cpp',
                                   'its one persistent index (SetPersistentDataCount(MAX_PERSISTENT_DATA 1)) is stored only by '
                                   'boss_felblood_kaelthas::DoAction(DATA_KAEL_INTRO), which no script names'),
}


def verify_not_applicable_saving(ac: Path):
    ok = {}
    for script, (token, owner, note) in NOT_APPLICABLE_SAVING.items():
        users = [f.relative_to(ac / 'src/server/scripts').as_posix() for f in (ac / 'src/server/scripts').rglob('*.cpp')
                 if re.search(r'\b' + token + r'\b', strip_cpp_comments(f.read_text(errors='replace')))]
        text = strip_cpp_comments((ac / 'src/server/scripts' / owner).read_text(errors='replace'))
        sends = re.findall(r'DoAction\s*\(\s*' + token + r'\s*\)', text)
        if users == [owner] and not sends:
            ok[script] = note
    return ok


def strip_cpp_comments(text: str) -> str:
    return re.sub(r'//[^\n]*', '', re.sub(r'/\*.*?\*/', '', text, flags=re.S))


def ratio(have: int, total: int) -> float:
    return 1.0 if total <= 0 else min(1.0, have / total)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('dbc', type=Path)
    p.add_argument('--azerothcore', type=Path, required=True)
    p.add_argument('--report', type=Path, default=DOCS / 'INSTANCE_SYSTEMS_REPORT.json')
    a = p.parse_args()
    ac = a.azerothcore
    base = PinnedWorld(ac, prefetch=['linked_respawn', 'creature_template', 'dungeon_access_requirements', 'dungeon_access_template', 'gameobject_template', 'instance_encounters', 'instance_template', 'smart_scripts', 'spell_target_position',
                                     'gameobject', 'gameobject_template_addon', 'gameobject_loot_template', 'quest_template', 'creature'])  # P16 the not-applicable chests' check  # 4.1900 was the base dumps
    scripts = [f.read_text(errors='replace') for f in (ac / 'src/server/scripts').rglob('*.cpp')]
    cat = json.loads((DOCS / 'INSTANCE_CATALOG_REPORT.json').read_text())
    # Dungeons and raids only (Map.dbc InstanceType 1 party, 2 raid): battlegrounds and arenas are package 18's.
    maps, _ = dbc(a.dbc, 'Map')
    dungeon_maps = {r[0] for r in maps if r[2] in (1, 2)}
    instance_maps = {r['map'] for r in sql_rows(base / 'instance_template.sql', 'instance_template')} & dungeon_maps
    c = {}

    # 1. Encounter states: InstanceScript::SetBossNumber calls vs the maps whose boss states the realm keeps.
    ac_states = sum(len(re.findall(r'\bSetBossNumber\s*\(\s*\w+\s*\)', t)) for t in scripts if 'InstanceMapScript' in t)
    c['encounterStates'] = (len(inc_rows('local_instance_boss_counts_generated.inc')), ac_states)
    # 2. Doors: LoadDoorData rows vs the door rules the realm runs.
    # P16 a row an array lists twice is one rule: InstanceScript::LoadDoorData (InstanceScript.cpp:191) inserts a second identical
    # DoorInfo, which UpdateDoorState ANDs to the same answer and AddDoor puts into the same std::set - instance_icecrown_citadel's
    # {GO_ICE_WALL, DATA_SINDRAGOSA, DOOR_TYPE_ROOM} at :121 and :122 (patch_instance_scripts keeps it once as well).
    ac_doors = sum(len({re.sub(r'\s+', '', row) for row in cpp_arrays(t, 'DoorData')}) for t in scripts)
    c['doors'] = (len(inc_rows('local_instance_doors_generated.inc')), ac_doors)
    # 3. Instance storage: the creature ObjectData rows of LoadObjectData(creatureData, gameObjectData) - the ones
    # SMART_TARGET_INSTANCE_STORAGE reads; the object arrays only serve C++ GetGameObject, which the ports replace.
    ac_storage = 0
    for t in scripts:
        arrays = {n: b for n, b in re.findall(r'\bObjectData\s+const\s+(\w+)\s*\[\s*\w*\s*\]\s*=\s*\{(.*?)\};', t, re.S)}
        for creature_array in re.findall(r'LoadObjectData\s*\(\s*(\w+)\s*,', t):
            body = arrays.get(creature_array, '')
            ac_storage += sum(1 for row in re.findall(r'\{([^{}]*)\}', body) if row.split(',')[0].strip() not in ('0', '0u', ''))
    c['instanceStorage'] = (len(inc_rows('local_instance_storage_generated.inc')), ac_storage)
    na_encounters, na_encounters_rejected = verify_not_applicable_encounters(ac, base, scripts)  # P16
    c['encounterCredit'] = (sum(cat['killEncountersWithCatalogCreatureByDifficulty'].values()) + cat['spellCreditEncounters'],
                            len(sql_rows(base / 'instance_encounters.sql', 'instance_encounters')) - len(na_encounters))
    # 5. Difficulty: MapDifficulty rows above normal, creature difficulty_entry pairs, difficulty spawn masks.
    md, _ = dbc(a.dbc, 'MapDifficulty')
    ac_hmaps = sum(1 for r in md if r[2] >= 1 and r[1] in instance_maps)
    templates = sql_rows(base / 'creature_template.sql', 'creature_template')
    by_entry = {t['entry'] for t in templates}
    ac_pairs = sum(1 for t in templates for d in (1, 2, 3) if t['difficulty_entry_%d' % d] in by_entry)
    c['difficultyMaps'] = (len(inc_rows('local_heroic_maps_generated.inc')), ac_hmaps)
    c['difficultyCreatures'] = (len(inc_rows('local_heroic_creatures_generated.inc')), ac_pairs)
    # 6. Access: dungeon_access_template / _requirements of every difficulty.
    c['accessTemplates'] = (len(inc_rows('local_instance_access_generated.inc')) + len(inc_rows('local_heroic_maps_generated.inc')),
                            len(sql_rows(base / 'dungeon_access_template.sql', 'dungeon_access_template')))
    c['accessRequirements'] = (len(inc_rows('local_instance_access_requirements_generated.inc')) + len(inc_rows('local_heroic_access_generated.inc')),
                               len(sql_rows(base / 'dungeon_access_requirements.sql', 'dungeon_access_requirements')))
    # 7. Resets: MapDifficulty rows with a reset period vs the realm's (difficulty 0 map rules, higher modes' reset days).
    ac_resets = sum(1 for r in md if r[1] in instance_maps and r[20] > 0)
    ours_resets = sum(1 for r in inc_rows('local_instance_map_rules_generated.inc') if int(r[1]) > 0) + \
        sum(1 for r in inc_rows('local_heroic_maps_generated.inc') if int(r[2]) > 0)
    c['resets'] = (ours_resets, ac_resets)
    # 8. Loot: boss loot tables and instance chests the catalog places.
    # P16 a credited boss without a creature_template.lootid (patch_instance_catalog's bossLootNone: Unit::Kill fills no loot,
    # Unit.cpp:14069 `if (uint32 lootid = ...)`) has no table to carry - its encounter's chest holds the loot. Re-checked here.
    loot_none_cited = 'GetCreatureTemplate()->lootid' in (ac / 'src/server/game/Entities/Unit/Unit.cpp').read_text(errors='replace').splitlines()[14068]
    loot_none = cat.get('bossLootNone', 0) if loot_none_cited else 0
    c['bossLoot'] = (cat['bossLootTables'], cat['bossLootTables'] + cat.get('bossLootRefused', 0) +
                     max(0, cat['bosses'] - cat['bossLootTables'] - cat.get('bossLootRefused', 0) - loot_none))
    na_chests, na_chests_rejected = verify_not_applicable_chests(ac, base, cat.get('instanceChestsRefusedSpawns', ()))
    c['instanceChests'] = (cat['instanceChests'], cat['instanceChests'] + cat['instanceChestsRefused'] - len(na_chests))
    # P16 a CHEST without any loot (lootId 0 or no gameobject_loot_template rows) is no loot chest in AzerothCore 4e80596
    # (src/server/game/Entities/Player/Player.cpp:8035 `if (lootid)`, src/server/game/Loot/LootMgr.cpp:550 FillLoot without a
    # template): patch_instance_catalog counts it among the instance objects it does not carry (instanceChestsLootless), so it
    # stays in the instanceObjects denominator. Both lines are re-checked here.
    lootless_cited = 'if (lootid)' in (ac / 'src/server/game/Entities/Player/Player.cpp').read_text(errors='replace').splitlines()[8034] and \
        'if (!tab)' in (ac / 'src/server/game/Loot/LootMgr.cpp').read_text(errors='replace').splitlines()[549]
    if cat.get('instanceChestsLootless') and not lootless_cited:
        c['instanceChests'] = (cat['instanceChests'], cat['instanceChests'] + cat['instanceChestsRefused'] + cat['instanceChestsLootless'])
    na_objects, na_objects_rejected = verify_not_applicable_objects(ac, base, a.dbc, cat.get('instanceObjectsRefusedSpawns', ()), scripts)  # P16
    c['instanceObjects'] = (cat['instanceObjects'], cat['instanceObjects'] + cat['instanceObjectsRefused'] - len(na_objects))
    # 9. Instance teleporters a player uses: TELEPORT_UNITS (5) spells to a spell_target_position on an instance map
    # that a gameobject casts (goober data10, spellcaster data0, a gameobject SmartAI cast), a gossip option casts
    # (SMART_EVENT_GOSSIP_SELECT 62) or a C++ teleporter script (a *teleport* source file) names.
    spells, _ = dbc(a.dbc, 'Spell')
    teleports = {r[0] for r in spells if 5 in (r[71], r[72], r[73])}
    used = set()
    for g in sql_rows(base / 'gameobject_template.sql', 'gameobject_template'):
        if g['type'] == 10 and g['data10']:
            used.add(g['data10'])
        if g['type'] == 22 and g['data0']:
            used.add(g['data0'])
    for s in sql_rows(base / 'smart_scripts.sql', 'smart_scripts'):
        if s['action_type'] in (11, 85, 134) and (s['source_type'] == 1 or s['event_type'] == 62):
            used.add(s['action_param1'])
    for f in (ac / 'src/server/scripts').rglob('*teleport*.cpp'):
        used |= {int(v) for v in re.findall(r'=\s*(\d{4,6})\b', f.read_text(errors='replace'))}
    for f in (ac / 'src/server/scripts').rglob('*.h'):  # the teleporter scripts' spell enums (icecrown_citadel.h)
        used |= {int(v) for v in re.findall(r'\b\w*TELEPORT\w*\s*=\s*(\d{4,6})\b', f.read_text(errors='replace'))}
    ac_tele = {r['id'] for r in sql_rows(base / 'spell_target_position.sql', 'spell_target_position')
               if r['mapid'] in instance_maps and r['id'] in teleports and r['id'] in used}
    ours_tele = {int(r[0]) for r in inc_rows('local_instance_teleporters.inc') if r[0].isdigit()}
    ours_tele |= {int(r[1]) for r in inc_rows('local_instance_teleports_generated.inc', 'LOCAL_INSTANCE_GO_TELEPORTS')}
    ours_tele |= {int(r[4]) for r in inc_rows('local_instance_teleports_generated.inc', 'LOCAL_INSTANCE_GOSSIP_TELEPORTS')}
    # P16 the cross-map instance entries (LocalGameplay::enterInstanceAt)
    ours_tele |= {int(r[1]) for r in inc_rows('local_instance_teleports_generated.inc', 'LOCAL_INSTANCE_GO_ENTRIES')}
    ours_tele |= {int(r[4]) for r in inc_rows('local_instance_teleports_generated.inc', 'LOCAL_INSTANCE_GOSSIP_ENTRIES')}
    # P16 and an item-placed SPELLCASTER's teleport (Atiesh's Portal to Karazhan 181146 -> 28147: an instance entry)
    ours_tele |= {int(r[1]) for r in inc_rows('local_item_spellcaster_objects_generated.inc')}
    c['teleporters'] = (len(ac_tele & ours_tele), len(ac_tele))
    report_missing_teleports = sorted(ac_tele - ours_tele)
    # 10. Achievements of instance maps: criteria the realm counts (followed) vs all of them.
    achievements = {int(r[0]): int(r[2]) for r in inc_rows('local_achievements_generated.inc', 'LOCAL_ACHIEVEMENTS')}
    crit = [r for r in inc_rows('local_achievements_generated.inc', 'LOCAL_ACHIEVEMENT_CRITERIA') if achievements.get(int(r[1]), -1) in instance_maps]
    crit_rows, _ = dbc(a.dbc, 'Achievement_Criteria')
    na_criteria, na_rejected = verify_not_applicable(ac, {r[0]: r[2] for r in crit_rows})
    counted_crit = [r for r in crit if int(r[0]) not in na_criteria]
    c['instanceAchievementCriteria'] = (sum(1 for r in counted_crit if r[8] == '1'), len(counted_crit))
    na_criteria = {cid: v for cid, v in na_criteria.items() if any(int(r[0]) == cid for r in crit)}

    # 11. Heroic / 25-player branches of the ported scripts: AzerothCore's IsHeroic / Is25ManRaid / GetDifficulty /
    # GetSpawnMode calls and DUNGEON_MODE / RAID_MODE picks of anything but spells (a spell pick is SpellDifficulty's, which
    # the runtime applies to every creature cast) in the source files of the ported creatures, against the ports' own
    # isHeroic / is25ManRaid / spawnMode / dungeonMode / raidMode calls (comments stripped on both sides).
    # 4.1900 counted per AzerothCore file: a port call is credited to the file its `// port <entry> <script> <file>`
    # header names (calls outside a port block credit nothing), at most the file's own branch count. A branch the ports
    # carry without such a call - a separate struct for the heroic path, a helper in another file, a mode-specific
    # entry - is credited only through heroic_branch_map.json: one reviewed entry per AzerothCore branch (file:line, which
    # must hold a branch) with the port location (a file and an anchor text that must occur in it). The report lists the
    # entries and the per-file gaps. A port call marked `[spell-difficulty value]` (a carried spell's SpellDifficulty
    # amounts, which AzerothCore picks through the spell and the count above leaves out) credits nothing.
    ports = json.loads((HERE / 'creature_ports.json').read_text())['ports']
    branch = re.compile(r'\b(IsHeroic|Is25ManRaid|GetDifficulty|GetSpawnMode)\s*\(')
    mode = re.compile(r'\b(DUNGEON_MODE|RAID_MODE)\s*(?:<[^>]*>)?\s*\(([^;]*?)\)')
    ours = re.compile(r'\b(isHeroic|is25ManRaid|spawnMode|dungeonMode|raidMode)\s*(?:<[^>]*>)?\s*\(')
    ac_lines = {}  # file -> the line numbers holding a branch (one entry per branch)
    for source in sorted({p['source'] for p in ports if p.get('source')}):
        f = ac / 'src/server/scripts' / source
        if not f.exists():
            continue
        lines = []
        for no, line in enumerate(f.read_text(errors='replace').splitlines(), 1):
            code = re.sub(r'//.*', '', line)
            lines += [no] * (len(branch.findall(code)) + sum(1 for _, args in mode.findall(code) if 'SPELL_' not in args))
        if lines:
            ac_lines[source] = lines
    attributed = {}
    for f in sorted(INC.glob('local_*port*.inc')):
        cur = None
        for line in f.read_text(errors='replace').splitlines():
            m = re.match(r'// port \S+(?: / \S+)* \w+ (\S+\.cpp)', line)
            if m:
                cur = m.group(1)
                continue
            n = len(ours.findall(re.sub(r'//.*', '', line)))
            if n and cur and '[spell-difficulty value]' not in line:
                attributed[cur] = attributed.get(cur, 0) + n
    branch_map = json.loads((HERE / 'heroic_branch_map.json').read_text())
    mapping = branch_map['entries']
    # 4.1900 reviewed branches the ports do not carry: they lower their file's cap, so the per-file count cannot cover them.
    uncarried = {}
    for e in branch_map.get('uncarried', []):
        source, _, no = e['azerothcore'].rpartition(':')
        if int(no) not in ac_lines.get(source, []):
            raise SystemExit(f"heroic_branch_map.json: uncarried {e['azerothcore']} holds no counted branch")
        if any(m['azerothcore'] == e['azerothcore'] for m in mapping):
            raise SystemExit(f"heroic_branch_map.json: {e['azerothcore']} is both mapped and uncarried")
        uncarried[source] = uncarried.get(source, 0) + 1
    mapped = {}
    for e in mapping:
        source, _, no = e['azerothcore'].rpartition(':')
        if int(no) not in ac_lines.get(source, []):
            raise SystemExit(f"heroic_branch_map.json: {e['azerothcore']} holds no counted branch")
        if e['anchor'] not in (ROOT / e['port']).read_text(errors='replace'):
            raise SystemExit(f"heroic_branch_map.json: anchor of {e['azerothcore']} not in {e['port']}")
        mapped[source] = mapped.get(source, 0) + 1
    ac_branches = our_branches = 0
    gaps = {}
    for source, lines in ac_lines.items():
        total = len(lines)
        m = min(mapped.get(source, 0), total)
        credited = m + min(max(0, total - m - uncarried.get(source, 0)), attributed.get(source, 0))
        ac_branches += total
        our_branches += credited
        if credited < total:
            gaps[source] = total - credited
    c['heroicBranches'] = (our_branches, ac_branches)
    heroic_detail = {'mapped': mapping, 'uncarried': branch_map.get('uncarried', []), 'gaps': dict(sorted(gaps.items(), key=lambda kv: (-kv[1], kv[0])))}

    # 12. P16 boss boundaries: the BossBoundaryData rows a script loads (LoadBossBoundaries; BossAI's SetBoundary, CheckInRoom every
    # 2.5 s - EVADE_REASON_BOUNDARY) vs the realm's boundary table (patch_instance_scripts.py), which LocalBossAI and the ports
    # calling SetBoundary check.
    ac_bounds = 0
    for t in scripts:
        loaded = set(re.findall(r'LoadBossBoundaries\s*\(\s*(\w+)\s*\)', t))
        for name, body in re.findall(r'BossBoundaryData\s+const\s+(\w+)\s*=\s*\{(.*?)\n\};', t, re.S):
            if name in loaded:
                ac_bounds += len(re.findall(r'\{\s*\w+\s*,\s*new\s+\w+Boundary\s*\(', strip_cpp_comments(body)))
    c['bossBoundaries'] = (len(inc_rows('local_instance_boundaries_generated.inc')), ac_bounds)
    # 13. P16 linked_respawn (Map::GetLinkedRespawnTime): the pinned rows of every link type vs the realm's (creature to creature
    # and creature to gameobject; generate_linked_respawn.py).
    ac_links = sql_rows(base / 'linked_respawn.sql', 'linked_respawn')
    ours_links = {(int(r[0]), int(r[1]), int(r[2])) for r in inc_rows('local_linked_respawn_generated.inc')}
    c['linkedRespawn'] = (sum(1 for r in ac_links if (r['guid'], r['linkedguid'], r['linktype']) in ours_links), len(ac_links))
    # 14. P16 minion data: the MinionData rows a script loads (LoadMinionData; AddMinion / UpdateMinionState) vs the realm's.
    ac_minions = 0
    for t in scripts:
        loaded = set(re.findall(r'LoadMinionData\s*\(\s*(\w+)\s*\)', t))
        for name, body in re.findall(r'MinionData\s+const\s+(\w+)\s*\[\s*\w*\s*\]\s*=\s*\{(.*?)\};', t, re.S):
            if name in loaded:
                ac_minions += sum(1 for row in re.findall(r'\{([^{}]*)\}', body) if row.split(',')[0].strip() not in ('0', '0u', ''))
    c['minionData'] = (len(inc_rows('local_instance_minions_generated.inc')), ac_minions)
    # 15. P16 LFG dungeon completion: instance_encounters rows with a lastEncounterDungeon (Map::UpdateEncounterState ->
    # LFGMgr::FinishDungeon) vs the realm's final-encounter table (encounter, dungeon) with the same pair.
    finals = {(int(r[0]), int(r[1])) for r in inc_rows('local_lfg_dungeons_generated.inc', 'LOCAL_LFG_FINAL_ENCOUNTER_ROWS')}
    ac_finals = [(r['entry'], r['lastencounterdungeon']) for r in sql_rows(base / 'instance_encounters.sql', 'instance_encounters')
                 if r['lastencounterdungeon']]
    c['lfgDungeonCompletion'] = (sum(1 for f in ac_finals if f in finals), len(ac_finals))
    # 16. P16 instance data persistence: the instance scripts that save script data beyond the boss states (a GetSaveData or
    # WriteSaveDataMore override, or SetPersistentDataCount) vs those whose map the realm saves a data type of
    # (local_instance_data_generated.inc's persisted column; patch_instance_scripts PORTED_STATE and instance_data_types).
    template_maps = {r['script']: r['map'] for r in sql_rows(base / 'instance_template.sql', 'instance_template')}
    persisted_maps = {int(r[0]) for r in inc_rows('local_instance_data_generated.inc') if r[2] == '1'}
    # the hand-carried saved types of localInstanceDataType (the Sunken Temple's statue phase, the Mechanar's bridge-mob count)
    persisted_maps |= {int(m) for m, flag in re.findall(r'LocalInstanceDataType\s+\w+\s*\{\s*(\d+)u\s*,\s*\d+u\s*,\s*(\d)u',
                                                       (INC / 'local_instance_content.hpp').read_text()) if flag == '1'}
    na_saving = verify_not_applicable_saving(ac)
    ac_saving, ours_saving, unsaved = 0, 0, []
    for t in scripts:
        m = re.search(r'InstanceMapScript\s*\(\s*"(\w+)"', t)
        code = strip_cpp_comments(t)
        if not m or template_maps.get(m.group(1)) not in instance_maps:
            continue
        if re.search(r'\bGetSaveData\s*\(\s*\)\s*override|\bWriteSaveDataMore\s*\(|\bSetPersistentDataCount\s*\(', code):
            if m.group(1) in na_saving:
                continue
            ac_saving += 1
            if template_maps[m.group(1)] in persisted_maps:
                ours_saving += 1
            else:
                unsaved.append(m.group(1))
    c['instanceDataPersistence'] = (ours_saving, ac_saving)
    # 17. P16 lockout extension (WorldSession::HandleSetSavedInstanceExtend; InstanceSaveMgr::_ResetSave keeps an extended bind):
    # the raid MapDifficulty rows with a reset period - each a save a character may extend - vs the ones the realm's
    # InstanceExtend reaches (its raid rules: the map rule's normal size and the heroic table's higher modes with a reset).
    raid_maps = {r[0] for r in maps if r[2] == 2}
    ac_ext = {(r[1], r[2]) for r in md if r[1] in instance_maps and r[1] in raid_maps and r[20] > 0}
    ours_ext = {(int(r[0]), 0) for r in inc_rows('local_instance_map_rules_generated.inc') if int(r[1]) > 0 and int(r[3]) == 1}
    ours_ext |= {(int(r[0]), int(r[1])) for r in inc_rows('local_heroic_maps_generated.inc') if int(r[2]) > 0}
    c['lockoutExtension'] = (len(ac_ext & ours_ext), len(ac_ext))

    cats = {k: {'carried': h, 'azerothcore': t, 'share': round(ratio(h, t) * 100, 1)} for k, (h, t) in c.items()}
    share = round(sum(v['share'] for v in cats.values()) / len(cats), 1)
    report = {'revision': '4e80596cdaa21fa31830522f6f2d7ed8750bfffd', 'categories': cats, 'share': share,
              'method': 'mean of carried / AzerothCore per category (instance_systems_census.py)', 'gameplayVerified': 0,
              'heroicBranchDetail': heroic_detail,
              'missingTeleports': report_missing_teleports,
              'notApplicable': {'criteria': {str(k): v for k, v in sorted(na_criteria.items())},
                                'branches': NOT_APPLICABLE_BRANCHES,
                                'chests': {str(k): v for k, v in sorted(na_chests.items())},
                                'instanceObjects': {str(k): v for k, v in sorted(na_objects.items())},
                                'encounters': {str(k): v for k, v in sorted(na_encounters.items())},
                                'instanceDataSaving': dict(sorted(na_saving.items()))},
              'notApplicableRejected': {**{str(k): v for k, v in sorted(na_rejected.items())},
                                        **{'chest %d' % k: v for k, v in sorted(na_chests_rejected.items())},
                                        **{'object %d' % k: v for k, v in sorted(na_objects_rejected.items())},
                                        **{'encounter %d' % k: v for k, v in sorted(na_encounters_rejected.items())}},
              'bossLootNone': loot_none, 'instanceDataUnsaved': sorted(unsaved)}
    a.report.write_text(json.dumps(report, indent=1, sort_keys=True) + '\n')
    for k, v in cats.items():
        print(f"{k:28s} {v['carried']:6d} / {v['azerothcore']:6d}  {v['share']:5.1f} %")
    print('share', share)


if __name__ == '__main__':
    main()
