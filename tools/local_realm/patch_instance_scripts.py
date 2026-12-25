#!/usr/bin/env python3
"""Instance scripts for the local realm: boss states and their doors (2.98).

Reference (AzerothCore, the pinned commit of import_azerothcore.py; the C++
sources this reads are vendored in instance_script_source.tar.gz):

- InstanceScript keeps one EncounterState per boss (SetBossNumber):
  NOT_STARTED 0, IN_PROGRESS 1, FAIL 2, DONE 3, SPECIAL 4.
- BossAI(creature, bossId) drives it: _JustEngagedWith -> IN_PROGRESS,
  _JustDied -> DONE, _Reset / _EnterEvadeMode -> NOT_STARTED (unless DONE).
  A script whose override of JustDied / JustEngagedWith / Reset /
  EnterEvadeMode does not reach the BossAI base leaves that transition out.
- LoadDoorData(DoorData[]): {door entry, boss id, type}. InstanceScript::
  UpdateDoorState opens a door when every rule on it agrees: ROOM while its
  boss is not IN_PROGRESS, PASSAGE once its boss is DONE, SPAWN_HOLE while it
  is IN_PROGRESS (GameObject::SetGoState). The doors register through
  InstanceScript::OnGameObjectCreate -> AddDoor; a script overriding it
  without reaching AddDoor registers none.
- SMART_ACTION_SET_INST_DATA type 1 is InstanceScript::SetBossState;
  CONDITION_INSTANCE_INFO value3 2 (INSTANCE_INFO_BOSS_STATE) reads it.

Rules the local realm cannot satisfy are left out, never guessed: a PASSAGE
door whose boss no local rule sets DONE (a boss without a BossAI death, one a
script summons, i.e. not placed on its map, or one placed unattackable -
UNIT_FLAG_NON_ATTACKABLE / IMMUNE_TO_PC / NOT_SELECTABLE, freed only by its
C++ event) would stay shut for good, so that door keeps its spawn state and
lets characters through.

Outputs:
- include/game/local_instance_bosses_generated.inc: {map, entry, boss id,
  flags (1 engage, 2 death, 4 evade)}, sorted by (map, entry);
- include/game/local_instance_boss_counts_generated.inc: {map, count};
- include/game/local_instance_doors_generated.inc: {map, door entry, boss id,
  type (0 room, 1 passage, 2 spawn hole)}, sorted;
- 3.01 include/game/local_instance_data_generated.inc: the SetData / GetData
  types whose value GetData returns unchanged (instance_data_types), with
  whether the script saves it and turns IN_PROGRESS into NOT_STARTED on load
  (3.22 a counter; 3.26 a persistent-only type, GetPersistentData);
- 3.16 include/game/local_instance_storage_generated.inc: {map, index,
  creature entry} of the creature ObjectData a script loads
  (LoadObjectData(creatureData, ...): InstanceScript::AddObject stores the
  guid of the last created creature of the entry under the index;
  GetCreature(index) returns it - SMART_TARGET_INSTANCE_STORAGE type 1). An
  index several entries share is left out (the stored one is whichever
  spawned last), as is a script whose own OnCreatureCreate never reaches
  InstanceScript::OnCreatureCreate / AddObject (P16 an index several entries
  share keeps one row per entry);
- P16 include/game/local_instance_boundaries_generated.inc: the BossBoundaryData a script loads (LoadBossBoundaries):
  {map, boss id, shape kind, inverted, parameters} - BossAI::BossAI's SetBoundary(GetBossBoundary(bossId)), checked by
  Creature::Update every 2.5 s while engaged (CreatureAI::CheckInRoom -> EnterEvadeMode(EVADE_REASON_BOUNDARY));
- tools/tests/fixtures/INSTANCE_SCRIPT_REPORT.json.

`--refresh-archive <azerothcore checkout>` rebuilds the vendored archive
(deterministically) and prints its SHA-256 for INSTANCE_SCRIPT_SHA256.
"""
from __future__ import annotations
import argparse, hashlib, io, json, re, sys, tarfile
from collections import Counter, defaultdict
from pathlib import Path, PurePosixPath

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
from patch_instance_catalog import load  # noqa: E402
from patch_trigger_catalog import read_spawns  # noqa: E402

SCRIPT_ARCHIVE = HERE / 'instance_script_source.tar.gz'
SCRIPT_SHA256 = 'c2f171573a9c5499fd962463eb5d9ac5ab1f1c557c4ae8f1b1179163bfac801b'
SCRIPT_ROOTS = ('EasternKingdoms', 'Kalimdor', 'Outland', 'Northrend')
DOOR_TYPES = {'DOOR_TYPE_ROOM': 0, 'DOOR_TYPE_PASSAGE': 1, 'DOOR_TYPE_SPAWN_HOLE': 2}
FLAG_ENGAGE, FLAG_DEATH, FLAG_EVADE = 1, 2, 4
# 3.02 BossAI::JustSummoned: summons.Summon (DespawnAll at _Reset/_JustDied)
# and DoZoneInCombat(summon) while engaged.
FLAG_SUMMON_TRACK, FLAG_SUMMON_ZONE = 8, 16
MAX_BOSSES = 64
# npcDisposition's unattackable unit flags: NON_ATTACKABLE, IMMUNE_TO_PC, NOT_SELECTABLE.
UNATTACKABLE = 0x2 | 0x100 | 0x02000000
CREATURE_PORTS = ROOT / 'include/game/local_creature_ports.inc'


# 4.1472 the saved state of the hand-ported InstanceScript parts (include/game/local_instance_ports.inc), which the script's
# own SaveToDB / persistent data keeps but instance_data_types does not read off its code: {script: [(type, persisted,
# resetsInProgress, initial, counter, persistentOnly)]}. A persistent index is kept under a key of 1000 + index where no GetData
# type names it; a SetData type the port stores itself (only raised) is persistent-only so a plain SetData leaves it alone.
PORTED_STATE = {
    'instance_violet_hold': [(1000, 1, 0, 0, 0, 1), (1001, 1, 0, 0, 0, 1)],  # PERSISTENT_DATA_FIRST_BOSS / SECOND_BOSS
    'instance_zulaman': [(17, 1, 0, 0, 0, 1), (1000, 1, 0, 0, 0, 1)],  # DATA_CHEST_LOOTED (DATA_CHEST_COUNT), DATA_TIMED_RUN
    'instance_pit_of_saron': [(4, 1, 0, 0, 0, 1)],  # DATA_INSTANCE_PROGRESS (InstanceProgress, raised only)
    # 4.1480 instance_old_hillsbrad's WriteSaveDataMore: _encounterProgress (DATA_ESCORT_PROGRESS, raised only), _attemptsCount.
    'instance_old_hillsbrad': [(0, 1, 0, 0, 0, 1), (15, 1, 0, 0, 0, 1)],
    # 4.1478 PERSISTENT_DATA_INTRO / PERSISTENT_DATA_FROSTSWORN_GENERAL; 4.1481 PERSISTENT_DATA_LK_INTRO
    'instance_halls_of_reflection': [(1000, 1, 0, 0, 0, 1), (1001, 1, 0, 0, 0, 1), (1002, 1, 0, 0, 0, 1), (1003, 1, 0, 0, 0, 1)],  # 4.1685 PERSISTENT_DATA_BATTERED_HILT
    # 4.1483 instance_culling_of_stratholme's GetSaveData: _encounterState (DATA_ARTHAS_EVENT); P16 and _guardianTimer
    # (DATA_GUARDIANTIME_EVENT, the heroic Guardian of Time's milliseconds).
    'instance_culling_of_stratholme': [(0, 1, 0, 0, 0, 1), (1, 1, 0, 0, 0, 1)],
    # 4.1484 instance_oculus' WriteSaveDataMore: CentrifugeCount (DATA_CC_COUNT, each SetData raises it - a counter).
    'instance_oculus': [(5, 1, 0, 0, 1, 0)],
    # P16 the classic scripts' _encounters (WriteSaveDataMore), each written by its SetData and read back by the script's
    # OnGameObjectCreate (local_instance_ports.inc classicObjectCreate): instance_shadowfang_keep's TYPE_COURTYARD / TYPE_FENRUS_THE_DEVOURER / TYPE_WOLF_MASTER_NANDOS (the three doors),
    # instance_blackfathom_deeps' TYPE_GELIHAST, TYPE_FIRE1-4 and TYPE_AKU_MAI_EVENT (the shrine, the fires, Aku'mai's door),
    # instance_uldaman's DATA_IRONAYA_DOORS / DATA_STONE_KEEPERS / DATA_ARCHAEDAS (its GetData returns them: the altar's
    # spell script reads DATA_ARCHAEDAS) and instance_razorfen_downs' _gongPhase (SetData / GetData(GO_GONG 148917), which the
    # Gong's SmartAI conditions read). The if-chains of the last two are not the switch instance_data_types reads.
    'instance_shadowfang_keep': [(0, 1, 0, 0, 0, 0), (1, 1, 0, 0, 0, 0), (2, 1, 0, 0, 0, 0)],
    'instance_blackfathom_deeps': [(t, 1, 0, 0, 0, 0) for t in range(6)],
    'instance_uldaman': [(0, 1, 0, 0, 0, 0), (1, 1, 0, 0, 0, 0), (2, 1, 0, 0, 0, 0)],
    'instance_razorfen_downs': [(148917, 1, 0, 0, 0, 0)],
    # P16 instance_shattered_halls' WriteSaveDataMore: RescueTimer (milliseconds, initially 100 min), stored by the port at each
    # SaveToDB under a persistent key (local_instance_ports.inc shatteredHallsSave).
    'instance_shattered_halls': [(1000, 1, 0, 6000000, 0, 1)],
    # P16 instance_trial_of_the_champion's GetSaveData: m_auiEncounter[0..2] and InstanceProgress (the announcer's port,
    # local_boss_ports_toch.inc saveToDB / loadSaved).
    'instance_trial_of_the_champion': [(1000, 1, 0, 0, 0, 1), (1001, 1, 0, 0, 0, 1), (1002, 1, 0, 0, 0, 1), (1003, 1, 0, 0, 0, 1)],
    # P16 instance_trial_of_the_crusader's WriteSaveDataMore: InstanceProgress (Barrett Ramsey's port, local_boss_ports_toc.inc).
    'instance_trial_of_the_crusader': [(1000, 1, 0, 0, 0, 1)],
    # P16 instance_deadmines' GetSaveData / Load: _encounters TYPE_RHAHK_ZOR (Rhahk'Zor's SmartAI SET_INST_DATA 0 3) and TYPE_CANNON
    # (written by no script at the pin), IN_PROGRESS loaded as NOT_STARTED; OnGameObjectCreate reads TYPE_RHAHK_ZOR for the Factory
    # Door's loot state (local_instance_ports.inc classicObjectCreate).
    'instance_deadmines': [(0, 1, 1, 0, 0, 0), (1, 1, 1, 0, 0, 0)],
    # P16 instance_halls_of_stone's WriteSaveDataMore: Encounter[0..5] (ReadSaveDataMore keeps an IN_PROGRESS), written by
    # Krystallus' and the Maiden of Grief's SetData and read by its IsEncounterInProgress (instanceEncounterInProgress).
    'instance_halls_of_stone': [(t, 1, 0, 0, 0, 0) for t in range(6)],
    # P16 instance_vault_of_archavon's WriteSaveDataMore: m_auiEncounter[0..3] (the four watchers' SetData at reset, pull and
    # death), read by its IsEncounterInProgress (raid entry: InstanceMap::CannotEnter).
    'instance_vault_of_archavon': [(t, 1, 0, 0, 0, 0) for t in range(4)],
    # P16 instance_gnomeregan's WriteSaveDataMore: TYPE_GRUBBIS (Grubbis' SmartAI SET_INST_DATA 0 3; he comes with Blastmaster Emi
    # Shortfuse's escort), read by its OnCreatureCreate (Emi despawned: local_instance_ports.inc classicCreatureCreate).
    # Type 1 (unsaved): GetData(1) of instance_gnomeregan, which has no GetData override - InstanceScript::GetData answers 0, so
    # gossip 1080's CONDITION_INSTANCE_INFO (data 1 == 0: "Blastmaster Emi Encounter is not started") holds and Emi's option shows.
    # No script writes the type.
    'instance_gnomeregan': [(0, 1, 0, 0, 0, 0), (1, 0, 0, 0, 0, 0)],
    # P16 instance_maraudon's WriteSaveDataMore: TYPE_NOXXION (Noxxion's SmartAI SET_INST_DATA 0 3), read by its OnGameObjectCreate
    # (the Corruption Spewer opened: local_instance_ports.inc classicObjectCreate; the spewer placed by patch_instance_catalog).
    'instance_maraudon': [(0, 1, 0, 0, 0, 0)],
}


# P16 boss ids a C++ port sets DONE that no BossAI-derived script names (so boss_scripts finds no creature): {(map, boss)} -
# - 631 / 14 instance_icecrown_citadel's DATA_BLOOD_PRINCE_TRASH (the four Crimson Hall darkfallen: iccBloodPrinceTrashDeath);
# - 580 / 3 the Sunwell's DATA_FELMYST_DOORS (the Fire Barrier, local_boss_ports_swp3.inc);
# - 724 / 3, 4 the Ruby Sanctum's DATA_HALION_INTRO1 / 2 (the burning trees, local_boss_ports_p16k.inc);
# - 603 / 4 Ulduar's BOSS_ASSEMBLY (the Assembly of Iron's three, local_boss_ports_uld.inc: the Archivum doors);
# - 564 / 8 the Black Temple's DATA_AKAMA_ILLIDAN (the Illidan gate, local_boss_ports_illidan.inc);
# - 576 / 5, 6, 7 the Nexus' DATA_TELESTRA_ORB .. DATA_ORMOROK_ORB (the Containment Spheres' SmartGameObjectAI SET_INST_DATA,
#   instance_nexus SetData: NOT_STARTED then DONE - local_instance_modes.inc nexusSphereSetData);
# - 631 / 13 ICC's DATA_SINDRAGOSA_GAUNTLET (Sindragosa's Ward, npc_icc_gauntlet_controller: local_boss_ports_icc3.inc).
PORTED_BOSS_STATES = frozenset({(631, 13), (631, 14), (580, 3), (724, 3), (724, 4), (603, 4), (564, 8), (576, 5), (576, 6), (576, 7)})


def ported_creatures(path=CREATURE_PORTS):
    """4.1459 the entries makeCreatureAI gives a C++ port (its switch's cases): a ported boss sets its own state
    (BossAI::_JustDied, or the script's SetBossState) whether it spawns attackable or not - Rend Blackhand dismounting
    from Gyth, Broggok freed by the prison event."""
    if not path.exists():
        return frozenset()
    text = path.read_text()
    start = text.find('std::unique_ptr<LocalCreatureAI> makeCreatureAI(')
    if start < 0:
        return frozenset()
    end = text.find('\n}\n', start)
    return frozenset(int(x) for x in re.findall(r'\bcase (\d+)u?:', text[start:end]))


# ---------------------------------------------------------------- archive
def refresh_archive(checkout: Path):
    scripts = checkout / 'src/server/scripts'
    names = set()
    for top in SCRIPT_ROOTS:
        for path in (scripts / top).rglob('*'):
            if not path.is_file():
                continue
            rel = path.relative_to(scripts).as_posix()
            text = path.read_text(errors='replace')
            if path.suffix == '.h' or (path.suffix == '.cpp' and (path.name.startswith('instance_') or 'BossAI' in text)):
                names.add(rel)
    # 3.02: every source beside an instance script (the ScriptedAI bosses too).
    dungeon_dirs = {PurePosixPath(n).parent for n in names if PurePosixPath(n).name.startswith('instance_')}
    for top in SCRIPT_ROOTS:
        for path in (scripts / top).rglob('*.cpp'):
            rel = PurePosixPath(path.relative_to(scripts).as_posix())
            if rel.parent in dungeon_dirs:
                names.add(rel.as_posix())
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode='w', format=tarfile.USTAR_FORMAT) as tar:
        for rel in sorted(names):
            data = (scripts / rel).read_bytes()
            info = tarfile.TarInfo(rel)
            info.size, info.mtime, info.mode, info.uid, info.gid = len(data), 0, 0o644, 0, 0
            tar.addfile(info, io.BytesIO(data))
    import gzip
    out = io.BytesIO()
    with gzip.GzipFile(fileobj=out, mode='wb', mtime=0, compresslevel=9) as gz:
        gz.write(buf.getvalue())
    SCRIPT_ARCHIVE.write_bytes(out.getvalue())
    print(hashlib.sha256(out.getvalue()).hexdigest(), len(names), 'files')


def read_archive():
    data = SCRIPT_ARCHIVE.read_bytes()
    if SCRIPT_SHA256 and hashlib.sha256(data).hexdigest() != SCRIPT_SHA256:
        raise ValueError('Unexpected ' + SCRIPT_ARCHIVE.name)
    files = {}
    with tarfile.open(fileobj=io.BytesIO(data)) as tar:
        for member in tar.getmembers():
            if member.isfile():
                files[member.name] = strip_comments(tar.extractfile(member).read().decode('utf-8', 'replace'))
    return files


# ---------------------------------------------------------------- C++ text
def strip_comments(text):
    """Comments out, string and character literals kept."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if c == '/' and i + 1 < n and text[i + 1] == '/':
            j = text.find('\n', i)
            i = n if j < 0 else j
        elif c == '/' and i + 1 < n and text[i + 1] == '*':
            j = text.find('*/', i + 2)
            i = n if j < 0 else j + 2
            out.append(' ')
        elif c in '"\'':
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == '\\' else 1
            out.append(text[i:j + 1])
            i = j + 1
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def block(text, start):
    """The text between the brace at or after `start` and its match."""
    i = text.find('{', start)
    if i < 0:
        return None, -1
    depth = 0
    for j in range(i, len(text)):
        if text[j] == '{':
            depth += 1
        elif text[j] == '}':
            depth -= 1
            if depth == 0:
                return text[i + 1:j], j
    return None, -1


ENUM_RE = re.compile(r'\benum\s+(?:class\s+)?\w*\s*(?::\s*[\w:]+\s*)?\{')
CONST_RE = re.compile(r'(?:^|;|\n)\s*(?:static\s+)?(?:inline\s+)?(?:constexpr\s+)?(?:const\s+)?(?:uint8|uint16|uint32|int32|int|uint8_t|uint32_t|unsigned)\s+(?:const\s+)?(?:constexpr\s+)?(\w+)\s*=\s*([^;{}]+);')
DEFINE_RE = re.compile(r'#define\s+(\w+)\s+([^\n]+)')
SAFE_EXPR = re.compile(r'^[\s0-9xXa-fA-F+\-*|&()<>~uUlL]*$')


def evaluate(expr, consts):
    expr = expr.strip()
    expr = re.sub(r'\b(\w+)\b', lambda m: str(consts[m.group(1)]) if m.group(1) in consts else m.group(1), expr)
    expr = re.sub(r'(?<=[0-9a-fA-F])[uU][lL]*\b|(?<=\d)[lL]+\b', '', expr)
    if not SAFE_EXPR.match(expr) or re.search(r'[A-Za-z_]{2,}', re.sub(r'0[xX][0-9a-fA-F]+', '', expr)):
        return None
    try:
        return int(eval(expr, {'__builtins__': {}}, {}))  # noqa: S307 - digits and operators only
    except Exception:
        return None


def constants(text, consts):
    """The file's enum entries, typed constants and #defines into `consts`."""
    for m in ENUM_RE.finditer(text):
        body, _ = block(text, m.end() - 1)
        if body is None:
            continue
        value = -1
        for entry in body.split(','):
            entry = entry.strip()
            if not entry:
                continue
            name, _, expr = entry.partition('=')
            name = name.strip()
            if not re.fullmatch(r'\w+', name):
                break
            if expr:
                v = evaluate(expr, consts)
                if v is None:
                    break
                value = v
            else:
                value += 1
            consts.setdefault(name, value)
    for m in CONST_RE.finditer(text):
        v = evaluate(m.group(2), consts)
        if v is not None:
            consts.setdefault(m.group(1), v)
    for m in DEFINE_RE.finditer(text):
        v = evaluate(m.group(2), consts)
        if v is not None:
            consts.setdefault(m.group(1), v)


# InstanceScript.h (game/Instances, outside the script archive): enum EncounterState.
ENCOUNTER_STATES = {'NOT_STARTED': 0, 'IN_PROGRESS': 1, 'FAIL': 2, 'DONE': 3, 'SPECIAL': 4, 'TO_BE_DECIDED': 5}


def file_constants(files, path):
    """The constants a source sees: its own, then the headers it includes
    (found beside it, else anywhere in the archive by name), transitively;
    3.07: and InstanceScript.h's EncounterState."""
    consts, seen = dict(ENCOUNTER_STATES), set()

    def visit(p):
        if p in seen or p not in files:
            return
        seen.add(p)
        text = files[p]
        for inc in re.findall(r'#include\s+"([^"]+)"', text):
            base = PurePosixPath(inc).name
            local = (PurePosixPath(p).parent / inc).as_posix()
            if local in files:
                visit(local)
            else:
                for other in sorted(files):
                    if PurePosixPath(other).name == base:
                        visit(other)
                        break
        constants(text, consts)
    visit(path)
    return consts


def string_macro(files, path, macro):
    """`#define macro "text"` in the source or a header of its directory."""
    folder = PurePosixPath(path).parent
    for other in [path] + sorted(f for f in files if PurePosixPath(f).parent == folder and f.endswith('.h')):
        m = re.search(r'#define\s+%s\s+"(\w+)"|\b%s\s*=\s*"(\w+)"' % (re.escape(macro), re.escape(macro)), files[other])
        if m:
            return m.group(1) or m.group(2)
    return None


# ---------------------------------------------------------------- scripts
METHOD = r'(?:void|bool)\s+{name}\s*\([^)]*\)\s*(?:const\s*)?(?:override\s*)?(?:final\s*)?\{{'


def method_body(body, name):
    m = re.search(METHOD.format(name=name), body)
    if not m:
        return None
    inner, _ = block(body, m.end() - 1)
    return inner


# P16 AreaBoundary.h's shapes: kind -> (C++ class, the parameters it stores here). RectangleBoundary(minX, maxX, minY, maxY);
# CircleBoundary(center, radius) and CircleBoundary(center, pointOnCircle) (radius = the 2D distance); EllipseBoundary(center,
# radiusX, radiusY); TriangleBoundary(a, b, c); ParallelogramBoundary(a, b, d); ZRangeBoundary(minZ, maxZ); each with an
# optional trailing isInverted.
BOUNDARY_RECT, BOUNDARY_CIRCLE, BOUNDARY_ELLIPSE, BOUNDARY_TRIANGLE, BOUNDARY_PARALLELOGRAM, BOUNDARY_ZRANGE, BOUNDARY_CIRCLE_POINT = range(1, 8)


def boundary_shape(cls, args):
    """(kind, inverted, p0..p5) of a `new cls(args)` boundary, or None."""
    points = [tuple(float(v.rstrip('fF')) for v in m.group(1).split(',')) for m in re.finditer(r'Position\s*\(([^()]*)\)', args)]
    rest = [a.strip() for a in re.sub(r'Position\s*\([^()]*\)', 'P', args).split(',')]
    inverted = 1 if rest and rest[-1] == 'true' else 0
    if rest and rest[-1] in ('true', 'false'):
        rest = rest[:-1]
    try:
        nums = [float(a.rstrip('fF')) for a in rest if a != 'P']
    except ValueError:
        return None
    if cls == 'RectangleBoundary' and not points and len(nums) == 4:
        kind, values = BOUNDARY_RECT, nums
    elif cls == 'CircleBoundary' and len(points) == 1 and len(nums) == 1:
        kind, values = BOUNDARY_CIRCLE, [points[0][0], points[0][1], nums[0]]
    elif cls == 'CircleBoundary' and len(points) == 2 and not nums:
        kind, values = BOUNDARY_CIRCLE_POINT, [points[0][0], points[0][1], points[1][0], points[1][1]]
    elif cls == 'EllipseBoundary' and len(points) == 1 and len(nums) == 2:
        kind, values = BOUNDARY_ELLIPSE, [points[0][0], points[0][1]] + nums
    elif cls in ('TriangleBoundary', 'ParallelogramBoundary') and len(points) == 3 and not nums:
        kind = BOUNDARY_TRIANGLE if cls == 'TriangleBoundary' else BOUNDARY_PARALLELOGRAM
        values = [c for pt in points for c in pt[:2]]
    elif cls == 'ZRangeBoundary' and not points and len(nums) == 2:
        kind, values = BOUNDARY_ZRANGE, nums
    else:
        return None
    return (kind, inverted) + tuple(values + [0.0] * (6 - len(values)))


def instance_scripts(files):
    """instance_*.cpp: script name, SetBossNumber, DoorData, door registration."""
    out = []
    for path, text in sorted(files.items()):
        # InstanceMapScript("name", map), InstanceMapScript(NameMacro, map)
        # with #define NameMacro "name", or RegisterInstanceScript(name, map).
        m = re.search(r'InstanceMapScript\s*\(\s*(?:"(\w+)"|(\w+))\s*,', text)
        registered = re.search(r'RegisterInstanceScript\s*\(\s*(\w+)\s*,', text)
        if m and m.group(1):
            name = m.group(1)
        elif m and m.group(2) != 'name':
            name = string_macro(files, path, m.group(2))
        elif registered:
            name = registered.group(1)
        else:
            continue
        if not name:
            continue
        consts = file_constants(files, path)
        entry = {'file': path, 'script': name, 'bossCount': None, 'doors': [], 'minions': [], 'storage': [], 'problems': []}
        count = re.search(r'SetBossNumber\s*\(\s*([^)]+)\)', text)
        if count:
            entry['bossCount'] = evaluate(count.group(1), consts)
        loaded = set(re.findall(r'LoadDoorData\s*\(\s*(\w+)\s*\)', text))
        for dm in re.finditer(r'DoorData\s+const\s+(\w+)\s*\[\s*\]\s*=\s*\{', text):
            if dm.group(1) not in loaded:
                continue
            body, _ = block(text, dm.end() - 1)
            for row in re.finditer(r'\{\s*([^,{}]+?)\s*,\s*([^,{}]+?)\s*,\s*(DOOR_TYPE_\w+)\s*,?\s*\}', body):
                door, boss = evaluate(row.group(1), consts), evaluate(row.group(2), consts)
                if door == 0:
                    continue  # the END row
                if door is None or boss is None or row.group(3) not in DOOR_TYPES:
                    entry['problems'].append('unresolved door row ' + row.group(0))
                    continue
                entry['doors'].append((door, boss, DOOR_TYPES[row.group(3)]))
        # 3.04 LoadMinionData(MinionData[]): {creature entry, boss id}.
        loaded = set(re.findall(r'LoadMinionData\s*\(\s*(\w+)\s*\)', text))
        for mm in re.finditer(r'MinionData\s+const\s+(\w+)\s*\[\s*\]\s*=\s*\{', text):
            if mm.group(1) not in loaded:
                continue
            body, _ = block(text, mm.end() - 1)
            for row in re.finditer(r'\{\s*([^,{}]+?)\s*,\s*([^,{}]+?)\s*,?\s*\}', body):
                creature, boss = evaluate(row.group(1), consts), evaluate(row.group(2), consts)
                if creature == 0:
                    continue  # the END row
                if creature is None or boss is None:
                    entry['problems'].append('unresolved minion row ' + row.group(0))
                    continue
                entry['minions'].append((creature, boss))
        # 3.16 LoadObjectData(creatureData, gameObjectData): {creature entry, index}.
        loaded = {m.group(1) for m in re.finditer(r'LoadObjectData\s*\(\s*(\w+)\s*,', text)} - {'nullptr'}
        for om in re.finditer(r'ObjectData\s+const\s+(\w+)\s*\[\s*\]\s*=\s*\{', text):
            if om.group(1) not in loaded:
                continue
            body, _ = block(text, om.end() - 1)
            for row in re.finditer(r'\{\s*([^,{}]+?)\s*,\s*([^,{}]+?)\s*,?\s*\}', body):
                creature, index = evaluate(row.group(1), consts), evaluate(row.group(2), consts)
                if creature == 0:
                    continue  # the END row
                if creature is None or index is None:
                    entry['problems'].append('unresolved object data row ' + row.group(0))
                    continue
                entry['storage'].append((creature, index))
        # P16 LoadBossBoundaries(BossBoundaryData): {boss id, new XBoundary(...)} - BossAI's SetBoundary(GetBossBoundary(bossId)).
        entry['boundaries'] = []
        loaded = set(re.findall(r'LoadBossBoundaries\s*\(\s*(\w+)\s*\)', text))
        for bm in re.finditer(r'BossBoundaryData\s+const\s+(\w+)\s*=\s*\{', text):
            if bm.group(1) not in loaded:
                continue
            body, _ = block(text, bm.end() - 1)
            for row in re.finditer(r'\{\s*(\w+)\s*,\s*new\s+(\w+)\s*\((.*?)\)\s*\}\s*(?:,|$)', body, re.S):
                boss, shape = evaluate(row.group(1), consts), boundary_shape(row.group(2), row.group(3))
                if boss is None or shape is None:
                    entry['problems'].append('unresolved boundary row ' + ' '.join(row.group(0).split()))
                    continue
                entry['boundaries'].append((boss,) + shape)
        if entry['storage']:
            override = re.search(r'void\s+OnCreatureCreate\s*\(', text)
            if override and not re.search(r'InstanceScript::OnCreatureCreate\s*\(|\bAddObject\s*\(', text):
                entry['problems'].append('OnCreatureCreate never reaches AddObject')
                entry['storage'] = []
        if entry['minions']:
            # InstanceScript::OnCreatureCreate registers them (AddMinion); a
            # script's own OnCreatureCreate must reach it.
            override = re.search(r'void\s+OnCreatureCreate\s*\(', text)
            if override and not re.search(r'InstanceScript::OnCreatureCreate\s*\(|\bAddMinion\s*\(', text):
                entry['problems'].append('OnCreatureCreate never reaches AddMinion')
                entry['minions'] = []
        if entry['doors']:
            # A script's own OnGameObjectCreate must reach AddDoor.
            override = re.search(r'void\s+OnGameObjectCreate\s*\(', text)
            if override and not re.search(r'InstanceScript::OnGameObjectCreate\s*\(|\bAddDoor\s*\(', text):
                entry['problems'].append('OnGameObjectCreate never reaches AddDoor')
                entry['doors'] = []
        out.append(entry)
    return out


def creature_macros(files):
    """The registration macros of creature AIs: RegisterCreatureAI and every
    `#define X(ai_name) RegisterCreatureAIWithFactory(ai_name, ...)`."""
    names = {'RegisterCreatureAI'}
    for text in files.values():
        names.update(re.findall(r'#define\s+(\w+)\s*\(\s*\w+\s*\)\s+RegisterCreatureAIWithFactory\s*\(', text))
    return names


def transitions(chain):
    """The BossAI transitions a class chain (most derived first) keeps: the
    first class that overrides a method decides whether it reaches BossAI."""
    def first(names):
        for body in chain:
            for name in names:
                found = method_body(body, name)
                if found is not None:
                    return found
        return None
    flags = FLAG_ENGAGE | FLAG_DEATH | FLAG_EVADE
    died = first(('JustDied',))
    if died is not None and not re.search(r'\b_JustDied\s*\(|BossAI::JustDied\s*\(|SetBossState\s*\([^,]+,\s*DONE\s*\)', died):
        flags &= ~FLAG_DEATH
    engaged = first(('JustEngagedWith', 'EnterCombat'))
    if engaged is not None and not re.search(r'\b_JustEngagedWith\s*\(|\b_EnterCombat\s*\(|BossAI::(?:JustEngagedWith|EnterCombat)\s*\(|SetBossState\s*\([^,]+,\s*IN_PROGRESS\s*\)', engaged):
        flags &= ~FLAG_ENGAGE
    reset, evade = first(('Reset',)), first(('EnterEvadeMode',))
    keeps = r'\b_Reset\s*\(|BossAI::Reset\s*\(|\b_EnterEvadeMode\s*\(|BossAI::EnterEvadeMode\s*\(|SetBossState\s*\([^,]+,\s*NOT_STARTED\s*\)'
    if (reset is not None and not re.search(keeps, reset)) and (evade is None or not re.search(keeps, evade)):
        flags &= ~FLAG_EVADE
    flags |= FLAG_SUMMON_TRACK | FLAG_SUMMON_ZONE
    summoned = None
    for body in chain:
        m = re.search(r'void\s+JustSummoned\s*\(\s*Creature\s*\*\s*(\w+)\s*\)\s*(?:override\s*)?\{', body)
        if m:
            summoned = (m.group(1), block(body, m.end() - 1)[0] or '')
            break
    if summoned is not None:
        param, text = summoned
        base = re.search(r'BossAI::JustSummoned\s*\(', text) is not None
        if not base and not re.search(r'(?<!_)\bsummons\.Summon\s*\(', text):
            flags &= ~FLAG_SUMMON_TRACK
        if not base and not re.search(r'DoZoneInCombat\s*\(\s*%s\s*\)|\b%s->SetInCombatWithZone\s*\(' % (re.escape(param), re.escape(param)), text):
            flags &= ~FLAG_SUMMON_ZONE
    return flags


def boss_scripts(files):
    """Creature AIs derived from BossAI: script name(s), boss id, the
    transitions they keep."""
    macros = creature_macros(files)
    register = re.compile(r'\b(?:%s)\s*\(\s*(\w+)\s*\)' % '|'.join(sorted(macros)))
    out = []
    for path, text in sorted(files.items()):
        if not path.endswith('.cpp') or 'BossAI' not in text:
            continue
        consts = None
        # Old style: class boss_x : public CreatureScript { ... CreatureScript("boss_x") ... struct boss_xAI : public BossAI
        holders = []
        for cm in re.finditer(r'class\s+(\w+)\s*(?:final\s*)?:\s*public\s+CreatureScript\b', text):
            body, end = block(text, cm.end())
            name = re.search(r'CreatureScript\s*\(\s*"(\w+)"', body or '')
            if body is not None and name:
                holders.append((cm.start(), end, name.group(1)))
        registered = set(register.findall(text)) | set(re.findall(r'RegisterCreatureAIWithFactory\s*\(\s*(\w+)\s*,', text))
        classes = {}
        for sm in re.finditer(r'(?:struct|class)\s+(\w+)\s*(?:final\s*)?:\s*public\s+(\w+)', text):
            body, _ = block(text, sm.end())
            if body is not None:
                classes[sm.group(1)] = (sm.group(2), body, sm.start())
        for name, (base, body, pos) in sorted(classes.items(), key=lambda kv: kv[1][2]):
            chain, seen, cur = [], set(), name
            while cur in classes and cur not in seen:
                seen.add(cur)
                chain.append(cur)
                cur = classes[cur][0]
            if cur != 'BossAI':
                continue
            names = {h[2] for h in holders if h[0] < pos < h[1]}
            if name in registered:
                names.add(name)
            if not names:
                continue  # a base class, or an AI nothing registers
            if consts is None:
                consts = file_constants(files, path)
            # The boss id: the first constant handed up the chain to BossAI.
            boss, expr = None, None
            for i, cls in enumerate(chain):
                parent = classes[cls][0]
                init = re.search(r'\b%s\s*\(\s*\w+\s*,\s*([^()]+?)\s*\)' % re.escape(parent), classes[cls][1])
                if init:
                    expr = init.group(1)
                    boss = evaluate(expr, consts)
                    if boss is not None:
                        break
            out.append({'file': path, 'struct': name, 'scripts': sorted(names), 'boss': boss, 'bossExpr': expr or '',
                        'flags': transitions([classes[c][1] for c in chain])})
    return out


def instance_data_types(files):
    """3.01 InstanceScript::SetData / GetData value tracking: the data types
    whose GetData returns exactly what SetData last stored. A type qualifies
    when its SetData case assigns the data unconditionally to a member (or a
    member array slot), its GetData case returns that member, and nothing else
    in the script writes it (Initialize, the constructor and the save reader
    aside). Other statements of the SetData case (side effects) do not change
    the value and are not reproduced by this table.
    3.26: a GetData case returning GetPersistentData(X) of its own type,
    where the script calls StorePersistentData(X, ...) and its SetData has no
    case for it, is a persistent-only type: the script's own code stores it
    (Shadow Labyrinth's TYPE_RITUALISTS), InstanceScript::GetSaveData always
    writes it, and a SetData of the type leaves it alone.
    Returns {script name: [(type, persisted, resetsInProgress, initial, counter, persistentOnly)]}."""
    import translate_boss_scripts as tbs
    out = {}
    for path, text in sorted(files.items()):
        m = re.search(r'InstanceMapScript\s*\(\s*(?:"(\w+)"|(\w+))\s*,', text)
        registered = re.search(r'RegisterInstanceScript\s*\(\s*(\w+)\s*,', text)
        name = m.group(1) if m and m.group(1) else (string_macro(files, path, m.group(2)) if m and m.group(2) != 'name' else None)
        if not name and registered:
            name = registered.group(1)
        sm = re.search(r'(?:struct|class)\s+\w+\s*(?:final\s*)?:\s*public\s+InstanceScript\b', text)
        if not name or not sm:
            continue
        body, _ = block(text, sm.end())
        if body is None:
            continue
        setm = re.search(r'void\s+SetData\s*\(\s*uint32(?:_t)?\s+(\w+)\s*,\s*uint32(?:_t)?\s+(\w+)\s*\)\s*(?:override\s*)?\{', body)
        getm = re.search(r'uint32(?:_t)?\s+GetData\s*\(\s*uint32(?:_t)?\s+(\w+)\s*\)\s*const\s*(?:override\s*)?\{', body)
        if not getm:
            continue
        set_body, set_end = block(body, setm.end() - 1) if setm else ('', None)
        get_body, _ = block(body, getm.end() - 1)
        consts = file_constants(files, path)
        tparam, dparam = (setm.group(1), setm.group(2)) if setm else ('type', 'data')
        gparam = getm.group(1)

        def cases(fn_body, param):
            nodes = tbs.flatten(tbs.parse_block(fn_body))
            for n in nodes:
                if n[0] == 'switch' and n[1] == param:
                    return n[2]
            return []

        def slot(expr, param, label):
            """`M`, `M[param]` or `M[CONST]` -> a normalised member slot."""
            e = expr.strip()
            mm = re.fullmatch(r'(\w+)\s*\[\s*(\w+)\s*\]', e)
            if mm:
                idx = label if mm.group(2) == param else pis_eval(mm.group(2))
                return None if idx is None else (mm.group(1), idx)
            if re.fullmatch(r'\w+', e) and e not in (param,):
                return (e, None)
            return None

        def pis_eval(x):
            return evaluate(x, consts)

        set_slots = {}
        for labels, stmts in cases(set_body, tparam):
            for label in labels:
                t = pis_eval(label)
                if t is None:
                    continue
                # A case that calls SetData again (BRD's Ring of Law turns
                # FAIL into NOT_STARTED) does not keep the value it was given.
                # 3.05: only the instance's own SetData - a creature AI's
                # (`ironhand->AI()->SetData(...)` in BRD's Iron Hall) is a side
                # effect that leaves the stored value alone.
                if re.search(r'(?<![\w>.])SetData\s*\(', repr(stmts)):
                    set_slots.setdefault(t, []).append(None)
                    continue
                for st in tbs.flatten(stmts):
                    if st[0] == 'expr':
                        am = re.fullmatch(r'(.+?)\s*=\s*%s' % re.escape(dparam), st[1])
                        if am and '==' not in st[1] and '!=' not in st[1]:
                            sl = slot(am.group(1), tparam, t)
                            if sl:
                                set_slots.setdefault(t, []).append(sl)
                        # 3.22 a counter: `++M` / `M++` / `M += 1` - each SetData of
                        # the type adds one whatever the data (Scholomance's
                        # DATA_MINI_BOSSES); GetData returns the count.
                        im = re.fullmatch(r'\+\+\s*(\w+)|(\w+)\s*\+\+|(\w+)\s*\+=\s*1', st[1].strip())
                        if im:
                            member = next(g for g in im.groups() if g)
                            if member not in (tparam, dparam):
                                set_slots.setdefault(t, []).append((member, None, 'count'))
        get_slots, get_persistent = {}, {}

        def persistent(expr, t):
            """3.26 `GetPersistentData(X)` of the case's own type -> X."""
            pm = re.fullmatch(r'GetPersistentData\s*\(\s*(\w+)\s*\)', expr.strip())
            return pm.group(1) if pm and pis_eval(pm.group(1)) == t else None

        for labels, stmts in cases(get_body, gparam):
            sts = tbs.flatten(stmts)
            if len(sts) != 1 or sts[0][0] != 'expr' or not sts[0][1].startswith('return '):
                continue
            for label in labels:
                t = pis_eval(label)
                if t is not None:
                    get_slots[t] = slot(sts[0][1][len('return '):], gparam, t)
                    if persistent(sts[0][1][len('return '):], t):
                        get_persistent[t] = persistent(sts[0][1][len('return '):], t)
        # `if (type == X) return M; else if (type == Y) return N; ...`
        node = next(iter(tbs.flatten(tbs.parse_block(get_body))), None)
        while node is not None and node[0] == 'if':
            cm = re.fullmatch(r'%s\s*==\s*(\w+)' % re.escape(gparam), node[1])
            then = tbs.flatten([node[2]])
            if not cm or len(then) != 1 or then[0][0] != 'expr' or not then[0][1].startswith('return '):
                break
            t = pis_eval(cm.group(1))
            if t is not None:
                get_slots.setdefault(t, slot(then[0][1][len('return '):], gparam, t))
                if persistent(then[0][1][len('return '):], t):
                    get_persistent.setdefault(t, persistent(then[0][1][len('return '):], t))
            nxt = tbs.flatten([node[3]]) if node[3] is not None else []
            node = nxt[0] if len(nxt) == 1 else None
        # Writes elsewhere: every method but SetData and the readers/initialisers.
        others = body[:setm.start()] + body[set_end + 1:] if setm else body
        excluded = []
        for meth in ('Initialize', 'Load', 'ReadSaveDataMore', 'ReadSaveData'):
            mb = re.search(r'void\s+%s\s*\([^)]*\)\s*(?:override\s*)?\{' % meth, others)
            if mb:
                b, e = block(others, mb.end() - 1)
                excluded.append((mb.start(), e))
        ctor = re.search(r'\w+\s*\(\s*(?:Map|InstanceMap)\s*\*\s*\w+\s*\)\s*:\s*InstanceScript\s*\([^)]*\)\s*\{', others)
        if ctor:
            b, e = block(others, ctor.end() - 1)
            excluded.append((ctor.start(), e))
        rest = ''.join(ch for i, ch in enumerate(others) if not any(a <= i <= b for a, b in excluded))
        save = ''.join(block(body, mm.end() - 1)[0] or '' for mm in re.finditer(r'(?:WriteSaveDataMore|GetSaveData)\s*\([^)]*\)\s*(?:override\s*)?\{', body))
        load = ''.join(block(body, mm.end() - 1)[0] or '' for mm in re.finditer(r'void\s+(?:Load|ReadSaveDataMore)\s*\([^)]*\)\s*(?:override\s*)?\{', body))
        rows = []
        for t, sls in sorted(set_slots.items()):
            counts = len(sls[0]) == 3 if sls and sls[0] is not None else False
            if None in sls or len(set(sls)) != 1 or get_slots.get(t) != sls[0][:2]:
                continue
            member = sls[0][0]
            if re.search(r'(?:\+\+|--)\s*%s\b|\b%s\s*(?:\[[^\]]*\]\s*)?(?:=(?!=)|\+=|-=|\|=|&=|\+\+|--)' % (re.escape(member), re.escape(member)), rest):
                continue
            if re.search(r'memset\s*\(\s*&?\s*%s\b' % re.escape(member), rest):
                continue
            # Saved when the script's loader reads it back (the writers differ:
            # WriteSaveDataMore, GetSaveData, or a string built in SetData).
            persisted = re.search(r'>>\s*%s\b' % re.escape(member), load) is not None
            # The value before any SetData: a constant from Initialize, the
            # constructor or the declaration (memset / none: 0).
            init_text = ''.join(others[a:b + 1] for a, b in excluded if not re.match(r'void\s+(?:Load|ReadSaveData)', others[a:a + 40]))
            inits = re.findall(r'\b%s\s*(?:\[[^\]]*\]\s*)?(?:=(?!=)\s*([^;]+);|\{\s*([^}]*)\})' % re.escape(member), init_text + rest)
            values = {pis_eval(a or b) if (a or b).strip() else 0 for a, b in inits}
            if None in values or len(values - {0}) > 1:
                continue
            initial = next(iter(values - {0}), 0)
            resets = re.search(r'if\s*\(\s*%s\s*(?:\[[^\]]*\])?\s*==\s*IN_PROGRESS\s*\)' % re.escape(member), load) is not None
            rows.append((t, 1 if persisted else 0, 1 if resets else 0, initial, 1 if counts else 0, 0))
        # 3.26 the persistent-only types (StorePersistentData in the script's
        # own code, no SetData case): persisted, initially 0 (SetPersistentDataCount).
        for t, index in sorted(get_persistent.items()):
            if t in set_slots or any(r[0] == t for r in rows):
                continue
            # Stored outside SetData, which does not name it.
            if re.search(r'StorePersistentData\s*\(\s*%s\s*,' % re.escape(index), others) and \
                    not re.search(r'\b%s\b' % re.escape(index), set_body):
                rows.append((t, 1, 0, 0, 0, 1))
        # 4.1668 a SetData case whose one statement is StorePersistentData(P, data) beside a GetData case of the same type
        # returning GetPersistentData(P), P stored nowhere else: a plain persisted type (Ulduar's DATA_MAGE_BARRIER 800 ->
        # PERSISTENT_DATA_MAGE_BARRIER, which the Kirin Tor mages' SmartAI conditions read).
        get_any = {}
        for labels, stmts in cases(get_body, gparam):
            sts = tbs.flatten(stmts)
            pm = re.fullmatch(r'return\s+GetPersistentData\s*\(\s*(\w+)\s*\)', sts[0][1].strip()) if len(sts) == 1 and sts[0][0] == 'expr' else None
            for label in labels if pm else ():
                if pis_eval(label) is not None:
                    get_any[pis_eval(label)] = pm.group(1)
        for labels, stmts in cases(set_body, tparam):
            sts = [st for st in tbs.flatten(stmts) if st != ('expr', 'break')]
            sm = re.fullmatch(r'StorePersistentData\s*\(\s*(\w+)\s*,\s*%s\s*\)' % re.escape(dparam), sts[0][1].strip()) \
                if len(sts) == 1 and sts[0][0] == 'expr' else None
            for label in labels if sm else ():
                t = pis_eval(label)
                if t is None or t in set_slots or any(r[0] == t for r in rows) or get_any.get(t) != sm.group(1) or \
                        re.search(r'StorePersistentData\s*\(\s*%s\s*,' % re.escape(sm.group(1)), others) or \
                        len(re.findall(r'StorePersistentData\s*\(\s*%s\s*,' % re.escape(sm.group(1)), set_body)) != 1:
                    continue
                rows.append((t, 1, 0, 0, 0, 0))
        rows.sort()
        if rows:
            out[name] = rows
    return out


def owning_instance(path, instances):
    """The instance script of a source's directory, else of its nearest parent."""
    by_dir = defaultdict(list)
    for inst in instances:
        by_dir[str(PurePosixPath(inst['file']).parent)].append(inst)
    d = PurePosixPath(path).parent
    while str(d) not in ('.', ''):
        if len(by_dir.get(str(d), [])) == 1:
            return by_dir[str(d)][0]
        if by_dir.get(str(d)):
            return None  # two instances in one directory: ambiguous
        d = d.parent
    return None


def build(files, templates, instance_template, placed, ported_placed=frozenset(), ported_summoned=frozenset()):
    instances = instance_scripts(files)
    maps = defaultdict(list)
    for row in instance_template:
        maps[row['script']].append(row['map'])
    by_script = defaultdict(list)
    for t in templates:
        if t['scriptname']:
            by_script[t['scriptname']].append(t['entry'])
    report = Counter()
    problems = []
    counts, bosses, doors = {}, {}, []
    for inst in instances:
        ids = maps.get(inst['script'], [])
        if len(ids) != 1:
            problems.append({'file': inst['file'], 'problem': 'instance_template maps %s' % ids})
            inst['map'] = None
            continue
        inst['map'] = ids[0]
        for p in inst['problems']:
            problems.append({'file': inst['file'], 'problem': p})
        if inst['bossCount'] is None or not 0 < inst['bossCount'] <= MAX_BOSSES:
            if inst['doors']:
                problems.append({'file': inst['file'], 'problem': 'boss count %s' % inst['bossCount']})
            inst['doors'] = []
            continue
        counts[inst['map']] = inst['bossCount']
    for boss in boss_scripts(files):
        inst = owning_instance(boss['file'], instances)
        if not inst or inst.get('map') is None or inst['map'] not in counts:
            report['bossesWithoutInstance'] += 1
            continue
        if boss['boss'] is None:
            problems.append({'file': boss['file'], 'problem': 'unresolved boss id %s of %s' % (boss['bossExpr'], boss['struct'])})
            continue
        if not 0 <= boss['boss'] < counts[inst['map']]:
            # InstanceScript::SetBossState ignores an id beyond SetBossNumber.
            report['bossIdsBeyondBossNumber'] += 1
            continue
        entries = sorted({e for name in boss['scripts'] for e in by_script.get(name, [])})
        if not entries:
            report['bossScriptsWithoutCreature'] += 1
            continue
        for entry in entries:
            key = (inst['map'], entry)
            if key in bosses and bosses[key][0] != boss['boss']:
                problems.append({'file': boss['file'], 'problem': 'entry %d on two bosses' % entry})
                continue
            bosses[key] = (boss['boss'], boss['flags'])
    # Doors: a PASSAGE rule needs a placed boss whose death sets DONE.
    reach = defaultdict(set)
    for (mapid, entry), (boss, flags) in bosses.items():
        if flags & FLAG_DEATH and (mapid, entry) in placed:
            reach[mapid].add(boss)
        elif (mapid, entry) in ported_placed:
            reach[mapid].add(boss)  # 4.1459 a placed boss whose C++ port sets DONE at its death
        elif entry in ported_summoned:
            reach[mapid].add(boss)  # P16 a summoned boss with a C++ port, which the realm summons (LocalBossAI::_justDied)
    for mapid, boss in PORTED_BOSS_STATES:
        reach[mapid].add(boss)
    skipped = []
    for inst in instances:
        if inst.get('map') not in counts:
            continue
        rules = defaultdict(list)
        for door, boss, kind in inst['doors']:
            if boss >= counts[inst['map']]:
                problems.append({'file': inst['file'], 'problem': 'door %d boss %d' % (door, boss)})
                continue
            rules[door].append((boss, kind))
        for door, rs in sorted(rules.items()):
            if any(kind == 1 and boss not in reach[inst['map']] for boss, kind in rs):
                unreached = sorted({boss for boss, kind in rs if kind == 1 and boss not in reach[inst['map']]})
                skipped.append({'map': inst['map'], 'door': door, 'bosses': unreached,  # 4.1705 which passage bosses
                                'entries': sorted(e for (m, e), (b, _) in bosses.items() if m == inst['map'] and b in unreached),
                                'reason': 'a passage boss no local rule sets done (C++ death, summoned or unattackable)'})
                continue
            for boss, kind in rs:
                doors.append((inst['map'], door, boss, kind))
    doors = sorted(set(doors))  # a DoorData array may list a rule twice
    # 3.04 MinionData: InstanceScript::SetBossState -> UpdateMinionState.
    minions = []
    for inst in instances:
        if inst.get('map') not in counts:
            continue
        for creature, boss in inst['minions']:
            if boss >= counts[inst['map']]:
                problems.append({'file': inst['file'], 'problem': 'minion %d boss %d' % (creature, boss)})
                continue
            minions.append((inst['map'], creature, boss))
    minions = sorted(set(minions))
    # P16 the boss boundaries: {map, boss id, kind, inverted, p0..p5} in the array's order (CreatureBoundary is a vector; every
    # shape must hold: CreatureAI::IsInBounds).
    boundaries = []
    for inst in instances:
        if inst.get('map') not in counts:
            continue
        for row in inst.get('boundaries', ()):
            if row[0] >= counts[inst['map']]:
                problems.append({'file': inst['file'], 'problem': 'boundary boss %d' % row[0]})
                continue
            boundaries.append((inst['map'],) + row)
    boundaries.sort(key=lambda r: (r[0], r[1]))
    report['boundaries'] = len(boundaries)
    report['bossesWithBoundaries'] = len({(r[0], r[1]) for r in boundaries})
    # 3.16 the creature ObjectData: {map, index, entry}.
    # P16 an index several entries share keeps a row per entry: InstanceScript::AddObject (InstanceScript.cpp, LoadObjectData's
    # _creatureInfo is entry -> index) stores whichever of them was created under the index, and localInstanceStorage hands the
    # runtime every entry of the index (instance_halls_of_reflection's DATA_SHIP_CAPTAIN: the Alliance ship's High Captain
    # Justin Bartlett 30344 or the Horde ship's Sky-Reaver Korm Blackscar 30824 - one ship per team, so one of them exists).
    storage = []
    for inst in instances:
        if inst.get('map') is None:
            continue
        by_index = defaultdict(set)
        for creature, index in inst['storage']:
            by_index[index].add(creature)
        for index, creatures in by_index.items():
            storage.extend((inst['map'], index, c) for c in creatures)
            if len(creatures) > 1:
                report['sharedStorageIndices'] += 1
    storage = sorted(set(storage))
    # 3.01 the tracked SetData / GetData types, by map.
    data_rows = []
    found = instance_data_types(files)
    for script in sorted(set(found) | set(PORTED_STATE)):
        rows = found.get(script, [])
        rows = sorted(set(rows) | {r for r in PORTED_STATE.get(script, ()) if all(o[0] != r[0] for o in rows)})
        ids = maps.get(script, [])
        if len(ids) != 1:
            continue
        data_rows.extend((ids[0],) + row for row in rows)
    data_rows.sort()
    report['dataTypes'] = len(data_rows)
    report.update({'instanceScripts': len(instances), 'mapsWithBossStates': len(counts), 'bosses': len(bosses),
                   'bossScripts': len({(m, b) for (m, _), (b, _) in bosses.items()}), 'doorRules': len(doors),
                   'doors': len({(m, d) for m, d, _, _ in doors}), 'skippedDoors': len(skipped), 'minions': len(minions),
                   'storage': len(storage)})
    return counts, bosses, doors, data_rows, minions, storage, {'counts': dict(sorted(report.items())), 'skippedDoors': skipped,
                                                                'problems': problems}, boundaries


def write(include: Path, counts, bosses, doors, data_rows=(), minions=(), storage=(), boundaries=()):
    header = '// Generated by tools/local_realm/patch_instance_scripts.py from the pinned AzerothCore instance scripts; sorted.\n'
    (include / 'local_instance_boss_counts_generated.inc').write_text(
        header + ''.join('{%du,%du},\n' % kv for kv in sorted(counts.items())))
    (include / 'local_instance_bosses_generated.inc').write_text(
        header + ''.join('{%du,%du,%du,%du},\n' % (m, e, b, f) for (m, e), (b, f) in sorted(bosses.items())))
    (include / 'local_instance_doors_generated.inc').write_text(
        header + ''.join('{%du,%du,%du,%du},\n' % row for row in doors))
    (include / 'local_instance_data_generated.inc').write_text(
        header.replace('; sorted.', '; {map, type, persisted, IN_PROGRESS loads NOT_STARTED, initial, a counter, persistent only}; sorted.') +
        ''.join('{%du,%du,%du,%du,%du,%du,%du},\n' % row for row in data_rows))
    (include / 'local_instance_minions_generated.inc').write_text(
        header.replace('; sorted.', '; {map, creature entry, boss id}; sorted.') +
        ''.join('{%du,%du,%du},\n' % row for row in minions))
    (include / 'local_instance_boundaries_generated.inc').write_text(
        header.replace('; sorted.', '; {map, boss id, kind (1 rectangle, 2 circle, 3 ellipse, 4 triangle, 5 parallelogram, '
                       '6 z range, 7 circle through a point), inverted, p0..p5}; by map and boss, each boss\'s shapes in order.') +
        ''.join('{%du,%du,%du,%du,%sf,%sf,%sf,%sf,%sf,%sf},\n' % (r[:4] + tuple(repr(float(v)) for v in r[4:])) for r in boundaries))
    (include / 'local_instance_storage_generated.inc').write_text(
        header.replace('; sorted.', '; {map, object data index, creature entry}; sorted.') +
        ''.join('{%du,%du,%du},\n' % row for row in storage))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--refresh-archive', type=Path, help='an AzerothCore checkout at the pinned commit')
    parser.add_argument('--catalog', type=Path, default=ROOT / 'assets/local_realm/catalog')
    parser.add_argument('--include', type=Path, default=ROOT / 'include/game')
    parser.add_argument('--report', type=Path, default=ROOT / 'tools/tests/fixtures/INSTANCE_SCRIPT_REPORT.json')
    args = parser.parse_args()
    if args.refresh_archive:
        refresh_archive(args.refresh_archive)
        return
    files = read_archive()
    world = load(HERE / 'world_source_sql.tar.gz', ('creature', 'creature_template', 'instance_template'))
    # The attackable placed creatures: a catalog spawn whose template and
    # spawn row carry none of the unattackable flags.
    flags = {t['entry']: t['unit_flags'] for t in world['creature_template']}
    spawn_flags = {c['guid']: c['unit_flags'] for c in world['creature']}
    placed = {(mapid, s[1]) for (mapid, _, _), spawns in read_spawns(args.catalog).items() for s in spawns
              if not (flags.get(s[1], 0) | spawn_flags.get(s[0], 0)) & UNATTACKABLE}
    # 4.1459 a placed boss with a C++ port, attackable or not (its script frees it).
    ported = ported_creatures()
    ported_placed = {(mapid, s[1]) for (mapid, _, _), spawns in read_spawns(args.catalog).items() for s in spawns if s[1] in ported}
    # P16 a ported boss no spawn places but something the realm runs summons (the NPC profile generator's summonEntries: the
    # SmartAI and C++ port summons - Anetheron and Azgalor of the Hyjal waves, Sindragosa after the Frostwing gauntlet).
    profile = ROOT / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'
    summoned = set(json.loads(profile.read_text()).get('summonEntries', ())) if profile.exists() else set()
    ported_summoned = frozenset(e for e in ported if e in summoned)
    counts, bosses, doors, data_rows, minions, storage, report, boundaries = build(files, world['creature_template'], world['instance_template'],
                                                                                   placed, ported_placed, ported_summoned)
    write(args.include, counts, bosses, doors, data_rows, minions, storage, boundaries)
    args.report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
    print(json.dumps(report['counts']))


if __name__ == '__main__':
    main()
