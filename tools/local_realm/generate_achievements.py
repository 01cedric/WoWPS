#!/usr/bin/env python3
"""Achievements (4.876).

AchievementMgr keeps each character's criteria progress (Achievement_Criteria.dbc:
a type, its asset and the quantity to reach) and completes an achievement
(Achievement.dbc) when IsCompletedAchievement finds its criteria done - all of
them, or Minimum_Criteria of them, those of the Shares_Criteria achievement
when it names one; a COUNTER achievement (a statistic) never completes.

This tool copies the client Achievement.dbc / Achievement_Criteria.dbc
(build 12340) and marks each criteria row the realm can follow: of a type the
realm counts, not timed (4.1895: or timed with a start the realm carries), whose additional requirements are none or BG_MAP (3,
CanUpdateCriteria's map), not in the pinned AzerothCore disables (sourceType 4)
and with no achievement_criteria_data row other than NONE (0), S_AREA (6, the
player's area) or MAP_ID (20); KILL_CREATURE, WIN_BG, WIN_ARENA and a counted
WIN_DUEL only with a row (LoadAchievementCriteriaData). Realm-first
achievements (flags 0x100 / 0x200) are left out. Output
include/game/local_achievements_generated.inc:

    #ifdef LOCAL_ACHIEVEMENTS          {id, faction, map, category, points, flags, minCriteria, sharesCriteria}
    #ifdef LOCAL_ACHIEVEMENT_CRITERIA  {id, achievement, type, asset, quantity, flags, dataKind, dataValue, followed,
                                        difficulty (0xff any), maxPlayers (0 any), instanceCheck,
                                        timedType, timedMisc, timeLimit (4.1895, 0 when not timed)}
        (4.1637 MAP_DIFFICULTY 12, MAP_PLAYER_COUNT 14 and the INSTANCE_SCRIPT 18 rows of INSTANCE_CHECKS)
    #ifdef LOCAL_ACHIEVEMENT_QUEST_ZONES {quest, zone}  (quest_template.QuestSortID > 0, for type 11)
    #ifdef LOCAL_ACHIEVEMENT_REWARDS   {achievement, titleBitAlliance, titleBitHorde, item, sender, subject, body}
        (4.878 achievement_reward; the titles as CharTitles.dbc bit_index)

sorted by their first column. A rerun writes the same file.

Usage: generate_achievements.py <client dbc directory> <azerothcore checkout>
"""
from __future__ import annotations
import argparse
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from import_azerothcore import sql_rows  # noqa: E402
from generate_item_use_spells import item_rows  # noqa: E402,F401
import tarfile  # noqa: E402
import tempfile  # noqa: E402

PIN = '4e80596cdaa21fa31830522f6f2d7ed8750bfffd'
# AchievementCriteriaTypes the realm counts (local_achievements.hpp).
FOLLOWED = {0, 1, 5, 7, 8, 9, 11, 20, 27, 32, 34, 36, 40, 41, 42, 43, 46, 47, 48, 57, 62, 65, 67, 68, 72, 76, 77,  # 4.877 43, 4.879 41 68
            16, 17, 26, 54, 59, 60, 61, 63, 66, 86, 87, 88, 89, 93, 94, 107, 108, 115,  # 4.880
            31, 35, 52, 53, 113,  # 4.887
            28, 69,  # 4.1637 BE_SPELL_TARGET, BE_SPELL_TARGET2 (Spell::DoAllEffectOnTarget of a creature spell or encounter credit)
            24}  # 4.1652 FALL_WITHOUT_DYING (Player::HandleFall)
# P15 CAST_SPELL (29) criteria of the spells the runtime casts for the character (the rest of the type stays unfollowed):
# Turkinator Credit 62021, which spell_pilgrims_bounty_turkey_tracker casts at the 40th Turkey Tracker stack (the runtime's
# turkeyTrackerHit, local_npc_smart.inc).
RUNTIME_CAST_SPELLS = {62021}
# P15 CAST_SPELL2 (110) criteria of the spells the runtime casts for the character, and their SPELL_CASTER timed start (5) of the
# same spell: Give Torch 45280 (spell_midsummer_torch_catch, the juggling torches' catch - Torch Juggler 272, 40 in 15 s).
RUNTIME_CAST_SPELLS2 = {45280}
# AchievementMgr achievIdByArenaSlot: DEATH counted only in an arena of that size.
ARENA_DEATHS = {1057, 1107, 1108}
# LoadAchievementCriteriaData: these types count only with an achievement_criteria_data row (WIN_DUEL with a count).
NEEDS_DATA = {0, 1, 32, 24}  # 4.1652 24: AchievementMgr skips FALL_WITHOUT_DYING without a criteria data set
# 4.1637 INSTANCE_SCRIPT (18) rows whose InstanceScript::CheckAchievementCriteriaMeet the realm answers
# (localInstanceCriteriaMeet in local_achievements.hpp): instance_naxxramas' The Dedicated Few / Subtraction
# (GetPlayersCountExceptGMs below 9 / 21); localInstanceCriteriaMeet carries the same ids.
INSTANCE_CHECKS = {6802, 7608, *range(7146, 7159),  # The Dedicated Few / Subtraction (10 player): below 9
                   7609, *range(7159, 7173),  # (25 player): below 21
                   # 4.1871 instance_obsidian_sanctum's Less Is More (player count) and the flags the ported scripts keep
                   # (LocalCreatureAI::setInstanceCriteria): Twilight Assist / Duo / Zone, She Deep Breaths More, Earth, Wind &
                   # Fire, and instance_naxxramas' Momma Said Knock You Out, The Safety Dance, Spore Loser, The Hundred Club,
                   # Shocking!, Just Can't Get Enough, And They Would All Go Down Together.
                   522, *range(7185, 7192), *range(7328, 7334), 12566, 12569, 12018, 12019,
                   7265, 7549, 7264, 7548, 7612, 7613, 7567, 7568, 7604, 7605, 7614, 7615, 7600, 7601,
                   # 4.1877 instance_ulduar's Champion / Conqueror of Ulduar (C_OF_ULDUAR_MASK, a death while a boss is in
                   # combat) and instance_naxxramas' The Immortal / The Undying (IMMORTAL_FAIL plus every other boss DONE).
                   10042, 10352, 10342, 10355, 10340, 10353, 10341, 10354, 10598, 10599, 10348, 10357, 10351, 10363,
                   10439, 10719, 10403, 10404, 10582, 10583, 10347, 10361, 10349, 10362, 10350, 10364,
                   7616, 7617, 13233, 13237, 13234, 13238, 13235, 13239, 13236, 13240,
                   # 4.1895 instance_icecrown_citadel: Boned (Marrowgar's spikes), Dances with Oozes (Rotface), Nausea... (Putricide),
                   # and the Lana'thel kill criteria answered by the map size (GetMaxPlayers 10 / 25); instance_halls_of_lightning's
                   # Shatter Resistant (Volkhan) and Lightning Struck (Bjarngrim); instance_utgarde_pinnacle's The Incredible Hulk
                   # (Svala) and My Girl Loves to Skadi All the Time (Grauf).
                   12775, 12962, 13393, 13394, 12984, 12966, 12985, 12983, 12987, 12968, 12988, 12981, 13340, 13360,
                   7321, 6835, 7322, 7595,
                   # 4.1899 instance_icecrown_citadel's Orb Whisperer (the council's DamageDealt over RAID_MODE(23000, 25000))
                   13033, 12969, 13034, 13032,
                   # 4.1899 instance_violet_hold's Defenseless (the seal at 100 %) and A Void Dance / Dehydration (DATA_ACHIEV from
                   # Zuramat and Ichoron), instance_forge_of_souls' Soul Power (4 living fragments) and Three Faced (the Devourer's
                   # GetData(1)), instance_pit_of_saron's Doesn't Go to Eleven (Garfrost's Permafrost stacks).
                   6803, 7320, 7587, 12752, 12976, 12993,
                   # instance_trial_of_the_crusader's Upper Back Pain (snobolds on their characters) and Three Sixty Pain Spike
                   # (two living Mistresses of Pain) - the heroic attempt tributes are not (the local raid runs normal mode).
                   11779, 11780, 11801, 11802, 11838, 11839, 11861, 11862,
                   # 4.1900 instance_halls_of_stone's Brann Spankin' New (DATA_BRANN_ACHIEVEMENT: PortBrannHallsOfStone)
                   7590,
                   # instance_utgarde_keep's On The Rocks (no Frost Tomb killed) and instance_halls_of_stone's Abuse the Ooze
                   # (five Iron Sludges for Sjonnir).
                   7231, 7593,
                   # instance_onyxias_lair's Many Whelps! Handle It! (ManyWhelpsCounter: the egg traps her port keeps)
                   12565, 12568,
                   # instance_utgarde_pinnacle's King's Bane (DATA_YMIRON_ACHIEVEMENT, set at Ymiron's reset)
                   7598,
                   # instance_oculus' Amber / Emerald / Ruby Void (no drake of the kind at Eregos' pull) and instance_eye_of_eternity's
                   # A Poke in the Eye (the player count at Malygos' pull).
                   7323, 7324, 7325, 7174, 7175,
                   # the character's vehicle (localInstanceCriteriaMeet): instance_oculus' Experienced Drake Rider.
                   7177, 7178, 7179,
                   # instance_obsidian_sanctum's Gonna Go When the Volcano Blows (the character not in Sartharion's volcanoBlows)
                   7326, 7327,
                   # 4.1900 instance_eye_of_eternity's Denyin' the Scion (the character's vehicle a Hover Disk)
                   7573, 7574}
# 4.1877 SCRIPT (11) rows whose AchievementCriteriaScript::OnCheck reads one creature AI's GetData, carried where the ported
# script keeps the same data (LocalCreatureAI::getData): script name -> (creature entry, data id, op, value). op 0: the data
# set, 1: the data clear, 2: data >= value, 3: data <= value, 4: data == value. The runtime copies the answer into the
# instance's criteria flags each AI update (localScriptCriteriaChecks). 4.1900 the Brain of Yogg-Saron's
# DATA_GET_CURRENT_ILLUSION (In His House He Waits Dreaming). Left out on purpose: the
# achievement_xt002_* rows (AzerothCore registers achievement_nerf_* - those rows never pass there either).
# P15 SCRIPT (11) rows whose AchievementCriteriaScript::OnCheck asks only what the source character wears
# (Player::HasItemOrGemWithIdEquipped): script name -> groups of item ids, every group needing one of its items equipped.
# pilgrims_bounty.cpp: Pilgrim's Peril (a Pilgrim's Dress, Robe or Attire) and Terokkar Turkey Time (the Pilgrim's Hat and one
# of those). The items are no gems (HasItemOrGemWithIdEquipped's socket half never matches them).
EQUIP_CHECKS = {
    'achievement_pb_pilgrims_peril': ((44785, 46824, 46800),),
    'achievement_pb_terokkar_turkey_time': ((46723,), (44785, 46824, 46800)),
}
# 4.1899 SCRIPT (11) rows whose OnCheck the ported scripts answer in the instance's criteria flags themselves
# (LocalCreatureAI::setInstanceCriteria with the criteria ids): achievement_cant_do_that_while_stunned (the killed Assembly
# member's two Supercharges and Brundir's _stunnedAchievement, PortAssemblyMember::stunnedCriteria) and
# achievement_flame_leviathan_unbroken (PERSISTENT_DATA_UNBROKEN: the fail-once flag Flame Leviathan's evade sets, answered
# by localInstanceCriteriaMeet), and the achievement_flame_leviathan_garage_* rows localInstanceCriteriaMeet answers from the
# character's vehicle.
PORT_SCRIPT_FLAGS = {'achievement_cant_do_that_while_stunned', 'achievement_flame_leviathan_unbroken',
                     'achievement_flame_leviathan_garage_chopper', 'achievement_flame_leviathan_garage_siege_engine',
                     'achievement_flame_leviathan_garage_demolisher',
                     'achievement_intense_cold',  # 4.1899 Keristrasza's aGuids as the character marks
                     'achievement_but_im_on_your_side',  # 4.1899 the killed Assembly member's two Supercharges (stunnedCriteria)
                     # 4.1900 the Hodir helpers' three buffs on the source (localInstanceCriteriaMeet's sourceHasAura)
                     'achievement_staying_buffed_all_winter_10', 'achievement_staying_buffed_all_winter_25',
                     # 4.1900 Lana'thel's _vampires as the character marks (12780) with the spawn mode
                     'achievement_once_bitten_twice_shy_n_10', 'achievement_once_bitten_twice_shy_v_10',
                     'achievement_once_bitten_twice_shy_n_25', 'achievement_once_bitten_twice_shy_v_25',
                     # P16 npc_gunship's ship visits (PortIgbGunship::setGuid sets the four criteria)
                     'achievement_im_on_a_boat'}
SCRIPT_CHECKS = {
    'achievement_ignis_shattered': (33118, 0, 0, 0),
    'achievement_kologarn_rubble_and_roll': (32930, 56, 0, 0),
    'achievement_kologarn_with_open_arms': (32930, 57, 0, 0),
    'achievement_quick_shave': (33186, 29192921, 0, 0),
    # 4.1900 achievement_yogg_saron_he_waits_dreaming_*: the brain's GetData(DATA_GET_CURRENT_ILLUSION) == the illusion
    'achievement_yogg_saron_he_waits_dreaming_chamber': (33890, 2, 4, 1),
    'achievement_yogg_saron_he_waits_dreaming_icecrown': (33890, 2, 4, 2),
    'achievement_yogg_saron_he_waits_dreaming_stormwind': (33890, 2, 4, 3),
    'achievement_flame_leviathan_orbital_bombardment': (33113, 2, 2, 1),
    'achievement_flame_leviathan_orbital_devastation': (33113, 2, 2, 2),
    'achievement_flame_leviathan_nuked_from_orbit': (33113, 2, 2, 3),
    'achievement_flame_leviathan_orbituary': (33113, 2, 2, 4),
    'achievement_flame_leviathan_shutout': (33113, 3, 0, 0),
    'achievement_auriaya_crazy_cat_lady': (33515, 10, 0, 0),
    'achievement_auriaya_nine_lives': (33515, 11, 0, 0),
    'achievement_freya_knock_on_wood': (32906, 1, 2, 1),
    'achievement_freya_knock_knock_on_wood': (32906, 1, 2, 2),
    'achievement_freya_knock_knock_knock_on_wood': (32906, 1, 2, 3),
    'achievement_freya_getting_back_to_nature': (32906, 2, 0, 0),
    'achievement_cheese_the_freeze': (32845, 1, 0, 0),
    'achievement_getting_cold_in_here': (32845, 2, 0, 0),
    'achievement_i_could_say_that_this_cache_was_rare': (32845, 3, 0, 0),
    'achievement_i_have_the_coolest_friends': (32845, 4, 0, 0),
    'achievement_smell_saronite': (33271, 1, 0, 0),
    'achievement_shadowdodger': (33271, 2, 0, 0),
    'achievement_thorim_stand_in_the_lightning': (32865, 1, 0, 0),
    'achievement_thorim_lose_your_illusion': (32865, 2, 0, 0),
    'achievement_mimiron_firefighter': (33350, 1, 0, 0),
    'achievement_algalon_he_feeds_on_your_tears': (32871, 1, 0, 0),
    'achievement_yogg_saron_drive_me_crazy': (33288, 4, 0, 0),
    'achievement_yogg_saron_three_lights_in_the_darkness': (33134, 1, 3, 3),
    'achievement_yogg_saron_two_lights_in_the_darkness': (33134, 1, 3, 2),
    'achievement_yogg_saron_one_light_in_the_darkness': (33134, 1, 3, 1),
    'achievement_yogg_saron_alone_in_the_darkness': (33134, 1, 3, 0),
    'achievement_yogg_saron_kiss_and_make_up': (33134, 3, 0, 0),
    'achievement_volunteer_work': (29310, 1, 4, 1),
    'achievement_snakes_whyd_it_have_to_be_snakes': (29304, 29304, 0, 0),
    'achievement_share_the_love': (29306, 0, 2, 5),
    'achievement_oh_novos': (26631, 26631, 0, 0),
    'achievement_hadronox_denied': (28921, 28921, 0, 0),
    'achievement_portal_jockey': (36789, 2, 1, 0),  # 4.1899 Valithria's GetData(MISSED_PORTALS) == 0
    'achievement_watch_him_die': (28684, 28684, 0, 0),  # 4.1899 Krik'thir's GetData(entry): his three watchers alive
    'achievement_chaos_theory': (26763, 26763, 0, 0),  # 4.1899 Anomalus' GetData(entry): no Chaotic Rift destroyed
    'achievement_better_off_dred': (27483, 27483, 2, 6),  # 4.1899 Dred's GetData(entry) >= 6 raptors
    'achievement_respect_your_elders': (29309, 1, 0, 0),  # 4.1899 Elder Nadox's DATA_RESPECT_YOUR_ELDERS
    'achievement_ive_gone_and_made_a_mess': (37813, 45374613, 0, 0),  # 4.1899 Saurfang's DATA_MADE_A_MESS
    'achievement_flu_shot_shortage': (36626, 69291, 3, 2),  # 4.1899 Festergut's DATA_INOCULATED_STACK < 3
    'achievement_all_you_can_eat': (36853, 0, 3, 5),  # 4.1899 Sindragosa's DATA_MYSTIC_BUFFET_STACK <= 5
    'achievement_neck_deep_in_vile': (36597, 45814622, 1, 0),  # 4.1899 the Lich King's DATA_VILE == 0
    'achievement_been_waiting_long_time': (36597, 70337, 2, 30),  # 4.1899 the Lich King's DATA_PLAGUE_STACK >= 30
    'achievement_kologarn_looks_could_kill': (32930, 55, 0, 0),  # 4.1899 Kologarn's DATA_KOLOGARN_LOOKS_ACHIEV
    # 4.1899 achievement_assembly_of_iron: the killed member with two Supercharges (the port's phase 3, getData(1000))
    'achievement_assembly_steelbreaker': (32867, 1000, 0, 0),
    'achievement_assembly_runemaster': (32927, 1000, 0, 0),
    'achievement_assembly_stormcaller': (32857, 1000, 0, 0),
    'achievement_algalon_herald_of_the_titans': (32871, 2, 0, 0),  # 4.1899 Algalon's DATA_HERALD_OF_THE_TITANS
    # 4.1899 Mimiron's GetData(11 / 12 / 13) clear: AzerothCore's scripts never SetData those, so the checks pass at its credit
    'achievement_mimiron_set_up_us_the_bomb_11': (33350, 11, 1, 0),
    'achievement_mimiron_set_up_us_the_bomb_12': (33350, 12, 1, 0),
    'achievement_mimiron_set_up_us_the_bomb_13': (33350, 13, 1, 0),
    'achievement_snakes_whyd_it_have_to_be_snakes': (29304, 29304, 0, 0),  # 4.1899 Slad'ran's GetData(entry)
    'achievement_less_rabi': (29305, 1, 0, 0),  # 4.1899 Moorabi untransformed (the port's getData(1))
    'achievement_consumption_junction': (26630, 49381, 3, 9),  # 4.1899 Trollgore's Consume stacks below 10
    # 4.1899 the killed Dark Rune Guardian's DATA_IRON_DWARF_ID (Razorscale's breath killed it); the victim's own answer is
    # restored at its credit (killedCreatureScriptFlags), so the other guardians' syncs do not stand in.
    'achievement_iron_dwarf_medium_rare': (33388, 29232924, 0, 0),
}
# 4.1895 timed criteria (timedCriteriaStartType / timedCriteriaMiscId / timeLimit): AchievementMgr::StartTimedAchievement.
# SPELL_TARGET (6, Spell::DoAllEffectOnTarget) and CREATURE (7, KilledMonsterCredit) start in the runtime for every
# spell / kill; EVENT (1) only where a ported script calls InstanceScript::DoStartTimedAchievement with that event id
# (LocalCreatureAI::startTimedAchievement). QUEST (2), SPELL_CASTER (5) and ITEM (9) are not started.
TIMED_STARTS = {6, 7}
TIMED_EVENTS = {
    10286,  # boss_patchwerk JustEngagedWith: Make Quick Werk of Him
    9891,   # boss_anubrekhan JustDied: Arachnophobia
    20381,  # boss_anubarak (Azjol-Nerub) JustEngagedWith: Gotta Go!
    20382,  # boss_herald_volazj JustEngagedWith: Quick Demise
    20383,  # boss_maiden_of_grief JustEngagedWith: Good Grief
    20384,  # boss_loken JustEngagedWith: Timely Death
    17726,  # boss_skadi: Lodi Dodi We Loves the Skadi
    20387,  # boss_malygos: You Don't Have an Eternity
    20951,  # boss_ignis JustEngagedWith: Stokin' the Furnace
    21027,  # boss_xt002 JustEngagedWith: Must Deconstruct Faster
    21687,  # boss_kologarn arm died: Disarmed
    21001,  # boss_yoggsaron: Not Getting Any Older
    21686,  # boss_freya elder died: Lumberjacked
    21597,  # 4.1900 instance_ulduar OnUnitDeath in the Conservatory of Life: Con-speed-atory
    21697,  # boss_algalon: Supermassive
    6601,   # boss_onyxia JustEngagedWith: More Dots!
    18153,  # instance_oculus DATA_DRAKOS DONE (heroic, boss_drakos JustDied): Make It Count
    22615,  # instance_halls_of_reflection ACTION_START_LK_FIGHT (the leader's run): We're Not Retreating
}


def dbc(directory: Path, name: str):
    blob = (directory / f'{name}.dbc').read_bytes()
    magic, count, fields, size, _ = struct.unpack_from('<4s4I', blob)
    if magic != b'WDBC' or size != fields * 4:
        raise ValueError(name)
    return [struct.unpack_from(f'<{fields}I', blob, 20 + i * size) for i in range(count)]


def i32(v):
    return v - (1 << 32) if v >= 1 << 31 else v


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dbc', type=Path)
    parser.add_argument('ac', type=Path)
    parser.add_argument('--world-archive', type=Path, default=HERE / 'world_source_sql.tar.gz')
    parser.add_argument('--output', type=Path, default=HERE.parent.parent / 'include/game/local_achievements_generated.inc')
    args = parser.parse_args()
    base = args.ac / 'data/sql/base/db_world'
    data = {}
    for r in sql_rows(base / 'achievement_criteria_data.sql', 'achievement_criteria_data'):
        data.setdefault(r['criteria_id'], []).append((r['type'], r['value1'], r.get('scriptname', r.get('ScriptName', ''))))
    disabled = {r['entry'] for r in sql_rows(base / 'disables.sql', 'disables') if r['sourcetype'] == 4}
    achievements = {}
    for r in dbc(args.dbc, 'Achievement'):
        if r[41] & 0x300:  # ACHIEVEMENT_FLAG_REALM_FIRST_REACH / _KILL
            continue
        achievements[r[0]] = (r[0], i32(r[1]), i32(r[2]), r[38], r[39], r[41], r[60], r[61])
    criteria, zones, script_checks = [], set(), []
    equip_checks = []  # P15 {criteria, group, item}
    holiday_checks = []  # P15 {criteria, holiday}
    for r in dbc(args.dbc, 'Achievement_Criteria'):
        if r[1] not in achievements:
            continue
        kind, value, followed = 0, 0, r[2] in FOLLOWED or (r[2] == 29 and r[3] in RUNTIME_CAST_SPELLS) or \
            (r[2] == 110 and r[3] in RUNTIME_CAST_SPELLS2)  # P15
        difficulty, max_players, instance_check = 0xff, 0, 0
        rows = data.get(r[0], [])
        if r[2] == 56 and any(t == 1 for t, _, _ in rows):  # 4.1900 GET_KILLING_BLOWS of a creature (Unit::Kill, T_CREATURE)
            followed = True
        for t, v, script in rows:
            if t == 0:
                continue
            if t in (6, 20) and not kind:
                kind, value = (2 if t == 6 else 1), v
            elif t == 1 and not kind and r[2] == 56:  # 4.1900 T_CREATURE of a killing blow: the victim's entry (dataKind 5)
                kind, value = 5, v
            elif t == 7 and not kind:  # 4.1898 T_AURA: the update's target unit holds the aura (dataKind 3)
                kind, value = 3, v
            elif t == 5 and not kind:  # 4.1899 S_AURA: the source character holds the aura (dataKind 4)
                kind, value = 4, v
            elif t == 12 and difficulty == 0xff:  # 4.1637 MAP_DIFFICULTY: the instance's difficulty
                difficulty = v
            elif t == 13 and not max_players:  # 4.1637 MAP_PLAYER_COUNT (13): players in the map at most value1
                max_players = v  # 4.1895 was read from 14, which is T_TEAM
            elif t == 18 and r[0] in INSTANCE_CHECKS:  # 4.1637 INSTANCE_SCRIPT: CheckAchievementCriteriaMeet the realm carries
                instance_check = 1
            elif t == 11 and script in SCRIPT_CHECKS:  # 4.1877 SCRIPT: an OnCheck of one creature AI's data the port keeps
                instance_check = 1
                script_checks.append((SCRIPT_CHECKS[script][0], r[0], *SCRIPT_CHECKS[script][1:]))
            elif t == 11 and script in PORT_SCRIPT_FLAGS:  # 4.1899 SCRIPT: a flag the ported script sets per criteria
                instance_check = 1
            elif t == 16:  # P15 HOLIDAY: IsHolidayActive(value1) at the update (the runtime's holidayActive)
                holiday_checks.append((r[0], v))
            elif t == 11 and script in EQUIP_CHECKS:  # P15 SCRIPT: an OnCheck of the character's equipment
                equip_checks += [(r[0], group, item) for group, items in enumerate(EQUIP_CHECKS[script]) for item in items]
            else:
                followed = False
        for t_, v_ in ((r[5], r[6]), (r[7], r[8])):
            if t_ == 3 and not kind:
                kind, value = 1, v_
            elif t_ == 13:  # 4.1899 ACHIEVEMENT_CRITERIA_CONDITION_UNK3: CanUpdateCriteria's default (no check), never reset
                pass
            elif t_ == 9:  # 4.1899 CONDITION_NO_SPELL_HIT: CanUpdateCriteria's default too, and no ResetAchievementCriteria call
                pass       # names it (only NO_DEATH, BG_MAP and NO_LOSE are reset) - no check at the pin
            elif t_:
                followed = False
        if (r[2] in NEEDS_DATA or (r[2] in (54, 76) and r[4])) and not rows:
            followed = False
        timed = bool(r[27] or r[29])
        if timed and not (r[27] in TIMED_STARTS or (r[27] == 1 and r[28] in TIMED_EVENTS) or (r[27] == 5 and r[28] in RUNTIME_CAST_SPELLS2)):
            followed = False
        if r[0] in disabled or (r[2] == 17 and r[1] in ARENA_DEATHS):
            followed = False
        if r[2] == 11 and followed:
            zones.add(r[3])
        criteria.append((r[0], r[1], r[2], r[3], r[4], r[26], kind, value, 1 if followed else 0, difficulty, max_players, instance_check,
                         r[27] if timed else 0, r[28] if timed else 0, r[29] if timed else 0))
    criteria.sort()
    quest_zones = []
    with tempfile.TemporaryDirectory() as directory, tarfile.open(args.world_archive) as tar:
        tar.extract(tar.getmember('quest_template.sql'), directory, filter='data')
        for q in sql_rows(Path(directory) / 'quest_template.sql', 'quest_template'):
            sort = q.get('questsortid', q.get('zoneorsort', 0))
            if sort and sort in zones:
                quest_zones.append((q['id'], sort))
    quest_zones.sort()
    lines = ['// Client Achievement.dbc / Achievement_Criteria.dbc (12340) and AzerothCore ' + PIN +
             ' achievement_criteria_data / disables; generated by tools/local_realm/generate_achievements.py.',
             '#ifdef LOCAL_ACHIEVEMENTS']
    lines += ['{%du,%d,%d,%du,%du,%du,%du,%du},' % a for a in sorted(achievements.values())]
    lines += ['#endif', '#ifdef LOCAL_ACHIEVEMENT_CRITERIA']
    lines += ['{%du,%du,%du,%du,%du,%du,%du,%du,%du,%du,%du,%du,%du,%du,%du},' % c for c in criteria]
    lines += ['#endif', '#ifdef LOCAL_ACHIEVEMENT_SCRIPT_CHECKS']  # 4.1877 {entry, criteria, data, op, value}
    lines += ['{%du,%du,%du,%du,%du},' % s for s in sorted(set(script_checks))]
    lines += ['#endif', '#ifdef LOCAL_ACHIEVEMENT_EQUIP_CHECKS']  # P15 {criteria, group, item}
    lines += ['{%du,%du,%du},' % e for e in sorted(set(equip_checks))]
    lines += ['#endif', '#ifdef LOCAL_ACHIEVEMENT_HOLIDAY_CHECKS']  # P15 {criteria, holiday}
    lines += ['{%du,%du},' % e for e in sorted(set(holiday_checks))]
    lines += ['#endif', '#ifdef LOCAL_ACHIEVEMENT_QUEST_ZONES']
    lines += ['{%du,%du},' % z for z in quest_zones]
    lines += ['#endif', '#ifdef LOCAL_ACHIEVEMENT_REWARDS']
    bits = {r[0]: r[36] for r in dbc(args.dbc, 'CharTitles')}

    def text(value):
        value = value or ''
        return '"' + value.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n').replace('\r', '') + '"'
    for r in sorted(sql_rows(base / 'achievement_reward.sql', 'achievement_reward'), key=lambda r: r['id']):
        if r['id'] not in achievements:
            continue
        lines.append('{%du,%du,%du,%du,%du,%s,%s},' % (r['id'], bits.get(r['titlea'], 0), bits.get(r['titleh'], 0), r['itemid'],
                                                     r['sender'], text(r['subject']), text(r['body'])))
    lines += ['#endif']
    args.output.write_text('\n'.join(lines) + '\n')
    print(f'{len(achievements)} achievements, {len(criteria)} criteria ({sum(c[8] for c in criteria)} followed), '
          f'{len(quest_zones)} quest zones')


if __name__ == '__main__':
    main()
