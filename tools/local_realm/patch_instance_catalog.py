#!/usr/bin/env python3
"""Instance content for the local realm: encounters, respawn times, boss loot (2.96).

Reference (AzerothCore, the pinned commit of import_azerothcore.py):

- ObjectMgr::LoadInstanceEncounters joins DungeonEncounter.dbc with
  instance_encounters (creditType 0: a creature kill, 1: a spell cast;
  creditEntry). A creature credited this way is a dungeon boss
  (CREATURE_FLAG_EXTRA_DUNGEON_BOSS); KillRewarder::Reward then calls
  Map::UpdateEncounterState, which sets bit DungeonEncounter.Bit in the
  instance's completed-encounter mask.
- Creatures in an instance respawn after their own creature.spawntimesecs,
  saved with the instance (Map::SaveCreatureRespawnTime); the open world's
  short local respawn does not apply there.
- A creature's loot is LootTemplate::Process over creature_loot_template
  (LOOT_MODE_DEFAULT rows): ungrouped rows roll their chance, each group
  yields at most one row, a reference row processes its reference_loot_template
  maxcount times (only its own group when the row names one).

Outputs (the catalog in place, the generated tables beside the code):

- include/game/local_instance_encounters_generated.inc: every encounter
  {DungeonEncounter id, map, difficulty, bit, creditType, creditEntry};
- include/game/local_instance_respawns_generated.inc: {spawn guid, seconds}
  for every catalog spawn on an instance map (spawntimesecs, 15 s to 7 days);
- npcs.pack: `lootTable` (and the `lootRefs` it names, recursively) for every
  catalog creature an encounter credits, with the loot rows as above;
  rows with a loot condition (conditions source type 1) are left out;
- 2.97 iobjects.pack / iobjects.idx: the game objects of the instance maps
  (normal spawn, baseline phase, a displayed template; P16 the rotation quaternion of a tilted one):
  doors (GAMEOBJECT_TYPE_DOOR) and buttons (BUTTON) with their spawn state,
  template flags and auto-close time, the rest as decoration (generic, chair,
  spell focus, text, goober); ids are 0x20000000 | the spawn guid;
- 3.00 include/game/local_instance_map_rules_generated.inc: {map, reset
  period in days, player cap, raid} from MapDifficulty.dbc (normal
  difficulty) and Map.dbc; local_instance_bind_creatures_generated.inc: the
  CREATURE_FLAG_EXTRA_INSTANCE_BIND creatures spawned on instance maps;
- tools/tests/fixtures/INSTANCE_CATALOG_REPORT.json and a refreshed manifest fingerprint.

The shipped catalog keeps its other creatures' fixed `loot` lists.
"""
from __future__ import annotations
import argparse, hashlib, json, math, struct, tarfile, tempfile
from collections import Counter, defaultdict
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
MIN_OBJECT_SIZE = 0.01  # 4.1168 patch_quest_catalog's
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from patch_reputation_catalog import read_pack, write_pack, refresh_manifest, encode  # noqa: E402
from patch_trigger_catalog import read_spawns  # noqa: E402

INSTANCE_ARCHIVE = HERE / 'instance_source_sql.tar.gz'
# 3.01 dungeon_access_template / dungeon_access_requirements of the pinned
# commit (data/sql/base/db_world), as a deterministic USTAR/gzip archive.
ACCESS_ARCHIVE = HERE / 'instance_access_source_sql.tar.gz'
ACCESS_SHA256 = '7ddba2ae74549e1999227f7ef6fc89b1f8c8e108de179f3ac40cdd0ea4828b8d'
INSTANCE_SHA256 = '8d9b93cdbcbb73f67fbcbbb9db70243ec967c7477445f168d2fd145b832914e1'
MIN_RESPAWN, MAX_RESPAWN = 15, 7 * 86400
MAX_LOOT_ROWS = 192          # kLocalMaxGameObjectLootRows
# P16 boss scripts whose creature no DungeonEncounter credits but whose kill drops its creature_template.lootid table like any
# boss's (Unit::Kill -> Creature::lootForBody / FillLoot): instance_karazhan's optional bosses, summoned by the instance port's
# karazhanUnitDeath - Hyakiss the Lurker 16179, Shadikith the Glider 16180, Rokad the Ravager 16181.
SCRIPT_BOSSES_WITHOUT_ENCOUNTER = {16179, 16180, 16181}
MAX_REFERENCE_DEPTH = 4
MAX_RECORD_BYTES = 65536   # LocalWorldCatalog::MaxRecordBytes
LOOT_MODE_DEFAULT = 1
CONDITION_CREATURE_LOOT, CONDITION_REFERENCE_LOOT = 1, 10


def dbc_rows(path: Path):
    data = path.read_bytes()
    magic, count, fields, size, _ = struct.unpack_from('<4sIIII', data)
    if magic != b'WDBC' or size != fields * 4:
        raise ValueError(f'{path.name}: unsupported DBC')
    return {row[0]: row for row in (struct.unpack_from(f'<{fields}I', data, 20 + i * size) for i in range(count))}


def load(archive: Path, names, sha256=None):
    data = archive.read_bytes()
    if sha256 and hashlib.sha256(data).hexdigest() != sha256:
        raise ValueError(f'Unexpected {archive.name}')
    out = {}
    with tempfile.TemporaryDirectory() as directory, tarfile.open(archive) as tar:
        for name in names:
            tar.extract(name + '.sql', directory, filter='data')
            out[name] = list(sql_rows(Path(directory) / (name + '.sql'), name))
    return out


def loot_rows(rows, conditioned, report, all_modes=False):
    """creature/reference loot rows -> catalog rows (LOOT_MODE_DEFAULT; 4.1637 with all_modes every row that has a
    loot mode, carrying it as lootMode - the hard-mode rows a script's AddLootMode / SetLootMode reaches)."""
    out = []
    for r in sorted(rows, key=lambda r: (r['groupid'], r['reference'], r['item'])):
        if not (r['lootmode'] if all_modes else r['lootmode'] & LOOT_MODE_DEFAULT):
            continue
        # P16 a reference row's conditions are never read: LootTemplate::Process (LootMgr.cpp:1696-1709) rolls the reference and
        # processes its template; only LootTemplate::AddItem's plain items copy their conditions (LootItem::AllowedForPlayer).
        # Eydis Darkbane's two faction references (34297 / 34303, conditions CONDITION_TEAM 469 / 67) both drop in AzerothCore.
        if (r['entry'], r['item']) in conditioned and not r['reference']:
            report['conditionedRows'] += 1
            continue
        chance = float(r['chance'])
        if chance < 0 or chance > 100 or (chance == 0 and not r['groupid']):
            report['invalidRows'] += 1
            continue
        row = {'chance': round(chance, 4), 'group': r['groupid'], 'minCount': max(1, min(255, r['mincount'])),
               'maxCount': max(1, min(255, r['maxcount']))}
        if all_modes:
            row['lootMode'] = r['lootmode']
        if row['maxCount'] < row['minCount']:
            row['maxCount'] = row['minCount']
        if r['reference']:
            row['reference'] = abs(r['reference'])
        else:
            row['itemId'] = r['item']
            if r['questrequired']:
                row['questRequired'] = True
        out.append(row)
    return out


INSTANCE_OBJECT_ID_BIT = 0x20000000
IOBJECT_MAGIC = b'WPIOBJ1\0'
GO_DOOR, GO_BUTTON, GO_QUESTGIVER, GO_CHEST = 0, 1, 2, 3
DECORATIVE_TYPES = {5, 7, 8, 9, 10}  # generic, chair, spell focus, text, goober
GO_FLAG_LOCKED, GO_FLAG_INTERACT_COND, GO_FLAG_NOT_SELECTABLE, GO_FLAG_NODESPAWN = 0x2, 0x4, 0x10, 0x20
GO_STATE_ACTIVE, GO_STATE_READY, GO_STATE_ACTIVE_ALTERNATIVE = 0, 1, 2


# 3.07 Spell::EffectOpenLock / SkillByLockType: a lock opens with its key item
# (LOCK_KEY_ITEM, Lock.dbc type 1) or with an opening spell of its lock type
# (LOCK_KEY_SKILL, type 2) - every character knows the opening spells; only
# picklock, herbalism, mining, fishing and inscription lock types need a skill.
OPENING_LOCK_TYPES = {5, 6, 10, 12, 13, 14, 16, 17}  # OPEN, TREASURE, QUICK_OPEN, OPEN_TINKERING, OPEN_KNEELING, OPEN_ATTACKING, BLASTING, SLOW_OPEN
GO_GOOBER = 10
GO_TRAP = 6  # P16
GO_SUMMONING_RITUAL = 18  # 4.1466 a ported script's ritual object whose GossipHello takes the use (returns true)
GO_CAMERA = 13
# P15 GAMEOBJECT_TYPE_CAMERA objects whose eventID (data2) a ported InstanceScript::ProcessEvent answers: entry -> (map, event).
# GameObject::Use CAMERA (GameObject.cpp:1702-1723): the cinematic (data1) and, with an eventID, ScriptsStart(sEventScripts)
# and EventInform -> the zone script's ProcessEvent; no state change, no quest gate (camera.lockId is data0, as a goober's).
# Placed as a usable goober of no auto-close time and no quest whose use sends the event, while the map's instance port is
# admitted (the generator report's creaturePorts.instances). The Scrying Orb (Magisters' Terrace): EVENT_SPAWN_KALECGOS
# (instance_magisters_terrace.cpp:80-93; local_instance_ports.inc magistersTerraceProcessEvent). Deviation: the cinematic
# (164) is not played.
PORTED_CAMERA_EVENTS = {187578: (585, 16547)}
# 4.1446 the object scripts the realm ports in C++ (gameobject_template ScriptName; LocalGameplay::Impl hooks): such an
# object is used by hand as a SmartGameObjectAI owner is (go_brazier_of_madness: local_boss_ports_raids_old.inc).
# 4.1538 go_elune_fire (zone_winterspring.cpp: Ranshalla's torches and altar, eluneFireUsed in local_creature_ports_quests.inc).
PORTED_OBJECT_SCRIPTS = frozenset({'go_brazier_of_madness', 'go_elune_fire'})
# 4.1625 open-world chests whose C++ OnGossipHello the realm ports beside the loot (local_gameplay.cpp's chest use):
# go_hive_pod (go_scripts.cpp) - the Hive'Ashi Pod's SendLoot plus its two Hive'Ashi Ambushers (13301).
PORTED_CHEST_SCRIPTS = frozenset({'go_hive_pod'})
# 4.1459 instance quest-giver objects whose C++ OnGossipHello the realm ports (local_instance_modes.inc): their gossip
# menu shows and the hello's AreaExploredOrEventHappens is given. go_table_theka (go_scripts.cpp): the Tablet of Theka's
# menu 1053 and The Spider God (2936). (go_loosely_turned_soil waits on the LFG
# Headless Horseman quests, which no starter offers.)
PORTED_QUESTGIVER_SCRIPTS = {'go_table_theka': 2936}
# 4.1562 instance quest-giver objects whose C++ script is only an OnGossipSelect the realm ports (src/game/local_gameplay.cpp):
# their gossip menu shows, their quests start and end there, the hello gives no quest event. go_pumpkin_shrine
# (Events/hallows_end.cpp): the Pumpkin Shrine (186267) of the Scarlet Monastery graveyard - menu 8891 calls the Headless
# Horseman (local_creature_ports_events.inc pumpkinShrineSelected); it ends The Headless Horseman (11135 / 11220).
PORTED_QUESTGIVER_GOSSIP = frozenset({'go_pumpkin_shrine', 'go_ahune_ice_stone'})  # 4.1702 go_ahune_ice_stone (boss_ahune.cpp): the Ice Stone 187882 starts the Ahune event (ahuneIceStoneSelected)
# 4.1633 instance teleporters whose gossip the realm ports (local_instance_teleporters.inc): GAMEOBJECT_TYPE_GOOBER objects with a
# gossip menu (data19) placed as gossip objects. icecrown_citadel_teleport (IcecrownCitadel/icecrown_citadel_teleport.cpp): the
# Scourge Transporters' OnGossipHello options by boss state and OnGossipSelect's teleport spell; the Ulduar Teleporter 194569
# (SmartGameObjectAI: GOSSIP_SELECT casts 64014 / 64024-64032 / 65042, spell_ulduar_teleporter's combat check) with menu 10389's
# CONDITION_INSTANCE_INFO rows evaluated by the port.
PORTED_TELEPORTER_SCRIPTS = frozenset({'icecrown_citadel_teleport'})
PORTED_TELEPORTER_ENTRIES = frozenset({194569})
# 4.1705 the data-driven instance teleporters (generate_instance_teleports.py): a spellcaster / goober whose spell is one
# TELEPORT_UNITS on its own map - placed as a usable goober whose use the runtime turns into the near teleport
# (local_instance_teleporters.inc goTeleporterUsed); it has no lock, quest gate or event of its own.
def _go_teleport_entries(section='LOCAL_INSTANCE_GO_TELEPORTS'):
    path = Path(__file__).resolve().parent.parent.parent / 'include/game/local_instance_teleports_generated.inc'
    entries, inside = set(), False
    if path.exists():
        for line in path.read_text().splitlines():
            line = line.strip()
            if line == '#ifdef ' + section:
                inside = True
            elif line.startswith('#endif'):
                inside = False
            elif inside and line.startswith('{'):
                entries.add(int(line.strip('{},').split(',')[0].rstrip('u')))
    return frozenset(entries)


# P16 and the cross-map ones (LOCAL_INSTANCE_GO_ENTRIES: the Portal to Inner Maraudon in Desolace) - an open-world spawn
# placed as a world goober whose use is an instance entry (LocalGameplay::enterInstanceAt).
GO_ENTRY_TELEPORTS = _go_teleport_entries('LOCAL_INSTANCE_GO_ENTRIES')
GO_TELEPORT_ENTRIES = _go_teleport_entries() | GO_ENTRY_TELEPORTS


def object_lock(lock_id, locks):
    """(openable, key item) of a gameobject lock, or None when only a skill opens it."""
    if not lock_id:
        return True, 0
    row = locks.get(lock_id)
    if row is None:
        return None
    key = 0
    for kind, index in zip(row['type'], row['index']):
        if kind == 2 and index in OPENING_LOCK_TYPES:
            return True, 0
        if kind == 1 and index and not key:
            key = index
    return (True, key) if key else None


# 4.1448 object entries whose C++ GameObjectScript is ported by hand (local_instance_ports.inc; GossipHello before
# GameObject::Use in the instance goober branch): they are stateful, usable objects like a SmartGameObjectAI owner.
PORTED_INSTANCE_GO_SCRIPTS = {
    181982,  # go_broggok_lever (The Blood Furnace)
    180327,  # 4.1747 go_brazier_of_madness (Zul'Gurub; local_boss_ports_raids_old.inc kLocalBrazierOfMadness) - already usable, now listed as scripted

    188593,  # 4.1466 go_palehoof_sphere (Utgarde Pinnacle)
    175706,  # 4.1472 the Blackrock Altar (Blackrock Spire): its one-participant ritual sends event 4884 (ProcessEvent)
    187359,  # 4.1478 the Strange Gong (Zul'Aman): its one-participant ritual (45217) completes Harrison Jones' gong ritual
    194092,  # 4.1530 go_blackened_urn (Karazhan): its use starts Nightbane's intro
    184568,  # 4.1539 the Lady Vashj Bridge Console (Serpentshrine Cavern): its use opens the Coilfang Bridge (refused SAI rows)
    194628,  # 4.1564 go_celestial_planetarium_access (Ulduar, 10-man): its use starts Brann's Algalon intro (ulduarPlanetariumUsed)
    194739,  # 4.1567 go_ulduar_do_not_push_this_button (Ulduar): Mimiron's hard mode (ulduarMimironButtonUsed)
    194264,  # 4.1567 go_thorim_lever (Ulduar): the arena's portcullis (ulduarThorimLeverUsed)
    194625,  # 4.1567 Flee to the Surface (Ulduar, Yogg-Saron's illusions): back to the chamber (ulduarYoggFleePortalUsed)
    181575, 181576, 181577, 181578,  # 4.1633 the Naxxramas Portals (wing exits): 28444 to the entrance once the wing is done
    180526,  # 4.1599 go_gong_of_bethekk (Zul'Gurub): its use summons High Priestess Arlokk (zulGurubGongUsed)
    201969, 202168,  # 4.1621 Ball and chain (Pit of Saron): 71291 -> spell_pos_slave_trigger_closest (pitOfSaronBallAndChainUsed)
    192175, 192176, 192177,  # 4.1643 the Harpoon Launchers (Utgarde Pinnacle): Launch Harpoon at Grauf (skadiHarpoonUsed)
    193958, 193960,  # 4.1662 the Focusing Iris (The Eye of Eternity): event 20711 starts Malygos (eyeOfEternityIrisUsed)
    130511, 133234,  # P16 the Altar of the Keepers / of Archaedas (Uldaman): one-participant rituals, 11568 / 10340 (uldamanAltarUsed)
}
# 4.1546 goobers whose own spell (data10) a hand port carries at the use (local_instance_ports.inc): the Orbs of the Blue Flight
# (Sunwell Plateau) and Power of the Blue Flight 45833 (spell_kiljaeden_power_of_the_blue_flight: sunwellOrbUsed).
# 4.1567 Flee to the Surface's Cancel Illusion Aura 63993 (its Teleport Back 63992: ulduarYoggFleePortalUsed).
PORTED_GOOBER_SPELLS = {187869: 45833, 188114: 45833, 188115: 45833, 188116: 45833, 194625: 63993, 201969: 71291, 202168: 71291,
                        181575: 28444, 181576: 28444, 181577: 28444, 181578: 28444,
                        201584: 70308}  # 4.1900 Drink Me!'s Mutated Transformation (putricideDrinkMe)  # 4.1633 the Naxxramas Portals' teleport (naxxWingPortalUsed)  # 4.1621 Ball and chain
# 4.1760 goobers whose own spell (data10) only credits the user: GameObject::Use casts it at the user (CastSpell(user, spellId,
# true)); its KILL_CREDIT2 lands on the user (Player::KilledMonsterCredit) beside an unscripted SPELL_AURA_DUMMY there. The
# Abbey Bell Rope (188713, SmartGameObjectAI: Ringing 48753 -> credit 27445, A Fall From Grace 12274). Carried as the record's
# useSpell, applied by the runtime's instance goober use.
INSTANCE_GOOBER_CREDIT_SPELLS = {48753: (27445,)}
# 4.1774 goobers whose own spell (data10) only summons a wild creature (SPELL_EFFECT_SUMMON, SummonProperties 64, at
# TARGET_DEST_CASTER): GameObject::Use casts it at the user. The Power Converter (184906, SmartGameObjectAI; Picking Up Some
# Power Converters 10584): the serverside Power Converters: Summon Electromental 37264 (spell_dbc, duration 26: 240 s) -
# the Electromental 21729, whose SmartAI death row credits its killer with 21731. Carried as the record's useSpell summon.
INSTANCE_GOOBER_SUMMON_SPELLS = {37264: {'creatureEntry': 21729, 'creatureDurationMs': 240000}}
# 4.1774 linked traps (data12) whose spell exists in neither Spell.dbc nor spell_dbc: the trap's cast fails, the goober's use
# goes on (the Power Converter's trap 184910, spell 37278).
INSTANCE_GOOBER_INERT_TRAPS = {184910}
# P15 and the Nether Drake Egg's trap 184958 (spell 37574, in neither: What Came First, the Drake or the Egg? 10609).
INSTANCE_GOOBER_INERT_TRAPS |= {184958}
# P15 goobers' own spells (data10) that do nothing: the Nether Drake Egg's (184867) serverside Signal the Bunny 37639 (spell_dbc:
# one DUMMY at TARGET_UNIT_NEARBY_ENTRY, no implicit-target conditions, no SpellScript, no SmartAI SPELLHIT row hears it).
INSTANCE_GOOBER_INERT_SPELLS = {37639}
# 4.1567 ported objects whose spell lock (Lock.dbc type 3: the lock's opening spell) the hand port stands for: go_thorim_lever's
# lock 1845 (spell 68398) - the use is gated by the port (Thorim's unlock) instead.
PORTED_SPELL_LOCKS = {194264}


def object_script_owners(include: Path):
    """3.07: object entries and spawn guids with installed SmartGameObjectAI rows.

    Include the SQL-only dynamic closure too (for example Eternal Flame
    templates reached without Spell.dbc), so their placed instance objects
    are typed as stateful goobers instead of decorative objects.
    """
    entries, guids = set(PORTED_INSTANCE_GO_SCRIPTS), set()
    for name in ('local_go_smart_profiles_generated.inc',
                 'local_go_smart_dynamic_profiles_generated.inc'):
        path = include / name
        if not path.exists():
            continue
        for line in path.read_text().splitlines():
            if line.startswith('{'):
                owner = int(line[1:].split(',')[0].rstrip('u'))
                (entries if owner > 0 else guids).add(abs(owner))
    return entries, guids


# P16 the shared chest tables the instance chests name (lootId), written into oloot.pack beside the quest chests'.
INSTANCE_SHARED_LOOT = {}
# P16 instance chests whose GO_FLAG_INTERACT_COND a boss script removes with GO_FLAG_NOT_SELECTABLE (RemoveGameObjectFlag): placed
# shut (flags NOT_SELECTABLE) until the boss is DONE (LocalGameplay::instanceModesBossState), then an ordinary chest - not a
# quest-loot-only one. boss_talon_king_ikiss JustDied (boss_talon_king_ikiss.cpp:121-124): the Talon King's Coffer 187372.
ENCOUNTER_FREED_CHESTS = {187372: GO_FLAG_NOT_SELECTABLE | GO_FLAG_INTERACT_COND}
# P16 instance chest traps' spells cast at the looter (GameObject::Use CHEST -> the linked trap's Use(user)), carried as
# patch_quest_catalog's REVIEWED_CHEST_TRAP_SPELLS (kLocalChestTrapCasts): Magenta Cap Sickness 10136 of the Magenta Cap
# Clusters' trap 128196 (Uldaman): an unscripted APPLY_AURA MOD_STAT -11 (all stats) and SCHOOL_DAMAGE 150 at
# TARGET_UNIT_TARGET_ENEMY, no SpellScript, condition or SmartAI row.
# P16 and Warpwood Pod - Root's 22800 (trap 179527 of the Warpwood Pods 179526, Dire Maul): an unscripted APPLY_AURA MOD_ROOT and
# PERIODIC_DAMAGE at TARGET_UNIT_TARGET_ENEMY (the user), 8 s.
# P16 and the Karazhan Sealed Tomes' traps 181831 / 181842 / 181844 (tomes 181833 / 181841 / 181843; no AI, diameter 0 - only the
# tome's use fires them): 30765 / 30763 / 30766, an unscripted APPLY_AURA MOD_STAT -50 (intellect / agility / spirit, 2 min) at
# TARGET_SRC_CASTER + TARGET_UNIT_SRC_AREA_ENTRY of 10 yd with no conditions row - every unit around the trap, which the runtime
# applies at each character within the radius (kLocalChestTrapCasts radius 10).
# P16 and the Stratholme Supply Crates' Plague Mist trap 175537 (crates 176309; no AI): 16432, 8 s of PERIODIC_DAMAGE 300 nature every
# 2 s and STATE_IMMUNITY to MOD_STEALTH / MOD_INVISIBILITY at every enemy within 10 yd (TARGET_UNIT_SRC_AREA_ENEMY), the looter the
# original caster (GameObject::CastSpell, GameObject.cpp:2142): the runtime's area trap applies it at each character within the radius
# with the looter's SpellDamageBonusDone (kLocalChestTrapCasts radius 10, chestTrapCasterBonus) and the state immunity (stateImmune).
INSTANCE_CHEST_TRAP_SPELLS = frozenset({10136, 22800, 30763, 30765, 30766, 16432})
# P16 a linked trap's SmartGameObjectAI that only clears its chest and itself once the trap fires: every row
# SMART_EVENT_GO_LOOT_STATE_CHANGED (70) to GO_ACTIVATED (2) or a row it links (SMART_EVENT_LINK 61), SET_GO_STATE (118) / FORCE_DESPAWN (41) on itself (target 1) or
# on the closest object of its chest's entry (target 20) - the Warpwood Pod traps 179527 / 179530 / 179531 (destroy and
# despawn the pod and themselves in 1 s). The chest's own deactivation at its use (WorldSession::DoLootRelease) is that
# removal in the runtime, so such a trap counts as a trap without AI.
SELF_CLEARING_TRAP_ACTIONS = frozenset({41, 118})


def self_clearing_trap(trap_t, chest_entry, smart_rows):
    rows = (smart_rows or {}).get(trap_t['entry'], ())
    return trap_t['ainame'] == 'SmartGameObjectAI' and not trap_t['scriptname'] and bool(rows) and all(
        ((r['event_type'] == 70 and r['event_param1'] == 2) or r['event_type'] == 61) and not r['event_phase_mask'] and r['event_chance'] == 100 and
        r['action_type'] in SELF_CLEARING_TRAP_ACTIONS and
        (r['target_type'] == 1 or (r['target_type'] == 20 and r['target_param1'] == chest_entry)) for r in rows)


def random_target32_trap_summons(factions):
    """P16 trap spell -> {entry, count, durationMs, radius}: a trap spell whose one script is spell_gen_random_target32
    (spell_generic.cpp:1074-1091: EFFECT_0's TARGET_DEST_CASTER_SUMMON moved to GetNearPosition(the effect radius, a random
    angle)) and which otherwise is chest_trap_summons' wild summon - the Warpwood Pods' Spore 22821 (Warpwood Spores 14366, 1 yd)
    and Summon 22803 (Whip Lasher 13022, 8 yd), whose creatures stay until they die (duration -1)."""
    from generate_npc_spell_profiles import serverside_spells, random_target32
    from patch_quest_catalog import dbc_rows
    props = dbc_rows(factions.dbc / 'SummonProperties.dbc')
    durations = dbc_rows(factions.dbc / 'SpellDuration.dbc')
    radii = dbc_rows(factions.dbc / 'SpellRadius.dbc')
    every = dict(serverside_spells())
    every.update(factions.spells)
    out = {}
    for spell, row in every.items():
        if not random_target32(spell) or row[71] != 28 or (row[86], row[89]) != (32, 0) or any(row[71 + k] for k in (1, 2)) or \
                row[110] <= 0 or props.get(row[113]) is None or props[row[113]][1] or props[row[113]][3] or props[row[113]][5] & 0x10:
            continue
        duration = durations.get(row[40])
        duration_ms = struct.unpack('<i', struct.pack('<I', duration[1]))[0] if duration else 0
        radius = radii.get(row[92])
        if (row[40] and duration_ms == 0) or radius is None:
            continue
        out[spell] = {'entry': row[110], 'count': 1, 'durationMs': min(max(0, duration_ms), 86400000),
                      'radius': round(struct.unpack('<f', struct.pack('<I', radius[1]))[0], 3)}
    return out


def instance_chest(t, g, addon_flags, loot, locks, items, templates, carried_events=frozenset(), reference_loot=None, trap_summons=None,
                   scripted_events=None, smart_rows=None):
    """3.09: a GAMEOBJECT_TYPE_CHEST of an instance any character loots
    (patch_quest_catalog.quest_chests' rules: an open lock, a supported loot
    template of catalog items, no event (4.1164: but one the realm runs), no linked trap that acts): the
    record's loot fields, or None.
    4.1442 also a herbalism / mining lock (a gathering node: `resource` with the skill and the tools its use needs,
    Spell::CanOpenLock's skill case, as quest_chests' 3.34 nodes) and a table naming reference_loot_template entries
    (lootRefs, 4.1116) - the instances' herbs and ore veins, the ore's gem references."""
    from compile_reviewed_original_content import _lock_requirement, _loot_rows
    from patch_quest_catalog import inert_trap, key_item_lock, chest_loot_with_references, reviewed_chest_trap
    data = [t['data%d' % i] for i in range(24)]
    # 4.1459 the core's GameObjectFlags end at GO_FLAG_DESTROYED (0x400): higher template bits do nothing (the Reinforced
    # Fel Iron Chest's 0x640010 is NOT_SELECTABLE until Vazruden's DONE, local_instance_modes.inc).
    addon_flags &= 0x7ff
    freed = ENCOUNTER_FREED_CHESTS.get(t['entry'], 0)  # P16
    if freed & GO_FLAG_INTERACT_COND:
        addon_flags &= ~GO_FLAG_INTERACT_COND
    # 4.1442 a linked trap the runtime reproduces, as quest_chests' (4.1118 a reviewed trap spell cast at the looter,
    # 4.1193 a trap that summons its creatures at the chest - the Serpentbloom Snapper, the Supply Crates' ambushers).
    trap_spell = 0 if inert_trap(data[7], templates) else reviewed_chest_trap(data[7], templates)
    trap_t = templates.get(data[7]) if data[7] else None
    no_ai = bool(trap_t) and ((not trap_t['ainame'] and not trap_t['scriptname']) or self_clearing_trap(trap_t, t['entry'], smart_rows))  # P16
    if not trap_spell and data[7] and not inert_trap(data[7], templates):  # P16 INSTANCE_CHEST_TRAP_SPELLS
        if trap_t and trap_t['type'] == 6 and no_ai and trap_t['data3'] in INSTANCE_CHEST_TRAP_SPELLS:
            trap_spell = trap_t['data3']
    trap_summon = (trap_summons or {}).get(trap_t['data3']) if trap_t and trap_t['type'] == 6 and no_ai and \
        not trap_spell and not inert_trap(data[7], templates) else None
    requirement, reason = _lock_requirement(data[0], locks)
    key = key_item_lock(data[0], locks) if reason else 0  # 4.1194 a chest its key opens (Thermaplugg's Safe)
    if reason and not key:
        return None
    if key:
        requirement = (0, 0, [])
    rows, reason = _loot_rows(data[1], loot)
    refs = {}
    # P16 a chest without any loot (lootId 0 or no gameobject_loot_template rows: Player::SendLoot fills nothing, Player.cpp:8035
    # `if (lootid)`) is still opened: Spell::SendLoot's CHEST case (SpellEffects.cpp:2078-2081) calls TriggeringLinkedGameObject
    # before the empty loot window, and WorldSession::DoLootRelease (LootHandler.cpp:357-370) deactivates the looted (empty) chest
    # until it respawns. Carried when its linked trap is one the runtime reproduces (the rule below) - the Stratholme Supply
    # Crates' Bugs / Maggots / Rats (176304 / 176307 / 176308: traps 175535 / 175536 / 175534 summon a Plagued Insect 10461,
    # Plagued Maggot 10536 or Plagued Rat 10441 for 5 minutes, spells 16369 / 16370 / 16371) - or none at all (the Infernal
    # 184834 Deathbringer Jovaan's script despawns) - and the Dire Maul Warpwood Pods (179526 Root 22800 at the user; 179532 /
    # 179533 Spore 22821 / Summon 22803: a Warpwood Spore 1 yd or a Whip Lasher 8 yd away, random_target32_trap_summons; their
    # traps' SmartAI only clears pod and trap, self_clearing_trap). Deviation, as every carried chest trap's (4.1193): a trap
    # acts at the use, not also when a player first steps within its radius (diameter 5 / 10, GameObject::Update GO_READY).
    # P16 the Karazhan Sealed Tomes (30763 / 30765 / 30766 at every unit within 10 yd, TARGET_UNIT_SRC_AREA_ENTRY without
    # conditions) are carried with the runtime's area trap (INSTANCE_CHEST_TRAP_SPELLS). P16 so are the Plague Mist crates (176309:
    # 16432 at every enemy within 10 yd of the trap): GameObject::CastSpell's ownerless trigger casts with the looter as the original
    # caster (GameObject.cpp:2142), so each target's PERIODIC_DAMAGE carries the looter's nature spell power x BonusMultiplier 1.0
    # and done modifiers (Unit::SpellDamageBonusDone; the runtime's chestTrapCasterBonus snapshot), and its STATE_IMMUNITY to
    # MOD_STEALTH / MOD_INVISIBILITY removes the held ones and keeps those effects off while it lasts (stateImmune). The crate's own
    # SmartGameObjectAI cast of 16432 at the user (GossipHello, the same use) names the looter as the original caster too: the
    # same aura of the same caster, refreshed - one application.
    lootless = not loot.get(data[1])
    if lootless:
        rows, reason = [], None
    if reason == "unsupported loot row" and reference_loot is not None:
        rows, refs, reason = chest_loot_with_references(data[1], loot, reference_loot)  # 4.1442
    shared = False
    if reason == "loot template too large" and reference_loot is not None:
        # P16 the table once in oloot.pack (patch_quest_catalog's 4.1119 shared form), named by lootId.
        from patch_quest_catalog import MAX_SHARED_LOOT_ROWS
        rows, refs, reason = chest_loot_with_references(data[1], loot, reference_loot, MAX_SHARED_LOOT_ROWS)
        shared = reason is None
    # 4.1459 an event no event_scripts row names does nothing at the loot release (WorldSession::DoLootRelease's
    # ScriptsStart finds no script; no C++ hook hears a chest's event): the Spire Spider Eggs (4799), the Neutralizers (-1),
    # the Underspore (12048), the Premium Siabi Tobacco (5225), the Ogre Tannin Basket (8175).
    inert_event = data[6] and scripted_events is not None and data[6] not in scripted_events
    if reason or (data[6] and data[6] not in carried_events and not inert_event) or data[4] > 1 or data[5] > 1 or \
            not (inert_trap(data[7], templates) or trap_spell or trap_summon):
        return None
    rows = [r for r in rows if r.get('itemId', 0) in items or 'reference' in r]
    refs = {k: [r for r in v if r.get('itemId', 0) in items or 'reference' in r] for k, v in refs.items()}
    while True:  # a reference whose rows all went yields nothing: drop it and the rows naming it
        empty = {k for k, v in refs.items() if not v}
        if not empty:
            break
        for k in empty:
            del refs[k]
        rows = [r for r in rows if r.get('reference') not in empty]
        refs = {k: [r for r in v if r.get('reference') not in empty] for k, v in refs.items()}
    bound = 2048 if shared else MAX_LOOT_ROWS
    if (not rows and not lootless) or len(rows) > bound or any(len(v) > bound for v in refs.values()) or len(refs) > 256 or \
            addon_flags & ~(GO_FLAG_INTERACT_COND | GO_FLAG_NODESPAWN | GO_FLAG_LOCKED | GO_FLAG_NOT_SELECTABLE):
        return None
    if addon_flags & GO_FLAG_INTERACT_COND and not any(r.get('questRequired') for r in rows + [x for v in refs.values() for x in v]):
        return None
    record = {'lootTable': rows, 'usable': True}
    if shared:
        INSTANCE_SHARED_LOOT[data[1]] = {'lootTable': rows, **({'lootRefs': {str(k): v for k, v in sorted(refs.items())}} if refs else {})}
        record = {'lootId': data[1], 'usable': True}
    elif refs:
        record['lootRefs'] = {str(k): v for k, v in sorted(refs.items())}  # 4.1442
    if trap_spell:
        record['trapSpell'] = trap_spell  # 4.1442
    if trap_summon:
        record['trapSummon'] = trap_summon  # 4.1442
    if requirement and requirement[0]:
        record.update({'resource': True, 'requiredSkillId': requirement[0], 'requiredSkill': requirement[1]})  # 4.1442
        if requirement[2]:
            record['toolItemIds'] = list(requirement[2])
    # GameObject::Update: a looted chest leaves until its spawn's respawn
    # delay passed (0: until the instance resets); a chest that stays (not
    # consumable) refills after its restock time (data2) or at once.
    if g['spawntimesecs'] > 0:
        record['respawnMs'] = min(86400, g['spawntimesecs']) * 1000
    elif g['spawntimesecs'] < 0:
        # 4.1452 a negative spawntimesecs: the chest is not spawned until a script respawns it (GameObject::LoadFromDB's
        # m_spawnedByDefault false - DoRespawnGameObject, SMART_ACTION_RESPAWN_TARGET): the Chest of The Seven, the Cache
        # of the Firelord, the Dust Covered Chest, the Cache of Eregos, the gopher's Blueleaf Tubers.
        record['despawned'] = True
    if data[3] != 1 and data[2]:
        record['respawnMs'] = min(86400, data[2]) * 1000
    elif data[3] != 1:
        record['persistent'] = True
    if addon_flags & GO_FLAG_INTERACT_COND:
        record['questLootOnly'] = True
    if addon_flags & (GO_FLAG_LOCKED | GO_FLAG_NOT_SELECTABLE):
        # 4.1452 a chest its encounter unlocks (gameobject_template_addon flags LOCKED / NOT_SELECTABLE, the instance or
        # boss script's RemoveGameObjectFlag at the kill): present but shut until then - the Cache of the Legion, the
        # Deathbringer's Cache, the Large Iron / Mithril Bound Chests, Tanzar's Trunk, the Scarab Coffers.
        record['flags'] = addon_flags & (GO_FLAG_LOCKED | GO_FLAG_NOT_SELECTABLE)
    if data[6] and not inert_event:
        record['useEvent'] = data[6]  # 4.1164 WorldSession::DoLootRelease: ScriptsStart(chest.eventId, player, go)
    if key:
        record['keyItem'] = key  # 4.1194
    return record


def event_gossip_objects(script):
    """4.1817 the open-world GAMEOBJECT_TYPE_QUESTGIVER spawns of exactly one positive world event (game_event_gameobject;
    4.1826 or of none: event 0, the spawn always stands)
    whose template has its own SmartGameObjectAI, no C++ ScriptName, a gossip menu (data3) and no quest relation: AzerothCore
    spawns them while that event runs (GameEventMgr::GameEventSpawn) and their gossip option fires the object script
    (SmartGameObjectAI::OnGossipSelect). {'entries': {entry}, 'guids': {guid: event}}."""
    templates = {t['entry']: t for t in script['gameobject_template']}
    related = {r['id'] for r in script.get('gameobject_queststarter', ())} | {r['id'] for r in script.get('gameobject_questender', ())}
    candidates = {e for e, t in templates.items() if t['type'] == GO_QUESTGIVER and t['ainame'] == 'SmartGameObjectAI' and
                  not t['scriptname'] and t['data3'] and e not in related}
    membership = defaultdict(set)
    for r in script['game_event_gameobject']:
        membership[r['guid']].add(r['evententry'])
    guids, entries, refused = {}, set(), set()
    for g in script['gameobject']:
        if g['id'] not in candidates:
            continue
        member = membership.get(g['guid'], set())
        if len(member) == 1 and next(iter(member)) > 0:
            guids[g['guid']] = (g['id'], next(iter(member)))
            entries.add(g['id'])
        elif not member:
            # 4.1826 a spawn of no world event stands always (event 0): Sha'ni Proudtusk's Remains 160445 (GossipHello summons
            # Sha'ni, Dreadmaul Rock / Krom'Grul), the Haal'eshi Altar 181606 (Aeranas, Avruu's Orb), the Ethereal Teleport
            # Pad 184073 (the Image of Wind Trader Marid, A Not-So-Modest Proposal / Getting Down to Business) - the quest
            # catalog accepted their quests on the summon while the realm placed no such object (quest_runtime_audit.py).
            guids[g['guid']] = (g['id'], 0)
            entries.add(g['id'])
        else:
            refused.add(g['id'])  # a spawn of several events: the entry keeps its earlier handling
    entries -= refused
    return {'entries': entries, 'guids': {g: event for g, (entry, event) in guids.items() if entry in entries}}


# 4.1819 the open-world spell foci a character's item spell reaches through its RequiresSpellFocus and whose own
# SmartGameObjectAI hears that SpellHit: object entry -> the item spell. Spell::CheckCast finds the focus (GameObjectFocusCheck:
# a spawned GAMEOBJECT_TYPE_SPELL_FOCUS of the spell's focus id within its spellFocus.dist) and, the ACTIVATE_OBJECT at
# TARGET_GAMEOBJECT_NEARBY_ENTRY having no implicit-target conditions, SelectImplicitNearbyTargets' emergency case adds
# that focus as its target (Spell::DoAllEffectOnTarget -> SmartGameObjectAI::SpellHit). The Greater Moonlight Spell Focus
# (180867, Lunar Festival) <- Lunar Invitation (26373, item 21711): its rows teleport the invoker (INVOKER_CAST).
FOCUS_SPELLHIT_OBJECTS = {180867: 26373}
# P15 the open-world objects of one world event whose own SmartGameObjectAI hears a ported C++ script's SetData: the Toasting
# Goblet (180754, event 72 at phaseMask 8192) <- go_firework_show's StopShow SetData(0, 1) (LocalGameplay's stopFireworkShow),
# whose rows show it at phase 8193 for ten minutes. Each spawn stands while its event runs.
PORTED_EVENT_SCRIPT_OBJECTS = {180754: 72}


def event_script_objects(script):
    """P15 the PORTED_EVENT_SCRIPT_OBJECTS spawns of exactly their one world event: {guid: event}."""
    membership = defaultdict(set)
    for r in script.get('game_event_gameobject', ()):
        membership[r['guid']].add(r['evententry'])
    return {g['guid']: PORTED_EVENT_SCRIPT_OBJECTS[g['id']] for g in script['gameobject'] if g['id'] in PORTED_EVENT_SCRIPT_OBJECTS
            and membership.get(g['guid']) == {PORTED_EVENT_SCRIPT_OBJECTS[g['id']]}}
GO_SPELL_FOCUS = 8


def focus_spellhit_objects(script):
    """4.1819 the FOCUS_SPELLHIT_OBJECTS spawns, each template checked against the pin (a spell focus with its own
    SmartGameObjectAI, no C++ ScriptName, every row a SPELLHIT of its item spell whose action is an INVOKER_CAST at the
    invoker): {'entries': {entry}, 'guids': {guid: event}} - event 0 for a spawn outside game_event_gameobject (it always
    stands), else its one positive world event (GameEventMgr::GameEventSpawn: it stands while that event runs)."""
    templates = {t['entry']: t for t in script['gameobject_template']}
    rows = defaultdict(list)
    for r in script.get('smart_scripts', []):  # 4.1898 optional like the other side tables (a caller without SmartAI rows)
        if r['source_type'] == 1 and r['entryorguid'] in FOCUS_SPELLHIT_OBJECTS:
            rows[r['entryorguid']].append(r)
    entries = set()
    for entry, spell in FOCUS_SPELLHIT_OBJECTS.items():
        t = templates.get(entry)
        if t and t['type'] == GO_SPELL_FOCUS and t['ainame'] == 'SmartGameObjectAI' and not t['scriptname'] and rows[entry] and \
                all(r['event_type'] == 8 and r['event_param1'] == spell and r['action_type'] == 134 and r['target_type'] == 7
                    for r in rows[entry]):
            entries.add(entry)
    membership = defaultdict(set)
    for r in script.get('game_event_gameobject', ()):
        membership[r['guid']].add(r['evententry'])
    guids = {}
    for g in script['gameobject']:
        if g['id'] not in entries:
            continue
        member = membership.get(g['guid'], set())
        if not member:
            guids[g['guid']] = 0
        elif len(member) == 1 and next(iter(member)) > 0:
            guids[g['guid']] = next(iter(member))
    return {'entries': entries, 'guids': guids}


def world_script_targets(script, instance_maps, carried_elsewhere):
    """4.1103 the open-world object spawns a SmartAI row reaches (SMART_TARGET_GAMEOBJECT_GUID,
    _DISTANCE, CLOSEST_GAMEOBJECT of a named entry; 4.1174 a goober's own SmartGameObjectAI): (guids, entries). Every spawn of a named
    entry is carried, so an entry search finds what the reference finds; a spawn of a game_event
    or one the catalog already places elsewhere (the reviewed content, the quest objects) leaves
    its guid or whole entry out."""
    guids, entries = set(), set()
    for r in script['smart_scripts']:
        # P14 and SMART_TARGET_GAMEOBJECT_RANGE of a named entry (the Prophet of Akali's SetData at the Zul'Drak Skull Piles
        # and Shadow Council Torches, whose own SmartGameObjectAI sets their phase).
        if r['target_type'] in (GO_TARGET_GUID, GO_TARGET_DISTANCE, GO_TARGET_CLOSEST, GO_TARGET_RANGE) and r['target_param1'] > 0:
            (guids if r['target_type'] == GO_TARGET_GUID else entries).add(r['target_param1'])
    # 4.1174 and an open-world goober with its own SmartGameObjectAI (GameObject::Use -> GossipHello,
    # SetLootState(GO_ACTIVATED) -> OnLootStateChanged): its script runs where it stands.
    # 4.1291 and an open-world button alike (GameObject::Use -> UseDoorOrButton -> SetLootState(GO_ACTIVATED): the
    # Ethereum Transponder Zeta's Image of Commander Ameer).
    entries.update(t['entry'] for t in script['gameobject_template'] if t['type'] in (GO_GOOBER, GO_BUTTON) and
                   t['ainame'] == 'SmartGameObjectAI' and not t['scriptname'])
    # 4.1538 and an open-world button or goober whose C++ GameObjectScript the realm ports (go_elune_fire: the Fires and the
    # Altar of Elune in Winterspring's Owl Wing Thicket).
    entries.update(t['entry'] for t in script['gameobject_template'] if t['type'] in (GO_GOOBER, GO_BUTTON) and
                   t['scriptname'] in PORTED_OBJECT_SCRIPTS)
    # 4.1625 and an open-world chest whose C++ script the realm ports with its loot (go_hive_pod).
    entries.update(t['entry'] for t in script['gameobject_template'] if t['type'] == GO_CHEST and
                   t['scriptname'] in PORTED_CHEST_SCRIPTS)
    events = {r['guid'] for r in script['game_event_gameobject']}
    # 4.1817 and an open-world gossip quest-giver object of one world event with its own SmartGameObjectAI and no quest
    # relation (event_gossip_objects): the Midsummer Ice Stones, the Wickerman Ember - its spawn stands while the event runs.
    gossip_events = event_gossip_objects(script)
    entries.update(gossip_events['entries'])
    # 4.1819 and an open-world spell focus whose SmartGameObjectAI hears an item spell's SpellHit (focus_spellhit_objects): the
    # Greater Moonlight Spell Foci - a spawn of one world event stands while it runs, the Moonglade ones always.
    focus_objects = focus_spellhit_objects(script)
    entries.update(focus_objects['entries'])
    # P15 and an open-world object of one world event a ported script sets data on (event_script_objects).
    event_objects = event_script_objects(script)
    entries.update(PORTED_EVENT_SCRIPT_OBJECTS)
    for g in script['gameobject']:
        if g['map'] in instance_maps:
            continue
        # 4.1601 a spawn of another phase too (gameobject.phaseMask; the runtime's InSamePhase reads the record's phaseMask).
        in_event = g['guid'] in events and g['guid'] not in gossip_events['guids'] and g['guid'] not in focus_objects['guids'] and \
            g['guid'] not in event_objects
        bad = in_event or carried_elsewhere(g) or not g['spawnmask'] & 1 or not g['phasemask']
        if bad and g['id'] in entries:
            entries.discard(g['id'])
        if bad:
            guids.discard(g['guid'])
    return guids, entries


def instance_objects(script, instance_maps, report, include=None, locks=None, items=frozenset(), world=(frozenset(), frozenset()),
                     trap_summons=None, map_modes=None):
    """2.97: the catalog records of the instance maps' game objects.
    3.07: a door, button or goober whose object script is installed is used
    by hand (GameObject::Use -> its SmartGameObjectAI's GossipHello), when a
    character can open its lock. 3.09: quest givers (GAMEOBJECT_TYPE_QUESTGIVER,
    with the quests the reference starts and ends at them - the quest
    catalog decides which are playable) and chests (instance_chest)."""
    templates = {r['entry']: r for r in script['gameobject_template']}
    addons = {r['entry']: r for r in script['gameobject_template_addon']}
    scripted_entries, scripted_guids = object_script_owners(include) if include else (set(), set())
    operated_guids, operated_entries = operated_objects(include) if include else (set(), set())  # P16 inert_state_trap
    event_scripts = {r['id'] for r in script.get('event_scripts', [])}
    object_smart_rows = defaultdict(list)  # P16 self_clearing_trap
    for r in script.get('smart_scripts', ()):
        if r['source_type'] == 1:
            object_smart_rows[r['entryorguid']].append(r)
    # 4.1164 the events the realm runs (generate_event_scripts.py's report).
    event_report = HERE.parent.parent / 'tools/tests/fixtures/EVENT_SCRIPT_REPORT.json'
    carried_events = set(json.loads(event_report.read_text()).get('events', ())) if event_report.exists() else set()
    loot = defaultdict(list)
    for r in script.get('gameobject_loot_template', []):
        loot[r['entry']].append(r)
    reference_loot = defaultdict(list)  # 4.1442
    for r in script.get('reference_loot_template', []):
        reference_loot[r['entry']].append(r)
    from patch_quest_catalog import _object_pool_limits  # 4.1442
    pool_limits, pool_kept = _object_pool_limits(), defaultdict(list)
    pooled = {r['guid']: r['pool_entry'] for r in script.get('pool_gameobject', [])}
    gossip_event_guids = event_gossip_objects(script)['guids'] if 'game_event_gameobject' in script else {}  # 4.1817
    focus_guids = focus_spellhit_objects(script)['guids']  # 4.1819
    npc_report = HERE.parent.parent / 'tools/tests/fixtures/NPC_SPELL_PROFILE_REPORT.json'  # P15 the admitted instance ports (PORTED_CAMERA_EVENTS)
    port_maps = set(json.loads(npc_report.read_text()).get('creaturePorts', {}).get('instances', ())) if npc_report.exists() else set()
    event_object_guids = event_script_objects(script) if 'game_event_gameobject' in script else {}  # P15
    quest_starts, quest_ends = defaultdict(list), defaultdict(list)
    for r in sorted(script.get('gameobject_queststarter', []), key=lambda r: r['quest']):
        quest_starts[r['id']].append(r['quest'])
    for r in sorted(script.get('gameobject_questender', []), key=lambda r: r['quest']):
        quest_ends[r['id']].append(r['quest'])
    out = []
    for g in sorted(script['gameobject'], key=lambda r: r['guid']):
        t = templates.get(g['id'])
        # 4.1103 an open-world spawn a SmartAI row reaches (world_script_targets).
        open_world = g['map'] not in instance_maps and (g['guid'] in world[0] or g['id'] in world[1] or g['id'] in GO_ENTRY_TELEPORTS)
        # 4.1452 an instance spawn of any of its map's modes (gameobject.spawnMask against MapDifficulty.dbc's modes of the
        # map): one not in every mode carries its mask (the runtime's instanceObjectInMode) - the heroic and 25-player
        # chests (Tribunal Chest, Cache of the Legion, Deathbringer's Cache), the normal-only ones beside them.
        modes = (map_modes or {}).get(g['map'], 1) if not open_world else 1
        # 4.1819 a script spell focus without a model (the Greater Moonlight Spell Focus, displayId 0) is placed unseen.
        unseen_focus = open_world and g['guid'] in focus_guids
        if (g['map'] not in instance_maps and not open_world) or not t or not (t['displayid'] or unseen_focus) or \
                not g['spawnmask'] & modes or not g['phasemask']:
            continue  # 4.1601 any phase (WorldObject::InSamePhase at the record's phaseMask)
        spawn_mask = g['spawnmask'] & modes if (g['spawnmask'] & modes) != modes else 0
        scripted = g['id'] in scripted_entries or g['guid'] in scripted_guids or t['scriptname'] in PORTED_OBJECT_SCRIPTS or \
            t['scriptname'] in PORTED_QUESTGIVER_SCRIPTS or t['scriptname'] in PORTED_QUESTGIVER_GOSSIP  # 4.1446; 4.1459; 4.1562
        # 4.1633 a ported teleporter: a goober whose gossip menu (data19) the port shows, placed as a gossip object.
        teleporter = t['type'] == GO_GOOBER and t['data19'] and \
            (t['scriptname'] in PORTED_TELEPORTER_SCRIPTS or g['id'] in PORTED_TELEPORTER_ENTRIES)
        scripted = scripted or bool(teleporter)
        go_teleport = g['id'] in GO_TELEPORT_ENTRIES  # 4.1705
        scripted = scripted or go_teleport
        camera = t['type'] == GO_CAMERA and PORTED_CAMERA_EVENTS.get(g['id']) == (g['map'], t['data2']) and g['map'] in port_maps  # P15
        scripted = scripted or camera
        # P15 a plain instance quest goober - no script, AI, event, spell, linked trap, page or gossip; data1 its quest: GameObject::Use
        # GOOBER (GameObject.cpp:1618-1690) is the quest gate, KillCreditGO for the user (and its party) and the autoclose wait,
        # which the runtime's instance goober use carries (questGate, objectiveCredit Object) - the Nerubian Scourge Eggs 193051
        # of Don't Forget the Eggs! 13182 (Azjol-Nerub).
        plain_quest_goober = t['type'] == GO_GOOBER and not open_world and t['data1'] > 0 and not t['scriptname'] and \
            not g['scriptname'] and not t['ainame'] and not any(t['data%d' % i] for i in (2, 7, 10, 12, 19))
        scripted = scripted or plain_quest_goober
        # P15 or a SmartGameObjectAI quest giver's menu before its rows are installed: GameObject::Use QUESTGIVER (GameObject.cpp:
        # 1510-1520) shows data3's gossip menu whatever the script does, and generate_npc_spell_profiles.py installs an object's
        # rows only once this catalog places it (iobjects.pack) - an instance gossip object of no quest (the Gnomeregan Matrix
        # Punchographs 3005-B / C / D: their GOSSIP_SELECT invoker casts of the Blue / Red / Prismatic Punch Card, Data Rescue
        # 2930; the Schematic: Field Repair Bot 74A, the Tablet of Madness, Draconic for Dummies, Kariel Winthalus' remains) was
        # never placed, so never installed.
        smart_menu = t['ainame'] == 'SmartGameObjectAI' and not t['scriptname'] and not g['scriptname']
        gossip_menu = t['data3'] if (scripted or smart_menu) and t['type'] == GO_QUESTGIVER and t['data3'] else t['data19'] if teleporter else 0
        # P16 a GAMEOBJECT_TYPE_TRAP that never acts - no lock, no spell, no diameter (GameObject::Update GO_READY: a trap of
        # diameter 0 searches nothing unless its cooldown is 3, GameObject.cpp:693-700), not a bomb (type 2), no AI or script -
        # whose GO state an installed creature SmartAI row sets (SMART_ACTION_GO_SET_GO_STATE and the like): placed as an unusable
        # stateful object (kind goober, usable false) so the row's state shows - Noxxion's death and instance_maraudon's
        # OnGameObjectCreate on the Corruption Spewer 178570.
        inert_state_trap = t['type'] == GO_TRAP and not open_world and not any(t['data%d' % i] for i in (0, 2, 3)) and \
            t['data4'] != 2 and t['data5'] != 3 and not t['ainame'] and not t['scriptname'] and not g['scriptname'] and \
            (g['guid'] in operated_guids or g['id'] in operated_entries)
        kind = 'door' if t['type'] == GO_DOOR else 'button' if t['type'] == GO_BUTTON else \
            'goober' if go_teleport or camera or inert_state_trap else \
            'questgiver' if teleporter else \
            'questgiver' if t['type'] == GO_QUESTGIVER and (quest_starts[g['id']] or quest_ends[g['id']] or gossip_menu) else \
            'chest' if t['type'] == GO_CHEST else \
            'decorative' if t['type'] in DECORATIVE_TYPES or (t['type'] == GO_SUMMONING_RITUAL and g['id'] in PORTED_INSTANCE_GO_SCRIPTS) else None
        if kind is None:
            continue
        chest = None
        if kind == 'chest':
            chest = instance_chest(t, g, addons.get(g['id'], {}).get('flags', 0), loot, locks or {}, items, templates, carried_events,
                                   reference_loot, trap_summons, event_scripts if 'event_scripts' in script else None,
                                   object_smart_rows) if locks is not None else None
            if chest is not None and not chest.get('lootTable', True):
                report['instanceChestsLootlessCarried'] += 1  # P16 a lootless chest carried (instance_chest)
            if chest is None:
                # P16 a CHEST with no loot at all - lootId 0 (Player::SendLoot fills nothing: Player.cpp:8035 `if (lootid)`) or a lootId without
                # gameobject_loot_template rows (Loot::FillLoot returns false) - is no loot chest in AzerothCore either: its use
                # is its linked trap or its script (the Supply Crates' bugs, the Warpwood Pods' root, the Sealed Tomes). It
                # counts as an instance object the realm does not carry, not as a chest.
                if not loot.get(t['data1']):
                    report['instanceChestsLootless'] = report.get('instanceChestsLootless', 0) + 1
                    report['instanceObjectsRefused'] += 1
                    report.setdefault('instanceObjectsRefusedSpawns', []).append([g['guid'], g['id'], 'lootless'])
                    continue
                report['instanceChestsRefused'] += 1
                # P16 the refused chests by spawn (instance_systems_census re-checks its not-applicable ones against them).
                report.setdefault('instanceChestsRefusedSpawns', []).append([g['guid'], g['id']])
                continue
            # 4.1442 a pool keeps max_limit members spawned (PoolGroup::SpawnObject): its first members by guid, none at an
            # accepted member's spot (the herb and ore pools' alternative nodes share it).
            pool = pooled.get(g['guid'])
            if pool is not None:
                if len(pool_kept[pool]) >= pool_limits[pool] or \
                        any((g['position_x'] - x) ** 2 + (g['position_y'] - y) ** 2 < 4.0 for x, y in pool_kept[pool]):
                    report['instanceChestsPooledOut'] += 1
                    continue
                pool_kept[pool].append((g['position_x'], g['position_y']))
        if kind == 'questgiver' and not teleporter and ((t['scriptname'] and t['scriptname'] not in PORTED_QUESTGIVER_SCRIPTS and
                                      t['scriptname'] not in PORTED_QUESTGIVER_GOSSIP) or g['scriptname'] or
                                     (not (quest_starts[g['id']] or quest_ends[g['id']]) and not gossip_menu)):
            report['instanceQuestGiversRefused'] += 1
            continue
        # 4.1732 a quest-giver object whose spawn starts hidden (a negative spawntimesecs: GameObject::LoadFromDB's
        # m_spawnedByDefault false) shows only when a script respawns it - the realm runs none of those reveal scripts
        # (SmartAI lists 137300 / 472000, the area-trigger SmartAI of 3746 / 3766, instance_blackrock_depths' C++), so it
        # stays out instead of standing permanently.
        if kind == 'questgiver' and not teleporter and g['spawntimesecs'] < 0 and t['scriptname'] not in PORTED_QUESTGIVER_SCRIPTS:
            report['instanceQuestGiversHidden'] = report.get('instanceQuestGiversHidden', 0) + 1
            continue
        # 4.1174 / 4.1442 / 4.1459 / 4.1633 the tilt is the rotation quaternion's x / y (2 asin |(x, y)|).
        # P16 a spawn of 3 degrees or more carries its whole rotation (gameobject.rotation0-3, GameObject::m_localRotation, which
        # Object::BuildMovementUpdate sends packed - UPDATEFLAG_ROTATION - and the client draws the model by): the runtime draws
        # it with that quaternion (EntitySpawner::setGameObjectRotation) instead of refusing it - the Uldaman camp's seats and
        # campfires, the Stratholme street signs, the Gnomeregan buttons and the wall levers of Shadowfang Keep. Below 3 degrees
        # an object stands with its yaw alone.
        tilted = math.degrees(2 * math.asin(min(1.0, math.hypot(g['rotation0'], g['rotation1'])))) >= 3.0
        if g['guid'] >= INSTANCE_OBJECT_ID_BIT or \
                not all(abs(v) < 1e6 for v in (g['position_x'], g['position_y'], g['position_z'])) or not MIN_OBJECT_SIZE <= t['size'] <= 30:  # P16 up to 30: the Cleansing Water Aura (30), the Mimiron pipes (13.33)
            report['instanceObjectsRefused'] += 1
            report.setdefault('instanceObjectsRefusedSpawns', []).append([g['guid'], g['id'], 'size' if not MIN_OBJECT_SIZE <= t['size'] <= 30 else 'position'])
            continue
        record = {'id': INSTANCE_OBJECT_ID_BIT | g['guid'], 'entry': g['id'], 'name': (t['name'] or 'Object')[:96],
                  'displayId': t['displayid'], 'scale': round(t['size'], 4), 'mapId': g['map'],
                  'x': round(g['position_x'], 3), 'y': round(g['position_y'], 3), 'z': round(g['position_z'], 3),
                  'orientation': round(g['orientation'], 4), 'kind': kind}
        if tilted:
            norm = math.sqrt(sum(g['rotation%d' % i] ** 2 for i in range(4))) or 1.0
            record['rotation'] = [round(g['rotation%d' % i] / norm, 6) for i in range(4)]  # P16 x, y, z, w
            report['instanceObjectsTilted'] += 1
        if open_world:
            record['world'] = True
        if unseen_focus and focus_guids[g['guid']]:
            record['event'] = focus_guids[g['guid']]  # 4.1819 it stands while its world event runs
        if open_world and g['guid'] in event_object_guids:
            record['event'] = event_object_guids[g['guid']]  # P15 the Toasting Goblet stands while event 72 runs
        if g['phasemask'] != 1:
            record['phaseMask'] = g['phasemask'] & 0xffffffff  # 4.1601 gameobject.phaseMask (WorldObject::InSamePhase)
        if spawn_mask:
            record['spawnMask'] = spawn_mask  # 4.1452
            report['instanceObjectsByMode'] += 1
        if gossip_menu:
            record['gossipMenuId'] = gossip_menu
        # 4.1466 a ported script's GAMEOBJECT_TYPE_SUMMONING_RITUAL whose GossipHello returns true: used like a goober, the ritual
        # itself (participants, spells) never starting - go_palehoof_sphere.
        ritual = t['type'] == GO_SUMMONING_RITUAL and g['id'] in PORTED_INSTANCE_GO_SCRIPTS
        if (scripted or open_world) and (t['type'] == GO_GOOBER or ritual or go_teleport or camera) and not teleporter:  # 4.1103 a world script target keeps its state
            kind = record['kind'] = 'goober'
            # A scripted goober has real SmartGameObjectAI state even when its
            # player-use lock cannot be resolved locally. Preserve its kind,
            # spawn state, timer, quest gate, and event without claiming that
            # a character can activate it. `usable` remains false below until
            # the Lock.dbc-backed admission succeeds.
        if kind == 'questgiver':
            record['questStarts'] = quest_starts[g['id']][:64]
            record['questEnds'] = quest_ends[g['id']][:64]
            # 4.1562 a ported gossip quest giver of one world event (game_event_gameobject: the Pumpkin Shrine, Hallow's End 12)
            # stands while that event runs (LocalGameplay::questObjectPresent; patch_quest_catalog keeps its quests then).
            if t['scriptname'] in PORTED_QUESTGIVER_GOSSIP:
                member = {r['evententry'] for r in script.get('game_event_gameobject', ()) if r['guid'] == g['guid']}
                if len(member) == 1 and next(iter(member)) > 0:
                    record['event'] = next(iter(member))
            # 4.1817 an open-world event gossip object (event_gossip_objects): it stands while its event runs.
            elif open_world and g['guid'] in gossip_event_guids:
                if gossip_event_guids[g['guid']]:  # 4.1826 event 0: no world event, it always stands
                    record['event'] = gossip_event_guids[g['guid']]
            report['instanceQuestGivers'] += 1
        elif kind == 'chest':
            record.update(chest)
            report['instanceChests'] += 1
        elif kind != 'decorative':
            flags = addons.get(g['id'], {}).get('flags', 0)
            # GameObject::SetGoState at the spawn: READY is closed, ACTIVE and
            # ACTIVE_ALTERNATIVE are open (1).
            record['open'] = g['state'] in (GO_STATE_ACTIVE, GO_STATE_ACTIVE_ALTERNATIVE)
            record['flags'] = flags
            record['autoCloseMs'] = 0 if ritual or go_teleport or camera or inert_state_trap else max(0, min(86400000, t['data3'] if kind == 'goober' else t['data2']))
            # GameObject::Use -> UseDoorOrButton by hand: the reference also
            # lets C++ instance scripts (DoorData) own many unlocked doors,
            # and those sources are not pinned here, so no object is usable
            # by hand yet; the runtime path (and the flags it checks) stands.
            # 3.07: except an object whose own SmartGameObjectAI is installed
            # and whose lock a character opens (data1 door/button, data0 goober).
            record['usable'] = False
            # A goober's own spell (data10), linked trap (data12) or an event
            # with event_scripts rows (data2, Map::ScriptsStart) the realm does not
            # run (4.1164) is not reproduced: such a goober is not used by hand.
            credit_spell = INSTANCE_GOOBER_CREDIT_SPELLS.get(t['data10']) if kind == 'goober' else None  # 4.1760
            summon_spell = INSTANCE_GOOBER_SUMMON_SPELLS.get(t['data10']) if kind == 'goober' else None  # 4.1774
            unsupported_goober = kind == 'goober' and not ritual and not go_teleport and ((t['data10'] and t['data10'] != PORTED_GOOBER_SPELLS.get(g['id']) and not credit_spell and
                                                                                         t['data10'] not in INSTANCE_GOOBER_INERT_SPELLS and  # P15
                                                                                         not summon_spell) or (t['data12'] and t['data12'] not in INSTANCE_GOOBER_INERT_TRAPS) or
                                                       (t['data2'] and t['data2'] in event_scripts and t['data2'] not in carried_events))
            if scripted and locks is not None and not unsupported_goober:
                lock = object_lock(0 if ritual or go_teleport else t['data0'] if kind == 'goober' else t['data1'], locks)  # 4.1466 a ritual has no lock; 4.1705 a spellcaster's data0 is its spell
                if lock is None and g['id'] in PORTED_SPELL_LOCKS:
                    lock = (True, 0)  # 4.1567
                if lock is not None:
                    record['usable'] = True
                    if credit_spell:  # 4.1760 the goober's data10 credit at the user
                        record['useSpell'] = {'spellId': t['data10'], 'targetSelf': True, 'castMs': 0, 'consume': False,
                                              'cooldownMs': 0, 'credits': list(credit_spell)}
                    if summon_spell:  # 4.1774 the goober's data10 summon beside the user
                        record['useSpell'] = {'spellId': t['data10'], 'castMs': 0, 'consume': False, 'cooldownMs': 0, **summon_spell}
                    if lock[1]:
                        record['keyItem'] = lock[1]
                    report['scriptedObjectsUsable'] += 1
                else:
                    report['scriptedObjectsSkillLocked'] += 1
            elif scripted and kind == 'goober' and locks is None:
                report['scriptedObjectsLockUnresolved'] += 1
            if kind == 'goober':
                # GAMEOBJECT_TYPE_GOOBER: questId (data1: usable while that quest
                # is incomplete) and the event it informs (data2).
                # 4.1472 a ritual's data1 / data2 are its spells, not a quest gate and an event.
                record['questId'] = 0 if ritual or go_teleport or camera or inert_state_trap else t['data1']  # P15 a camera's data1 is its cinematic
                record['eventId'] = 0 if ritual or go_teleport or inert_state_trap else t['data2']  # P16 a trap's data1 / data2: level, diameter
                if record['usable'] and (t['data2'] in carried_events or camera):  # P15 the camera's ported ProcessEvent
                    record['useEvent'] = t['data2']  # 4.1164 GameObject::Use: ScriptsStart(goober.eventId, player, this)
        out.append(record)
    # 2.97: whether every instance spawn of the entry is carried - an entry
    # search (SMART_TARGET_GAMEOBJECT_DISTANCE, CLOSEST_GAMEOBJECT) then finds
    # what the reference finds.
    spawned, carried = Counter(), Counter(r['entry'] for r in out)
    for g in script['gameobject']:
        if (g['map'] in instance_maps or g['id'] in world[1]) and g['spawnmask'] & ((map_modes or {}).get(g['map'], 1) if g['map'] in instance_maps else 1) and \
                g['phasemask']:  # 4.1601 every phase's spawn counts, as the reference's entry search finds it
            spawned[g['id']] += 1
    for r in out:
        r['entryComplete'] = carried[r['entry']] == spawned[r['entry']]
    return out


GO_ACTIONS = {9, 99, 104, 105, 106, 118}
GO_TARGET_GUID, GO_TARGET_DISTANCE, GO_TARGET_CLOSEST, GO_TARGET_SELF = 14, 15, 20, 1
GO_TARGET_RANGE = 13  # P14 SMART_TARGET_GAMEOBJECT_RANGE (an entry within a range of the script's object)


def operated_objects(include: Path):
    """2.97: the object spawn guids and entries an installed creature row
    operates (the generated SmartAI rows: action, target, t1)."""
    guids, entries = set(), set()
    for name in ('local_npc_spell_profiles_generated.inc', 'local_npc_spell_lists_generated.inc',
                 'local_go_smart_profiles_generated.inc', 'local_go_smart_lists_generated.inc'):
        path = include / name
        if not path.exists():
            continue
        for line in path.read_text().splitlines():
            if not line.startswith('{'):
                continue
            f = [v.strip().rstrip('uf') for v in line[1:].split(',')[:23]]
            action, target, t1 = int(f[14]), int(f[21]), int(float(f[22]))
            if action not in GO_ACTIONS:
                continue
            if target == GO_TARGET_SELF and name.startswith('local_go_smart_profiles'):
                # 3.07: an object script operating its own object.
                owner = int(f[0])
                (entries if owner > 0 else guids).add(abs(owner))
            elif target in (GO_TARGET_GUID, GO_TARGET_DISTANCE, GO_TARGET_CLOSEST):
                (guids if target == GO_TARGET_GUID else entries).add(t1)
    return guids, entries


def door_rules(include: Path):
    """2.98: the (map, door entry) pairs the instance scripts' DoorData
    drives (local_instance_doors_generated.inc, patch_instance_scripts.py)."""
    path = include / 'local_instance_doors_generated.inc'
    if not path.exists():
        return set()
    return {tuple(int(v.rstrip('u')) for v in line.strip().strip('{},').split(','))[:2]
            for line in path.read_text().splitlines() if line.startswith('{')}


def mark_blocking(records, include: Path):
    """A door blocks while closed only when the realm can open it: a
    character by hand, an installed creature row, or (2.98) its instance
    script's DoorData through a boss state. A door only other C++ instance
    code or an object script opens is shown but lets characters through
    (documented deviation)."""
    guids, entries = operated_objects(include)
    ruled = door_rules(include)
    for r in records:
        if r['kind'] == 'door':
            r['blocking'] = bool(r.get('usable') or (r['id'] & ~INSTANCE_OBJECT_ID_BIT) in guids or r['entry'] in entries or
                                 (r['mapId'], r['entry']) in ruled)


def harder_mode_spawn_entries(include: Path):
    """4.1442 the entries of the spawns only a harder spawn mode has (local_spawn_difficulty_generated.inc rows whose
    last field, in the catalog, is 0): the runtime places them in that mode (4.1054), given a definition."""
    path = include / 'local_spawn_difficulty_generated.inc'
    if not path.exists():
        return set()
    out = set()
    for line in path.read_text().splitlines():
        if line.startswith('{'):
            fields = line.strip().strip('{},').split(',')
            if fields[-1].rstrip('u') == '0':
                out.add(int(fields[2].rstrip('u')))
    return out


def harder_mode_definitions(npcs, items, include: Path, report):
    """4.1442 Creature::InitEntry of a spawn only a heroic / 25-player mode has (Skar'this the Heretic, Prospector Loren,
    Randy Whizzlesprocke and the heroic Steamvault and Utgarde prisoners): the definitions the catalog lacks, compiled as
    patch_untyped_catalog.py compiles its creatures (import_world_catalog.npc_record, the faction lists' hostility, the
    compiler's loot selection). Returns whether npcs changed."""
    wanted = sorted(e for e in harder_mode_spawn_entries(include) if e not in npcs)
    if not wanted:
        return False
    from import_world_catalog import npc_record, NEUTRAL_FACTIONS, AGGRESSIVE_FACTIONS
    from patch_untyped_catalog import compiler_loot
    from patch_vehicle_catalog import load_tables as load_world
    tables = load_world(HERE / 'world_source_sql.tar.gz')
    templates = {r['entry']: r for r in tables['creature_template']}
    stats = {(r['level'], r['class']): r for r in tables['creature_classlevelstats']}
    models = {}
    for r in sorted(tables['creature_template_model'], key=lambda r: r['idx']):
        if r['creaturedisplayid']:
            models.setdefault(r['creatureid'], r)
    model_info = {r['displayid']: r for r in tables['creature_model_info']}
    immunities = {r['id']: r for r in tables['creature_immunities']}
    resistances = defaultdict(lambda: [0] * 6)
    for r in tables['creature_template_resistance']:
        if 1 <= r['school'] <= 6:
            resistances[r['creatureid']][r['school'] - 1] = max(0, min(65535, r['resistance'] or 0))
    direct = defaultdict(list)
    for r in tables['creature_loot_template']:
        if r['item'] > 0 and not r['reference'] and r['lootmode'] & 1:
            direct[r['entry']].append(r)
    spawntime = {}
    for c in tables['creature']:
        if c['id1'] in wanted:
            spawntime[c['id1']] = min(spawntime.get(c['id1'], 300), max(15, c['spawntimesecs']))
    added = 0
    for e in wanted:
        t = templates.get(e)
        if not t or e not in models or t['flags_extra'] & 0x80 or t['vehicleid']:
            report['harderModeDefinitionsRefused'] += 1
            continue
        hostile = t['faction'] in NEUTRAL_FACTIONS | AGGRESSIVE_FACTIONS and not t['npcflag']
        npcs[e] = npc_record(e, t, stats, models, model_info, immunities, resistances, min(300, spawntime.get(e, 300)), hostile=hostile,
                             aggressive_faction=t['faction'] in AGGRESSIVE_FACTIONS, quest_giver=bool(t['npcflag'] & 2),
                             loot=compiler_loot(t, direct, set(), set(items)) if hostile else [])
        added += 1
    report['harderModeDefinitionsAdded'] = added
    return bool(added)


def write_instance_objects(catalog: Path, records):
    """iobjects.pack (keyed by id) and iobjects.idx: a sorted list of
    (id, map, x, y, z) the catalog keeps in memory for its range queries."""
    write_pack(catalog / 'iobjects.pack', {r['id']: r for r in records})
    rows = sorted((r['mapId'], r['id'], r['x'], r['y'], r['z']) for r in records)
    with (catalog / 'iobjects.idx').open('wb') as f:
        f.write(struct.pack('<8sII', IOBJECT_MAGIC, len(rows), 20))
        for mapid, oid, x, y, z in rows:
            f.write(struct.pack('<IIfff', oid, mapid, x, y, z))


def merge_instance_gossip(catalog: Path, include: Path, script):
    """Attach a scripted QUESTGIVER object's pinned data3 gossip menu to its spawn.

    This narrow data closure does not need client DBCs or Lock.dbc; it updates
    only already-carried instance placements and preserves every other field.
    """
    templates = {r['entry']: r for r in script['gameobject_template']}
    spawns = {r['guid']: r for r in script['gameobject']}
    scripted_entries, scripted_guids = object_script_owners(include)
    records = list(read_pack(catalog / 'iobjects.pack').values())
    changed = 0
    owners = set()
    for record in records:
        guid = record['id'] & ~INSTANCE_OBJECT_ID_BIT
        spawn = spawns.get(guid)
        template = templates.get(record['entry'])
        scripted = bool(spawn and (record['entry'] in scripted_entries or guid in scripted_guids))
        menu = template['data3'] if scripted and template and template['type'] == GO_QUESTGIVER else 0
        before = record.get('gossipMenuId', 0)
        if menu:
            record['gossipMenuId'] = menu
            owners.add(record['entry'])
        else:
            record.pop('gossipMenuId', None)
        changed += before != menu
    if changed:
        write_instance_objects(catalog, records)
    fingerprint = refresh_manifest(catalog)
    return {'changed': changed, 'gossipObjects': sum(1 for r in records if r.get('gossipMenuId')),
            'gossipEntries': len(owners), 'fingerprint': fingerprint}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dbc', type=Path, help='client DBFilesClient (DungeonEncounter.dbc)')
    parser.add_argument('--catalog', type=Path, default=ROOT / 'assets/local_realm/catalog')
    parser.add_argument('--include', type=Path, default=ROOT / 'include/game')
    parser.add_argument('--report', type=Path, default=ROOT / 'tools/tests/fixtures/INSTANCE_CATALOG_REPORT.json')
    parser.add_argument('--gossip-owners-only', action='store_true',
                        help='merge pinned instance GO gossip menus without client DBCs')
    args = parser.parse_args()

    if args.gossip_owners_only:
        script = load(HERE / 'world_script_source_sql.tar.gz', ('gameobject', 'gameobject_template'))
        result = merge_instance_gossip(args.catalog, args.include, script)
        report = json.loads(args.report.read_text()) if args.report.exists() else {}
        report.update(result)
        args.report.write_text(json.dumps(report, indent=2, sort_keys=True) + '\n')
        print(json.dumps(result))
        return
    if args.dbc is None:
        parser.error('--dbc is required unless --gossip-owners-only is selected')

    world = load(HERE / 'world_source_sql.tar.gz', ('creature', 'creature_template', 'creature_loot_template', 'instance_template'))
    script = load(HERE / 'world_script_source_sql.tar.gz', ('reference_loot_template', 'gameobject', 'gameobject_template',
                                                           'gameobject_template_addon', 'event_scripts',
                                                           'smart_scripts', 'game_event_gameobject',  # 4.1103
                                                           # 3.09: the instance quest givers and chests
                                                           'gameobject_queststarter', 'gameobject_questender', 'gameobject_loot_template',
                                                           'pool_gameobject'))  # 4.1442 the gathering nodes' pools
    encounters_sql = load(INSTANCE_ARCHIVE, ('instance_encounters',), INSTANCE_SHA256)['instance_encounters']
    with tempfile.TemporaryDirectory() as directory, tarfile.open(HERE / 'vendor_source_sql.tar.gz') as tar:
        tar.extract('conditions.sql', directory, filter='data')
        conditions = list(sql_rows(Path(directory) / 'conditions.sql', 'conditions'))
    dbc = dbc_rows(args.dbc / 'DungeonEncounter.dbc')
    maps = dbc_rows(args.dbc / 'Map.dbc')
    report = Counter()

    # Encounters: DungeonEncounter.dbc rows instance_encounters credits.
    encounters = []
    for r in sorted(encounters_sql, key=lambda r: r['entry']):
        row = dbc.get(r['entry'])
        if row is None or r['credittype'] not in (0, 1) or not r['creditentry']:
            report['encountersRefused'] += 1
            continue
        mapid, difficulty, bit = row[1], row[2], row[4]
        if bit > 31 or difficulty > 3 or mapid not in maps:
            report['encountersRefused'] += 1
            continue
        encounters.append((r['entry'], mapid, difficulty, bit, r['credittype'], r['creditentry']))
    lines = ['// Generated by tools/local_realm/patch_instance_catalog.py - do not edit.',
             '// {DungeonEncounter id, map, difficulty, bit, creditType (0 kill, 1 spell), creditEntry}']
    lines += [f'{{{e}u,{m}u,{d}u,{b}u,{t}u,{c}u}},' for e, m, d, b, t, c in sorted(encounters, key=lambda e: (e[1], e[2], e[4], e[5], e[0]))]
    (args.include / 'local_instance_encounters_generated.inc').write_text('\n'.join(lines) + '\n')

    # Respawn times of the catalog's instance spawns.
    instance_maps = {r['map'] for r in world['instance_template']} | {m for m, row in maps.items() if row[2] in (1, 2)}
    spawntimes = {c['guid']: c['spawntimesecs'] for c in world['creature']}
    respawns = []
    for (mapid, _, _), rows in read_spawns(args.catalog).items():
        if mapid not in instance_maps:
            continue
        for s in rows:
            seconds = spawntimes.get(s[0])
            if seconds is None:
                continue
            respawns.append((s[0], max(MIN_RESPAWN, min(MAX_RESPAWN, seconds))))
    respawns.sort()
    lines = ['// Generated by tools/local_realm/patch_instance_catalog.py - do not edit.',
             '// {spawn guid, respawn seconds}: creature.spawntimesecs of the catalog spawns on instance maps.']
    lines += [f'{{{g}u,{s}u}},' for g, s in respawns]
    (args.include / 'local_instance_respawns_generated.inc').write_text('\n'.join(lines) + '\n')

    # 3.00 MapDifficulty.dbc (normal difficulty) of the instance maps: the
    # global reset period (InstanceSaveMgr: resetTime rounded down to whole
    # days, at least one; 0 = never) and the player cap; Map.dbc's raid flag.
    difficulty_rows = dbc_rows(args.dbc / 'MapDifficulty.dbc')
    rules = []
    for row in difficulty_rows.values():
        mapid, difficulty, reset, players = row[1], row[2], row[20], row[21]
        if difficulty or mapid not in instance_maps or mapid not in maps:
            continue
        days = max(1, reset // 86400) if reset else 0
        rules.append((mapid, days, players, 1 if maps[mapid][2] == 2 else 0))
    rules.sort()
    lines = ['// Generated by tools/local_realm/patch_instance_catalog.py - do not edit.',
             '// {map, reset period in days (0 never), MapDifficulty.MaxPlayers, raid}: MapDifficulty.dbc difficulty 0.']
    lines += [f'{{{m}u,{d}u,{p}u,{r}u}},' for m, d, p, r in rules]
    (args.include / 'local_instance_map_rules_generated.inc').write_text('\n'.join(lines) + '\n')
    report['mapRules'] = len(rules)
    report['resettingMaps'] = sum(1 for r in rules if r[1])

    # 3.00 CREATURE_FLAG_EXTRA_INSTANCE_BIND (flags_extra 0x1): a kill binds
    # the players of a raid or heroic instance permanently (Unit::Kill ->
    # InstanceMap::PermBindAllPlayers). The flagged creatures spawned on an
    # instance map.
    flagged = {t['entry'] for t in world['creature_template'] if t['flags_extra'] & 0x1}
    binders = sorted({c['id1'] for c in world['creature'] if c['map'] in instance_maps and c['id1'] in flagged})
    lines = ['// Generated by tools/local_realm/patch_instance_catalog.py - do not edit.',
             '// creature entries with CREATURE_FLAG_EXTRA_INSTANCE_BIND spawned on an instance map; sorted.']
    lines += [f'{e}u,' for e in binders]
    (args.include / 'local_instance_bind_creatures_generated.inc').write_text('\n'.join(lines) + '\n')
    report['instanceBindCreatures'] = len(binders)

    # 3.01 Player::Satisfy: the normal-difficulty access rules (level range,
    # quests, items, achievements) and MapDifficulty.dbc's own error text.
    access = load(ACCESS_ARCHIVE, ('dungeon_access_template', 'dungeon_access_requirements'), ACCESS_SHA256)
    dbc_text = {}
    mapdiff_data = (args.dbc / 'MapDifficulty.dbc').read_bytes()
    _, count, fields, size, _ = struct.unpack_from('<4sIIII', mapdiff_data)
    strings = mapdiff_data[20 + count * size:]
    for row in difficulty_rows.values():
        if row[2] == 0 and row[3]:
            dbc_text[row[1]] = strings[row[3]:strings.index(b'\0', row[3])].decode('utf-8')
    templates = {t['id']: t for t in access['dungeon_access_template'] if t['difficulty'] == 0 and t['map_id'] in instance_maps}
    lines = ['// Generated by tools/local_realm/patch_instance_catalog.py - do not edit.',
             '// {map, min level, max level, MapDifficulty.dbc AreaTriggerText (difficulty 0)}: dungeon_access_template difficulty 0.']
    for t in sorted(templates.values(), key=lambda t: t['map_id']):
        lines.append('{%du,%du,%du,%s},' % (t['map_id'], t['min_level'] or 0, t['max_level'] or 0, json.dumps(dbc_text.get(t['map_id'], ''))))
    (args.include / 'local_instance_access_generated.inc').write_text('\n'.join(lines) + '\n')
    lines = ['// Generated by tools/local_realm/patch_instance_catalog.py - do not edit.',
             '// {map, type (0 achievement, 1 quest, 2 item), id, faction (0 Alliance, 1 Horde, 2 both), leader only, note}: dungeon_access_requirements of the rows above.']
    requirements = []
    for r in access['dungeon_access_requirements']:
        t = templates.get(r['dungeon_access_id'])
        if t is None:
            continue
        requirements.append((t['map_id'], r['requirement_type'], r['requirement_id'], r['faction'], r['leader_only'], r['requirement_note'] or ''))
    for m, kind, rid, faction, leader, note in sorted(requirements):
        lines.append('{%du,%du,%du,%du,%du,%s},' % (m, kind, rid, faction, leader, json.dumps(note)))
    (args.include / 'local_instance_access_requirements_generated.inc').write_text('\n'.join(lines) + '\n')
    report['accessTemplates'] = len(templates)
    report['accessRequirements'] = len(requirements)

    # Boss loot: the rolled table of every catalog creature an encounter credits.
    npcs = read_pack(args.catalog / 'npcs.pack')
    items = read_pack(args.catalog / 'items.pack')
    templates = {r['entry']: r for r in world['creature_template']}
    creature_loot, reference_loot = defaultdict(list), defaultdict(list)
    for r in world['creature_loot_template']:
        creature_loot[r['entry']].append(r)
    for r in script['reference_loot_template']:
        reference_loot[r['entry']].append(r)
    conditioned = {kind: {(c['sourcegroup'], c['sourceentry']) for c in conditions if c['sourcetypeorreferenceid'] == kind}
                   for kind in (CONDITION_CREATURE_LOOT, CONDITION_REFERENCE_LOOT)}
    changed = harder_mode_definitions(npcs, items, args.include, report)  # 4.1442
    bosses = sorted({c for _, _, _, _, t, c in encounters if t == 0 and c in npcs} | (SCRIPT_BOSSES_WITHOUT_ENCOUNTER & set(npcs)))
    report['scriptBossesWithoutEncounter'] = sorted(SCRIPT_BOSSES_WITHOUT_ENCOUNTER & set(npcs))
    for entry in sorted(npcs):
        npc = npcs[entry]
        before = (npc.get('lootTable'), npc.get('lootRefs'))
        npc.pop('lootTable', None)
        npc.pop('lootRefs', None)
        if entry in bosses and templates.get(entry, {}).get('lootid'):
            table = loot_rows(creature_loot.get(templates[entry]['lootid'], ()), conditioned[CONDITION_CREATURE_LOOT], report)
            refs, pending, depth = {}, [(r['reference'], 1) for r in table if 'reference' in r], {}
            ok = True
            while pending:
                ref, level = pending.pop()
                if ref in refs:
                    continue
                if level > MAX_REFERENCE_DEPTH or ref not in reference_loot:
                    ok = False
                    break
                refs[ref] = loot_rows(reference_loot[ref], conditioned[CONDITION_REFERENCE_LOOT], report)
                pending += [(r['reference'], level + 1) for r in refs[ref] if 'reference' in r]
            # A reference whose every row was left out (conditioned, another
            # loot mode) yields nothing; drop it and the rows naming it.
            while True:
                empty = {k for k, v in refs.items() if not v}
                if not empty:
                    break
                report['emptyReferencesDropped'] += len(empty)
                for k in empty:
                    del refs[k]
                table = [r for r in table if r.get('reference') not in empty]
                for k in refs:
                    refs[k] = [r for r in refs[k] if r.get('reference') not in empty]
            rows_ok = ok and table and len(table) <= MAX_LOOT_ROWS and all(len(v) <= MAX_LOOT_ROWS for v in refs.values()) and \
                all(r.get('itemId', 0) in items for v in [table] + list(refs.values()) for r in v if 'itemId' in r)
            if rows_ok:
                npc['lootTable'] = table
                if refs:
                    npc['lootRefs'] = {str(k): v for k, v in sorted(refs.items())}
                if len(encode(npc)) > MAX_RECORD_BYTES:
                    npc.pop('lootTable')
                    npc.pop('lootRefs', None)
                    report['bossLootRefused'] += 1
                else:
                    report['bossLootTables'] += 1
                    report['bossLootReferences'] += len(refs)
            else:
                report['bossLootRefused'] += 1
        elif entry in bosses:
            # P16 a credited boss without a loot table (creature_template.lootid 0: Unit::Kill fills nothing, Unit.cpp:14069 - its
            # encounter's loot is elsewhere, a chest or its members: Anger'rel 9035, Grimstone 10096, Barnes 16812, the Illidari Council
            # 23426, Majordomo 12018, Malygos 28859, Kologarn 32930, Deathbringer Saurfang 37813).
            report['bossLootNone'] += 1
        if before != (npc.get('lootTable'), npc.get('lootRefs')):
            changed += 1
    if changed:
        write_pack(args.catalog / 'npcs.pack', npcs)
    report['scriptedObjectsUsable'] = report['scriptedObjectsSkillLocked'] = 0
    from extract_lock_rows import read_lock_dbc
    locks = read_lock_dbc((args.dbc / 'Lock.dbc').read_bytes())
    from patch_gossip_catalog import keyed_pack_index
    catalog_items = set(keyed_pack_index(args.catalog / 'items.pack')[1]) if (args.catalog / 'items.pack').exists() else set()
    # 4.1103 the open-world spawns SmartAI rows reach, unless the catalog places them already.
    from patch_quest_catalog import reviewed_object_spawns, QUEST_OBJECT_ID_BIT
    reviewed = reviewed_object_spawns()
    # 4.1725 qobjects.pack is the previous regen's output. Its smartLoot chests (patch_quest_catalog 4.1717) yield to the
    # world script objects (patch_quest_catalog.world_script_object_guids), so they must not push a spawn out here: that
    # feedback flipped the Azsharite Formations (and 3602) between iobjects and nothing on every second regen.
    from patch_quest_catalog import read_pack as _read_pack
    quest_guids = {k & ~QUEST_OBJECT_ID_BIT for k, r in _read_pack(args.catalog / 'qobjects.pack').items()
                   if not r.get('smartLoot')} if (args.catalog / 'qobjects.pack').exists() else set()
    world_targets = world_script_targets(script, instance_maps, lambda g: g['guid'] in quest_guids or (
        g['map'], g['id'], round(g['position_x'], 2), round(g['position_y'], 2), round(g['position_z'], 2)) in reviewed)
    # 4.1442 the chest traps that summon (patch_quest_catalog.chest_trap_summons, Spell.dbc / SummonProperties.dbc).
    from patch_quest_catalog import Factions, chest_trap_summons, load_inert_dummy_spells
    factions = Factions(args.dbc)
    load_inert_dummy_spells({'smart_scripts': script['smart_scripts'], 'conditions': conditions}, factions)
    # 4.1452 the spawn modes of each instance map (MapDifficulty.dbc: bit = difficulty), for the objects' spawn masks.
    map_modes = defaultdict(int)
    for row in difficulty_rows.values():
        map_modes[row[1]] |= 1 << row[2]
    trap_summons = chest_trap_summons(factions)
    trap_summons.update({k: v for k, v in random_target32_trap_summons(factions).items() if k not in trap_summons})  # P16
    objects = instance_objects(script, instance_maps, report, args.include, locks, catalog_items, world_targets,
                               trap_summons, map_modes)
    report['worldScriptObjects'] = sum(1 for o in objects if o.get('world'))
    mark_blocking(objects, args.include)
    write_instance_objects(args.catalog, objects)
    # P16 the shared tables the instance chests name, merged into oloot.pack (patch_quest_catalog keeps the ids iobjects.pack
    # names when it rewrites the pack).
    if INSTANCE_SHARED_LOOT or (args.catalog / 'oloot.pack').exists():
        shared = read_pack(args.catalog / 'oloot.pack') if (args.catalog / 'oloot.pack').exists() else {}
        named = {o['lootId'] for o in objects if 'lootId' in o}
        shared.update({k: v for k, v in INSTANCE_SHARED_LOOT.items() if k in named})
        write_pack(args.catalog / 'oloot.pack', dict(sorted(shared.items())))
        report['instanceSharedLootTables'] = len(named)
    fingerprint = refresh_manifest(args.catalog)

    by_difficulty = Counter(d for _, _, d, _, _, _ in encounters)
    placed = sum(1 for _, _, d, _, t, c in encounters if d == 0 and t == 0 and c in npcs)
    # 4.1452 the kill encounters of every difficulty whose creature (its normal entry: Creature::GetEntry) the catalog has,
    # and the spell-credit encounters (SPELL_ATTR0_CU_ENCOUNTER_REWARD).
    report['killEncountersWithCatalogCreatureByDifficulty'] = {str(k): v for k, v in sorted(Counter(
        d for _, _, d, _, t, c in encounters if t == 0 and c in npcs).items())}
    report['spellCreditEncounters'] = sum(1 for _, _, _, _, t, _ in encounters if t == 1)
    out = {'instanceObjects': len(objects), 'instanceObjectKinds': dict(sorted(Counter(o['kind'] for o in objects).items())),
           'usableInstanceObjects': sum(1 for o in objects if o.get('usable')),
           'blockingDoors': sum(1 for o in objects if o.get('blocking')), 'encounters': len(encounters), 'encountersByDifficulty': {str(k): v for k, v in sorted(by_difficulty.items())},
           'normalKillEncountersWithCatalogCreature': placed, 'instanceSpawnRespawns': len(respawns),
           'bosses': len(bosses), **{k: v for k, v in sorted(report.items())}, 'fingerprint': fingerprint,
           'gameplayVerified': 0}
    args.report.write_text(json.dumps(out, indent=2, sort_keys=True) + '\n')
    print(json.dumps(out))


if __name__ == '__main__':
    main()
