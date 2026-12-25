#!/usr/bin/env python3
"""Creature-side ports of SpellScripts / AuraScripts (4.1432).

A spell with a spell_script_names row is refused by
generate_npc_spell_profiles.spell_blocker ("spell script or condition")
unless the creature caster reproduces the script, and a refused row keeps its
whole SmartAI owner out. This module carries the scripts that need no code of
their own in the creature spell runtime:

INERT_SCRIPTS   scripts that do nothing for a creature caster / holder, or
                whose work is a presentation the realm does not keep. The
                spell then runs as its Spell.dbc columns say.
ROW_SCRIPTS     scripts whose work is exactly another Spell.dbc effect: the
                script is written as column edits of the spell's row
                (a SCRIPT_EFFECT whose handler makes the caster cast a spell
                at the hit unit is SPELL_EFFECT_TRIGGER_SPELL of that spell;
                an effect whose whole work is a display is dropped; ...). The
                edits join SpellMgr::LoadSpellInfoCorrections' edits
                (load_spell_rules()['corrections']), which both the generator
                (Dbc) and the creature caster decoder
                (localCorrectedSpellColumn, local_spell_corrections_generated.inc)
                read the rows through - player spells keep the raw rows.
CONDITION_MASKS implicit-target conditions that filter nothing a creature's
                cast reaches.

`install(spells, corrections)` applies the edits (Dbc.__init__);
`admitted(spell)` is spell_blocker_whole's question.
"""
from __future__ import annotations
import struct

EFFECT_DUMMY, EFFECT_APPLY_AURA, EFFECT_TRIGGER_SPELL, EFFECT_SCRIPT_EFFECT, EFFECT_INEBRIATE = 3, 6, 64, 77, 100
EFFECT_THREAT = 63  # 4.1435
EFFECT_SCHOOL_DAMAGE, EFFECT_PERSISTENT_AREA_AURA = 2, 27  # 4.1482
AURA_DUMMY, AURA_PROC_TRIGGER_SPELL = 4, 42
SCHOOL_DAMAGE_EFFECTS = (2, 7, 9, 10, 17, 31, 58, 121)  # the effects whose hit carries damage (Spell::GetHitDamage)


def _si(value):
    return struct.unpack('<i', struct.pack('<I', value & 0xffffffff))[0]


def _value(row, k):
    """SpellEffectInfo::CalcValue of a fixed effect: BasePoints + 1 with a die of 1 (the ids the scripts read)."""
    return _si(row[80 + k]) + (1 if _si(row[74 + k]) >= 1 else 0)


# name -> (why it is inert for a creature, optional row predicate)
INERT_SCRIPTS = {
    # P14 R7 d spell_quest.cpp spell_q10985_light_of_the_naaru (Light of the Naaru 39832, cast by Xi'ri's SmartAI script 1852800): only a DoCheckProc that
    # lets the proc through on victims of faction 1843 (Illidari demons) - a gate, no handler. GERATEN: read as the plain aura without the faction gate
    # (the quest's Illidari are the only creatures in range that die; ~75 %).
    'spell_q10985_light_of_the_naaru': None,
    # P15 zone_dragonblight.cpp spell_q12243_fire_upon_the_waters_aura (Sinner's Folly Fire Bunny 48522, Fire Upon the Waters 12243): the
    # apply / remove handlers only walk the Onslaught Deckhands (27233) within 40 / 100 yd off at 0.7 speed (MoveFleeing for the aura's
    # duration) and back to 1.1 - presentation around the burning ship that nothing in the quest reads. GERATEN: the deckhands' flight
    # is not reproduced (the credit is the bunny's own row 0).
    'spell_q12243_fire_upon_the_waters_aura': None,
    # P14 F6 spell_item.cpp spell_item_lil_phylactery (Lil' Phylactery 69732, the pet's SmartAI cross cast at its owner): the PROC_TRIGGER_SPELL
    # (ProcFlags KILL 0x2, no trigger spell of its own) is PreventDefaultAction'd and the handler casts Lich Pet Aura On Kill 69731 at the
    # owner's critter - one unscripted DUMMY at TARGET_UNIT_TARGET_ANY, whose only reader is the pet's SmartAI row (spell hit 69731 ->
    # play sound 16493, a sound not kept). Inert; INERT_PROC_SPELLS keeps the proc itself out of the proc definition checks.
    'spell_item_lil_phylactery': None,
    # 4.1588 pit_of_saron.cpp spell_pos_glacial_strike_aura: OnEffectPeriodic of EFFECT_2's PERIODIC_DAMAGE_PERCENT - a target
    # at full health ends the aura (Remove(AURA_REMOVE_BY_EXPIRE)) instead of the tick: the generator's FULL_HEALTH_WOUNDS
    # rule (the runtime's npcRemovedAtFullHealth) reproduces it for Glacial Strike 70292 / 71316.
    'spell_pos_glacial_strike_aura': None,
    # spell_druid.cpp: AfterHit energizes only a unit with King of the Jungle (a druid talent's dummy aura).
    'spell_dru_tiger_s_fury': None,
    # spell_hunter.cpp: Load() returns GetCaster()->IsPet() - not loaded for a creature that is no pet (Furious Howl).
    'spell_hun_target_self_and_pet': None,
    # 4.1779 spell_hunter.cpp spell_hun_scatter_shot: Load() returns GetCaster()->IsPlayer() - not loaded for a creature caster
    # (Scatter Shot 19503's trigger 37506, whose DUMMY then has no handler).
    'spell_hun_scatter_shot': None,
    # spell_shaman.cpp: HandleDispel acts only for a caster with the Lava Flows talent's dummy aura.
    'spell_sha_flame_shock': None,
    # spell_warlock.cpp: OnApply acts only when the caster's owner holds the Glyph of Succubus (56250).
    'spell_warl_seduction': None,
    # spell_generic.cpp: OnHit scales the hit's damage for a target above level 60 - nothing for a spell without a
    # damage effect (Chilled 20005).
    'spell_gen_reduced_above_60': lambda row: not any(row[71 + k] in SCHOOL_DAMAGE_EFFECTS for k in range(3)),
    # spell_generic.cpp: UNIT_FLAG_PREVENT_EMOTES_FROM_CHAT_TEXT for the aura's life - the realm plays no chat emotes on
    # creatures.
    'spell_gen_prevent_emotes': None,
    # spell_mage.cpp: the DUMMY makes Aurosalia (18744) within 30 yd show a random polymorph model - a display.
    'spell_mage_polymorph_cast_visual': None,
    # zone_the_scarlet_enclave.cpp: the SCRIPT_EFFECT casts the armour visual of the hit initiate's display id - a display.
    'spell_death_knight_initiate_visual': None,
    # 4.1615 spell_generic.cpp spell_gen_whisper_to_controller: the SCRIPT_EFFECT makes a temporary summon whisper the
    # broadcast text of its effect value to the player who summoned it - a text, not kept (Your Inner Turmoil 27959's
    # 50222 / 50223).
    'spell_gen_whisper_to_controller': None,
    # 4.1841 zone_howling_fjord.cpp (The Cleansing 11317 / 11322, Your Inner Turmoil 27959): 50217's SCRIPT_EFFECT has the hit
    # unit (the summoner) cast The Cleansing: Your Inner Turmoil's Mirror Image Aura 50218 - spell_gen_clone at the Turmoil
    # (conditions: entry 27959), the summoner's look and weapons on it - a display; 50238's SCRIPT_EFFECT at the Turmoil's
    # death has its summoner cast 50236, a SPELL_AURA_DUMMY nothing reads (no condition, script or check names it).
    'spell_the_cleansing_mirror_image_script_effect': None,
    'spell_the_cleansing_on_death_cast_on_master': None,
    # spell_item.cpp: OnDestinationTargetSelect moves the summon spot by (3, 3, 20) - the kite's lightning bunny, a
    # visual; the realm summons it at the spell's own destination.
    'spell_item_dragon_kite_summon_lightning_bunny': None,
    # love_in_air.cpp: OnApply / OnRemove act on a character holder alone (the goblin model of its gender, its dismount) -
    # nothing for the creature that wears the uniform; a character a creature casts it at keeps the TRANSFORM's own model.
    'spell_gen_aura_service_uniform': None,
    # zone_dragonblight.cpp: the aura leaves a target that holds the spell of EFFECT_0's value (47430, a quest ward
    # nothing in the realm gives): never.
    'spell_dragonblight_corrosive_spit': None,
    # 4.1435 icecrown_citadel.cpp: AfterCast casts 70963 ten times - a DUMMY at a random point around the caster that no
    # script, condition or SmartAI row hears (the bones' visual). The spell's own damage stands.
    'spell_icc_shattered_bones': None,
    # 4.1446 boss_hazzarah.cpp: Chain Burn's (24684, a mana POWER_BURN at TARGET_UNIT_TARGET_ENEMY) chain targets leave
    # out units without mana and the caster's victim. Not kept: a jump may still land on a unit without mana (its burn
    # takes nothing) or on the victim; the first target is the port's own mana user that is not its victim.
    'spell_chain_burn': None,
    # 4.1461 spell_paladin.cpp: Seal of Command's (20424) chain filter clears the targets only for a cast whose
    # SpellValue MaxAffectedTargets is 1 (the paladin aura script's CastCustomSpell for Hammer of the Righteous / Divine
    # Storm) - a creature's own Seal of Command aura (29385 / 33127, no aura script) procs it with the default value.
    'spell_pal_seal_of_command': None,
    # 4.1515 spell_generic.cpp spell_gen_charmed_unit_spell_cooldown (OnCast): the charmer's client gets a cooldown packet
    # for the spell (BuildCooldownPacket) - a display; the realm's vehicle kit already keeps the ability's own cooldown.
    'spell_gen_charmed_unit_spell_cooldown': None,
    # 4.1454 boss_jedoga_shadowseeker.cpp: OnDestinationTargetSelect moves Random Lightning Visual Effect's (56328, a
    # DUMMY at TARGET_DEST_CASTER_RANDOM) point by a random (+-15, +-15, -19) - a visual no script or condition hears.
    'spell_random_lightning_visual_effect': None,
    # 4.1514 boss_skeram.cpp: OnObjectAreaTargetSelect of Arcane Explosion's (26192) TARGET_UNIT_SRC_AREA_ENEMY removes what
    # PlayerOrPetCheck flags - every unit that is neither a player nor a pet; a creature's hostile area hits the characters
    # (and their pets) alone, so the filter leaves its list unchanged.
    'spell_skeram_arcane_explosion': None,
    # 4.1470 boss_ossirian.cpp: spell_crystal_weakness keeps Ossirian (15339) alone among the SRC_AREA_ENTRY units of the
    # crystal weaknesses (25177-25183, no implicit-target conditions): carried as their entry targets (SCRIPT_ENTRY_TARGETS),
    # which the runtime's entry effects select alone.
    'spell_crystal_weakness': None,
    # 4.1571 spell_quest.cpp spell_q12274_a_fall_from_grace_costume: the SCRIPT_EFFECT makes a hit *player* cast the Scarlet
    # Raven Priest image of its gender - nothing when EFFECT_0 lands on the creature caster itself (TARGET_UNIT_CASTER:
    # the Onslaught Raven Priest's and Agent Skully's own costume cast).
    'spell_q12274_a_fall_from_grace_costume': lambda row: (row[71], row[86], row[89]) == (77, 1, 0) and not row[72] and not row[73],
    # 4.1578 spell_item.cpp spell_item_hourglass_sand: OnEffectHitTarget of EFFECT_0's DUMMY - but Hourglass Sand's (30536)
    # EFFECT_0 aims at a destination (TARGET_DEST_DB, 17): Spell::DoEffectHitTarget never runs a unit-hit handler for it, so
    # the script never acts; the two SEND_EVENT effects stand.
    'spell_item_hourglass_sand': lambda row: (row[71], row[86], row[89]) == (3, 17, 0),
    # 4.1578 spell_quest.cpp spell_q9718_crow_transform: OnEffectRemove of the TRANSFORM completes quest 9718 for a *player*
    # owner (GetOwner()->ToPlayer()) - nothing when every effect lands on the creature caster itself (TARGET_UNIT_CASTER).
    'spell_q9718_crow_transform': lambda row: all((row[86 + k], row[89 + k]) == (1, 0) for k in range(3) if row[71 + k]),
    # 4.1746 spell_generic.cpp spell_gen_clone_weapon: the SCRIPT_EFFECT makes the hit unit cast its effect value (Copy Weapon
    # 41054 / 63418, Copy Offhand / Ranged Weapon) back at the caster - the caster shows the hit unit's weapon model, a display.
    'spell_gen_clone_weapon': lambda row: (row[71], row[72], row[73]) == (EFFECT_SCRIPT_EFFECT, 0, 0),
    # 4.1746 boss_muru.cpp spell_gen_summon_target_floor: OnEffectHit of EFFECT_0's SUMMON moves the summon point down to the
    # ground or water level under it - the realm places summons at the ground height under their point (4.1652).
    'spell_gen_summon_target_floor': lambda row: row[71] == 28 and not row[72] and not row[73],
    # 4.1746 boss_flame_leviathan.cpp spell_transitus_shield_beam_aura: OnEffectApply / OnEffectRemove of the beam's DUMMY add and
    # remove Transitus Shield Impact 48387 on the target - a DUMMY aura no script, condition or SmartAI row reads (the Kirin Tor
    # battle-mages' beam visual at Dalaran's shield).
    'spell_transitus_shield_beam_aura': lambda row: (row[71], row[95]) == (EFFECT_APPLY_AURA, AURA_DUMMY) and not row[72] and not row[73],
    # P14 instance_scarlet_monastery.cpp:324-345 spell_transform_ghost_visual: AfterHit sends SMSG_PLAY_SPELL_VISUAL (the impact kit
    # 500) for the hit unit - a display; the TRANSFORM of Transform Ghost 28443 (High Inquisitor Fairbanks' list 454205) stands.
    'spell_transform_ghost_visual': lambda row: (row[71], row[95], row[86]) == (EFFECT_APPLY_AURA, 56, 1) and not row[72] and not row[73],
    # P14 utgarde_keep.cpp:244-270 spell_ticking_time_bomb_aura: OnEffectRemove of Ticking Time Bomb 59686's PERIODIC_DUMMY casts the explosion
    # 59687 only when the aura's caster is its target (GetCaster() == GetTarget()) - but 59686 is a PERSISTENT_AREA_AURA whose dynamic
    # object applies it to the enemies of its caster (TARGET_DEST_DYNOBJ_ENEMY, 28), never to the Ticking Bomb 34307 itself: the
    # condition never holds. The bomb's own SmartAI explosion row (59687 at 5 s) stands.
    'spell_ticking_time_bomb_aura': lambda row: (row[71], row[95], row[89]) == (27, 226, 28) and not row[72] and not row[73],
}



def _trigger_at_hit(k, spell=None):
    """`GetCaster()->CastSpell(GetHitUnit(), spell, true)` in the handler of effect k: SPELL_EFFECT_TRIGGER_SPELL."""
    return lambda row: [(71 + k, 0, EFFECT_TRIGGER_SPELL), (116 + k, 0, spell or _value(row, k)), (80 + k, 0, 0), (74 + k, 0, 0)]


def _steal_weapon(row):
    # spell_gen_steal_weapon: AfterEffectApply of the MOD_DISARM - a creature caster shows the disarmed weapon in its
    # hand (UNIT_VIRTUAL_ITEM_SLOT_ID, a display) and casts Steal Weapon (EFFECT_0's value, 36207) on itself: an
    # unscripted PERIODIC_DUMMY and a proc of 30023, which only removes three auras (35321, 38363, 39215) from the unit
    # it hits - a marker the realm does not keep. The SCRIPT_EFFECT has no handler of its own: dropped.
    return [(71, 0, 0)] if row[71] == EFFECT_SCRIPT_EFFECT and _value(row, 0) == 36207 else None


def _parachute(row):
    # spell_gen_parachute: the PERIODIC_DUMMY swaps the aura for Parachute (44795: FEATHER_FALL) once the character
    # falls; the aura is SPELL_AURA_FEATHER_FALL itself. The realm has no falling state: neither is kept (a DUMMY).
    if row[71] != EFFECT_APPLY_AURA or row[95] != 226 or row[72] != EFFECT_APPLY_AURA or row[96] != 105 or row[73]:
        return None
    return [(71, 0, EFFECT_DUMMY), (72, 0, 0)]


def _desperate_defense(row):
    # spell_item_desperate_defense: EFFECT_2's PROC_TRIGGER_SPELL (30023, the proc placeholder) is prevented and the
    # holder casts Desperate Rage (33898) on itself; OnEffectRemove of the absorb takes the serverside root and pacify
    # (33897, EFFECT_1's trigger) away - ROW_EXTRAS gives 33897 the aura's own duration.
    return [(118, 0, 33898)] if row[73] == EFFECT_APPLY_AURA and row[97] == AURA_PROC_TRIGGER_SPELL else None


def _contagion_of_rot(row):
    # spell_contagion_of_rot: AfterEffectApply removes the holder's other Contagion of Rot auras (7102, 7103) - one
    # application per holder: the creature runtime already replaces another caster's non-periodic aura of the same spell
    # on a character (npcAuraApply, Aura::CanStackWith). EFFECT_2's PROC_TRIGGER_SPELL spreads 7103 by the holder's own
    # melee hits to an ally beside it (TARGET_UNIT_NEARBY_ALLY): the realm has no proc of a creature's aura on a
    # character that casts at the character's allies - the proc is dropped (NOT reproduced: the rot does not spread).
    return [(73, 0, 0)] if row[73] == EFFECT_APPLY_AURA and row[97] == AURA_PROC_TRIGGER_SPELL and row[118] == 7103 else None


def _sober_up(row):
    # spell_gen_sober_up: AfterEffectRemove lowers the character's drunk value by the spell's INEBRIATE amount again -
    # the inebriation lasts only as long as the aura (4 s / 25 s). The realm has no timed drunk value: the INEBRIATE
    # effect is dropped (NOT reproduced: the character is not drunk while the aura lasts).
    edits = [(71 + k, 0, 0) for k in range(3) if row[71 + k] == EFFECT_INEBRIATE]
    return edits or None


def _moss_covered_feet(row):
    # 4.1435 spell_gen_moss_covered_feet: EFFECT_0's SPELL_AURA_DUMMY procs (the Spell.dbc columns: the holder's melee and
    # ranged hits taken, 5 %) and HandleProc makes the hit unit - the holder - cast Fall Down (6869, a stun on itself).
    # Written as PROC_TRIGGER_SPELL of 6869, which ROW_EXTRAS aims at the unit target: the runtime casts it at the holder
    # as the aura's caster's (npcPlayerProcSelfCastSpellId).
    if row[71] != EFFECT_APPLY_AURA or row[95] != AURA_DUMMY or (row[86], row[89]) != (6, 0) or row[72] or row[73]:
        return None
    return [(95, 0, AURA_PROC_TRIGGER_SPELL), (116, 0, 6869)]


def _taunt_by_hit_unit(row):
    # 4.1435 spell_azjol_nerub_fixate / spell_taunt_brann / spell_trollgore_invader_taunt: EFFECT_0's SCRIPT_EFFECT at the
    # nearby entry the implicit-target condition names (Hadronox, Brann, Trollgore) - PreventHitDefaultEffect, and the hit
    # unit casts EFFECT_0's value (a MOD_TAUNT, 53799 / 51775 / 49406) at the caster: the caster turns on the hit creature
    # (Unit::TauntApply: the taunter on top of the caster's threat list). Written as SPELL_EFFECT_THREAT at the same entry,
    # the runtime's entry threat (npcEntryEffect: the caster attacks the creature, which gains the caster's threat).
    if row[71] != EFFECT_SCRIPT_EFFECT or (row[86], row[89]) != (38, 0) or row[72] or row[73]:
        return None
    return [(71, 0, EFFECT_THREAT), (80, 0, 9999), (74, 0, 0)]


# 4.1435 the taunt scripts' (spell, effect) whose implicit-target creatures carry a C++ ScriptName the realm does not run
# (Hadronox 28921, Brann Bronzebeard 28070, Trollgore 26630): the entry threat reaches them all the same.
TAUNT_ENTRY_EFFECTS = {(53798, 0), (51774, 0), (49405, 0)}


def _victim_excluded(count):
    """4.1454 OnObjectAreaTargetSelect on the enemies around the caster (TARGET_UNIT_SRC_AREA_ENEMY): the caster's victim
    leaves the list, then RandomResize(count) - MaxAffectedTargets' resize; the decoder's kLocalNpcVictimExcludedSpells
    takes the victim out (VICTIM_EXCLUDED, the same spells)."""
    def make(row):
        effects = [k for k in range(3) if row[71 + k]]
        return [(212, 0, count)] if effects and all((row[86 + k], row[89 + k]) == (22, 15) for k in effects) and not row[212] else None
    return make


def _random_threat_target(row):
    """4.1454 OnObjectTargetSelect of TARGET_UNIT_TARGET_ENEMY: the creature caster's SelectTarget(Random, 0, 100) - a
    random unit of its threat list within 100 yd - replaces the explicit target (the decoder's
    kLocalNpcRandomThreatTargetSpells, RANDOM_TARGET_SPELLS: the same spells)."""
    effects = [k for k in range(3) if row[71 + k]]
    return [] if effects and all((row[86 + k], row[89 + k]) == (6, 0) for k in effects) else None


def _leave_health_pct(row):
    # 4.1454 spell_gluth_decimate_damage: SetHitDamage(health - CountPctFromMaxHealth(5)), at least 0 - the decoder's
    # npcLeaveHealthPct (5).
    effects = [k for k in range(3) if row[71 + k]]
    return [] if effects == [0] and row[71] == 2 and (row[86], row[89]) in ((25, 0), (6, 0)) else None


def _gluth_decimate(row):
    # 4.1473 spell_gluth_decimate: EFFECT_0's SCRIPT_EFFECT at the units around Gluth its implicit-target conditions keep
    # (CONDITION_OBJECT_ENTRY_GUID: the Zombie Chows 16360 or any player, alive) - a player takes Decimate 28375 from the
    # caster (CastSpell, triggered: SPELL_EFFECT_TRIGGER_SPELL at the hit unit, TARGET_UNIT_SRC_AREA_ENEMY - the players
    # around him); a Zombie Chow is left at 5 % by Unit::DealDamage and walks to Gluth, passive: the Gluth port's own
    # work (PortGluth::decimateChows), as the decoder has no creature-side selection of the chows beside the players.
    # NOT kept: the players' pets and guardians in the radius are hit too (the conditions keep them out).
    # EFFECT_1's MOD_STUN on Gluth himself (3 s) leaves the row - one shape per cast: the port stuns him for the
    # duration (UNIT_FLAG_STUNNED); EFFECT_2's SEND_EVENT 10495 has no event_scripts row and no instance script hears it.
    if row[71] != EFFECT_SCRIPT_EFFECT or (row[86], row[89]) != (22, 7) or row[72] != EFFECT_APPLY_AURA or row[96] != 12 or row[73] != 61:
        return None
    return _trigger_at_hit(0, 28375)(row) + [(89, 0, 15), (72, 0, 0), (73, 0, 0)]


def _web_wrap(row):
    # 4.1479 boss_maexxna.cpp: the webbed player casts Web Wrap 28622 at itself (EVENT_WEB_WRAP_APPLY_STUN, triggered); the
    # aura's three effects (FLY, the periodic damage, the stun) sit at TARGET_UNIT_CASTER - carried as the creature's
    # cast at the player (the rows aimed at the unit target, as ROW_EXTRAS does for the holders' own casts).
    # spell_web_wrap_damage's OnEffectPeriodic (EFFECT_1, the second tick: the holder casts Web Wrap 28627, the summon of
    # the Web Wrap creature 16486 at itself) is the Maexxna port's own work (PortMaexxna::wrapTick).
    effects = [k for k in range(3) if row[71 + k]]
    if effects != [0, 1, 2] or row[96] != 3 or row[97] != 12 or any((row[86 + k], row[89 + k]) != (1, 0) for k in effects):
        return None
    return [(86 + k, 0, 6) for k in effects]


def _threat_wipe_few(row):
    # 4.1479 spell_gahzranka_slam: OnObjectAreaTargetSelect of EFFECT_1 (TARGET_UNIT_SRC_AREA_ENEMY) compares the units with
    # the threat list, OnEffectHitTarget of its KNOCK_BACK wipes the hit unit's threat - the runtime's npcThreatWipeFew.
    effects = [k for k in range(3) if row[71 + k]]
    return [] if effects == [0, 1] and row[72] == 98 and all((row[86 + k], row[89 + k]) == (22, 15) for k in effects) else None


def _beam_buff(extra_health=0):
    """4.1479 boss_netherspite.cpp: UpdatePortals' target->AddAura(PlayerBuff[j], target) - the beam's player takes its
    buff, the aura's caster itself (TARGET_UNIT_TARGET_ANY / TARGET_UNIT_CASTER). Carried as the Netherspite port's aura at
    the player (the rows aimed at the unit target, as ROW_EXTRAS does for the holders' own casts); spell_nether_portal_
    perseverence's OnEffectApply adds 30000 to EFFECT_2's MOD_INCREASE_HEALTH (Perseverence 30421: -1000 + 30000)."""
    def make(row):
        effects = [k for k in range(3) if row[71 + k]]
        if not effects or any(row[71 + k] != EFFECT_APPLY_AURA or (row[86 + k], row[89 + k]) not in ((25, 0), (1, 0)) for k in effects):
            return None
        edits = [(86 + k, 0, 6) for k in effects]
        if extra_health:
            if row[97] != 34:
                return None
            edits.append((82, 0, _si(row[82]) + extra_health))
        return edits
    return make


def _torch_target_picker(row):
    # 4.1434 spell_torch_target_picker (midsummer.cpp): OnObjectAreaTargetSelect keeps one random unit of the
    # TARGET_UNIT_SRC_AREA_ENTRY list - Spell::SelectImplicitAreaTargets' RandomResize to MaxAffectedTargets 1.
    return [(212, 0, 1)] if row[71] == EFFECT_DUMMY and (row[86], row[89]) == (22, 7) and not row[72] and not row[73] else None


AURA_PERIODIC_DUMMY, AURA_PERIODIC_TRIGGER_SPELL = 226, 23  # 4.1583


def _periodic_dummy_as_trigger(row):
    """4.1583 EFFECT_0's PERIODIC_DUMMY whose script tick makes the aura's caster cast the effect's TriggerSpell at the
    holder: SPELL_AURA_PERIODIC_TRIGGER_SPELL of that spell (spell_deathwhisper_dark_reckoning)."""
    if row[71] != EFFECT_APPLY_AURA or row[95] != AURA_PERIODIC_DUMMY or not row[116] or not row[98] or row[72] or row[73]:
        return None
    return [(95, 0, AURA_PERIODIC_TRIGGER_SPELL)]


def _tick_list_aura(row):
    """4.1583 the tick-cast list auras (TICK_CAST_LISTS): EFFECT_0's PERIODIC_DUMMY is carried as a PERIODIC_TRIGGER_SPELL of
    the list's first spell, which gives the decoder the aura's amplitude; the runtime replaces each tick's cast by the
    list's pick (npcTickCasts) - the default trigger never runs."""
    picks = next((lists[row[0]][0] for lists in TICK_CAST_LISTS.values() if row[0] in lists), ())
    if row[71] != EFFECT_APPLY_AURA or row[95] != AURA_PERIODIC_DUMMY or not row[98] or row[72] or row[73] or not picks:
        return None
    return [(95, 0, AURA_PERIODIC_TRIGGER_SPELL), (116, 0, picks[0])]


def _dummy_tick_aura(row):
    """4.1588 a DUMMY aura a script makes periodic (TICK_TIMINGS): carried as a PERIODIC_TRIGGER_SPELL of the list's first
    pick at the lowest amplitude, like _tick_list_aura - the runtime draws the amplitude and replaces the cast by the pick."""
    picks = next((lists[row[0]][0] for lists in TICK_CAST_LISTS.values() if row[0] in lists), ())
    timing = TICK_TIMINGS.get(row[0])
    if row[71] != EFFECT_APPLY_AURA or row[95] != AURA_DUMMY or row[98] or row[72] or row[73] or not picks or not timing:
        return None
    return [(95, 0, AURA_PERIODIC_TRIGGER_SPELL), (116, 0, picks[0]), (98, 0, timing[0])]


def _bleakheart_aura(row):
    """P14 F6 Curse of the Bleakheart 41170: the periodic DUMMY of _dummy_tick_aura beside an unread second effect (a DUMMY at the caster) that goes."""
    if row[72] != EFFECT_DUMMY or (row[87], row[90]) != (1, 0) or row[73]:
        return None
    edits = _dummy_tick_aura(row[:72] + (0,) + row[73:])
    return None if edits is None else edits + [(72, 0, 0)]


def _drop_periodic_dummy(duration_index):
    """4.1583 spell_npc22275_crystal_prison_aura: EFFECT_0's PERIODIC_DUMMY first tick ends the aura (SetDuration(0)) and the
    holder casts the shatter - the aura lasts until that tick (the duration index of the amplitude) and the shatter is the
    expiry's cast (kind 1, flags 2); the dummy itself is dropped, EFFECT_1's stun stays."""
    def make(row):
        if row[71] != EFFECT_APPLY_AURA or row[95] != AURA_PERIODIC_DUMMY or row[72] != EFFECT_APPLY_AURA or row[73]:
            return None
        return [(71, 0, 0), (95, 0, 0), (40, 0, duration_index)]
    return make


def _periodic_dummy_as_marker(row):
    """4.1583 spell_sladran_grip_of_sladran_aura: EFFECT_0's PERIODIC_DUMMY does nothing but count the stacks its tick
    reads - carried as an AURA_DUMMY whose stacks the full-stack cast (kind 2) reads."""
    if row[71] != EFFECT_APPLY_AURA or row[95] != AURA_PERIODIC_DUMMY or row[72] or row[73]:
        return None
    return [(95, 0, AURA_DUMMY), (98, 0, 0)]


# P14 the rows install() reads a script's other spell from (spell -> row; set at install).
_ROWS = {}


def _axe_flurry(row):
    """P14 zulgurub.cpp:27 spell_axe_flurry: Axe Flurry 24019 (spell_dbc, the 1 s tick of the Gurubashi Axe Thrower's 24018) is
    a DUMMY at TARGET_UNIT_SRC_AREA_ENEMY 30 yd - OnObjectAreaTargetSelect drops the units under Axe Flurry 24020
    (remove_if UnitAuraCheck(true, 24020)) and keeps one at random (RandomResize 1); OnEffectHitTarget has the caster cast 24020
    at it, triggered: 24020's physical SCHOOL_DAMAGE and its 2 s MOD_STUN at TARGET_UNIT_TARGET_ENEMY. Written as 24020's two
    effects (their values, mechanic, the 2 s duration, the damage multipliers) at 24019's area and radius, MaxAffectedTargets 1,
    the pick leaving out the units under the spell's own stun (OWN_AURA_EXCLUDED). Not kept (deviation): the hit and the stun
    carry 24019's id instead of 24020's, and 24020's 40 yd/s missile flight (the hit lands at the tick)."""
    stun = _ROWS.get(24020)
    if stun is None or (row[71], row[86], row[89], row[72], row[73], row[212]) != (EFFECT_DUMMY, 22, 15, 0, 0, 0) or \
            (stun[71], stun[72], stun[73], stun[96], stun[86], stun[87], stun[89], stun[90]) != (EFFECT_SCHOOL_DAMAGE, EFFECT_APPLY_AURA, 0, 12, 6, 6, 0, 0):
        return None
    edits = [(212, 0, 1), (40, 0, stun[40]), (72, 0, EFFECT_APPLY_AURA), (87, 0, 22), (90, 0, 15), (93, 0, row[92])]
    for column in (71, 74, 75, 77, 78, 80, 81, 83, 84, 95, 96, 229, 230):
        edits.append((column, 0, stun[column]))
    return edits


def _swarmer_aura(row):
    """P14 boss_elder_nadox.cpp:304 spell_ahn_kahet_swarmer_aura: Swarm 56159 (the 3 s tick of the Ahn'kahar Swarmer's passive
    56158) is a DUMMY at TARGET_UNIT_SRC_AREA_ALLY 10 yd, no conditions - CountTargets (OnObjectAreaTargetSelect) keeps the
    number of units the area found (the caster among them: WorldObjectSpellTargetCheck's TARGET_CHECK_ALLY passes the caster
    itself), and HandleDummy sets the caster's Swarm 56281 (MOD_DAMAGE_PERCENT_DONE +10 % and MOD_MELEE_HASTE +10 % a stack,
    permanent) to that many stacks - cast first when absent (CastCustomSpell SPELLVALUE_AURA_STACK), removed at none. The
    DUMMY itself lands nothing; the count and the stacks are the runtime's (ALLY_COUNT_STACKS)."""
    return [] if (row[71], row[86], row[89], row[72], row[73]) == (EFFECT_DUMMY, 22, 30, 0, 0) and row[92] else None


def _aggro_drones(row):
    """P14 temple_of_ahnqiraj.cpp:499-524 spell_aggro_drones: Agro Drones Effect 25153 (spell_dbc; the 1 s tick of the Vekniss
    Soldier's Agro Drones 25152) is a DUMMY at TARGET_UNIT_SRC_AREA_ALLY 30 yd, no conditions - HandleDummy makes each hit
    Vekniss Drone (15300) AttackStart the caster's victim. The DUMMY itself lands nothing; the attack is the runtime's
    (ALLY_ATTACK_VICTIM)."""
    return [] if (row[71], row[86], row[89], row[72], row[73]) == (EFFECT_DUMMY, 22, 30, 0, 0) and row[92] else None


# name -> row -> [(column, op, value)] or None (not this shape: the spell stays refused); op 0 sets the column.
def _nearest_targets(row):
    """4.1526 OnObjectAreaTargetSelect of TARGET_UNIT_SRC_AREA_ENEMY (spell_huhuran_poison_bolt): above MaxAffectedTargets
    the list is sorted by distance to the caster and cut there - the nearest units stay instead of the default random
    resize (the decoder's kLocalNpcNearestTargetSpells, NEAREST_TARGET_SPELLS: the same spells)."""
    effects = [k for k in range(3) if row[71 + k]]
    return [] if effects and row[212] and all((row[86 + k], row[89 + k]) in ((22, 15), (1, 0)) for k in effects) and \
        any((row[86 + k], row[89 + k]) == (22, 15) for k in effects) else None


def _random_resize(count):
    """4.1900 OnObjectAreaTargetSelect on the enemies around the caster (TARGET_UNIT_SRC_AREA_ENEMY): RandomResize(count) -
    MaxAffectedTargets' resize."""
    def make(row):
        effects = [k for k in range(3) if row[71 + k]]
        return [(212, 0, count)] if effects and all((row[86 + k], row[89 + k]) == (22, 15) for k in effects) and not row[212] else None
    return make


ROW_SCRIPTS = {
    # P14c spell_generic.cpp spell_gen_consumption: OnEffectLaunchTarget of EFFECT_0's SCHOOL_DAMAGE - a creature caster made by a
    # spell (UNIT_CREATED_BY_SPELL) deals that spell's EFFECT_1 CalcValue instead. Consumption 28865 is cast by the Void Zone 16697
    # alone (its SmartAI row), which Void Zone 28863 (SUMMON, EFFECT_1 a DUMMY of 2999 + die 1) summons: the damage is 3000.
    # GERATEN: three more spells summon 16697 (37014: 6500, 37063: 1111, 57463: 4500); the runtime keeps no UNIT_CREATED_BY_SPELL, so every
    # Void Zone deals Lady Blaumeux's 3000 (sure for Naxxramas, a guess for the others).
    'spell_gen_consumption': lambda row: [(74, 0, 0), (80, 0, _value(_ROWS[28863], 1))]
        if row[0] == 28865 and row[71] == EFFECT_SCHOOL_DAMAGE and 28863 in _ROWS and _ROWS[28863][71] == 28 and _ROWS[28863][72] == 3 and
        not row[72] and not row[73] else None,
    # P14c zone_sholazar_basin.cpp spell_q12611_deathbolt: the SCRIPT_EFFECT at the hit unit - with Freya's Ward (51845) the unit casts
    # Sevenfold Retribution 51856 at the caster, else the caster casts Deathbolt 51855 at it (triggered): SPELL_EFFECT_TRIGGER_SPELL
    # of 51855. GERATEN: the ward branch (a character holding the quest ward reflects the bolt) is not kept - nothing in the realm
    # reads 51845 on a hit unit here, so every hit unit takes the Deathbolt.
    'spell_q12611_deathbolt': lambda row: _trigger_at_hit(0, 51855)(row) if row[0] == 51854 and row[71] == EFFECT_SCRIPT_EFFECT and not row[72] and not row[73] else None,
    'spell_gen_burn_brutallus': lambda row: [(86, 0, 6), (72, 0, 0), (87, 0, 0), (96, 0, 0), (117, 0, 0)]
        if (row[71], row[95], row[86], row[72], row[96], row[117]) == (EFFECT_APPLY_AURA, 3, 1, EFFECT_APPLY_AURA, 23, 45151) else None,  # 4.1529 Burn 46394
    'spell_azjol_nerub_fixate': _taunt_by_hit_unit,  # 4.1435
    'spell_gen_moss_covered_feet': _moss_covered_feet,
    # P14 instance_karazhan.cpp spell_karazhan_overload_aura: OnEffectPeriodic of Overload 29768's PERIODIC_TRIGGER_SPELL (2 s, its
    # DUMMY 29767 prevented) - the holder casts Overload 29766 (arcane damage at TARGET_SRC_CASTER + SRC_AREA_ALLY, 10 yd) at itself
    # with BasePoints0 = amount x 2^tick (CastCustomSpell). Written as a PERIODIC_TRIGGER_SPELL_WITH_VALUE of 29766 (the aura's
    # amount, 200) - the harm-on-allies tick; TICK_VALUE_DOUBLES (kLocalNpcTickValueDoubles) doubles it per tick number.
    'spell_karazhan_overload_aura': lambda row: [(95, 0, 227), (116, 0, 29766)]
        if (row[71], row[95], row[86], row[89], row[116]) == (EFFECT_APPLY_AURA, 23, 6, 0, 29767) and not row[72] and not row[73] else None,
    # P14 instance_black_temple.cpp:344-364 spell_black_temple_shadow_inferno_aura: OnEffectPeriodic of Shadow Inferno 39645's
    # PERIODIC_TRIGGER_SPELL (1 s on the caster, its serverside DUMMY 39657 prevented) - the holder casts Shadow Inferno 39646
    # (shadow damage at TARGET_SRC_CASTER + SRC_AREA_ENEMY, 20 yd) with BasePoints0 = the effect's amount (CastCustomSpell), then
    # raises the amount by 500 (SetAmount). Written as a PERIODIC_TRIGGER_SPELL_WITH_VALUE of 39646 (the aura's amount, 1000);
    # TICK_VALUE_STEPS (kLocalNpcTickValueSteps) adds the 500 after each tick.
    'spell_black_temple_shadow_inferno_aura': lambda row: [(95, 0, 227), (116, 0, 39646)]
        if (row[71], row[95], row[86], row[89], row[116]) == (EFFECT_APPLY_AURA, 23, 1, 0, 39657) else None,
    # P14 ulduar.cpp spell_ulduar_energy_sap_aura: OnEffectPeriodic of Energy Sap 64740's PERIODIC_DAMAGE (1 s, the tick itself kept)
    # the holder casts Energy Sap 64747 at itself, triggered - school damage at TARGET_SRC_CASTER + TARGET_UNIT_SRC_AREA_ALLY, the
    # holder and its allies within 8 yd. Written as a PERIODIC_TRIGGER_SPELL of 64747 beside the damage (EFFECT_1, the same
    # amplitude and target): the harm-on-allies tick (HandlePeriodicTriggerSpellAuraTick with the holder as triggerCaster).
    'spell_ulduar_energy_sap_aura': lambda row: [(72, 0, EFFECT_APPLY_AURA), (87, 0, 6), (90, 0, 0), (96, 0, 23), (99, 0, row[98]),
                                                 (117, 0, 64747), (75, 0, 0), (81, 0, 0)]
        if (row[71], row[95], row[86], row[89]) == (EFFECT_APPLY_AURA, 3, 6, 0) and not row[72] and not row[73] and row[0] == 64740 else None,
    'spell_taunt_brann': _taunt_by_hit_unit,
    'spell_trollgore_invader_taunt': _taunt_by_hit_unit,
    'spell_torch_target_picker': _torch_target_picker,  # 4.1434
    # 4.1454 boss_anetheron.cpp: Sleep (31298) leaves the victim out and keeps three of the others.
    'spell_anetheron_sleep': _victim_excluded(3),
    # 4.1900 boss_freya.cpp spell_freya_unstable_sun_beam (62450, 2026_07_03_00): the characters of the area, RandomResize(1)
    # (3 on 25 players: the 10-player id's count - the 25-player difficulty spell has no script row). Not kept (deviation):
    # a non-character enemy (a pet) may be the one.
    'spell_freya_unstable_sun_beam': _random_resize(1),
    # 4.1514 boss_prince_malchezaar.cpp: Enfeeble (30843) leaves Malchezaar's victim out and keeps five of the others
    # (spell_malchezaar_enfeeble, Load: a creature caster); the health set to 1 is PortMalchezaar's SpellHitTarget.
    'spell_malchezaar_enfeeble': _victim_excluded(5),
    # 4.1454 boss_nethekurse.cpp: Shadow Bolt (30505, the ticks of Dark Spin 30502) at a random unit of the threat list.
    'spell_tsh_shadow_bolt': _random_threat_target,
    # 4.1454 boss_gluth.cpp: Decimate 28375 leaves its target at 5 % of its maximum health.
    'spell_gluth_decimate_damage': _leave_health_pct,
    # 4.1479 boss_gahzranka.cpp: Slam 24326 - the knockback's hit units lose their threat when the area selected fewer
    # units than the threat list holds (the decoder's kLocalNpcThreatWipeFewSpells, THREAT_WIPE_FEW).
    'spell_gahzranka_slam': _threat_wipe_few,
    # 4.1479 boss_netherspite.cpp: Perseverence 30421 - the beam's buff at the player, +30000 maximum health.
    'spell_nether_portal_perseverence': _beam_buff(30000),
    # 4.1473 boss_gluth.cpp: Decimate 28374's SCRIPT_EFFECT - the players around him take Decimate 28375.
    'spell_gluth_decimate': _gluth_decimate,
    # 4.1479 boss_maexxna.cpp: Web Wrap 28622 - the creature's cast at the player; the second tick's cocoon is the port's.
    'spell_web_wrap_damage': _web_wrap,
    # instance_black_temple.cpp: PreventHitEffect, GetCaster()->CastSpell(target, GetEffectValue(), true).
    'spell_black_temple_bloodbolt': _trigger_at_hit(0),
    # spell_generic.cpp: EFFECT_1's SCRIPT_EFFECT - GetCaster()->CastSpell(GetHitUnit(), GetEffectValue(), true).
    'spell_gen_throw_shield': _trigger_at_hit(1),
    # boss_leotheras_the_blind.cpp: the DUMMY's hit unit takes Chaos Blast (37675) from the caster.
    'spell_leotheras_chaos_blast': _trigger_at_hit(0, 37675),
    'spell_gen_parachute': _parachute,
    'spell_gen_steal_weapon': _steal_weapon,
    'spell_item_desperate_defense': _desperate_defense,
    'spell_contagion_of_rot': _contagion_of_rot,
    'spell_gen_sober_up': _sober_up,
    # 4.1526 boss_huhuran.cpp: Poison Bolt 26052 (15 nearest) and Wyvern Sting 26180 (10 nearest).
    'spell_huhuran_poison_bolt': _nearest_targets,
    # 4.1583 boss_lady_deathwhisper.cpp spell_deathwhisper_dark_reckoning: OnEffectPeriodic of Dark Reckoning's (69483)
    # PERIODIC_DUMMY - PreventDefaultAction, the aura's caster casts EFFECT_0's TriggerSpell (69482: shadow damage around the
    # holder, TARGET_DEST_TARGET_ENEMY) at the holder, triggered by the aura effect. That is AuraEffect::
    # HandlePeriodicTriggerSpellAuraTick's own cast for a triggered spell that needs an explicit unit target
    # (SpellInfo::NeedsToBeTriggeredByCaster: the caster casts it at the aura's target) - written as PERIODIC_TRIGGER_SPELL.
    'spell_deathwhisper_dark_reckoning': _periodic_dummy_as_trigger,
    # 4.1746 instance_gnomeregan.cpp spell_gnomeregan_radiation_bolt: OnEffectHit of EFFECT_1's TRIGGER_SPELL (Radiation 9775)
    # is prevented four times in five (roll_chance_i(80)). Not kept (deviation): the one-in-five Radiation - the effect is
    # dropped, Radiation Bolt's own shadow damage stands.
    'spell_gnomeregan_radiation_bolt': lambda row: [(72, 0, 0), (117, 0, 0), (75, 0, 0), (81, 0, 0)]
        if (row[71], row[72], row[117], row[73]) == (EFFECT_SCHOOL_DAMAGE, EFFECT_TRIGGER_SPELL, 9775, 0) else None,
    # 4.1746 instance_ahnkahet.cpp spell_shadow_sickle_periodic_damage: OnEffectPeriodic of Shadow Sickle's PERIODIC_TRIGGER_SPELL
    # (no TriggerSpell of its own) - a creature caster casts Shadow Sickle 56701 at SelectTarget(Random, 0, 40). Written as
    # the trigger of 56701, which RANDOM_TARGET_SPELLS casts at a random unit of the threat list. Not kept (deviation): the
    # 40 yd limit of the pick.
    # P15 spell_item.cpp spell_item_light_lamp: Light Lamp 60535's ACTIVATE_OBJECT at the nearby Lamp Post (TARGET_GAMEOBJECT_
    # NEARBY_ENTRY, the conditions' 56 lamp entries) - PreventHitDefaultEffect, then UseDoorOrButton on the hit object: a goober
    # (type 10, no lock, spell or event) toggled lit for its 8 h autoclose - a display. The effect is dropped (Windle
    # Sparkshine's lamp round on game event 25). Not kept: the lamps' lit state.
    'spell_item_light_lamp': lambda row: [(71, 0, 0), (86, 0, 0), (110, 0, 0)]
        if (row[71], row[86], row[72], row[73]) == (86, 40, 0, 0) else None,
    'spell_axe_flurry': lambda row: _axe_flurry(row),  # P14
    'spell_ahn_kahet_swarmer_aura': lambda row: _swarmer_aura(row),  # P14
    # F6 boss_morogrim_tidewalker.cpp:171-199 spell_morogrim_tidewalker_water_globule_new_target: FilterTargets RandomResize(1) on
    # TARGET_UNIT_SRC_AREA_ENEMY (_random_resize: MaxAffectedTargets 1) and HandleDummy - PreventHitDefaultEffect, then unless the caster's victim
    # has 100000 threat or more AddThreat(hit unit, 1000000) (THREAT_TOP_SPELLS, the runtime's npcThreatTopOnHit).
    'spell_morogrim_tidewalker_water_globule_new_target': _random_resize(1),
    'spell_aggro_drones': lambda row: _aggro_drones(row),  # P14
    # P14 instance_ruby_sanctum.cpp:249-273 spell_ruby_sanctum_rallying_shout: Rallying Shout 75415 (the 2 s tick of the Charscale
    # Commander's Rallying Shout 75414 on each ally around it) is a DUMMY at TARGET_UNIT_SRC_AREA_ALLY 8 yd, no conditions - AfterHit
    # counts the spell's unique targets (the holder among them) and, when that differs from the holder's Rally 75416 stacks
    # (GetAuraCount), removes Rally and casts it anew with that many stacks (CastCustomSpell SPELLVALUE_AURA_STACK) - a count it
    # already has leaves Rally as it is (its 10 s run on). The count and the stacks are the runtime's (ALLY_COUNT_STACKS,
    # ALLY_COUNT_RECAST).
    'spell_ruby_sanctum_rallying_shout': lambda row: _swarmer_aura(row),
    'spell_shadow_sickle_periodic_damage': lambda row: [(116, 0, 56701)]
        if (row[71], row[95], row[116], row[72], row[73]) == (EFFECT_APPLY_AURA, 23, 0, 0, 0) else None,
    # P14 boss_flame_leviathan.cpp spell_shield_generator_aura: Shield Generator 64677's SCHOOL_ABSORB (EFFECT_0, schools 85) has
    # an unlimited amount (CalculateAmount -1) and absorbs EFFECT_0's value percent of every hit of those schools
    # (CalculatePct(damage, 15)) for the aura's 5 s - the damage those schools deal the holder lowered by 15 %: written as
    # MOD_DAMAGE_PERCENT_TAKEN -15 of the same schools. Not kept (deviation): the combat log's absorbed part (the hit reads as
    # lower damage instead).
    # P14 spell_generic.cpp:4943-4975 spell_freezing_circle: OnEffectHitTarget of Freezing Circle 34779's EFFECT_1 SCHOOL_DAMAGE (0 + 1d1)
    # sets the hit damage to EFFECT_0's CalcValue of 34787 outside a dungeon (69574 / 70276 in one: the Pit of Saron's) before the
    # effect adds its own 1 (Spell::EffectSchoolDMG's m_damage +=): 1870 + 1d661 + 1. Its one caster, the Frostbite Invisible Stalker
    # 20061 (summoned by 34787's trigger 34778 of the Zangarmarsh Darkcrest Sorceresses, Bloodscale Enchantresses and Rajis Fyashe,
    # open world), so 34787's value - written as EFFECT_1's BasePoints 1870, DieSides 661.
    'spell_freezing_circle': lambda row: [(81, 0, 1870), (75, 0, 661)]
        if row[0] == 34779 and (row[72], row[81], row[75], row[73]) == (EFFECT_SCHOOL_DAMAGE, 0, 1, 0) else None,
    # P14 boss_kaelthas.cpp:987-1000 spell_kaelthas_burn: OnEffectPeriodic of Burn 36720's PERIODIC_TRIGGER_SPELL (2 s, the Phoenix
    # 21362's own permanent aura; the trigger 36721 is not prevented) deals the holder 5 % of its maximum health + 1 (Unit::DealDamage,
    # itself as attacker) at each tick - written as a PERIODIC_DAMAGE_PERCENT 5 at the caster beside it (EFFECT_1, the same amplitude):
    # the holder's own periodic share (holderPeriodic). Not kept (deviation): the extra 1 point (the share rounds up instead).
    'spell_kaelthas_burn': lambda row: [(72, 0, EFFECT_APPLY_AURA), (96, 0, 89), (87, 0, 1), (90, 0, 0), (81, 0, 4), (75, 0, 1),
                                        (99, 0, row[98])]
        if row[0] == 36720 and (row[71], row[95], row[86], row[72], row[73]) == (EFFECT_APPLY_AURA, 23, 1, 0, 0) and row[98] == 2000 else None,
    # P14 spell_generic.cpp:3843-3873 spell_gen_bandage (the Daggerfen Servant 19733's Bandage 35207 at a friend below 25 %): OnCheckCast
    # fails (SPELL_FAILED_TARGET_AURASTATE) at an explicit unit that has Recently Bandaged 11196, AfterHit the caster casts 11196 at
    # the hit unit (triggered) - written as ExcludeTargetAuraSpell 11196 (Spell.dbc column 27, SpellInfo::CheckTarget's own
    # SPELL_FAILED_TARGET_AURASTATE) and an EFFECT_1 TRIGGER_SPELL of 11196 at the same TARGET_UNIT_TARGET_ALLY (Spell::EffectTriggerSpell's
    # caster casts it at that unit, 11196 needing an explicit one - the decoder's explicit-target trigger): the bandaged friend.
    'spell_gen_bandage': lambda row: [(27, 0, 11196), (72, 0, EFFECT_TRIGGER_SPELL), (87, 0, 21), (90, 0, 0), (117, 0, 11196), (81, 0, 0), (75, 0, 0)]
        if row[0] == 35207 and (row[71], row[86], row[89], row[72], row[73], row[27]) == (EFFECT_APPLY_AURA, 21, 0, 0, 0, 0) else None,
    # P14 boss_koralon.cpp:210-236 spell_flame_warder_meteor_fists_aura: OnEffectProc of Meteor Fists 66808's DUMMY aura (the Flame Warder
    # 35143's own buff; spell_proc: DONE_MELEE_AUTO_ATTACK) - PreventDefaultAction, the holder casts Meteor Fists 66809 (120 % weapon
    # damage at TARGET_UNIT_TARGET_ENEMY) at the proc target, triggered: AuraEffect::HandleProcTriggerSpellAuraProc's own cast (the
    # holder at eventInfo.GetProcTarget()) - written as PROC_TRIGGER_SPELL of 66809 (for the heroic 68160 too: the script names 66809), the
    # row's ProcFlags spell_proc's 4 (SpellMgr::LoadSpellProcs' replacement, which the decoder then reads from the row).
    'spell_flame_warder_meteor_fists_aura': lambda row: [(95, 0, AURA_PROC_TRIGGER_SPELL), (116, 0, 66809), (34, 0, 4)]
        if row[0] in (66808, 68160) and (row[71], row[95], row[86], row[72], row[73]) == (EFFECT_APPLY_AURA, AURA_DUMMY, 1, 0, 0) else None,
    'spell_shield_generator_aura': lambda row: [(95, 0, 87), (80, 0, -_value(row, 0) - 1)]
        if (row[71], row[95], row[72], row[73], row[74]) == (EFFECT_APPLY_AURA, 69, 0, 0, 1) else None,
}

# 4.1434 scripts the creature spell runtime ports by spell id: the spell runs as its columns say and the runtime adds
# the script's work.
RUNTIME_SCRIPTS = {
    # P14 F6 spell_generic.cpp spell_gen_clone_weapon_aura (Copy Weapon 41054 / Copy Offhand Weapon 45205 and the other copy auras): OnApply /
    # OnRemove set the holder's virtual item slots (UNIT_VIRTUAL_ITEM_SLOT_ID) to the caster's weapons and back - the holder's display, which the
    # realm keeps no slot of for a creature (the clone_script / spell_gen_clone weapon copies carry the same display work).
    'spell_gen_clone_weapon_aura': None,
    # P14 F6 instance_black_temple.cpp spell_black_temple_charge_rage_aura: OnEffectPeriodic of Charge Rage's (39575) PERIODIC_TRIGGER_SPELL -
    # PreventDefaultAction, and the creature casts the effect's trigger spell (Charge 39574) at SelectNearbyNoTotemTarget(50 yd): the runtime's
    # npcRandomNearby (RANDOM_NEARBY_SPELLS) picks that unit for the tick's cast.
    'spell_black_temple_charge_rage_aura': None,
    # P15 pilgrims_bounty.cpp: Turkey Tracker 62014's SCRIPT_EFFECT reads the hit character's Turkey Tracker stacks - milestone
    # whispers at 10 / 20 / 30 (the texts not kept), and at 40 Turkinator Credit 62021 (CAST_SPELL criteria) and the aura gone:
    # LocalGameplay::Impl::turkeyTrackerHit at the Wild Turkey's invoker cast.
    'spell_pilgrims_bounty_turkey_tracker': None,
    # midsummer.cpp: AfterEffectApply of the hit character's Braziers Hit! stack - at 8 stacks under Torch Tossing
    # Training (45716) or 20 under Practice (46630) the character casts both success spells (QUEST_COMPLETE 11731 /
    # 11921, 11922 / 11926): LocalGameplay::Impl::braziersHit.
    'spell_braziers_hit': None,
    # 4.1531 boss_hydross_the_unstable.cpp: OnEffectApply of every Mark of Hydross / Corruption (38215-38218, 38231, 40584,
    # 38219-38222, 38230, 40583: MOD_DAMAGE_PERCENT_TAKEN at TARGET_UNIT_SRC_AREA_ENEMY) removes the target's
    # MOD_DAMAGE_PERCENT_TAKEN auras of the same caster - the newest mark replaces the older one. PortHydrossTheUnstable
    # erases its own earlier marks on the characters before each mark (castMark).
    'spell_hydross_mark_of_hydross': None,
    # P15 zone_borean_tundra.cpp spell_q11919_q11940_drake_hunt_aura: Red Dragonblood 46620, the harpooning character's
    # cross-cast at a Nexus Drake Hatchling (26127's SmartAI row 3) - when the DUMMY aura expires (AURA_REMOVE_BY_EXPIRE,
    # the caster still there) the hatchling drops its other auras, leaves combat, follows the caster (4 yd, pi), casts
    # Subdued 46675 at itself, turns friendly and immune and despawns in 180 s; the caster casts Drake Hatchling Subdued
    # 46691 at itself. LocalGameplay::Impl::drakeHuntCast / drakeHuntExpire (local_npc_smart.inc).
    'spell_q11919_q11940_drake_hunt_aura': None,
    # P14 F6 boss_moragg.cpp spell_optic_link_aura: OnEffectPeriodic of Optic Link's (54396) PERIODIC_DAMAGE, before the tick:
    # SetAmount(BasePoints + int(distance to the caster) * 25 + tick number * 100) - tickNpcPeriodic's kLocalNpcOpticLink.
    'spell_optic_link_aura': None,
    # P14 F6 boss_alar.cpp spell_alar_ember_blast: AfterCast of Ember Blast 34133 (the Ember of Al'ar's death cast) deals 2 % of Al'ar's
    # maximum health to him (Unit::DealDamage by the caster) unless he holds Model Visibility (hidden): LocalGameplay::Impl::
    # alarEmberBlast (npcSpellEffects, kLocalAlarEmberBlast).
    'spell_alar_ember_blast': None,
    # P14 F6 instance_black_temple.cpp spell_black_template_free_friend: the SCRIPT_EFFECT of Free Friend 40081 (the Coilskar General's
    # cast at the friendly creature in crowd control) removes the hit unit's auras of IMMUNE_TO_MOVEMENT_IMPAIRMENT_AND_LOSS_CONTROL_MASK
    # mechanics (RemoveAurasWithMechanic): LocalGameplay::Impl::npcFreeFriend (kLocalFreeFriend).
    'spell_black_template_free_friend': None,
    # P14 F6 instance_the_botanica.cpp spell_botanica_shift_form_aura: DoCheckProc of Shift Form 34201 (Frayer's own DUMMY, proc on the
    # spells it takes) - a spell of fire / frost / arcane / shadow (its first school) swaps the creature's form aura (34203 / 34202 /
    # 34204 / 34205: the old one off, the new one cast at itself, triggered) unless a spell of an overlapping school came within the last
    # 6 s: LocalGameplay::Impl::npcShiftFormProc (kLocalShiftForm, from the damage a player's spell deals it).
    'spell_botanica_shift_form_aura': None,
    # P14 F6 zulaman.cpp spell_call_of_the_beast: OnEffectHitTarget of Call of the Beast's (43359) APPLY_AURA - the hit unit casts
    # Fixate 43360 at itself: MOD_TAUNT at TARGET_UNIT_SRC_AREA_ENTRY, 27 yd, whose effect has NO spell_implicit_target condition row -
    # Spell::SearchAreaTargets' entry check then matches every creature (WorldObjectSpellAreaTargetCheck returns true without a
    # condition list): LocalGameplay::Impl::callOfTheBeast taunts every creature within 27 yd (2D) of the hit character onto it for 9 s.
    'spell_call_of_the_beast': None,
    # P14 F6 boss_teron_gorefiend.cpp spell_teron_gorefiend_shadowy_construct: AfterEffectApply of Shadowy Construct 40326's DUMMY on the
    # creature itself - physical-school immunity (frost Spirit spells are allowed by id, which physical immunity never meets), in combat with
    # the zone, 1000000 threat on every attackable character, Brief Stun 41421 at itself: LocalGameplay::Impl::shadowyConstructApply.
    'spell_teron_gorefiend_shadowy_construct': None,
}

# P14 F6 the proc auras whose whole work is an inert script (INERT_SCRIPTS: spell_item_lil_phylactery) - no trigger spell, the
# generator's inert_proc_triggers and the decoder's localNpcInertProcSpell skip their proc definition.
INERT_PROC_SPELLS = {69732}

# P15 the spells a creature's CROSS_CAST has characters cast at it whose script a hand-written runtime carries (the generator's
# synthetic AC_PLAYER_SCRIPT_CAST): Red Dragonblood 46620 (spell_q11919_q11940_drake_hunt_aura above).
PLAYER_SCRIPT_CROSS_CASTS = {46620}

# name -> row -> {other spell: edits}: the edits of other rows a script's port needs. spell_item_desperate_defense's
# OnEffectRemove of the absorb takes the serverside root and pacify (33897, UntilCancelled) away: it takes the
# aura's own duration index.
ROW_EXTRAS = {'spell_item_desperate_defense': lambda row: {33897: [(40, 0, row[40])]},
              # 4.1435 the holder's casts at itself, aimed at the unit target for the creature caster that carries them.
              'spell_gen_moss_covered_feet': lambda row: {6869: [(86, 0, 6)]},
              'spell_azjol_nerub_web_wrap_aura': lambda row: {52087: [(72, 0, 0), (73, 0, 0), (86, 0, 6)]},
              'spell_gen_paralytic_poison': lambda row: {35202: [(86, 0, 6)]},
              'spell_gen_choking_vines': lambda row: {35247: [(86, 0, 6), (87, 0, 6)]},
              # 4.1450 spell_bloodspore_haze: EFFECT_2's SCRIPT_EFFECT is the stack check itself (the mechanism's kind 2);
              # the hit unit's Psychosis (50396: periodic damage and confusion on itself) aims at the unit target.
              'spell_bloodspore_haze': lambda row: {50380: [(73, 0, 0)], 50396: [(86, 0, 6), (87, 0, 6)]},
              # 4.1583 Snake Wrap 55126 (the holder's cast at itself: stun and transform at TARGET_UNIT_CASTER) aims at the
              # unit target; EFFECT_2's summon of the Snake Wrap creature 29742 at the holder's spot is dropped (NOT kept: the
              # wrap the others kill to free the holder - the stun runs its 10 s).
              'spell_sladran_grip_of_sladran_aura': lambda row: {55126: [(86, 0, 6), (87, 0, 6), (73, 0, 0)]},
              # P14 Worgen's Call 53095 (the holder's cast at itself at TARGET_UNIT_CASTER) aims at the unit target.
              'spell_infected_worgen_bite_aura': lambda row: {53095: [(86, 0, 6), (87, 0, 6), (88, 0, 6)]},
              # 4.1583 the tick-cast lists' picks (the holder's casts at itself) aim at the unit target.
              'spell_item_dementia': lambda row: {s: [(86 + k, 0, 6) for k in range(3)] for s in (41406, 41409)},
              'spell_shadowfang_keep_forsaken_skills_aura': lambda row: {s: [(86, 0, 6)] for s in list(range(7038, 7052)) + [7053]},
              # 4.1588 Sneeze 31428 (stun at TARGET_UNIT_CASTER) and Rattled 32437 (transform and armor at the caster).
              'spell_allergies': lambda row: {31428: [(86, 0, 6)]},
              'spell_mark_of_malice': lambda row: {33494: [(86, 0, 6)]},  # 4.1588 the holder's damage at itself
              'spell_karazhan_brittle_bones_aura': lambda row: {32437: [(86, 0, 6), (87, 0, 6)]},
              # P14 F6 Chest Pains 41356 (a stun and school damage at TARGET_UNIT_CASTER: the holder's own cast, aimed at the unit target)
              'spell_black_temple_curse_of_the_bleakheart_aura': lambda row: {41356: [(86, 0, 6), (87, 0, 6)]},
              # P14 spell_pal_immunities: Forbearance 25771 (MECHANIC_IMMUNITY at TARGET_UNIT_TARGET_ANY) lands on the hit unit, the
              # Divine Shield caster itself - aimed at the caster for the creature that adds it to itself (the self-cast list).
              'spell_pal_immunities': lambda row: {25771: [(86, 0, 1)]}}

# 4.1435 the scripts the creature spell runtime ports with code of its own (include/game/local_npc_spell_mechanisms.inc;
# the decoder's kLocalNpcMechanismScripts carries the same table): name -> {spell: (cast, kind, flags)} - kind 1 the cast
# at the holder at the aura's removal (flags 1: unless the holder has it, 2: at the expiry alone), 2 at its StackAmount,
# 3 a buff's melee cleave with that extra attack, 4.1454 kind 5 a buff whose holder's damage of the DONE proc flags in `flags`
# heals it for half (the cast's BasePoints).
#   spell_azjol_nerub_web_wrap_aura      OnRemove of the root: the holder casts Web Wrap (52087: the stun; its cocoon
#                                         model and the Web Wrap creature 28619 that frees it when killed are not kept)
#                                         unless it has it.
#   spell_black_temple_wyvern_sting_aura AfterEffectRemove of the stun: the caster casts Wyvern Sting (24336) at it.
#   spell_gen_paralytic_poison           at the expiry (AURA_REMOVE_BY_EXPIRE) the holder casts Paralysis (35202).
#   spell_gen_choking_vines              at the fifth stack the vines go and the holder casts Choking Wound (35247).
#   spell_warr_sweeping_strikes          the melee hits strike a nearby second enemy for the unmitigated damage
#   spell_rog_blade_flurry               (26654 / 22482: CastCustomSpell BP0, SelectNearbyNoTotemTarget).
#   spell_gen_vampiric_touch             4.1454 the holder's melee damage (ProcFlags 0x14: DONE_MELEE_AUTO_ATTACK,
#                                         DONE_SPELL_MELEE_DMG_CLASS) heals it for half: CastCustomSpell 52724 BP0.
MECHANISM_SCRIPTS = {
    'spell_azjol_nerub_web_wrap_aura': {52086: (52087, 1, 1)},
    'spell_black_temple_wyvern_sting_aura': {41186: (24336, 1, 0)},
    'spell_gen_paralytic_poison': {35201: (35202, 1, 2)},
    # 4.1526 spell_huhuran_wyvern_sting (boss_huhuran.cpp): AfterEffectRemove of the MOD_STUN, only for
    # AURA_REMOVE_BY_ENEMY_SPELL (a dispel) - the caster casts Wyvern Sting 26233 at the holder with BasePoints 3000
    # (PLAIN_ROW_EDITS below). Flags 4: the removal cast only after a dispel.
    'spell_huhuran_wyvern_sting': {26180: (26233, 1, 4)},
    # 4.1524 spell_astromancer_wrath_of_the_astromancer (boss_astromancer.cpp): AfterEffectRemove of the PERIODIC_TRIGGER_SPELL
    # at the expiry (AURA_REMOVE_BY_EXPIRE) - the holder casts EFFECT_1's value, Wrath of the Astromancer 42787, at itself with
    # the aura's caster as original caster: carried as the caster's cast at the holder (42787's row edit below).
    'spell_astromancer_wrath_of_the_astromancer': {42783: (42787, 1, 2)},
    'spell_gen_choking_vines': {35244: (35247, 2, 0)},
    'spell_warr_sweeping_strikes': {18765: (26654, 3, 0), 35429: (26654, 3, 0)},
    'spell_rog_blade_flurry': {33735: (22482, 3, 0), 51211: (22482, 3, 0)},
    # 4.1450 spell_bloodspore_haze (zone_borean_tundra.cpp): OnEffectHitTarget of EFFECT_2 - at five Bloodspore Haze
    # (its StackAmount) the hit unit casts Psychosis (50396) at itself and the haze goes.
    'spell_bloodspore_haze': {50380: (50396, 2, 0)},
    # 4.1461 spell_shield_of_bones_aura (forge_of_souls.cpp): AfterEffectAbsorb sums the absorbed damage; once it reaches
    # EFFECT_0's BasePoints + 1 the aura's caster casts Shield of Bones (69642, school damage around itself) - once.
    # Kind 4: the absorb-spent cast (the runtime's npcAbsorbSpentCasts).
    'spell_shield_of_bones_aura': {69069: (69642, 4, 0)},
    # 4.1454; 4.1578 its second spell 60501 carries 52723's columns (EFFECT_0 DUMMY at the caster, ProcFlags 0x14).
    'spell_gen_vampiric_touch': {52723: (52724, 5, 0x14), 60501: (52724, 5, 0x14)},
    # 4.1470 spell_four_horsemen_mark_aura (boss_four_horsemen.cpp): AfterEffectApply of the DUMMY - the aura's caster casts
    # Mark of the Horsemen (28836, school damage at the unit) at the holder with the damage of the stack count (none at
    # one stack, then 500 / 1500 / 4000 / 12500 / 20000, 1000 more per stack beyond the sixth). Kind 6: the stack cast
    # (the runtime's npcStackCasts).
    'spell_four_horsemen_mark_aura': {28832: (28836, 6, 0), 28833: (28836, 6, 0), 28834: (28836, 6, 0), 28835: (28836, 6, 0)},
    # 4.1479 spell_boss_salramm_steal_flesh_aura (boss_salramm.cpp): AfterEffectRemove of Steal Flesh's PERIODIC_DUMMY
    # channel (52708, any removal) - the aura's caster casts Steal Flesh 52712 at itself (REMOVAL_CASTER_CASTS) and Steal
    # Flesh 52711 at the holder, both triggered. Kind 7: the removal cast at the holder (kind 1's) with the caster's own cast.
    'spell_boss_salramm_steal_flesh_aura': {52708: (52711, 7, 0)},
    # 4.1482 spell_mark_of_kazrogal / spell_mark_of_kazrogal_aura (boss_kazrogal.cpp): OnObjectAreaTargetSelect of EFFECT_0
    # removes the units without mana (Acore::PowerCheck(POWER_MANA, false): flags 1), and OnEffectPeriodic of the
    # PERIODIC_MANA_LEECH - a holder whose mana is below the effect's base amount (BasePoints + 1) casts Mark of Kaz'rogal
    # 31463 at itself (triggered) and the aura ends (SetDuration(0)). Kind 20: the mana-below cast (the runtime's
    # npcManaBelowCasts); the holder's cast is carried as the aura's caster's at the holder (31463's row aims at the unit
    # target's surroundings, PLAIN_ROW_EDITS below).
    'spell_mark_of_kazrogal': {31447: (31463, 20, 1)},
    # 4.1578 spell_gen_apply_aura_after_expiration as spell_itch_aq20 / spell_itch_aq40 (spell_generic.cpp): AfterEffectRemove of
    # Itch's EFFECT_0 DUMMY at the expiry (AURA_REMOVE_BY_EXPIRE) - the aura's caster casts Hive'Zara Catalyst 25187 / Vekniss
    # Catalyst 26078 at the holder: kind 1 at the expiry alone (flags 2).
    'spell_itch_aq20': {25185: (25187, 1, 2)},
    'spell_itch_aq40': {26077: (26078, 1, 2)},
    # 4.1583 zone_blades_edge_mountains.cpp spell_npc22275_crystal_prison_aura: OnEffectPeriodic of Crystal Prison's (40846)
    # PERIODIC_DUMMY, at its first tick (4 s) - PreventDefaultAction, SetDuration(0) and the holder casts Crystal Shatter
    # 40898 (fire damage at its allies around it) at itself, triggered. Carried as the aura lasting until that tick and the
    # expiry's cast (kind 1, flags 2: not after a dispel, which ends it before the tick); the holder's cast is the aura
    # caster's at the holder (40898's row edit below, REMOVAL_AREA_AT_HOLDER). MECHANISM_ROW_EDITS gives the aura its 4 s.
    'spell_npc22275_crystal_prison_aura': {40846: (40898, 1, 2)},
    # 4.1583 boss_slad_ran.cpp spell_sladran_grip_of_sladran_aura: OnEffectPeriodic of Grip of Slad'ran's (55093)
    # PERIODIC_DUMMY (1 s) - at five stacks (its StackAmount) SetDuration(0) and the holder casts Snake Wrap 55126 at itself,
    # triggered. Kind 2: the cast at the StackAmount. NOT kept: AzerothCore casts at the tick after the fifth application
    # (up to a second later) - here at the fifth application itself.
    'spell_sladran_grip_of_sladran_aura': {55093: (55126, 2, 0)},
    # 4.1588 instance_shadow_labyrinth.cpp spell_mark_of_malice: OnEffectProc of Mark of Malice's (33493) DUMMY - its five charges
    # spent by the melee hits the holder takes (ProcFlags 0x28, the decoder's player charges); PreventDefaultAction, and at the
    # proc that finds one charge left (GetCharges() > 1 returns; ConsumeProcCharges follows the hook) the holder casts Mark of
    # Malice 33494 (shadow damage at itself), triggered. Kind 1 flags 8: the removal cast only when the charges are spent.
    'spell_mark_of_malice': {33493: (33494, 1, 8)},
    # P14 zone_grizzly_hills.cpp spell_infected_worgen_bite_aura: AfterEffectApply of Infected Worgen Bite's (53094) PERIODIC_DAMAGE
    # (REAPPLY: each stack) - on a character at StackAmount (3) SetDuration(0) and the holder casts Worgen's Call 53095 at itself
    # (transform into 27020, silence, +250 attack power), triggered. Kind 2: the cast at the StackAmount.
    'spell_infected_worgen_bite_aura': {53094: (53095, 2, 0)},
    # P14 pit_of_saron.cpp spell_pos_blight_aura: OnEffectPeriodic of Blight 69603's PERIODIC_DAMAGE - at its last tick (GetTickNumber
    # == GetTotalTicks: 15 s / 3 s, the expiry itself) the holder casts Blight 69604 at itself, triggered (an area of the same
    # damage over time at TARGET_DEST_CASTER + TARGET_UNIT_DEST_AREA_ALLY, 12 yd). Kind 1 flags 2: the cast at the expiry alone (a
    # dispel or the holder's death ends it before the last tick). 69604 is carried as the aura caster's cast at the holder
    # (MECHANISM_ROW_EDITS: the enemies of the creature around the holder). The script is 69604's too: each unit it reached
    # casts 69604 again at its own last tick - the blight goes on from holder to holder.
    'spell_pos_blight_aura': {69603: (69604, 1, 2), 69604: (69604, 1, 2)},
    # P14 F6 instance_black_temple.cpp spell_black_temple_skeleton_shot_aura: AfterEffectRemove of Skeleton Shot's (41171) EFFECT_1 PERIODIC_DAMAGE
    # with AURA_REMOVE_BY_DEATH - the dead holder casts EFFECT_2's value (41173 + 1 die point = 41174, Summon Skeleton: a Skeletal Corpse
    # 23389 at its own spot), triggered. Kind 1 flags 16: the removal cast only at the holder's death - the holder's own summon
    # (the runtime's playerSpellSummon; the generator's death_summon_cast).
    'spell_black_temple_skeleton_shot_aura': {41171: (41174, 1, 16)},
    # P14 F6 instance_serpent_shrine.cpp spell_serpentshrine_cavern_serpentshrine_parasite: AfterEffectRemove of Serpentshrine Parasite's (39044)
    # PERIODIC_DAMAGE - any removal, the death included - in an instance with a script: the holder casts Summon Serpentshrine Parasite 39045
    # (a Serpentshrine Parasite 22379 in front of it), triggered. Kind 1 flags 32: the holder's own summon at any removal (the runtime's
    # playerSpellSummon; the generator's death_summon). GERATEN: the instance condition is read as met (the Colossus stands in Serpentshrine Cavern).
    'spell_serpentshrine_cavern_serpentshrine_parasite': {39044: (39045, 1, 32)},
    # P14 F6 boss_shirrak_the_dead_watcher.cpp spell_auchenai_possess: Possess 33401 (the Phantasmal Possessor's channel: PERIODIC_TRIGGER_SPELL without
    # a trigger spell, the root beside it) - OnEffectRemove at AURA_REMOVE_BY_EXPIRE: the caster casts Possess 32830 (MOD_CHARM) at the target, triggered:
    # kind 1 flags 2. 32830 itself (no mechanism cast: kind 0) is the charm whose OnEffectUpdatePeriodic (CalcPeriodic: every 2 s) ends it
    # (SetDuration(0)) once its holder is at 50 % health or below - kLocalNpcEndsBelowHealth (the runtime's npcPeriodic tick).
    'spell_auchenai_possess': {33401: (32830, 1, 2), 32830: (0, 0, 0)},
    # P14 F6 instance_serpent_shrine.cpp spell_serpentshrine_cavern_infection (Initial Infection 39032, Rampant Infection 39042): AfterEffectRemove of
    # EFFECT_1's DUMMY at AURA_REMOVE_BY_EXPIRE in an instance with a script - the holder casts Rampant Infection 39042 at itself, MaxTargets 1,
    # BasePoints 0 / 1 = the aura's amount + 500: a spread to one ally within 10 yd (39042: school damage and the same dummy aura at
    # TARGET_UNIT_SRC_AREA_ALLY around the holder), whose own aura spreads on at its expiry. Carried as the aura caster's cast at the holder
    # (kind 1 flags 2, REMOVAL_AREA_AT_HOLDER: TARGET_DEST_TARGET_ENEMY / TARGET_UNIT_DEST_AREA_ENEMY, MaxAffectedTargets 1, the
    # MECHANISM_ROW_EDITS below). GERATEN: every hop carries the first hop's amount 3501 (AC adds 500 per hop: 4001, 4501, ...); the
    # instance condition is read as met (Underbog Colossus 21251 stands in Serpentshrine Cavern); the chain ends with the caster (the Colossus).
    'spell_serpentshrine_cavern_infection': {39032: (39042, 1, 2), 39042: (39042, 1, 2)},
}

# P14 F5r5 spell_gen_turkey_marker (spell_generic.cpp, 25281 Turkey Marker: the killed turkeys' Marker at their killer - SmartAI action 134): the
# aura's OnEffectPeriodic pops each stack when its own 25 s ran out and, once StackAmount reaches 15 (and stays below 40: the script's own latch,
# `stackAmount = 40` after the cast), the HOLDER casts Turkey Vengeance 25285 at itself with the marker's caster as original caster. Kind 21: the cast
# at the stack threshold in `flags` (15), once per aura, the aura staying (the runtime's npcMaxStackSpellId + npcMaxStackThreshold); the dummy tick is
# dropped (_periodic_dummy_as_marker). GERATEN: the per-stack expiry is one timer - every application refreshes the whole aura (the runtime's
# stacking), so a stack never expires alone; a marker kept for 25 s without a new kill ends all stacks at once (~80 %: the kills come within seconds).
MECHANISM_SCRIPTS['spell_gen_turkey_marker'] = {25281: (25285, 21, 15)}
# P14 F5r5 spell_gen_consume as spell_consume_aq20 (spell_generic.cpp, Consume 25371: the Flesh Hunter 15335's 8 s stun on its victim):
#   OnEffectUpdatePeriodic of EFFECT_2 (every tick, trigger spell 0): the aura's caster casts Consume Leech 25373 at the holder, triggered - and a dead
#   caster removes the aura; spell_gen_10pct_count_pct_from_max_hp on 25373 makes its hit 10 % of the holder's maximum health (a HEALTH_LEECH).
#   AfterEffectRemove of the MOD_STUN: by DEATH the caster casts Consume Leech Heal 25378 (HEAL_MAX_HEALTH) at itself; by EXPIRE it casts Consume Spit
#   Out 25383 at the holder. Kind 22: the expiry cast at the holder (flags 2) with the caster's own heal at the holder's death (REMOVAL_CASTER_CASTS,
#   the decoder's npcRemovalCasterDeathOnly); the tick is the tick-cast list below, EFFECT_0's TELEPORT_UNITS (the victim behind the caster) is dropped.
#   GERATEN: the teleport behind the caster is not kept (the victim stays where it stood, ~75 % harmless: the stun holds it 8 s); the aura does not end when
#   the caster dies first (the tick finds no caster and casts nothing; the stun runs out); 25373's heal of the caster is the damage dealt times its
#   multiplier (AC heals from the effect's own small amount).
MECHANISM_SCRIPTS['spell_consume_aq20'] = {25371: (25383, 22, 2)}
# 4.1583 the row edits of MECHANISM_SCRIPTS / TICK_CAST_LISTS scripts whose port also needs its spell's own row changed
# (install applies them beside the mechanism): name -> row -> edits or None.
MECHANISM_ROW_EDITS = {
    # P14 F5r5 Consume 25371: EFFECT_0 TELEPORT_UNITS dropped (GERATEN above), EFFECT_2's PERIODIC_TRIGGER_SPELL (no trigger spell) names Consume Leech 25373.
    'spell_consume_aq20': lambda row: [(71, 0, 0), (118, 0, 25373)] if row[0] == 25371 and (row[71], row[72], row[95 + 1], row[73], row[95 + 2], row[116 + 2]) ==
        (5, EFFECT_APPLY_AURA, 12, EFFECT_APPLY_AURA, AURA_PERIODIC_TRIGGER_SPELL, 0) else None,
    'spell_gen_turkey_marker': lambda row: _periodic_dummy_as_marker(row),  # P14 F5r5
    'spell_npc22275_crystal_prison_aura': _drop_periodic_dummy(35),  # SpellDuration 35: 4000 ms, the first tick
    'spell_sladran_grip_of_sladran_aura': _periodic_dummy_as_marker,
    'spell_item_dementia': _tick_list_aura,
    'spell_shadowfang_keep_forsaken_skills_aura': _tick_list_aura,
    'spell_allergies': lambda row: _dummy_tick_aura(row),  # 4.1588
    'spell_karazhan_brittle_bones_aura': lambda row: _dummy_tick_aura(row),
    # P14 F6 Curse of the Bleakheart 41170 carries a second effect, an unscripted DUMMY at the caster (BasePoints 4499) that the script never reads
    # (only EFFECT_0 is registered) - dropped with the periodic edit.
    'spell_black_temple_curse_of_the_bleakheart_aura': lambda row: _bleakheart_aura(row),
    # P14 F6 Possess 32830's EFFECT_1 (MECHANIC_IMMUNITY to charm on the possessed character, 10 s) is dropped: the character keeps no charm immunity
    # after the possession. GERATEN: a second Possess in the seconds after the first would not be refused. 33401 stays as it is.
    'spell_auchenai_possess': lambda row: [(72, 0, 0)] if row[0] == 32830 and (row[72], row[96], row[111]) == (EFFECT_APPLY_AURA, 77, 1) and not row[73] else
        [] if row[0] == 33401 else None,
    'spell_shadowfang_keep_haunting_spirits_aura': lambda row: _dummy_tick_aura(row),  # P14
    # P14 Blight 69604 (PERIODIC_DAMAGE at TARGET_DEST_CASTER / TARGET_UNIT_DEST_AREA_ALLY, 12 yd): the blighted character casts it at
    # itself (spell_pos_blight_aura, kind 1), so it reaches that character and its allies around it. Carried as the aura caster's
    # cast at the holder, as Mark of Kaz'rogal 31463: TARGET_DEST_TARGET_ENEMY / TARGET_UNIT_DEST_AREA_ENEMY. 69603 stays as it is.
    # P14 F6 Rampant Infection 39042 (school damage and a dummy aura at TARGET_SRC_CASTER / TARGET_UNIT_SRC_AREA_ALLY, 10 yd): the infected character
    # casts it at itself (spell_serpentshrine_cavern_infection, kind 1), the one ally around it takes it: the aura caster's cast at the holder,
    # TARGET_DEST_TARGET_ENEMY / TARGET_UNIT_DEST_AREA_ENEMY, one random target (SPELLVALUE_MAX_TARGETS 1), both amounts 3500 + 1 die point
    # (SPELLVALUE_BASE_POINT0 / 1 = the aura's 3000 + 500). Initial Infection 39032 itself stays.
    'spell_serpentshrine_cavern_infection': lambda row: [] if row[0] == 39032 and row[71] == 2 and row[95 + 1] == AURA_DUMMY else \
        [(86, 0, 53), (89, 0, 16), (87, 0, 53), (90, 0, 16), (212, 0, 1), (80, 0, 3500), (81, 0, 3500)] if row[0] == 39042 and \
        (row[71], row[86], row[89], row[72], row[87], row[90]) == (2, 22, 30, EFFECT_APPLY_AURA, 22, 30) and row[96] == AURA_DUMMY and not row[73] and not row[212] else None,
    'spell_pos_blight_aura': lambda row: [(86, 0, 53), (89, 0, 16)] if (row[71], row[95], row[86], row[89]) == (EFFECT_APPLY_AURA, 3, 18, 31) and
        not row[72] and not row[73] else [] if (row[71], row[95], row[86], row[89]) == (EFFECT_APPLY_AURA, 3, 6, 0) and not row[72] and not row[73] else None,
}

# 4.1583 the scripts whose aura tick makes its holder cast a spell picked from a list at itself (the decoder's
# kLocalNpcTickCastLists carries the same table): name -> {spell: (spells, flags)} - one pick per tick
# (SelectRandomContainerElement / RAND / urand: a spell listed twice is twice as likely); flags 1: a pick at the aura's
# application as well, 2: the previous pick's aura goes before the next (RemoveAurasDueToSpell). The holder's casts are
# carried as the aura caster's at the holder (the picks' rows aim at the unit target, ROW_EXTRAS).
#   spell_item_dementia                       Dementia 41404: every 5 s Dementia 41406 or 41409 (RAND).
#   spell_shadowfang_keep_forsaken_skills_aura Forsaken Skills 7054: at the application and every 30 s one of the fifteen
#                                              Forsaken Skill auras, urand(7038, 7053) with 7052 read as 7053 (so 7053 twice).
#                                              NOT kept: the picks' SPELL_AURA_MOD_SKILL (-101 to one weapon or magic skill)
#                                              has no creature-side reading on a character - the aura lands, the skill stays.
TICK_CAST_LISTS = {
    'spell_item_dementia': {41404: ((41406, 41409), 0)},
    'spell_consume_aq20': {25371: ((25373,), 0)},  # P14 F5r5 Consume: Consume Leech 25373 every tick, the caster's cast at the holder
    # 4.1588 the DUMMY auras a script makes periodic (DoEffectCalcPeriodic: isPeriodic, its own amplitude - TICK_TIMINGS):
    #   spell_allergies                   Allergies 31427: every urand(10 s, 60 s) - drawn once, at the application - the holder
    #                                     casts Sneeze 31428 (a 1 s stun) at itself (OnEffectUpdatePeriodic: each tick).
    #   spell_karazhan_brittle_bones_aura Brittle Bones 32441: every 5 s, roll_chance_i(35) - the holder casts Rattled 32437
    #                                     (skeleton transform and -100 % armor for 10 s) at itself; PreventDefaultAction.
    'spell_allergies': {31427: ((31428,), 0)},
    'spell_karazhan_brittle_bones_aura': {32441: ((32437,), 0)},
    # P14 F6 instance_black_temple.cpp spell_black_temple_curse_of_the_bleakheart_aura: Curse of the Bleakheart 41170's DUMMY made periodic
    # (CalcPeriodic: 5 s), each tick PreventDefaultAction and roll_chance_i(20): the holder casts Chest Pains 41356 (a 5 s stun and 7-31
    # school damage at itself), triggered - the same shape as Brittle Bones above.
    'spell_black_temple_curse_of_the_bleakheart_aura': {41170: ((41356,), 0)},
    'spell_shadowfang_keep_forsaken_skills_aura': {7054: (tuple(range(7038, 7052)) + (7053, 7053), 3)},
    # P14 instance_shadowfang_keep.cpp spell_shadowfang_keep_haunting_spirits_aura: Haunting Spirits 7057's DUMMY made periodic
    # (CalcPeriodic: urand(30 s, 90 s), redrawn after every tick by OnEffectUpdatePeriodic's CalculatePeriodic): each tick the
    # holder casts the effect's amount, Summon Haunting Spirit 7067 (a Haunting Spirit 4958 at its summon spot), triggered -
    # the holder's own summon (the runtime's playerSpellSummon).
    'spell_shadowfang_keep_haunting_spirits_aura': {7057: ((7067,), 0)},
}

# 4.1583 the scripts whose hit or AfterCast makes the caster cast spells picked from a list at the hit / explicit unit
# (the decoder's kLocalNpcTargetCastLists carries the same table): name -> {spell: (spells, count)} - `count` picks, each
# random from the list (repeats allowed; a spell listed several times is as many times as likely).
#   spell_voodoo                RAND(Brew, Ghostly, RAND(Hex 16707 / 16708 / 16709), Grow, Launch): one of five, the hex
#                               one of three - the list holds each of the four others three times.
#   spell_cataclysm_breath      AfterCast: four casts at the explicit target, each RAND of the eight breaths, triggered.
#   spell_winter_veil_mistletoe the SCRIPT_EFFECT's hit player: RAND(Create Holly, Create Mistletoe, Create Snowflakes).
TARGET_CAST_LISTS = {
    'spell_voodoo': {17009: ((16712, 16712, 16712, 16713, 16713, 16713, 16707, 16708, 16709, 16711, 16711, 16711, 16716, 16716, 16716), 1)},
    'spell_cataclysm_breath': {46292: ((46293, 46294, 46295, 46296, 46297, 46298, 46299, 46300), 4)},
    'spell_winter_veil_mistletoe': {26218: ((26207, 26206, 45036), 1)},
    # P14 instance_karazhan.cpp:562-582 spell_karazhan_blink: OnEffectHitTarget of Blink 29883's EFFECT_0 DUMMY (TARGET_UNIT_SRC_AREA_ENEMY
    # 30 yd, one random unit - spell_gen_select_target_count_15_1) - PreventHitDefaultEffect, the caster's ThreatMgr::ResetAllThreat
    # (THREAT_RESET_SPELLS) and CastSpell(hit unit, Blink 29884, true): the caster's TELEPORT_UNITS to the unit's spot.
    'spell_karazhan_blink': {29883: ((29884,), 1)},
}
# 4.1583 list picks the creature runtime does not cast (the generator does not require them; the runtime skips a pick it has no
# definition for or one read as the creature's own buff, the cast doing nothing): Special Brew 16712 (INEBRIATE and
# SPELL_AURA_MOD_INVISIBILITY_DETECT on the hit character - no creature-side reading of either), Grow 16711 (a positive scale
# and speed buff at TARGET_UNIT_TARGET_ANY, which the creature decoder reads as the caster's own buff) and Launch 16716 (its
# knockback carries a periodic trigger of its own - a triggered creature spell may not trigger further). NOT kept: three
# Voodoo casts in five do nothing (Ghostly and the three hexes land).
NOT_CAST_PICKS = {16712, 16711, 16716}

# 4.1588 the tick timing of the DUMMY auras TICK_CAST_LISTS names that a script makes periodic (the decoder's
# kLocalNpcTickTimings carries the same table): spell -> (lowest amplitude ms, highest ms, the pick's chance in percent).
# A range is drawn once per aura, at its application (CalcPeriodic runs when the aura is built).
TICK_TIMINGS = {31427: (10000, 60000, 100), 32441: (5000, 5000, 35), 41170: (5000, 5000, 20)}
# P14 the timings drawn again after every tick (OnEffectUpdatePeriodic -> CalculatePeriodic; the decoder's redraw flag): Haunting
# Spirits 7057's urand(30 s, 90 s).
TICK_TIMINGS[7057] = (30000, 90000, 100)
TICK_REDRAWS = {7057}

# 4.1588 the stack decay scripts (the decoder's kLocalNpcStackDecays carries the same table): name -> {spell: stacks}. At the
# aura's first application (OnEffectApply, AURA_EFFECT_HANDLE_REAL) ModStackAmount(stacks) - up to the spell's StackAmount;
# at each periodic tick ModStackAmount(-1) before the default tick (whose amount follows the stack count: AuraEffect::
# CalculateAmount x the stacks); the tick that finds one stack removes the aura - that tick still lands at one stack.
#   spell_fungal_decay           Fungal Decay 32065: five stacks, one fewer at each 3 s periodic damage tick (and slow).
#   spell_gen_shriveling_gaze    Shriveling Gaze 37589: twenty stacks, one fewer each second at EFFECT_0's tick, whose
#                                trigger (the 30023 proc placeholder) PreventDefaultAction keeps from casting - the dropped
#                                EFFECT_0 (STACK_DECAY_ROW_EDITS) leaves no tick: NOT kept, the stacks stepping back (its
#                                MOD_STAT is 0 and its MOD_SCALE has no reading on a character; the aura ends at 20 s, as
#                                the twenty one-second steps end it, unless recast).
STACK_DECAY_SCRIPTS = {
    'spell_fungal_decay': {32065: 5},
    'spell_gen_shriveling_gaze': {37589: 20},
}


def _drop_prevented_trigger(row):
    """4.1588 spell_gen_shriveling_gaze: EFFECT_0's PERIODIC_TRIGGER_SPELL of 30023 whose every tick PreventDefaultAction
    stops - the trigger never runs; the effect is dropped."""
    if row[71] != EFFECT_APPLY_AURA or row[95] != AURA_PERIODIC_TRIGGER_SPELL or row[116] != 30023:
        return None
    return [(71, 0, 0), (95, 0, 0), (98, 0, 0), (116, 0, 0)]


STACK_DECAY_ROW_EDITS = {'spell_gen_shriveling_gaze': _drop_prevented_trigger}


# 4.1454 the scripts whose hit or AfterCast makes the caster cast spells at itself, triggered (the decoder's
# kLocalNpcSelfCastLists carries the same table): name -> {spell: (spells, count)} - `count` equal to the list's length
# casts each in order, a smaller one picks `count` at random, a pick may repeat (SelectRandomContainerElement, urand).
#   spell_kormok_summon_bone_minions     the SCRIPT_EFFECT's four Summon Bone Minion (27690-27693).
#   spell_kormok_summon_bone_mages       two of the four Summon Bone Mage corners (27696-27699).
#   spell_ragnaros_summon_sons_of_flame  AfterCast: the eight Summon Son of Flame (21110-21117).
#   spell_ragnaros_lava_burst_randomizer AfterCast: three of the eight Lava Burst traps (21886-21907).
SELF_CAST_LISTS = {
    'spell_kormok_summon_bone_minions': {27687: ((27690, 27691, 27692, 27693), 4)},
    'spell_kormok_summon_bone_mages': {27695: ((27696, 27697, 27698, 27699), 2)},
    'spell_ragnaros_summon_sons_of_flame': {21108: ((21117, 21110, 21111, 21112, 21113, 21114, 21115, 21116), 8)},
    'spell_ragnaros_lava_burst_randomizer': {21908: ((21886, 21900, 21901, 21902, 21903, 21905, 21906, 21907), 3)},
    # 4.1578 arcatraz.cpp spell_arcatraz_soul_steal_aura: OnEffectApply of the holder's MOD_DAMAGE_PERCENT_DONE the aura's caster
    # casts Soul Steal 36782 (its own damage buff) at itself. Not kept: OnEffectRemove's removal of the buff when the debuff
    # ends early (a dispel or the holder's death); 36782 has the debuff's duration (index 18), so it ends with it otherwise.
    'spell_arcatraz_soul_steal_aura': {36778: ((36782,), 1)},
    # 4.1900 boss_razorscale.cpp spell_razorscale_summon_iron_dwarves (2026_07_21_01): the SCRIPT_EFFECT's caster (the spawner)
    # casts two Summon Iron Dwarf Guardian (62926) and a Summon Iron Dwarf Watcher (63135) for 63968, a guardian and two
    # watchers for 63970 / 63969.
    'spell_razorscale_summon_iron_dwarves': {63968: ((62926, 62926, 63135), 3), 63970: ((62926, 63135, 63135), 3),
                                             63969: ((62926, 63135, 63135), 3)},
    # 4.1746 instance_drak_tharon_keep.cpp spell_dtk_summon_random_drakkari: the SCRIPT_EFFECT's caster casts one of Summon
    # Drakkari Shaman 49958 / Guardian 49959 at itself (RAND).
    'spell_dtk_summon_random_drakkari': {49960: ((49958, 49959), 1)},
    # P14 instance_black_temple.cpp:450-473 spell_black_temple_summon_shadowfiends: the SCRIPT_EFFECT of Summon Shadowfiends 39649 (at
    # the caster) makes the caster cast Summon Shadowfiends 41159 (a Shadowfiend 22929 at a random spot within 10 yd, 30 s) at
    # itself eleven times, triggered - count 11 over the one listed spell.
    'spell_black_temple_summon_shadowfiends': {39649: ((41159,), 11)},
    # P14 instance_azjol_nerub.cpp spell_azjol_drain_power: OnEffectHitTarget of Drain Power 54314's EFFECT_0 (the enemies around
    # the Anub'ar Prime Guard): the caster casts Drain Power 54315 (+2 % damage done, +1 % scale; StackAmount 999) at itself,
    # triggered, once per enemy hit - count 0: one cast per unit the spell reached.
    'spell_azjol_drain_power': {54314: ((54315,), 0)},
    # P14 boss_chromaggus.cpp spell_gen_elemental_shield (the Death Talon Wyrmguard and Overseer): the SCRIPT_EFFECT's caster loses
    # any earlier pick (RemoveAurasDueToSpell of all five) and casts one of Fire / Frost / Shadow / Nature / Arcane Elemental
    # Shield 22277-22281 (urand) at itself - SELF_CAST_REPLACE: the earlier picks go.
    'spell_gen_elemental_shield': {22276: ((22277, 22278, 22279, 22280, 22281), 1)},
    # P14 boss_chromaggus.cpp spell_gen_brood_power (the Death Talon Wyrmguard): OnEffectHitTarget of Brood Power 22282's DUMMY at
    # the caster - RemoveAurasDueToSpell of 22283..22288, then one of Red / Blue / Bronze / Black / Green Brood Power 22283 /
    # 22285 / 22286 / 22287 / 22288 (RAND) at itself, triggered - SELF_CAST_REPLACE. (22284 in that loop is Red Brood Power's
    # damage over time on the victims, never on the caster.) Bronze 22286's proc stuns the victim with 22291, whose ticks are
    # the holder's own weapon strike at its allies (holder_weapon_strike).
    'spell_gen_brood_power': {22282: ((22283, 22285, 22286, 22287, 22288), 1)},
    # P14 spell_paladin.cpp:2045-2085 spell_pal_immunities on Divine Shield 642 (Lieutenant Valorcall 2612, at itself below 50 %): AfterHit
    # the caster adds Forbearance 25771 (MECHANIC_IMMUNITY 25, 2 min), Avenging Wrath Marker 61987 (30 s) and Immune Shield Marker 61988
    # (3 min) to the hit unit - itself: the three at itself in order. OnCheckCast fails while the target (the caster) has 25771 or
    # 61987; 642's own ExcludeCasterAuraSpell 61988 (Spell.dbc column 26, npcExcludeCasterAuraSpell) outlasts both, so it decides alone.
    'spell_pal_immunities': {642: ((25771, 61987, 61988), 3)},
}
# P14 the periodic trigger-with-value auras whose value doubles with each tick number (amount x 2^tick: spell_karazhan_overload_aura;
# the decoder's kLocalNpcTickValueDoubles).
TICK_VALUE_DOUBLES = {29768}
# P14 the periodic trigger-with-value auras whose value grows by a step after each tick (the decoder's kLocalNpcTickValueSteps, the
# same pairs): Shadow Inferno 39645 +500 (spell_black_temple_shadow_inferno_aura: SetAmount(GetAmount() + 500)).
TICK_VALUE_STEPS = {39645: 500}
# P14 the self-cast lists whose earlier picks the caster loses before the new pick (the decoder's kLocalNpcSelfCastReplace).
SELF_CAST_REPLACE = {22276, 22282}


# spell -> the effect mask of its CONDITION_SOURCE_TYPE_SPELL_IMPLICIT_TARGET rows that filter nothing a creature's cast
# reaches. Thorns Aura 8990 (APPLY_AREA_AURA_PARTY at the caster): "the target is not Highlord Mograine (16062)" - the
# creature's party aura reaches the caster alone, never that entry.
# 4.1473 Decimate 28374's EFFECT_0 conditions (the Zombie Chows or any player, alive) at its rewritten player area
# (spell_gluth_decimate's row edits): the players they admit are the enemies around Gluth.
CONDITION_MASKS = {8990: 1, 28374: 1,
                   # 4.1531 Blessing of the Tides 38449: its NEARBY_ENTRY conditions name Karathress, the explicit target
                   # the row edit below aims all three effects at - they filter nothing.
                   38449: 7}

# 4.1436 spells without a script whose effect nothing hears, written as column edits the same way: the Plague Wagon
# aura 49215 (Steamtank Surprise, the siege engineer's ADD_AURA on the wagon) - EFFECT_0's PERIODIC_TRIGGER_SPELL of 49218,
# a DUMMY at the holder no script, SpellHit row or condition hears, is dropped; EFFECT_1's MOD_STUN is carried as an
# AURA_DUMMY: the aura's 10 s presence, which the wagon's own HAS_AURA row reads, is what the scene needs (NOT reproduced:
# the creature runtime has no stun another creature's AddAura puts on a creature - the wagon is not held).
PLAIN_ROW_EDITS = {49215: lambda row: [(71, 0, 0), (96, 0, AURA_DUMMY)]
                   if row[71] == EFFECT_APPLY_AURA and row[95] == 23 and row[116] == 49218 and row[72] == EFFECT_APPLY_AURA and row[96] == 12
                   else None}

# 4.1779 tick-cast lists of an unscripted aura whose triggered spells carry the script (the decoder's kLocalNpcTickCastLists
# carries the same entries): spell -> (picks, flags), flags as TICK_CAST_LISTS' plus 4: a pick at every application, a refresh
# included (Spell::EffectTriggerSpell runs at each hit, not only when the aura is new).
#   Focused Bursts 36414 (Collidus 18694, Eye of Culuthas 20394, Xeleth 21894): EFFECT_0's PERIODIC_TRIGGER_SPELL of 36448 every
#   second and EFFECT_1's TRIGGER_SPELL of 36475 at the target. Both triggered spells are three DUMMYs at TARGET_UNIT_TARGET_ENEMY
#   with spell_gen_focused_bursts (spell_generic.cpp): PreventHitDefaultEffect, and EFFECT_0's handler alone makes the caster
#   cast BasePoints (36414) + urand(1, 3) at the hit unit, triggered - Focused Burst 36415 (arcane), 36416 (shadow) or 36417
#   (fire). The tick's 36448 needs an explicit unit (SpellInfo::NeedsToBeTriggeredByCaster), so the aura's caster casts it at
#   the holder: each tick is the caster's pick at the holder, and EFFECT_1 one more pick at each application.
PLAIN_TICK_CASTS = {36414: ((36415, 36416, 36417), 1 | 4)}
PLAIN_ROW_EDITS[36414] = lambda row: [(116, 0, 36415), (72, 0, 0), (117, 0, 0)] \
    if (row[71], row[95], row[116], row[72], row[117]) == (EFFECT_APPLY_AURA, AURA_PERIODIC_TRIGGER_SPELL, 36448, EFFECT_TRIGGER_SPELL, 36475) else None

# F2 Fishy Scent 55937 (Orinoko Tuskbreaker 30020's combat cast at its victim): EFFECT_0's PERIODIC_TRIGGER_SPELL_WITH_VALUE (227) of
# Fishy Scent 55938 every second (SPELLVALUE_BASE_POINT0 = the aura's 0: 55938's effects 0 (a SUMMON of Hungry Penguin 30110) and 1 (a
# THREAT, the second effect keeps its own value) never read it), EFFECT_1's FORCE_REACTION. 55938 names no explicit unit target
# (SUMMON at TARGET_DEST_CASTER_RANDOM-like 18/86, THREAT around the caster), so NeedsToBeTriggeredByCaster is false and the aura's
# holder - the character - casts it triggered: its own summon, one Hungry Penguin (SmartAI: faction 7, attack the summoner) a tick.
# Carried like Haunting Spirits 7057: a tick-cast pick the runtime's playerSpellSummon summons (the decoder's kLocalNpcTickCastLists
# carries the same entry); the aura is carried as a PERIODIC_TRIGGER_SPELL of the pick (the amplitude 1000 ms is the decoder's).
# GERATEN: 55938's THREAT (299 + 1 threat on every hostile unit within 27 yd towards the holder) is dropped - the runtime's summon pick
# carries no threat effect; the penguin itself is the quest's mechanic, ~85 % sure the threat only wakes bystanders.
PLAIN_TICK_CASTS[55937] = ((55938,), 0)
PLAIN_ROW_EDITS[55937] = lambda row: [(95, 0, AURA_PERIODIC_TRIGGER_SPELL)] \
    if (row[71], row[95], row[116], row[86], row[89]) == (EFFECT_APPLY_AURA, 227, 55938, 6, 0) else None
# P14 F5r5 Turkey Vengeance 25285 (EFFECT_0 PERIODIC_TRIGGER_SPELL_WITH_VALUE of Summon Angry Turkey 25301 every 500 ms for the spell's duration at the
# holder, EFFECT_1 FORCE_REACTION): carried as Fishy Scent 55937 is - the tick pick the holder summons itself (playerSpellSummon, 29594 at its
# spot). The cast is the dead turkey's at the holder (aimed at the unit target). GERATEN: EFFECT_1's FORCE_REACTION is dropped - the Angry Turkeys
# attack by their own SmartAI (start attacking the nearest player, action 49) and are hostile by faction 14 already (~85 %).
PLAIN_TICK_CASTS[25285] = ((25301,), 0)
PLAIN_ROW_EDITS[25285] = lambda row: [(95, 0, AURA_PERIODIC_TRIGGER_SPELL), (86, 0, 6), (72, 0, 0)] \
    if (row[71], row[95], row[116], row[86], row[89], row[72], row[96]) == (EFFECT_APPLY_AURA, 227, 25301, 1, 0, EFFECT_APPLY_AURA, 139) and not row[73] else None


EFFECT_FORCE_CAST = 140


def _force_self_as_trigger(drop=()):
    """4.1445 Spell::EffectForceCast at TARGET_UNIT_CASTER of a creature's own spell: the unit target - the caster itself -
    casts the triggered spell, triggered (CastSpell(unitTarget, triggered_spell_id, true)), which is
    Spell::EffectTriggerSpell's cast for a creature caster: written as SPELL_EFFECT_TRIGGER_SPELL. `drop`: effects whose
    forced spell does nothing (a DUMMY at the caster's spot no script or SPELLHIT row hears)."""
    def make(row):
        edits = [(71 + k, 0, 0) for k in drop if row[71 + k] == EFFECT_FORCE_CAST]
        edits += [(71 + k, 0, EFFECT_TRIGGER_SPELL) for k in range(3)
                  if k not in drop and row[71 + k] == EFFECT_FORCE_CAST and (row[86 + k], row[89 + k]) == (1, 0) and row[116 + k]]
        return edits or None
    return make


# 4.1445 the boss spells whose FORCE_CAST at the caster is a creature's own triggered cast (boss scripts' DoCast(me, ...)):
# Ymiron's Bane 48529 (EFFECT_0's forced 48453 is a DUMMY at the caster's spot nothing hears), Sjonnir's Static Charge
# auras 50840 / 51849 (the forced first discharge is the aura's own triggered spell: the aura's tick at once,
# npcPeriodicTriggerAtOnce) and Freya's Attuned to Nature 62211.
for _spell, _drop in {48529: (0,), 50840: (), 51849: (), 62211: ()}.items():
    PLAIN_ROW_EDITS[_spell] = _force_self_as_trigger(_drop)

# 4.1461 a TRIGGER_SPELL at the caster (TARGET_UNIT_CASTER) of a spell needing an explicit enemy unit target: Spell::
# EffectTriggerSpell sets the creature itself as the unit target and casts without a triggering aura, so Spell::CheckCast's
# CheckExplicitTarget refuses it (the caster is no valid attack target: SPELL_FAILED_BAD_TARGETS) - the effect does
# nothing and is dropped. The Fleshfiend's / Crystal Flayer's 36471 (EFFECT_1 -> 36470, a school damage at
# TARGET_UNIT_TARGET_ENEMY; its EFFECT_0 periodic trigger of the same spell hits the creature itself, a triggered-by-aura
# cast the check skips).
PLAIN_ROW_EDITS[36471] = lambda row: [(72, 0, 0), (117, 0, 0)] \
    if row[72] == EFFECT_TRIGGER_SPELL and (row[87], row[90]) == (1, 0) and row[117] == 36470 and row[71] == EFFECT_APPLY_AURA and row[95] == 23 else None
# 4.1454 the ROW_SCRIPTS spells whose area leaves the caster's victim out (the decoder's kLocalNpcVictimExcludedSpells).
VICTIM_EXCLUDED = {31298, 30843}  # 4.1514 Enfeeble
# 4.1514 spells whose spell_linked_spell SPELL_LINK_CAST rows cast a spell that does nothing (Spell::_cast's linked cast):
# Enfeeble 30843 -> Enfeeble Effect 41624, a SCRIPT_EFFECT at the area's entry units with no SpellScript and no spell_scripts
# row in AzerothCore 4e80596 (Spell::EffectScriptEffect without a handler) - the rows change nothing the realm keeps.
INERT_CAST_LINKS = {30843}
# 4.1769 Corsair Costume 50517 -> -51926 ("Corsair Costume - Remover"): the removed aura, a TRANSFORM at TARGET_UNIT_TARGET_ANY,
# is cast by nothing in AzerothCore 4e80596 (no SmartAI, spell_linked_spell, spell_area, script or item names 51926) - no
# unit ever holds it, so the removal changes nothing.
INERT_CAST_LINKS |= {50517}
# P14 f7 Nerubian Submerge 56422 (the Innocuous Scarab's ADD_AURA, a lone DUMMY at the caster): its only spell_linked_spell row is
# (56418, -56422, "remove submerge on cast") - the removal fires when 56418 (a KNOCK_BACK_DEST, Spell.dbc 56418) is cast, and nothing
# in AzerothCore 4e80596 casts it (no SmartAI row, creature or spell script, EffectTriggerSpell column, spell_linked_spell cast or
# spell_scripts row names 56418; its only other mention is a gameobject guid) - the row never runs. The scripts' own remove-aura
# actions on 56422 (Innocuous Scarab's action list, Forgotten Depths Ambusher) are unaffected.
INERT_CAST_LINKS |= {56422}
# 4.1769 spell_linked_spell SPELL_LINK_AURA (type 2) rows whose added aura changes nothing: Burning Depths Necrolyte Image
# 48750 -> Serinar's Vision 48770, a lone unscripted DUMMY aura at TARGET_UNIT_TARGET_ANY that no condition, SmartAI row or
# script reads (Aura::HandleAuraSpecificMods adds and removes it with 48750; it does nothing while held).
INERT_AURA_LINKS = {48750}
# 4.1769 spell_linked_spell SPELL_LINK_AURA rows with a negative effect (Aura::HandleAuraSpecificMods: ApplySpellImmune
# IMMUNITY_ID while the aura is held, Unit::SpellHitResult then SPELL_MISS_IMMUNE): Shadowmoon Weapon Master's stances, each
# a permanent DUMMY at the caster with SPELL_ATTR0_NO_IMMUNITIES - Battle 41099 -> -41107 / -41100, Berserker 41100 -> -41105 /
# -41101, Defensive 41101 -> -41106 / -41099. The runtime refuses a self application its held auras' links name
# (localSpellLinkedImmunities in npcApplyPositive); the stance auras 41105-41107 are special only as those effects.
# P14 and Infected Worgen Bite's 53095 -> -53094 ("Worgen's Call Immunity"): Worgen's Call, the character's cast at itself at
# three bites (spell_infected_worgen_bite_aura, carried as the creature's at the holder), keeps further bites off it while
# held - the runtime's SPELL_MISS_IMMUNE for a held creature aura's linked immunities (npcSpellEffectsOn).
IMMUNITY_AURA_LINKS = {41099, 41100, 41101, 41105, 41106, 41107, 53094, 53095}
# 4.1454 the ROW_SCRIPTS spells cast at a random unit of the threat list (the decoder's kLocalNpcRandomThreatTargetSpells).
RANDOM_TARGET_SPELLS = {30505, 56701}  # 4.1746 Shadow Sickle (spell_shadow_sickle_periodic_damage)
# P14 F6 the triggers a creature's own periodic trigger casts at a random unit within the yards, its victim left out
# (instance_black_temple.cpp spell_black_temple_charge_rage_aura: Unit::SelectNearbyNoTotemTarget(nullptr, 50) - an unfriendly attackable
# unit in line of sight, the victim removed): Charge 39574 under Charge Rage 39575. The decoder's kLocalNpcRandomNearbySpells.
RANDOM_NEARBY_SPELLS = {39574: 50.0}
# P14 F6 scripted spells whose PERIODIC_TRIGGER_SPELL carries no TriggerSpell and whose script has no tick handler (the generator's
# TRIGGERLESS_PERIODIC_CASES read an unscripted one as a dummy aura): Possess 33401 (spell_auchenai_possess registers EFFECT_0's OnEffectRemove alone;
# the other registration, for 32830, hooks the MOD_CHARM's periodic) - the tick casts nothing. The decoder reads a triggerless periodic as a dummy aura
# without a script check.
TRIGGERLESS_SCRIPTED_INERT = {33401}
# 4.1526 the ROW_SCRIPTS spells whose area keeps the nearest MaxAffectedTargets units (the decoder's
# kLocalNpcNearestTargetSpells): Huhuran's Poison Bolt 26052 and Wyvern Sting 26180.
NEAREST_TARGET_SPELLS = {26052, 26180}
# P14 the scripted areas whose pick leaves out the units under the spell's own aura (the decoder's kLocalNpcOwnAuraExcludedSpells,
# the same spells): Axe Flurry 24019 (spell_axe_flurry, written with 24020's stun - _axe_flurry).
OWN_AURA_EXCLUDED = {24019}
# P14 the area dummies whose cast sets the caster's aura to as many stacks as the area's allies, the caster included (the
# decoder's kLocalNpcAllyCountStackSpells, the same pairs): spell -> the aura - Swarm 56159 -> Swarm 56281
# (spell_ahn_kahet_swarmer_aura - _swarmer_aura).
ALLY_COUNT_STACKS = {56159: 56281, 75415: 75416}
# P14 the ALLY_COUNT_STACKS dummies whose script removes and recasts the aura only when the count differs from its stacks (the
# decoder's recast flag of kLocalNpcAllyCountStackSpells): Rallying Shout 75415 (spell_ruby_sanctum_rallying_shout).
ALLY_COUNT_RECAST = {75415}
# P14 the area dummies whose hit creatures of one entry attack the caster's victim (the decoder's kLocalNpcAllyAttackVictimSpells,
# the same pairs): spell -> the entry - Agro Drones Effect 25153 -> the Vekniss Drone 15300 (spell_aggro_drones - _aggro_drones).
ALLY_ATTACK_VICTIM = {25153: 15300}
# P14 the scripted spells whose hit resets the caster's threat (ThreatMgr::ResetAllThreat; the decoder's kLocalNpcThreatResetSpells,
# the same ids): Blink 29883 (spell_karazhan_blink).
THREAT_RESET_SPELLS = {29883}
# F6 the scripted spells whose hit gives one random enemy character 1000000 threat unless the caster's victim holds 100000 already (the decoder's
# kLocalNpcThreatTopSpells, the same ids): Water Globule New Target 39848.
THREAT_TOP_SPELLS = {39848}
# P14 the spell_gen_select_target_count scripts the generator carries itself (script_target_count) beside another script carried
# here: the target count is the generator's, the other script's work this module's.
TARGET_COUNT_COMPANION = 'spell_gen_select_target_count_'
# 4.1470 SPELL_ATTR0_CU_SHARE_DAMAGE (SpellMgr::LoadSpellInfoCustomAttributes) on a creature's hostile area damage: the
# damage divided among the units hit (the decoder's kLocalNpcShareDamageSpells). Korth'azz's Meteor 28884.
SHARE_DAMAGE = {28884}
# 4.1765 the same attribute (spell_custom_attr 8) on Meteor 36837 / 41276: a school damage at TARGET_UNIT_DEST_AREA_ENEMY, the
# shape of Korth'azz's Meteor - the damage divided among the units hit.
SHARE_DAMAGE |= {36837, 41276}
# 4.1765 spell_linked_spell SPELL_LINK_CAST (type 0) rows whose cast lands on the caster alone: Spell::_cast, after
# handle_immediate, has the caster cast the linked spell, triggered, at the explicit unit or itself - a spell whose every
# effect is at TARGET_UNIT_CASTER hits the caster either way. Carried as a self-cast list of one (the decoder's
# kLocalNpcSelfCastLists): Sapper Explode 3204 -> Suicide 8329 (the Bomb Sapper's death after its blast).
LINKED_SELF_CASTS = {3204: ((8329,), 1)}
# P14 f7 Quest - Jormungar Explosion Spell Spawner 47311 (the Hulking Jormungar's potent-charge script, SmartAI 2629301): three
# SPELL_LINK_CAST rows (47309, 47924, 47925 - each a SUMMON of the explosion's rubble creature at the caster), cast at the explicit
# unit or the caster itself - the creature casts it at itself - so the caster's three summons, in row order.
LINKED_SELF_CASTS[47311] = ((47309, 47924, 47925), 3)
# P14 f7 spell_linked_spell SPELL_LINK_HIT casts whose aura lasts no tick: Dropped Weapon 6608 (a MOD_DISARM at TARGET_UNIT_CASTER; the Hive'Zara
# Tail Lasher's Tail Lash 25654 and the Thistle Lasher's Lash 31286 have the unit hit cast it at itself). Its Spell.dbc DurationIndex
# is 0 - SpellInfo::GetDuration() 0, Aura::CalcMaxDuration 0 (not passive, so not -1) - and Unit::_UpdateSpells removes an aura whose
# IsExpired() (no duration) holds at the next update: the disarm flag is set and cleared inside one world tick, changing nothing.
INERT_HIT_LINK_CASTS = {6608}
# P14 f7 Thunderblade 55866 (Stinkbeard's own aura, SmartAI 30017): EFFECT_0 PROC_TRIGGER_SPELL_WITH_VALUE (231) of Thunderblade 55864 on his
# melee auto attacks. AuraEffect::HandleProcTriggerSpellWithValueAuraProc casts the trigger spell with SPELLVALUE_BASE_POINT0 = the aura's
# amount (BasePoints 14 + one die point = 15) - the value 55864's own EFFECT_0 (a WEAPON_DAMAGE of 14 + 1) already has, so the cast is
# the plain PROC_TRIGGER_SPELL's: read as aura 42 (the creature proc the runtime carries).
PLAIN_ROW_EDITS[55866] = lambda row: [(95, 0, 42)] if (row[71], row[95], row[116], row[74], row[80]) == (6, 231, 55864, 1, 14) else None
# P14 f7 Phase Slip 36574 (the Phase Hunter 18879's and Mana Snapper 18883's self cast, SmartAI target self: MECHANIC_IMMUNITY at the
# caster): the SPELL_LINK_CAST row 36574 -> 36650 ("Apply Phase Slip Vulnerability") has Spell::_cast cast 36650, triggered, at the explicit
# unit - the caster itself - whose MOD_RESISTANCE (-2000 physical) at TARGET_UNIT_TARGET_ANY then lands on it. Nothing else casts 36650
# (no SmartAI row, script or trigger column names it).
LINKED_SELF_CASTS[36574] = ((36650,), 1)
LINKED_CAST_AT_CASTER = {36650}
# P14 F1 (round 3) spells whose only casts are SmartAI self casts (target type 1) and whose effects sit at TARGET_UNIT_TARGET_ANY (25, 0): the
# explicit unit of such a cast is the caster itself, so the effects land on it as a self buff - Ice Lock 22856 (Guard Slip'kik's SmartAI row
# 14323/12, SMART_TARGET_SELF: a permanent MOD_STUN on himself) and Eco-Contamination 35556 (Congealed Void Horror's row 20779/0, target self:
# MOD_SCALE / MOD_ATTACK_POWER / MOD_INCREASE_SPEED on itself). grep of smart_scripts: no other cast names either spell. The decoder's shapeOf twin.
SELF_CAST_ANY_TARGET = {22856, 35556}
# P14 F5 (round 5) Knockdown Fel Cannon: The Aggro Burst 40119 (the dummy 23077's SmartAI cast at the Legion Flak Cannon 23076, target type 19): no ally or enemy
# rule reads its TARGET_UNIT_TARGET_ANY - the periodic trigger lands on the cast's creature target as a buff (the cannon casts Choose Loc at itself).
SELF_CAST_ANY_TARGET.add(40119)
# P14 F5 (round 5) the character self-damage procs whose Spell.dbc ProcFlags are the wide DONE set 0x51154 (Temptation 29497 -> 29496, the Concubine 16461): the
# runtime procs them on the DONE melee / ranged hits it fires (the low byte 0x54); GERATEN: DONE_SPELL_NONE_DMG_CLASS_NEG 0x1000 and DONE_PERIODIC 0x40000 are not fired.
WIDE_DONE_PROC_SPELLS = {29497}
# P14 f7 SPELL_ATTR0_CU_CONE_LINE (spell_custom_attr 4: WorldObjectSpellConeTargetCheck keeps the units Position::HasInLine(target, target
# object size, caster object size) selects - the half plane ahead within the two combat reaches of the line) on a cone at the caster
# (the decoder's npcConeLine, the same ids): Wing Buffet 37319 (the Phoenix-Hawk Hatchling's cone knockback and damage).
CONE_LINE = {37319}
# P14 f7 Disengage 57635 (Njorndar / Vrykul, SmartAI 30086) and 60932 (Brita 30484): a DUMMY at the explicit enemy with the SPELL_LINK_CAST
# row (57635 -> 57636, 60932 -> 60934): Spell::_cast has the caster cast the linked spell, triggered, at that unit - a LEAP_BACK and
# a SCRIPT_EFFECT, both at TARGET_UNIT_CASTER, so the caster itself leaps (the runtime's self cast list).
LINKED_SELF_CASTS[57635] = ((57636,), 1)
LINKED_SELF_CASTS[60932] = ((60934,), 1)
# P14 f7 spell_linked_spell SPELL_LINK_AURA (type 2) rows of creature self buffs (Aura::HandleAuraSpecificMods: while the aura is
# held its caster casts the linked aura on the holder, AddAura, and removes it again with it - the runtime's linked aura,
# kLocalNpcAuraLinks): the Evolving Ectoplasm colours (each a TRANSFORM at the caster) - Red 7943 -> Fire Immunity 7942,
# Blue 7944 -> Frost Immunity 7940, Green 7945 -> Nature Immunity 7941, Black 7946 -> Shadow Immunity 7743 (each a school
# immunity at the caster). Their SPELL_LINK_HIT rows remove the three other colours from the unit hit (hit links).
AURA_SELF_LINKS = {7943: 7942, 7944: 7940, 7945: 7941, 7946: 7743}
# P14 f7 spell_linked_spell removal links (type 0, negative trigger) of a creature buff whose cast is another self buff
# (Aura::HandleAuraSpecificMods: the holder casts it on itself, triggered, when the aura goes by anything but death): Incite Rage
# 29612 (the Ghostly Philanthropist's haste at the units around it, TARGET_UNIT_NEARBY_ENTRY) -> Exhausted 29650 (-25 % attack
# speed on the holder). The runtime's npcEraseBuffs casts it at the holder (kLocalNpcRemovalCasts).
REMOVAL_SELF_CASTS = {29612: 29650}
# P14 f7 spell_group_stack_rules EXCLUSIVE / EXCLUSIVE_FROM_SAME_CASTER groups whose members are creature self buffs the runtime
# keeps as npcBuffs (npcApplyPositive erases a held group-mate before the new aura lands, as Aura::CanStackWith's
# CheckSpellGroupStackRules does): group 1121 "Elemental Slave Buffs" - Cracking Stone 3671 (MOD_DAMAGE_DONE_PCT + MOD_SCALE),
# Crumbling Stone 3672, Reduced to Rubble 3673, the Elemental Slave's 75 / 50 / 25 % health casts at itself (SmartAI 2359).
EXCLUSIVE_BUFF_GROUPS = {1121}
# 4.1479 kind 7 mechanisms (spell -> the spell the aura's caster casts at itself at the removal, before the holder's cast;
# the decoder's kLocalNpcRemovalCasterCasts): Salramm's Steal Flesh 52708 -> 52712.
REMOVAL_CASTER_CASTS = {52708: 52712, 25371: 25378}  # P14 F5r5 Consume 25371 -> Consume Leech Heal 25378 at the holder's death
# 4.1479 the area spells whose hit units lose their threat when the area selected fewer units than the caster's threat
# list (the decoder's kLocalNpcThreatWipeFewSpells): spell_gahzranka_slam's Slam 24326.
THREAT_WIPE_FEW = {24326}
# 4.1479 the auras on characters whose inert removal link (spell_linked_spell, a DUMMY marker) a port keeps itself: the
# Netherspite beam buffs 30421-30423, whose removal gives Nether Exhaustion 38637-38639 (PortNetherspite's exhaustion).
PORT_REMOVAL_LINKS = {30421, 30422, 30423}
# 4.1479 (spell, effect) aura effects read as cosmetic for a creature's cast (the generator's 'cosmetic' kind): Web Wrap's
# (28622) SPELL_AURA_FLY on the webbed player - the client's hover; the stun and the periodic damage are the spell's work;
# Salramm's Steal Flesh (52708) PERIODIC_DUMMY channel, whose ticks no script hears (its removal is the kind 7 mechanism);
# the green Netherspite portal's visual (30490: an APPLY_AURA of no aura type on the portal itself).
COSMETIC_EFFECTS = {(28622, 0), (52708, 0), (30490, 0),
                    # 4.1537 the Wintergarde Gryphon's (30564, 32535) Flight Form 57403: SPELL_AURA_FLY on the hull itself -
                    # its flying comes from the vehicle template's movement and the driver's control; no local work.
                    (57403, 0),
                    # P14F2 GERATEN: Magister Keldonus' Fury of the Blue 51808 effect 2, SPELL_AURA_FLY on the slowed, burning character
                    # (AuraEffect::HandleAuraAllowFlight: Unit::SetCanFly for the client's flight mode while it lasts) - as Web Wrap's
                    # (28622, 0) the fly move flag is not sent here, so the character cannot lift off; the slow and the damage over time
                    # (effects 0 and 1) are the whole local effect. How sure: the AC handler is exactly that; the loss is the flight only.
                    (51808, 2)}
# 4.1482 Kaz'rogal's Malevolent Cleave 31436 (spell_custom_attr 8 on a school damage at TARGET_UNIT_TARGET_ENEMY): the
# share is the whole damage on its one target (Spell::DoAllEffectOnTarget divides by the units hit: one).
SHARE_DAMAGE.add(31436)
# 4.1900 Koralon's Meteor Fists 66765 (spell_custom_attr 8 since 2026_07_25_06, a WEAPON_PERCENT_DAMAGE at TARGET_UNIT_TARGET_ENEMY):
# the share is the whole damage on its one target, as for 31436.
SHARE_DAMAGE.add(66765)
# P14 the Flame Warder's Meteor Fists 66809 (spell_custom_attr 8, WEAPON_PERCENT_DAMAGE 120 at TARGET_UNIT_TARGET_ENEMY - the proc of 66808,
# spell_flame_warder_meteor_fists_aura): the share is the whole damage on its one target, as for 66765.
SHARE_DAMAGE.add(66809)
# 4.1494 Nalorakk's Brutal Swipe 42384 (spell_custom_attr 8 on a school damage at the victim with two chain targets): the damage
# split among the units hit.
SHARE_DAMAGE.add(42384)
# 4.1525 Mother Shahraz's Saber Lash 40810 (spell_custom_attr 8 on a school damage at TARGET_UNIT_TARGET_ENEMY): the
# 76000 split among the units hit - one, the victim (the realm has no SPELL_EFFECT_SCHOOL_DAMAGE chain or area here).
SHARE_DAMAGE.add(40810)
# 4.1529 Brutallus's Meteor Slash 45150 (spell_custom_attr 8 on a school damage in the cone in front of him): the 20 000
# split among the units the cone hits (Spell::DoAllEffectOnTarget); EFFECT_1's fire damage taken +75 % lands on each.
SHARE_DAMAGE.add(45150)
# 4.1529 Brutallus's Burn 46394: spell_brutallus_burn (45141's SCRIPT_EFFECT) makes the hit character cast it at itself
# (TARGET_UNIT_CASTER) - carried as the boss's cast at that character (TARGET_UNIT_TARGET_ENEMY, as 72428 above). EFFECT_1's
# periodic trigger of Burn 45151 every second (spell_brutallus_burn again: each ally within 7 yd without 46394 casts it at
# itself) is dropped: PortBrutallus spreads the burn itself. spell_gen_burn_brutallus's doubling is the runtime's
# (kLocalNpcBrutallusBurn); the edit is that script's row script (ROW_SCRIPTS below).
# 4.1529 Brutallus's Stomp 45185: EFFECT_2's SCRIPT_EFFECT only starts its spell_scripts row (SCRIPT_COMMAND_REMOVE_AURA 46394 on
# the target) - dropped; PortBrutallus removes the burn from its victim after the stomp.
PLAIN_ROW_EDITS[45185] = lambda row: [(73, 0, 0)] if row[73] == EFFECT_SCRIPT_EFFECT and row[88] == 6 else None

# 4.1615 pass-through triggers: a PERIODIC_TRIGGER_SPELL at the caster whose triggered spell carries nothing but an
# unscripted DUMMY (Spell::EffectDummy has no case for it and no spell_script_names row names it, so it does nothing) and
# one TRIGGER_SPELL at TARGET_UNIT_CASTER: every tick the holder casts the inner spell, which only makes it cast its own
# trigger at itself - the same as the aura triggering that spell directly. The aura's trigger column names the inner
# trigger, so the one-level trigger rule (the runtime carries a single triggered id) reaches it:
# - Colonel Jules' Summon Flying Skulls aura 39284 -> 39280 (dummy at TARGET_DEST_CASTER_RANDOM) -> Summon Flying Skull 39305;
# - the Ironwool Mammoth's 29402 -> 29421 (dummy) -> 29403.
def _pass_through(outer_inner, inner_trigger):
    return lambda row: [(116, 0, inner_trigger)] \
        if row[71] == EFFECT_APPLY_AURA and row[95] == 23 and (row[86], row[89]) == (1, 0) and row[116] == outer_inner else None


PLAIN_ROW_EDITS[39284] = _pass_through(39280, 39305)
PLAIN_ROW_EDITS[29402] = _pass_through(29421, 29403)

# P14 Wandering Plague 3439 (three auras at TARGET_UNIT_NEARBY_PARTY, the proc trigger of the creatures' Wandering Plague 3436 and
# of itself): Spell::SelectImplicitNearbyTargets keeps the nearest unit WorldObjectSpellTargetCheck admits for TARGET_CHECK_PARTY
# (_IsValidAssistTarget, IsInPartyWith) - the plagued character itself, at distance 0 (the generator's 4.1461 reading of
# TARGET_UNIT_NEARBY_ALLY). The plague never moves on: the holder casts it at itself. Carried as the aura caster's cast at the
# holder (npcPlayerProcSelfCastSpellId): the three effects aim at the unit target.
PLAIN_ROW_EDITS[3439] = lambda row: [(86, 0, 6), (87, 0, 6), (88, 0, 6)] \
    if all(row[71 + k] == 6 and row[86 + k] == 4 and not row[89 + k] for k in range(3)) else None

# F2 Contagion of Rot 56708 / 7103 (MOD_MELEE_HASTE, MOD_CASTING_SPEED_NOT_STACK and a PROC_TRIGGER_SPELL at TARGET_UNIT_NEARBY_ALLY, the
# proc trigger of the Plague Walker's Contagion of Rot 56707 and of itself): the same reading as Wandering Plague 3439 above - the nearest
# ally of the holder is the holder itself at distance 0, the contagion is cast at the holder (npcPlayerProcSelfCastSpellId).
for _spell in (56708, 7103):
    PLAIN_ROW_EDITS[_spell] = lambda row: [(86, 0, 6), (87, 0, 6), (88, 0, 6)] \
        if all(row[71 + k] == 6 and row[86 + k] == 4 and not row[89 + k] for k in range(3)) else None

# P14 Outbreak 50304 (PERIODIC_DAMAGE and MOD_DECREASE_SPEED at TARGET_UNIT_CASTER, the proc trigger of the Unliving Swine's
# Swine Flu 50303): HandleProcTriggerSpellAuraProc makes the infected character cast it, landing on itself (SpellEffects:
# TARGET_UNIT_CASTER). Carried as the aura caster's cast at the holder (npcPlayerProcSelfCastSpellId): both effects aim at the
# unit target.
PLAIN_ROW_EDITS[50304] = lambda row: [(86, 0, 6), (87, 0, 6)] \
    if [row[71 + k] for k in range(3)] == [6, 6, 0] and [row[95 + k] for k in range(2)] == [3, 33] and \
    all((row[86 + k], row[89 + k]) == (1, 0) for k in range(2)) else None

# P14 Stun 36254 (MOD_STUN and INTERRUPT_CAST at TARGET_UNIT_CASTER, the trigger of Nether Beast's Debilitating Spray 33731):
# HandleProcTriggerSpellAuraProc makes the sprayed character cast it, landing on itself. Carried as the aura caster's cast at the
# holder (npcPlayerProcSelfCastSpellId): both effects aim at the unit target.
PLAIN_ROW_EDITS[36254] = lambda row: [(86, 0, 6), (87, 0, 6)] \
    if [row[71 + k] for k in range(2)] == [6, 68] and row[95] == 12 and \
    all((row[86 + k], row[89 + k]) == (1, 0) for k in range(2)) else None

# P14 R6 F1 Stun 36824 (MOD_STUN at TARGET_UNIT_CASTER, the trigger of the periodic trigger of aura 36823 (owner 21411)):
# HandlePeriodicTriggerSpellAuraTick makes each holder cast it at itself - carried as the aura caster's cast at the holder.
# GERATEN: the one-effect MOD_STUN row is read as the plain 36254 shape (stun the holder), ~85 %.
PLAIN_ROW_EDITS[36824] = lambda row: [(86, 0, 6), (87, 0, 6)] \
    if row[71] == 6 and row[95] == 12 and (row[86], row[89]) == (1, 0) else None

# 4.1482 Mark of Kaz'rogal 31463 (school damage at TARGET_SRC_CASTER / TARGET_UNIT_SRC_AREA_ALLY): the marked character
# casts it at itself, so it hits that character and its allies around it. Carried as the aura caster's cast at the
# holder (spell_mark_of_kazrogal, kind 20): TARGET_DEST_TARGET_ENEMY / TARGET_UNIT_DEST_AREA_ENEMY - the enemies of the
# creature (the character and its allies) within the effect radius of the holder.
PLAIN_ROW_EDITS[31463] = lambda row: [(86, 0, 53), (89, 0, 16)] \
    if (row[71], row[86], row[89]) == (EFFECT_SCHOOL_DAMAGE, 22, 30) and not row[72] and not row[73] else None

# 4.1524 Wrath of the Astromancer 42787 (school damage and knockback at TARGET_SRC_CASTER / TARGET_UNIT_SRC_AREA_ALLY, a
# SAFE_FALL on the caster): the marked character casts it at itself (spell_astromancer_wrath_of_the_astromancer, kind 1), so
# it hits that character's allies around it. Carried as Solarian's cast at the holder: TARGET_DEST_TARGET_ENEMY /
# TARGET_UNIT_DEST_AREA_ENEMY around the holder; the holder's own SAFE_FALL (EFFECT_2) is dropped (not kept: the marked
# character's safe fall).
PLAIN_ROW_EDITS[42787] = lambda row: [(86, 0, 53), (89, 0, 16), (87, 0, 53), (90, 0, 16), (73, 0, 0)] \
    if (row[71], row[86], row[89], row[87], row[90]) == (EFFECT_SCHOOL_DAMAGE, 22, 30, 22, 30) else None

# 4.1524 Arcane Missiles 39414 (Solarian's 33031 channel tick: school damage at TARGET_UNIT_CHANNEL_TARGET): the channel's
# target is the unit the boss chose; carried as her cast at that target (TARGET_UNIT_TARGET_ENEMY), the channel itself
# (33031: a DUMMY aura and a SCRIPT_EFFECT on the target, its periodic trigger on her) being run by the port.
PLAIN_ROW_EDITS[39414] = lambda row: [(86, 0, 6)] if (row[71], row[86], row[89]) == (EFFECT_SCHOOL_DAMAGE, 77, 0) else None
# 4.1524 kind 1 mechanisms whose removal cast is an area around the holder (the generator's mechanism shape check).
REMOVAL_AREA_AT_HOLDER = {42783, 40846, 69603, 69604, 39032, 39042}  # 4.1583 Crystal Prison -> Crystal Shatter; P14 Blight -> Blight 69604
# 4.1583 Crystal Shatter 40898 (fire damage at TARGET_DEST_CASTER / TARGET_UNIT_DEST_AREA_ALLY): the imprisoned character casts
# it at itself (spell_npc22275_crystal_prison_aura), so it hits that character and its allies around it - carried as the aura
# caster's cast at the holder: TARGET_DEST_TARGET_ENEMY / TARGET_UNIT_DEST_AREA_ENEMY around the holder (as 42787).
PLAIN_ROW_EDITS[40898] = lambda row: [(86, 0, 53), (89, 0, 16)] \
    if (row[71], row[86], row[89]) == (EFFECT_SCHOOL_DAMAGE, 18, 31) and not row[72] and not row[73] else None

# 4.1482 Azgalor's Rain of Fire 31340 (PERSISTENT_AREA_AURA at the destination): EFFECT_0's periodic damage of the area is
# kept; EFFECT_1's periodic trigger of Rain of Fire 31341 (each unit inside casts that lingering burn, a PERIODIC_DAMAGE,
# at itself every 2 s) is dropped - the runtime's ground effects carry one damage aura (NOT kept: the lingering burn).
PLAIN_ROW_EDITS[31340] = lambda row: [(72, 0, 0)] \
    if (row[71], row[72], row[95], row[96], row[117]) == (EFFECT_PERSISTENT_AREA_AURA, EFFECT_PERSISTENT_AREA_AURA, 3, 23, 31341) else None
# 4.1470 (spell, effect) -> the creature entries a spell script's target filter keeps of an entry target that has no
# implicit-target conditions (the generator's ENTRY_DUMMY_ENTRIES): spell_crystal_weakness, Ossirian (15339) at both
# effects of the five crystal weaknesses.
SCRIPT_ENTRY_TARGETS = {(spell, k): (15339,) for spell in (25177, 25178, 25180, 25181, 25183) for k in (0, 1)}

# 4.1454 Falric's Impending Despair 72426 (PERIODIC_TRIGGER_SPELL at the victim): each tick the holder casts Despair Stricken
# 72428 (MOD_STUN at TARGET_UNIT_CASTER) at itself - carried as the aura's caster's cast at the holder, the row aimed at
# the unit target as ROW_EXTRAS does for the holders' own casts (the triggered stun's hit is the creature's).
PLAIN_ROW_EDITS[72428] = lambda row: [(86, 0, 6)] if (row[71], row[95], row[86], row[89]) == (EFFECT_APPLY_AURA, 12, 1, 0) and \
    not row[72] and not row[73] else None

# 4.1479 Morogrim's Watery Grave Explosion 37852 (the grave's periodic trigger, cast by the entombed player at
# its spot: school damage at its allies within 40 yd, TARGET_UNIT_DEST_AREA_ALLY, and EFFECT_1's KNOCK_BACK of itself) -
# EFFECT_1 is dropped (NOT kept: the entombed player is not thrown up when the grave bursts; the knockback of a triggered
# holder's own cast has no runtime shape).
PLAIN_ROW_EDITS[37852] = lambda row: [(72, 0, 0)] if (row[71], row[72], row[86], row[89], row[87]) == (2, 98, 18, 31, 1) and not row[73] else None

# 4.1484 Varos' Energize Cores 50785: EFFECT_1 / EFFECT_2 trigger Energize Cores 54069 (a DUMMY) and 56251 (MOD_SCALE) at
# the caster - both only at the Centrifuge Cores in the cone (TARGET_UNIT_CONE_ENTRY), unscripted creatures nothing of
# which is heard or shown here; the two triggers are dropped and EFFECT_0's cone damage stays (NOT kept: the cores' glow
# and growth).
PLAIN_ROW_EDITS[50785] = lambda row: [(72, 0, 0), (73, 0, 0)] if (row[71], row[72], row[73], row[117], row[118]) == \
    (2, 64, 64, 54069, 56251) else None

# 4.1479 boss_netherspite.cpp: the Serenity (30422) and Dominance (30423) beam buffs the player gives itself - carried as
# the Netherspite port's aura at the player (npc_spell_scripts._beam_buff: the rows aimed at the unit target).
# Serenity's EFFECT_2 (MOD_INCREASE_ENERGY -200: the player's maximum mana per stack) is dropped - the realm keeps no
# maximum-power aura on characters (NOT kept: the beam's mana drawback).
PLAIN_ROW_EDITS[30423] = _beam_buff()
PLAIN_ROW_EDITS[30422] = lambda row: (lambda e: e and e + [(73, 0, 0)])(_beam_buff()(row)) if row[97] == 35 else None

# 4.1454 Lieutenant Drake's Frightening Shout 33789: EFFECT_0 triggers Frightening Shout 29544 (the same MOD_FEAR, the same
# duration) at the victim beside EFFECT_1's fear of every enemy within 14 yd around the caster - the melee victim is
# among them; EFFECT_0 is dropped (NOT kept: a victim farther than the shout's radius goes unfeared).
PLAIN_ROW_EDITS[33789] = lambda row: [(71, 0, 0)] if (row[71], row[116], row[86], row[72], row[96], row[87], row[90]) == \
    (EFFECT_TRIGGER_SPELL, 29544, 6, EFFECT_APPLY_AURA, 7, 22, 15) else None
# 4.1485 Frightening Shout 38945 (seven SmartAI owners): the same shape - EFFECT_0 triggers 38946 (one MOD_FEAR at the victim,
# the same duration index) beside EFFECT_1's fear and EFFECT_2's snare of every enemy within 14 yd around the caster; EFFECT_0
# is dropped as for 33789 (NOT kept: a victim farther than the shout's radius goes unfeared).
PLAIN_ROW_EDITS[38945] = lambda row: [(71, 0, 0)] if (row[71], row[116], row[86], row[72], row[96], row[87], row[90]) == \
    (EFFECT_TRIGGER_SPELL, 38946, 6, EFFECT_APPLY_AURA, 7, 22, 15) else None

# 4.1494 Doomwalker's Overrun 32636 (DoCastVictim): EFFECT_0 his +100 % run speed (MOD_INCREASE_SPEED at the caster) beside
# EFFECT_1's TRIGGER_SPELL of 32637 at the caster (the area damage, knockback and script around him). EFFECT_1 is dropped and
# PortDoomwalker casts 32637 itself, triggered, right after Overrun (NOT kept: the trigger's own cast order inside the spell).
PLAIN_ROW_EDITS[32636] = lambda row: [(72, 0, 0), (117, 0, 0)] if (row[71], row[95], row[72], row[117], row[87]) == \
    (EFFECT_APPLY_AURA, 31, EFFECT_TRIGGER_SPELL, 32637, 1) else None
# 4.1494 Doomwalker's Earthquake 32686: EFFECT_1 is a PERSISTENT_AREA_AURA of PERIODIC_TRIGGER_SPELL with no trigger spell
# (EffectTriggerSpell 0) - AuraEffect::HandlePeriodicTriggerSpellAuraTick finds no spell and does nothing; dropped. EFFECT_0's
# periodic damage on the ground stays.
PLAIN_ROW_EDITS[32686] = lambda row: [(72, 0, 0), (96, 0, 0)] if (row[71], row[95], row[72], row[96], row[117]) == \
    (27, 3, 27, 23, 0) else None

# 4.1494 Nalorakk's Mangle 42389: EFFECT_0 the weapon percent damage at the victim, EFFECT_1 SPELL_AURA_MOD_MECHANIC_DAMAGE_TAKEN_
# PERCENT (255, +100 % bleed damage taken, MiscValue 15) on it - an aura type the local damage rules do not read on characters;
# EFFECT_1 is dropped (NOT kept: the bleed damage taken by the mangled tank - Lacerating Slash and Rend Flesh hit for half).
PLAIN_ROW_EDITS[42389] = lambda row: [(72, 0, 0), (96, 0, 0)] if (row[71], row[72], row[96], row[111]) == \
    (31, EFFECT_APPLY_AURA, 255, 15) else None

# 4.1506 Attumen's Charge 29847: EFFECT_2 triggers Fixate 34719 at the charged unit, whose spell_midnight_fixate makes the
# caster's ThreatManager fixate that unit while the aura holds (EFFECT_1 +50 % melee haste on the caster). EFFECT_2 is dropped;
# PortAttumenMounted sets the fixate after the charge itself (NOT kept: the +50 % haste of the fixate's own aura).
PLAIN_ROW_EDITS[29847] = lambda row: [(73, 0, 0), (118, 0, 0)] if (row[71], row[72], row[73], row[118]) == \
    (96, 58, 64, 34719) else None

# 4.1531 boss_fathomlord_karathress.cpp: the Fathomguards cast Blessing of the Tides (38449, three self buffs at
# TARGET_UNIT_NEARBY_ENTRY) with Karathress as the explicit target (fathomguard->CastSpell(me, ...)): the entry target's
# conditions resolve to him - carried at the explicit unit target (TARGET_UNIT_TARGET_ANY).
PLAIN_ROW_EDITS[38449] = lambda row: [(86, 0, 25), (87, 0, 25), (88, 0, 25)] if (row[86], row[87], row[88]) == (38, 38, 38) else None
# 4.1531 Fathomguard Caribdis's / Karathress's Tidal Surge 38358: EFFECT_1's SCRIPT_EFFECT runs spell_scripts (38358: the
# hit unit casts Tidal Surge 38353 - its knock up and the freeze trigger 38357 - at itself), and spell_linked_spell 38358 ->
# 38353 (SPELL_LINK_HIT) does the same; both dropped (DROPPED_LINKS) (NOT kept: the hit characters are neither thrown up
# nor frozen; the area damage stays).
PLAIN_ROW_EDITS[38358] = lambda row: [(72, 0, 0)] if (row[71], row[72], row[87], row[90]) == (2, 77, 22, 15) else None
DROPPED_LINKS = {38358}
# 4.1742 Varidus the Flenser's Shadow Prison 45923 (the Foolish Endeavors scene, 11705): its SPELL_LINK_HIT 45922 stuns the unit
# hit (Shadowstalker Getry; the players part is not carried, REVIEWED_PLAYERS_TOO_SPELLS). Dropped: Getry's own SPELLHIT 45923
# rows run his list 2572901, which casts the same Shadow Prison 45922 on himself, so the stun still lands through his script
# (NOT kept: the link's second application of it).
DROPPED_LINKS |= {45923}
# P14 R6 F1 Drain Power Effect 52860 (the DUMMY the Rampage-drain periodic 52884 of owner 28996 ticks at its channel target creature): its
# SPELL_LINK_HIT 45254 (Spellcast Suicide) kills that creature. Dropped: the hit unit is a creature (28952 etc.), never a character, and
# nothing here carries a creature-on-creature death. GERATEN: the target dies in AC; the runtime leaves it alive, ~80 %.
DROPPED_LINKS |= {52860}

_ADMITTED = set()
_EDITED = {}
_MECHANISM = {}  # 4.1435 spell -> (cast, kind, flags)
_SELF_CASTS = {}  # 4.1454 spell -> (spells, count)
_TICK_CASTS = {}  # 4.1583 spell -> (spells, flags)
_TARGET_CASTS = {}  # 4.1583 spell -> (spells, count)
_STACK_DECAY = {}  # 4.1588 spell -> stacks added at the first application


# P14 spell_generic.cpp spell_gen_break_shield (Boneguard Lieutenant 33429's Strong Guy Sundering Thrust Aura 62710):
#   - 62710's PROC_TRIGGER_SPELL casts Sundering Thrust 63825 at the proc's other party (its melee victim, TARGET_UNIT_TARGET_ANY).
#     63825's only effect is a SCRIPT_EFFECT whose EFFECT_0 handler makes the caster - no charmer - cast Shield-Breaker 62626 at
#     the hit unit (SPELL_BREAK_SHIELD_TRIGGER_SUNDERING_THURST -> SPELL_BREAK_SHIELD_DAMAGE_2K). Written as a plain edit of
#     62710's trigger to 62626 (63825 itself, creature-only, is left as it is).
#   - 62626 (2000 school damage, a SCRIPT_EFFECT, a FORCE_CAST of Vulnerable! 62665) is shared with the players' own Shield-Breaker,
#     so its row is not edited: its script is admitted for 62626 alone and carried by the runtime by id
#     (kLocalBreakShieldSpell: EFFECT_1 removes one Defend layer - the SpellIconID 2007 MOD_DAMAGE_PERCENT_TAKEN aura - of the hit
#     unit). Every other spell of the script stays refused.
PLAIN_ROW_EDITS[62710] = lambda row: [(116, 0, 62626)] \
    if (row[71], row[95], row[86], row[116], row[72], row[73]) == (EFFECT_APPLY_AURA, AURA_PROC_TRIGGER_SPELL, 1, 63825, 0, 0) else None
ROW_SCRIPTS['spell_gen_break_shield'] = lambda row: [] \
    if (row[0] == 62626 and (row[71], row[72], row[73], row[118]) == (EFFECT_SCHOOL_DAMAGE, EFFECT_SCRIPT_EFFECT, EFFECT_FORCE_CAST, 62665)) or \
    (row[0] in (63233, 65147) and (row[71], row[72], row[73], row[86], row[87]) == (EFFECT_SCHOOL_DAMAGE, EFFECT_SCRIPT_EFFECT, 0, 6, 6)) else None
# P14 the same script's EFFECT_1 on Necrocution 63233 (the Boneguard Scouts 33550: 813 nature damage and a SCRIPT_EFFECT at the victim) and on
# the Black Knight 33785's Shield-Breaker 65147 (2000 damage and a SCRIPT_EFFECT at the
# victim), and spell_gen_mounted_charge's SCRIPT_EFFECT handler (EFFECT_FIRST_FOUND, here EFFECT_2) on the creatures' Charge 63003 /
# 63010 (the Black Knight 33785, the Boneguard Commanders 34127: SCHOOL_DAMAGE, CHARGE, SCRIPT_EFFECT at the victim) - its
# EFFECT_1 / EFFECT_2 case: one Defend layer of the hit unit goes (kLocalDefendLayerBreakSpells; the rider's dummy follows it).
# HandleChargeEffect is registered for an EFFECT_0 CHARGE only, which these do not have. Their rows are not edited.
ROW_SCRIPTS['spell_gen_mounted_charge'] = lambda row: [] \
    if row[0] in (63003, 63010) and (row[71], row[72], row[73], row[86], row[87], row[88]) == \
    (EFFECT_SCHOOL_DAMAGE, 96, EFFECT_SCRIPT_EFFECT, 6, 6, 6) else None


def install(spells, corrections, script_names):
    """Apply the ROW_SCRIPTS edits to `spells` (spell -> row tuple) and record them in `corrections`; note the
    admitted spells. Idempotent: a second Dbc reuses the recorded edits."""
    _ROWS.clear()
    _ROWS.update(spells)  # P14 (_axe_flurry)
    for spell, entry in PLAIN_TICK_CASTS.items():  # 4.1779
        if spell in spells and spell not in script_names:
            _TICK_CASTS[spell] = entry
    for spell, make in PLAIN_ROW_EDITS.items():  # 4.1436
        row = spells.get(spell)
        if row is None or spell in script_names:
            continue
        if spell in _EDITED:
            spells[spell] = _apply(row, _EDITED[spell])
            continue
        edits = make(row)
        if edits:
            _EDITED[spell] = edits
            corrections[spell] = list(corrections.get(spell, [])) + edits
            spells[spell] = _apply(row, edits)
    for spell, names in script_names.items():
        row = spells.get(spell)
        if row is None or not names:
            continue
        if spell in _EDITED:
            spells[spell] = _apply(row, _EDITED[spell])
            continue
        if not all(n in INERT_SCRIPTS or n in ROW_SCRIPTS or n in RUNTIME_SCRIPTS or (n in MECHANISM_SCRIPTS and spell in MECHANISM_SCRIPTS[n]) or
                   (n.startswith(TARGET_COUNT_COMPANION) and len(names) > 1) or  # P14 the generator's script_target_count
                   (n in SELF_CAST_LISTS and spell in SELF_CAST_LISTS[n]) or  # 4.1454
                   (n in TICK_CAST_LISTS and spell in TICK_CAST_LISTS[n]) or (n in TARGET_CAST_LISTS and spell in TARGET_CAST_LISTS[n]) or  # 4.1583
                   (n in STACK_DECAY_SCRIPTS and spell in STACK_DECAY_SCRIPTS[n])  # 4.1588
                   for n in names):
            continue
        edits, ok = [], True
        for name in sorted(names):
            if name in RUNTIME_SCRIPTS or name.startswith(TARGET_COUNT_COMPANION):
                continue  # 4.1434; P14 the generator's target count
            if name in INERT_SCRIPTS:
                check = INERT_SCRIPTS[name]
                ok = ok and (check is None or bool(check(row)))
            elif name in MECHANISM_SCRIPTS or name in TICK_CAST_LISTS or name in TARGET_CAST_LISTS:
                if name in MECHANISM_SCRIPTS:
                    _MECHANISM[spell] = MECHANISM_SCRIPTS[name][spell]  # 4.1435
                if name in TICK_CAST_LISTS and spell in TICK_CAST_LISTS[name]:
                    _TICK_CASTS[spell] = TICK_CAST_LISTS[name][spell]  # 4.1583; P14 F5r5 beside a mechanism (spell_consume_aq20)
                elif name in MECHANISM_SCRIPTS:
                    pass
                else:
                    _TARGET_CASTS[spell] = TARGET_CAST_LISTS[name][spell]  # 4.1583
                if name in MECHANISM_ROW_EDITS:  # 4.1583 the mechanism's own row edits
                    made = MECHANISM_ROW_EDITS[name](row)
                    ok = ok and made is not None
                    edits += made or []
            elif name in SELF_CAST_LISTS:
                _SELF_CASTS[spell] = SELF_CAST_LISTS[name][spell]  # 4.1454
            elif name in STACK_DECAY_SCRIPTS:
                _STACK_DECAY[spell] = STACK_DECAY_SCRIPTS[name][spell]  # 4.1588
                if name in STACK_DECAY_ROW_EDITS:
                    made = STACK_DECAY_ROW_EDITS[name](row)
                    ok = ok and made is not None
                    edits += made or []
            else:
                made = ROW_SCRIPTS[name](row)
                ok = ok and made is not None
                edits += made or []
        if not ok:
            continue
        _ADMITTED.add(spell)
        for name in sorted(names):
            for other, more in (ROW_EXTRAS[name](row) if name in ROW_EXTRAS else {}).items():
                if other in spells and other not in _EDITED:
                    _EDITED[other] = more
                    corrections[other] = list(corrections.get(other, [])) + more
                    spells[other] = _apply(spells[other], more)
        if edits:
            _EDITED[spell] = edits
            corrections.setdefault(spell, [])
            corrections[spell] = list(corrections[spell]) + edits
            spells[spell] = _apply(row, edits)


def _apply(row, edits):
    out = list(row)
    for column, op, value in edits:
        out[column] = value & 0xffffffff if op == 0 else out[column]
    return tuple(out)


def admitted(spell):
    """True when every script of the spell is carried here (install ran over the Dbc rows)."""
    return spell in _ADMITTED


def mechanism_cast(spell):
    """4.1435 the spell a mechanism script casts (the generator checks it as the creature's own), or 0."""
    return _MECHANISM.get(spell, (0,))[0]


def ally_count_cast(spell):
    """P14 the aura an admitted ALLY_COUNT_STACKS dummy stacks on its caster by the allies it counts, or None."""
    return ALLY_COUNT_STACKS.get(spell) if spell in _ADMITTED else None


def self_casts(spell):
    """4.1454 the spells a self-cast list script makes the caster cast at itself (the generator checks each), or ()."""
    return _SELF_CASTS.get(spell, LINKED_SELF_CASTS.get(spell, ((), 0)))[0]  # 4.1765 or a linked cast's


def tick_casts_set():
    """P14 the spells whose tick-cast list is installed."""
    return set(_TICK_CASTS)


def tick_casts(spell):
    """4.1583 the picks a tick-cast list script casts at the aura's holder (the generator checks each), or ()."""
    return _TICK_CASTS.get(spell, ((), 0))[0]


def target_casts(spell):
    """4.1583 the picks a target-cast list script casts at the hit / explicit unit (the generator checks each), or ()."""
    return _TARGET_CASTS.get(spell, ((), 0))[0]


def stack_decay(spell):
    """4.1588 the stacks a stack decay script adds at the aura's first application, or 0."""
    return _STACK_DECAY.get(spell, 0)


def mechanism_flags(spell):
    """P14 F6 the flags of the spell's mechanism script, or 0."""
    return _MECHANISM.get(spell, (0, 0, 0))[2]


def mechanism_kind(spell):
    """4.1454 the kind of the spell's mechanism script, or 0."""
    return _MECHANISM.get(spell, (0, 0))[1]


def condition_mask(spell, mask):
    """The implicit-target condition mask left once the conditions that filter nothing are taken out."""
    return mask & ~CONDITION_MASKS.get(spell, 0)

# 4.1526 Wyvern Sting 26233 (school damage at TARGET_UNIT_TARGET_ENEMY, BasePoints 0, DieSides 1): its only caster is
# spell_huhuran_wyvern_sting's CastCustomSpell(SPELLVALUE_BASE_POINT0, 3000) - SpellEffectInfo::CalcValue adds the one die
# point to the custom base, 3001 damage; the row carries that base.
PLAIN_ROW_EDITS[26233] = lambda row: [(80, 0, 3000)] if (row[71], row[86], row[80], row[74]) == (2, 6, 0, 1) else None

# 4.1526 Ouro Submerge Visual 26063: EFFECT_1's ACTIVATE_OBJECT (TARGET_GAMEOBJECT_TARGET, GameObjectActions 15) is
# dropped - boss_ouro's Submerge uses the sandworm base itself (PortOuro: base->Use(me)); EFFECT_0's stun stays.
PLAIN_ROW_EDITS[26063] = lambda row: [(72, 0, 0)] if (row[71], row[72], row[87], row[111]) == (6, 86, 40, 15) else None

# 4.1532 Kael'thas's Pyroblast 36819 (school damage at TARGET_SRC_CASTER / TARGET_UNIT_SRC_AREA_ENEMY): spell_kael_pyroblast's
# OnObjectAreaTargetSelect keeps only the caster's victim (remove_if ObjectGUIDCheck(victim, false)) - the area at the
# victim alone is the explicit enemy target: written as TARGET_UNIT_TARGET_ENEMY (the script then filters nothing).
INERT_SCRIPTS['spell_kael_pyroblast'] = None
# 4.1900 scripts the pin's database updates gave ported creatures' spells (the world archives carry them since
# build_updated_source_archives.py):
# spell_generic.cpp spell_gen_submerge_visual (28819, 2026_07_03_03) and boss_xt002.cpp spell_xt002_submerged (37751,
# 2026_07_04_03): UNIT_STAND_STATE_SUBMERGED on the creature (STAND again at the aura's end) - a creature's stand state, which
# the realm does not present (its creatures carry no stand state). Not kept (deviation): the submerged pose.
INERT_SCRIPTS['spell_gen_submerge_visual'] = None
INERT_SCRIPTS['spell_xt002_submerged'] = None
# boss_ignis.cpp spell_ignis_brittle_aura (62382, 2026_06_18_00): CheckProc (a hit of 5000, Brittle 62382 / 3000) and
# HandleProc (Shatter, the construct killed, ACTION_CONSTRUCT_SHATTERED) - PortIronConstruct's damageTaken carries both
# (local_boss_ports_uld.inc); the aura itself is what its check reads.
INERT_SCRIPTS['spell_ignis_brittle_aura'] = None
# boss_auriaya.cpp spell_auriaya_feral_essence_removal (64456, 2026_07_24_01): the caster's Feral Essence ModStackAmount(-1) -
# PortFeralDefender drops the stack itself beside the cast (uld2::dropStacks, local_boss_ports_uld2.inc).
INERT_SCRIPTS['spell_auriaya_feral_essence_removal'] = None
# F6 zone_borean_tundra.cpp spell_dispel_freed_soldier_debuff (45522, cast by a freed Warsong soldier on its summoner): the hit unit's
# RemoveAuraFromStack(45523) - the hidden Freed Soldier debuff stack. PortNerubarVictim (local_creature_ports_quests.inc) does not cast
# the captive spells 45514 / 45526 / 45527, so no 45523 stack and no freed soldier ever exists; the removal has nothing to remove.
# GERATEN: carried as inert only because of that port deviation - once the captives are cast, the stack removal needs a port.
INERT_SCRIPTS['spell_dispel_freed_soldier_debuff'] = None
# F6 boss_novos.cpp spell_novos_crystal_handler_death_aura (Crystal Handler Death 47336): OnEffectApply interrupts the dying handler's
# casts and sets the nearest crystal door (GAMEOBJECT_TYPE_DOOR, 5 yd) to GO_STATE_READY - the crystal closing. PortNovos carries the
# crystals as a count (a crystal beams while fewer than four handlers have died: summonedCreatureDies, local_boss_ports_northrend5b.inc),
# so the aura's work is the port's; the dummy aura itself changes nothing else.
INERT_SCRIPTS['spell_novos_crystal_handler_death_aura'] = None
# F6 boss_skadi.cpp spell_freezing_cloud_area_left / _right (47574 / 47594): the area's FilterTargets keeps the breath trigger bunnies on
# one side of the hall (Y -511) and HandleScript has each hit bunny cast Freezing Cloud 47579 at itself. PortGrauf (local_boss_ports_p16j.inc)
# never casts the breath's trigger spells (47563 / 47593): it carries the cloud as 47579's damage at the characters on that side
# of the hall each second, so the SmartAI breath trigger's area cast is never reached and its script work is the port's.
INERT_SCRIPTS['spell_freezing_cloud_area_left'] = None
INERT_SCRIPTS['spell_freezing_cloud_area_right'] = None
# F6 violet_hold.cpp spell_destroy_door_seal_aura (Destroy Door Seal 58040: a PERIODIC_TRIGGER_SPELL without a trigger spell, at the nearby Prison
# Seal door 30896 - CONDITION_SOURCE_TYPE_SPELL_IMPLICIT_TARGET 31 row): OnEffectPeriodic's PreventDefaultAction and
# instance->DoAction(ACTION_DECREASE_DOOR_HEALTH) - the seal's 1 % every tick per attacker. The Violet Hold instance port carries the seal's
# health (violetHoldDoorAttacker / evDoorSeal, local_instance_ports.inc), so the aura is written as a DUMMY aura on the caster (its
# attacker mark: npcSpellEffects, local_npc_smart.inc, adds the casting creature to the port's door attackers; a dead or despawned
# attacker is dropped at the next tick). GERATEN: the aura stands on the attacker, not on the door bunny 30896; the door's health is the
# port's, so the only difference is which unit holds the (invisible) aura.
ROW_SCRIPTS['spell_destroy_door_seal_aura'] = lambda row: [(95, 0, AURA_DUMMY), (86, 0, 1), (89, 0, 0)] \
    if (row[71], row[95], row[116], row[72], row[73]) == (EFFECT_APPLY_AURA, 23, 0, 0, 0) and (row[86], row[89]) == (38, 0) else None
CONDITION_MASKS[58040] = 1  # the NEARBY_ENTRY condition names the door 30896 the row edit's self target replaces
# boss_razorscale.cpp spell_razorscale_firebolt (62669, 2026_07_21_01): OnObjectAreaTargetSelect keeps the Harpoon Fire States
# (33282) of TARGET_UNIT_SRC_AREA_ENTRY - Firebolt's one effect is a DUMMY, which does nothing on any other unit; the fire
# states' SpellHit takes the hit (PortRazorscale hands it to them, local_boss_ports_uld.inc).
INERT_SCRIPTS['spell_razorscale_firebolt'] = None
# spell_generic.cpp spell_gen_clear_demonic_circle (62037, 2026_08_08_08; General Vezax at his pull): the SCRIPT_EFFECT's hit
# units lose Demonic Circle: Summon (48018). Not kept (deviation, as before the update): a warlock's circle stays.
INERT_SCRIPTS['spell_gen_clear_demonic_circle'] = None
# boss_xt002.cpp spell_xt002_stand (37752, 2026_07_04_03): UNIT_STAND_STATE_STAND on the hit creature - as spell_xt002_submerged.
INERT_SCRIPTS['spell_xt002_stand'] = None
# boss_xt002.cpp spell_xt002_heart_overload_periodic (62791, 2026_07_04_03): Lightning Tether and an Energy Orb at a random XT
# Toy Pile within 250 yd - PortXtHeart's damageTaken carries both beside its 62791 cast (local_boss_ports_uld.inc).
INERT_SCRIPTS['spell_xt002_heart_overload_periodic'] = None
# boss_auriaya.cpp spell_auriaya_feral_rush (64496, 2026_07_24_01): the hit's caster casts Feral Rush 64489 at itself -
# PortFeralDefender casts it beside its 64496 (local_boss_ports_uld2.inc).
INERT_SCRIPTS['spell_auriaya_feral_rush'] = None
# zone_storm_peaks.cpp spell_riding_jokkum (Riding Jokkum 56606, 2026_06_25_00, cast at King Jokkum by spell_q13010_jokkum_summon -
# SUMMON_RIDE_SCRIPTS): OnEffectRemove of EFFECT_1's DUMMY despawns the charmed Jokkum when the rider cancels the aura. Not kept
# (deviation): a cancelled ride leaves Jokkum until his summon's own end.
INERT_SCRIPTS['spell_riding_jokkum'] = None
# zone_storm_peaks.cpp spell_q13010_jokkum_summon (Jokkum Summon 56541, 2026_06_25_00): PreventHitDefaultEffect, King Jokkum summoned
# at the caster's own spot and Riding Jokkum (Effects[0].CalcValue) cast at him - the generator's SUMMON_RIDE_SCRIPTS (4.1682)
# carries exactly this (the caster's position, the ride); the shapeshift removal before it is not kept.
INERT_SCRIPTS['spell_q13010_jokkum_summon'] = None
# P14 R7 zone_sholazar_basin.cpp spell_venture_pilot_summon (Summon Venture Co. Pilot 51036, owner 28192's 51038 periodic trigger): its
# OnDestinationTargetSelect only moves the summon spot 10 yd to the caster's right at flight altitude. GERATEN: the offset is dropped (the pilot
# appears at the caster's own spot; a cosmetic fly-by of the Archmage Pentarus' Flying Machine quest scene), ~90 %.
INERT_SCRIPTS['spell_venture_pilot_summon'] = None
# P14 R7 zone_dragonblight.cpp spell_q24545_aod_special (Zap Ghouls 70790, owner 37952's 70789 periodic 500 ms): the script keeps two random
# creatures of displayId 11686 / not 11686 among the SRC_AREA_ENTRY hits and runs their C++ AI DoAction(-1 / -2) of the Vegard scene (Light's Vengeance
# bunny kills the Wretched Ghouls). GERATEN: nothing a character feels - the ghouls are scripted scene extras; the DoAction is not carried, ~85 %.
INERT_SCRIPTS['spell_q24545_aod_special'] = None
# P14 R7 spell_quest.cpp spell_q11026_a11051_banish_the_demons (Banish the Demons 40825 aura / 40828 credit, owner 23322's 40849 periodic):
# the aura's remove handler casts Banish kill credit 40828 on a dead holder, 40828's SCRIPT_EFFECT gives the summoner player KilledMonsterCredit 23327.
# The local death handler resolves the credit for active portal owners (local_banishment.hpp). Avoid a second credit from the generic spell path.
INERT_SCRIPTS['spell_q11026_a11051_banish_the_demons'] = None
PLAIN_ROW_EDITS[36819] = lambda row: [(86, 0, 6), (89, 0, 0)] if (row[71], row[86], row[89]) == (2, 22, 15) else None
# 4.1532 Flame Strike 36731 (the Flame Strike Trigger's cast when its 36730 aura goes, spell_kaelthas_flame_strike):
# EFFECT_1's PERSISTENT_AREA_AURA (3000 fire a second for 8 s at the spot) is dropped - the realm carries no dynamic
# objects; EFFECT_0's area damage at TARGET_DEST_CASTER / TARGET_UNIT_DEST_AREA_ENEMY is the same area around the trigger
# itself, written as TARGET_SRC_CASTER / TARGET_UNIT_SRC_AREA_ENEMY. Its 115 625 damage is above the creature effect bound
# (100 000, generator and decoder): capped at 100 000, still lethal (NOT reproduced: the cap; the burning ground after it).
PLAIN_ROW_EDITS[36731] = lambda row: [(72, 0, 0), (86, 0, 22), (89, 0, 15), (80, 0, 99999)] if (row[71], row[72], row[86], row[89]) == (2, 27, 18, 16) else None
# 4.1535 Seethe 41364 (boss_essence_of_anger): EFFECT_2's FORCE_CAST of 41520 (+200 % threat of the enemies around the
# essence, a threat modifier the realm has no aura for) is dropped; the melee haste and scale auras stay.
PLAIN_ROW_EDITS[41364] = lambda row: [(73, 0, 0), (118, 0, 0)] if (row[73], row[118]) == (140, 41520) else None

# 4.1622 Metamorphosis 36298 (the Book of Fel Names' demons): EFFECT_1 is a MOD_DAMAGE_PERCENT_TAKEN (+50 %) with
# MiscValue 0 - no school. Unit::SpellDamageBonusTaken / MeleeDamageBonusTaken read it through
# GetTotalAuraMultiplierByMiscMask(..., schoolMask), which no school matches, so it changes nothing: dropped. (Its missing
# implicit target would be the caster: SpellInfo::_InitializeExplicitTargetMask drops the unit flag of a spell without
# range.) EFFECT_0's transform stays.
PLAIN_ROW_EDITS[36298] = lambda row: [(72, 0, 0), (96, 0, 0)] \
    if (row[46], row[71], row[95], row[86], row[72], row[96], row[87], row[90]) == (1, 6, 56, 1, 6, 87, 0, 0) else None


# 4.1622 the proc placeholder 30023 as the PROC_TRIGGER_SPELL of a creature's own aura (Elemental Response 34524 / 36733,
# Shaleskin 36576, Rune Ward 43453): the proc makes the holder cast 30023 at the other party of the event. 30023's EFFECT_0
# (REMOVE_AURA of Rotting Flesh 35321 at TARGET_DEST_CASTER) reaches no unit; EFFECT_1 / EFFECT_2 remove 38363 / 39215 from
# that party (its explicit target) - a debuff other creatures put on characters, which the attacker of these creatures
# practically never carries. The proc effect is dropped (NOT reproduced: those two removals). Where the aura has charges
# (Shaleskin, Rune Ward: one), Aura::ConsumeProcCharges still ends it at its first taken proc - the other effect keeps the
# spell's proc flags and charges (the taken charges). Where the proc trigger is the aura's only effect (Elemental Response,
# no charges) it stays as an inert dummy aura: nothing reads it.
def _drop_placeholder_proc(row):
    procs = [k for k in range(3) if row[71 + k] == EFFECT_APPLY_AURA and row[95 + k] == 42 and row[116 + k] == 30023]
    if len(procs) != 1:
        return None
    k = procs[0]
    if any(row[71 + j] for j in range(3) if j != k):
        return [(71 + k, 0, 0), (95 + k, 0, 0), (116 + k, 0, 0)]
    return [(95 + k, 0, AURA_DUMMY), (116 + k, 0, 0)]


for _spell in (34524, 36733, 36576, 43453):
    PLAIN_ROW_EDITS[_spell] = _drop_placeholder_proc

# 4.1622 Love Boat 69341 (the Love Boats' AddAura every 3 s out of combat): a PERIODIC_DUMMY at TARGET_UNIT_PASSENGER_0.
# AuraEffect::HandlePeriodicDummyAuraTick has no case for it and no spell_script_names row names it, so its ticks do
# nothing, and no condition or SmartAI row reads it. Carried as a plain DUMMY aura on the boat itself (NOT kept: the marker
# sits on the boat rather than on its first passenger; the boats carry none here).
PLAIN_ROW_EDITS[69341] = lambda row: [(95, 0, AURA_DUMMY), (86, 0, 1), (98, 0, 0)] \
    if (row[71], row[95], row[86], row[89]) == (EFFECT_APPLY_AURA, 226, 96, 0) and not row[72] and not row[73] and not row[116] else None

# 4.1622 Shadowflame 51337 (the cone breath with its lingering burn): EFFECT_1's TRIGGER_SPELL of 51338 has no implicit
# target and the spell no range, so Spell::EffectTriggerSpell (SPELL_EFFECT_HANDLE_LAUNCH) casts 51338 with the caster as
# its unit target; 51338 is a periodic shadow damage (123 every 2 s for 8 s) at TARGET_UNIT_CONE_ENEMY_24 with the same
# radius - the same cone in front of the caster. Written as that aura in EFFECT_1 of the breath itself (51338's base points,
# die, amplitude and duration; the duration column is read by the aura alone, EFFECT_0 is an instant hit). NOT kept: the
# burn's own spell id (the aura shows as Shadowflame 51337).
PLAIN_ROW_EDITS[51337] = lambda row: [(72, 0, EFFECT_APPLY_AURA), (96, 0, 3), (87, 0, 24), (90, 0, 0), (81, 0, 122), (75, 0, 1),
                                      (99, 0, 2000), (117, 0, 0), (40, 0, 31), (93, 0, row[92])] \
    if (row[46], row[71], row[86], row[72], row[87], row[90], row[117], row[40]) == (1, 2, 24, 64, 0, 0, 51338, 0) else None

# 4.1622 SCRIPT_EFFECTs whose only spell_scripts row is a SCRIPT_COMMAND_CAST_SPELL (Map::ScriptsProcess, triggered) or a
# sound, written as the effect that does the same:
# - Lightning Strike 53062 (SF_CASTSPELL_TARGET_TO_TARGET: the hit character casts 53067 at itself, a CREATE_ITEM of the
#   True Power of the Tempest 39614 at TARGET_UNIT_CASTER): Spell::EffectCreateItem gives the item to the unit target -
#   the same character - written as the CREATE_ITEM at the hit unit.
PLAIN_ROW_EDITS[53062] = lambda row: [(71, 0, 24), (107, 0, 39614)] \
    if (row[71], row[86], row[89]) == (EFFECT_SCRIPT_EFFECT, 25, 0) and not row[72] and not row[73] else None
# - Quest - Sunwell Daily - Dead Scar Bombing Run 45071: EFFECT_2's script is a SCRIPT_COMMAND_PLAY_SOUND (12318) alone
#   (its one spell_scripts row), dropped (NOT kept: the sound); EFFECT_0's SEND_TAXI stays.
PLAIN_ROW_EDITS[45071] = lambda row: [(73, 0, 0)] \
    if (row[71], row[72], row[73], row[88]) == (123, 0, EFFECT_SCRIPT_EFFECT, 25) else None
# - Poisonous Blood 24320 (SF_CASTSPELL_TARGET_TO_TARGET: every enemy around the caster casts 24321 at itself, a periodic
#   nature damage of 100 every 3 s): written as that aura from the caster on the units its area hits (24321's base points,
#   die, amplitude and duration). NOT kept: the aura's caster is the creature rather than the hit unit itself.
PLAIN_ROW_EDITS[24320] = lambda row: [(71, 0, EFFECT_APPLY_AURA), (95, 0, 3), (80, 0, 99), (74, 0, 1), (98, 0, 3000), (40, 0, 23)] \
    if (row[71], row[86], row[89]) == (EFFECT_SCRIPT_EFFECT, 18, 16) and not row[72] and not row[73] else None

# 4.1622 Aura of Rot 3106 (Stitches, Foulbelly): school damage at TARGET_DEST_CASTER / TARGET_UNIT_SRC_AREA_ENEMY - the
# source of that area is the caster's position (as the 4.1560 (18, 8) pair), the same area as TARGET_SRC_CASTER (22).
PLAIN_ROW_EDITS[3106] = lambda row: [(86, 0, 22)] if (row[71], row[86], row[89]) == (EFFECT_SCHOOL_DAMAGE, 18, 15) and not row[72] else None
# 4.1622 Water Spout 47479 (the ELM bunnies' cast on Data Set 0 1): a DUMMY at TARGET_UNIT_CASTER with the destination in
# front of it (TARGET_DEST_CASTER_FRONT). No spell script, spell_scripts row or coded case reads it and no SPELLHIT row
# names it, so it hits the caster and does nothing; the destination half is dropped.
PLAIN_ROW_EDITS[47479] = lambda row: [(89, 0, 0)] if (row[71], row[86], row[89]) == (EFFECT_DUMMY, 1, 47) and not row[72] else None
# 4.1622 Seed of Revitalization Lightning Cloud Visual 35487: a PERSISTENT_AREA_AURA of a plain DUMMY (no script reads it)
# at the caster's spot - the cloud's visual. Carried as that DUMMY on the caster itself (NOT kept: the ground visual).
PLAIN_ROW_EDITS[35487] = lambda row: [(71, 0, EFFECT_APPLY_AURA), (86, 0, 1), (89, 0, 0)] \
    if (row[71], row[95], row[86], row[89]) == (EFFECT_PERSISTENT_AREA_AURA, AURA_DUMMY, 18, 29) and not row[72] and not row[73] else None

# 4.1622 aura / dispel effects with no implicit target in spells that have a range: Spell::SelectEffectTypeImplicitTargets
# gives them the cast's explicit unit target (SpellInfo::_InitializeExplicitTargetMask asks for a unit of any kind) -
# what TARGET_UNIT_TARGET_ANY (25) selects: the Argent Medic's Cure Disease 28133 at the gossip invoker.
def _explicit_any(row):
    slots = [k for k in range(3) if row[71 + k]]
    if not slots or row[46] == 1 or any((row[86 + k], row[89 + k]) != (0, 0) for k in slots) or \
            any(row[71 + k] not in (EFFECT_APPLY_AURA, 38) for k in slots):
        return None
    return [(86 + k, 0, 25) for k in slots]


PLAIN_ROW_EDITS[28133] = _explicit_any

# 4.1636 Scared Chicken 51846 (the Chicken Escapee's cast at its reset and every 20.5-22.5 s): MOD_FEAR and +50 %
# MOD_INCREASE_SPEED at TARGET_DEST_CASTER / TARGET_UNIT_DEST_AREA_ENTRY (13 yd), whose implicit-target condition names
# the Chicken Escapee (28161) - the casting chicken among them. Written on the caster itself (TARGET_UNIT_CASTER): the
# chicken flees, faster. NOT kept: the other Chicken Escapees within 13 yd (each casts its own on the same timers).
PLAIN_ROW_EDITS[51846] = lambda row: [(86, 0, 1), (89, 0, 0), (87, 0, 1), (90, 0, 0)] \
    if (row[71], row[72], row[86], row[89], row[87], row[90]) == (EFFECT_APPLY_AURA, EFFECT_APPLY_AURA, 18, 8, 18, 8) and not row[73] else None
# 4.1636 Scared Chicken 51846: its implicit-target condition (CONDITION_SOURCE_TYPE_SPELL_IMPLICIT_TARGET, mask 3,
# CONDITION_CREATURE_TYPE... entry 28161 Chicken Escapee) names the caster's own entry - with both effects written on
# the caster itself (PLAIN_ROW_EDITS above) it filters nothing.
CONDITION_MASKS[51846] = 3
# 4.1639 HOVER (106) on a creature: AuraEffect::HandleAuraHover only calls Unit::SetHover - a movement flag the realm's
# creatures do not read (no hover height in the local movement). Carried as a plain DUMMY aura on the same unit (NOT kept:
# the hover display). Floating Drowned 36550 (Olum's Spirit, cast at itself on summon): a DUMMY and HOVER on the caster -
# the hover half.
def _inert_creature_movement_aura(aura, target):
    def edit(row):
        slots = [k for k in range(3) if row[71 + k] == EFFECT_APPLY_AURA and row[95 + k] == aura and (row[86 + k], row[89 + k]) == target]
        if len(slots) != 1 or row[116 + slots[0]]:
            return None
        return [(95 + slots[0], 0, AURA_DUMMY)]
    return edit


PLAIN_ROW_EDITS[36550] = _inert_creature_movement_aura(106, (1, 0))

# 4.1639 Frost Fever 69917 (a creature's disease on its victim: frost damage every 3 s, -14 % melee and -14 % ranged
# attack speed): EFFECT_2's MOD_RANGED_HASTE (140) has no character reading here - the character's ranged attack speed is
# not slowed by creature auras locally. Dropped (NOT kept: the ranged attack slow); the periodic damage and the melee
# haste slow (138) stay.
PLAIN_ROW_EDITS[69917] = lambda row: [(73, 0, 0), (97, 0, 0)] \
    if (row[71], row[95], row[72], row[96], row[73], row[97], row[88]) == (EFFECT_APPLY_AURA, 3, EFFECT_APPLY_AURA, 138, EFFECT_APPLY_AURA, 140, 6) else None

# 4.1765 a passive spell a creature casts at itself (SMART_TARGET_SELF) whose aura effect names TARGET_UNIT_TARGET_ENEMY:
# Spell::CheckCast skips CheckExplicitTarget for a passive spell at the caster (Spell.cpp:5882), and the effect's explicit
# unit is that caster - the aura lands on the creature itself. Carried as TARGET_UNIT_CASTER; the generator refuses any
# cast of these spells at another unit (where the aura would land on it instead). Sticky Tar 14178 (the Tar Beasts'
# respawn cast, also their addon aura): PROC_TRIGGER_SPELL on the melee hits it takes, 10 %, Sticky Tar 14180 at the
# attacker.
PASSIVE_SELF_TARGET_SPELLS = {14178}
PLAIN_ROW_EDITS[14178] = lambda row: [(86, 0, 1)] if (row[71], row[95], row[86], row[89], row[72], row[73]) == (6, 42, 6, 0, 0, 0) and \
    row[4] & 0x40 else None


# ---------------------------------------------------------------------------------------------------------------------------------
# P14f F5 (even-entry owners, "spell script or condition"): further creature-side ports. Every guess is marked GERATEN.
# ---------------------------------------------------------------------------------------------------------------------------------
# instance_scarlet_monastery.cpp spell_forgiveness_dummy_visual: HandleDummy of Forgiveness' (28697) EFFECT_0 DUMMY at the hit unit -
# SendPlaySpellVisual (a display) and KillSelf 500 ms later (so the visual is not cut off). The DUMMY (TARGET_UNIT_NEARBY_ENTRY, the
# implicit-target condition names Scarlet Commander Mograine 3976) is carried as the INSTAKILL at the same entry. GERATEN: the 500 ms
# delay is dropped (the kill is instant), the visual is a display.
ROW_SCRIPTS['spell_forgiveness_dummy_visual'] = lambda row: [(71, 0, 1)] \
    if row[0] == 28697 and (row[71], row[86], row[89]) == (EFFECT_DUMMY, 38, 0) and not row[72] and not row[73] else None

# Avenging Fury 57742 (Onyx Brood General 30680, its Devotion-Aura-like buff): EFFECT_0 / EFFECT_1 aim at TARGET_UNIT_CASTER_AREA_PARTY
# (20) with the implicit-target condition CONDITION_DISTANCE_TO (35): "only hit targets within 2 yards of the caster" (the caster itself
# is at distance 0). A creature has no party: the area holds the caster alone, which the condition keeps - it filters nothing.
CONDITION_MASKS[57742] = 3

# spell_quest.cpp spell_q13011_bear_flank_master (Bear Flank Master 56565, cast by the Dead Icemaw Bear 30292 at the character that carved
# it, SMART row 0): HandleScript of the SCRIPT_EFFECT at the hit player - RAND(0, 1): "failed" makes the player cast Bear Flank Fail 56569
# at the bear (and the bear Talk 0) - the bear is despawned by the SmartAI row linked to the cast anyway, and 56569 is the bear's own
# SpellHit despawn row (30292 row 2, the same despawn); otherwise the player casts Create Bear Flank 56566 (CREATE_ITEM) at itself.
# Carried as a target-cast list of one pick, Create Bear Flank or Bear Flank Fail (NOT_CAST_PICKS: the fail cast does nothing here).
# GERATEN: the casts are the creature's at the character (the item is created for the hit character either way; 56566's row is
# aimed at the unit target below); the bear's Talk(0) at the fail is a text, not kept. The 50 % roll is exact.
TARGET_CAST_LISTS['spell_q13011_bear_flank_master'] = {56565: ((56566, 56569), 1)}
NOT_CAST_PICKS.add(56569)
ROW_EXTRAS['spell_q13011_bear_flank_master'] = lambda row: {56566: [(86, 0, 6)]}

# spell_warlock.cpp spell_warl_demonic_knowledge (Demonic Knowledge 35696, Kerri Hicks 14832's respawn cast at herself): EFFECT_0 is
# SPELL_EFFECT_APPLY_AREA_AURA_OWNER (MOD_DAMAGE_DONE) - AreaAura::FillTargetMap (SpellAuras.cpp:2861) targets the caster's
# GetCharmerOrOwner() alone, and a creature that is no pet / charm has none: the aura lands on nobody. The script only recalculates the
# amount (stamina + intellect of the caster) every 5 s. The effect is dropped (it reaches no unit); a caster WITH an owner (a warlock pet)
# is a player's - no creature owner of this spell. GERATEN: Kerri Hicks has no owner in the realm's spawn data (not verified against
# a summoner; she is a plain spawn), so the cast is inert for her.
ROW_SCRIPTS['spell_warl_demonic_knowledge'] = lambda row: [(71, 0, 0), (95, 0, 0), (86, 0, 0)] \
    if row[0] == 35696 and (row[71], row[95]) == (143, 13) and not row[72] and not row[73] else None

# ---- P14 round 3, slice F5 ----
# instance_sunwell_plateau.cpp spell_sunwell_teleport (Teleport to Apex Point 46877 / Witch's Sanctum 46879 / Sunwell Plateau 46880, cast at the
# invoking character by the Sunblade teleport crystals' SmartAI): HandleScript of the SCRIPT_EFFECT - PreventHitDefaultEffect, and the hit
# PLAYER casts the teleport (46881 / 46883 / 46884: TELEPORT_UNITS at TARGET_DEST_DB, its spell_target_position row) at itself, triggered.
# Written as SPELL_EFFECT_FORCE_CAST of that teleport (Spell::EffectForceCast: the hit unit casts the trigger spell triggered), which the
# generator reads as the invoker's own cast (force_cast_trigger -> INVOKER_CAST at itself).
_SUNWELL_TELEPORTS = {46877: 46881, 46879: 46883, 46880: 46884}
_sunwell_teleport = lambda row: [(71, 0, 140), (116, 0, _SUNWELL_TELEPORTS[row[0]])] \
    if row[0] in _SUNWELL_TELEPORTS and (row[71], row[86], row[89]) == (EFFECT_SCRIPT_EFFECT, 25, 0) and not row[72] and not row[73] else None
FORCE_CAST_ROWS = set(_SUNWELL_TELEPORTS)  # the generator's force_cast_trigger reads these scripted spells as the plain FORCE_CAST they were rewritten to
for _name in ('spell_teleport_to_apex_point', 'spell_teleport_to_witchs_sanctum', 'spell_teleport_to_sunwell_plateau'):
    ROW_SCRIPTS[_name] = _sunwell_teleport

# zone_storm_peaks.cpp spell_mammoth_explosion (Mammoth Explosion Spell Spawner 54581, the dead Mammoth's SPELLHIT 54577 cast at itself):
# HandleOnEffectHit of the SCRIPT_EFFECT at the caster - it casts the three Mammoth Explosion gore summons 54627 / 54628 / 54623 and the
# Main Mammoth Meat 57444 (the meat object) at itself, triggered, then SetVisible(false). GERATEN: the visibility flag is dropped - the
# row after it despawns the mammoth (SmartAI row 2, DESPAWN 3000) and the gore pieces stand in its place anyway.
SELF_CAST_LISTS['spell_mammoth_explosion'] = {54581: ((54627, 54628, 54623, 57444), 4)}

# spell_paladin.cpp spell_pal_judgement (Judgement of Light 20271, cast by the Scarlet paladins 17810 / 17812 at their victim): the
# SCRIPT_EFFECT's caster casts the judgement debuff (20185) and the judgement damage 54158 at the hit unit, triggered (a creature has no
# seal DUMMY in EFFECT_2: the damage is 54158; no Improved Judgement / Judgements of the Just). The damage is the row's own trigger, the
# debuff the target-cast list's one pick.
TARGET_CAST_LISTS['spell_pal_judgement_of_light'] = {20271: ((20185,), 1)}
MECHANISM_ROW_EDITS['spell_pal_judgement_of_light'] = lambda row: _trigger_at_hit(0, 54158)(row) \
    if row[0] == 20271 and row[71] == EFFECT_SCRIPT_EFFECT and not row[72] and not row[73] else None
# spell_pal_judgement_of_light_heal (20185, the debuff's DUMMY proc): HandleProc heals the ATTACKER that hit the holder by the aura's
# percent (2 %) of the attacker's max health (20267). GERATEN: the heal is dropped - the realm has no proc of a character's debuff on
# the creatures that hit it; the Scarlet paladins therefore do not heal off their own judgement (~85 % sure that is the only effect).
INERT_SCRIPTS['spell_pal_judgement_of_light_heal'] = None

# instance_sunken_temple.cpp spell_temple_of_atal_hakkar_hex_of_jammal_an_aura (Hex of Jammal'an 12479, Jammal'an the Prophet 5710): OnEffectRemove
# of the DUMMY - while the caster lives and is in combat it casts Hex of Jammal'an 12480 (transform 8505, +400 % damage) and the charm 12483
# (MOD_CHARM, -80 % speed) at the holder, triggered. Carried as the removal cast of 12480 (kind 1), whose row gets the charm as its third
# effect (12483's EFFECT_0: both last 8 s, duration index 8). GERATEN: 12483's -80 % speed aura is dropped (no free effect slot) and the
# "caster alive and in combat" test is the runtime's removal cast (a dead caster casts nothing; the combat flag is not checked).
MECHANISM_SCRIPTS['spell_temple_of_atal_hakkar_hex_of_jammal_an_aura'] = {12479: (12480, 1, 0)}
ROW_EXTRAS['spell_temple_of_atal_hakkar_hex_of_jammal_an_aura'] = lambda row: {12480: [(73, 0, EFFECT_APPLY_AURA), (97, 0, 6), (88, 0, 6), (91, 0, 0), (82, 0, 99), (76, 0, 1)]}

# boss_eredar_twins.cpp (Shadow Image 25214's Dark Strike 45271: SCHOOL_DAMAGE and a PERIODIC_DAMAGE, the victim a character):
#   spell_eredar_twins_apply_touch (AfterHit): the hit player casts Dark Touched 45347 at itself, triggered - the row's third effect, the
#                                              TRIGGER_SPELL of 45347 at the explicit target (the creature casts it at the character; the aura
#                                              is the same, its caster is not read).
#   spell_eredar_twins_handle_touch_periodic (EFFECT_1's PERIODIC_DAMAGE): every tick the holder casts 45347 at itself - the tick-cast list
#                                              of one pick, the periodic damage's default tick kept (flag 8).
#   spell_eredar_twins_handle_touch (CheckCast of 45347 / 45348): a unit with Dark Flame 45345 takes no touch; a Dark Touched cast at a
#                                              holder with Flame Touched 45348 removes it and casts Dark Flame instead. GERATEN: dropped
#                                              (Flame Touched is Alythess's, the Dark Flame marker only locks out further touches);
#                                              the stack of Dark Touched is kept.
# (The same script is on Shadow Nova 45270, the area at TARGET_UNIT_SRC_AREA_ENEMY: the trigger takes the first effect's targets and radius.)
ROW_SCRIPTS['spell_eredar_twins_apply_dark_touched'] = lambda row: [(73, 0, EFFECT_TRIGGER_SPELL), (88, 0, row[86]), (91, 0, row[89]), (94, 0, row[92]), (118, 0, 45347)] \
    if row[0] in (45271, 45270) and row[73] == 0 and (row[71], row[72]) == (EFFECT_SCHOOL_DAMAGE, EFFECT_APPLY_AURA) and (row[86], row[89]) in ((6, 0), (22, 15)) else None
TICK_CAST_LISTS['spell_eredar_twins_handle_dark_touched_periodic'] = {45271: ((45347,), 8)}
# Dark Touched 45347 is the periodic list's pick: its own row aims at the unit target (a creature's cast at the character). Flame Touched 45348
# (Alythess's) is only carried inert here - the same script, no cast of it from the Shadow Image.
ROW_SCRIPTS['spell_eredar_twins_handle_touch'] = lambda row: [(86, 0, 6), (89, 0, 0)] \
    if row[0] == 45347 and (row[71], row[72], row[73], row[86]) == (EFFECT_APPLY_AURA, 0, 0, 1) else [] if row[0] == 45348 else None

# spell_linked_spell -12480 -> -12483 (Hex of Jammal'an - Remove Charm: the charm 12483 ends with the hex 12480): 12483 is carried as 12480's third
# effect (above), so it ends with the hex by construction - the link has nothing left to do.
INERT_AURA_LINKS.add(12480)
# R6 F8 spell_linked_spell SPELL_LINK_AURA 37493 -> Feign Death 31261 (Akama's invoker cast at the character, list 2170000 row 6): Akama's own
# 37493 carries the MOD_STUN (3 s) the character is held by; 31261 adds a MOD_ROOT (already held by the stun) and the DUMMY whose script
# spell_gen_feign_death_all_flags sets the dead flags on a CREATURE alone (a character only holds the aura, FEIGN_DEATH_SPELLS) - nothing more.
# GERATEN: the character does not lie down (the dead stand state / dead look of the reference's feign death is not shown); only the 3 s stun.
INERT_AURA_LINKS.add(37493)
# spell_proc 20185 (Judgement of Light's debuff, the DUMMY whose only handler is spell_pal_judgement_of_light_heal, dropped above): the
# proc is carried as one that changes nothing.
INERT_PROC_SPELLS |= {20185, 43593}  # P14 F1 (round 3): the merge of F5 and F6 had this line assign the set and drop 69732 (Lil' Phylactery)

# Spirit of Zandalar 24425 (Zandalarian Spirit 15076 at itself): EFFECT_2's MOD_STAT at TARGET_UNIT_SRC_AREA_ALLY (12 yd) carries the implicit-target
# condition CONDITION_LEVEL (27) <= 63 (ComparisionType 4): only allies of level 63 or lower take the buff. The condition is the runtime's own
# per-hit check on the creatures of an ally area (kLocalNpcAllyMaxLevels, LocalNpcAllyMaxLevel below) - the generator reads the mask as carried.
ALLY_MAX_LEVELS = {24425: 63}
CONDITION_MASKS[24425] = 4

# P14 F5 the ally areas (TARGET_UNIT_SRC_AREA_ALLY) whose implicit-target conditions are CONDITION_OBJECT_ENTRY_GUID TYPEID_UNIT rows (one
# per else group) beside a player clause: only the allies of the listed entries take the effect (the runtime's own per-hit check on the
# creatures of an ally area, kLocalNpcAllyEntries - the same ids; the generator reads the mask as carried).
#   Fordragon's Resolve 49765 (Highlord Bolvar Fordragon 27858's aggro cast, sourcegroup 7 = all three effects): the entries 27713, 26780,
#   27587 and Bolvar himself 27858, else any player (TYPEMASK_PLAYER, else group 4).
#   Icemist's Blessing 47379 (Roanauk Icemist 26654's actionlist cast, effects 0-1): Roanauk himself 26654 and 26772, else a player with
#   quest 12069 taken (CONDITION_QUESTTAKEN, else group 2).
# GERATEN: the player clause (every player for 49765, the players on quest 12069 for 47379) is not reached - a creature's ally area in the
# runtime reaches creatures only; the buffs on characters are not applied (the scenes' creatures take them).
ALLY_ENTRIES = {49765: (27713, 26780, 27587, 27858), 47379: (26654, 26772)}
CONDITION_MASKS[49765] = 7
CONDITION_MASKS[47379] = 3

# P14 F5 boss_mimiron.cpp spell_mimiron_magnetic_core_aura (Magnetic Core 64436, the Magnetic Core 34068's self cast 3 s after it appears): the
# aura's EFFECT_1 MOD_DAMAGE_PERCENT_TAKEN (+50 %) lands on the Aerial Command Units (33670, 34109) around it (the spell's own implicit-target
# rows, the runtime's entry-aura path); the scripts' work beside it - the ACU's DoAction DISABLE_AERIAL / ENABLE_AERIAL (the unit lands and takes
# off again: the ported ACU 33670 never flies, local_boss_ports_uld4.inc "does not fly or hover") and the Magnetic Core visual 64438 on it - is a
# presentation of a hover the port does not have. OnRemoveSelf of EFFECT_0's DUMMY (the core's TempSummon DespawnOrUnsummon at the end of the 20 s aura).
# GERATEN: the core stays until its own SmartAI row's 25 s despawn (5 s after the aura ends); it does nothing in between.
INERT_SCRIPTS['spell_mimiron_magnetic_core_aura'] = None

# P14 F5 spell_druid.cpp spell_dru_innervate (Innervate 29166, Tur Ragepaw 27328's self cast on low mana): DoEffectCalcAmount of EFFECT_0's
# PERIODIC_ENERGIZE (TARGET_UNIT_TARGET_ALLY, 10 s at 1 s) - the amount becomes CalculatePct(caster->GetCreatePowers(POWER_MANA), 225) / ticks =
# 22.5 % of the caster's base mana per tick. A creature's mana is its max mana (npcMaxMana): written as the OBS_MOD_POWER on the creature itself
# (HandleObsModPowerAuraTick: amount % of its maximum mana per tick) of 22 %. GERATEN: 22 % instead of 22.5 % (the amount is an integer percent),
# and the create mana is taken as the maximum mana; the caster is the holder (Tur casts it at himself).
ROW_SCRIPTS['spell_dru_innervate'] = lambda row: [(95, 0, 21), (86, 0, 1), (80, 0, 21)] \
    if row[0] == 29166 and (row[71], row[95], row[86], row[89], row[80], row[98]) == (EFFECT_APPLY_AURA, 24, 21, 0, 224, 1000) and not row[72] and not row[73] else None

# P14 F5 spell_generic.cpp spell_gen_lifebloom as spell_tur_ragepaw_lifebloom (Lifebloom 52551, Tur Ragepaw 27328's self cast): AfterEffectRemove of
# EFFECT_0's PERIODIC_HEAL - only at the expiry (AURA_REMOVE_BY_EXPIRE) or a dispel (BY_ENEMY_SPELL) the holder casts Lifebloom final heal 52552
# (a HEAL at TARGET_UNIT_CASTER) at itself, triggered. The runtime's removal cast of a creature buff (npcEraseBuffs, kLocalNpcRemovalCasts) heals the
# holder when the aura goes by anything but death. The cast condition (the target at 80 % health or less) is HP_CASTS' (generate_npc_spell_profiles).
# GERATEN: a removal by a script's REMOVE_AURAS also heals here (AzerothCore: expiry and dispel alone) - Tur's script removes only his bear form.
SCRIPT_REMOVAL_CASTS = {52551: 52552}
INERT_SCRIPTS['spell_tur_ragepaw_lifebloom'] = None

# P14 F5 Scourge Reanimator 26626's Raise Dead 48597 / 48605 (Drak'Tharon Keep, the Drakkari Guardians 26620 its actionlist's Suicide 45254
# left dead): EFFECT_0 is an APPLY_AURA of SPELL_AURA_DUMMY at TARGET_UNIT_NEARBY_ENTRY whose implicit-target rows (the dead creature of
# entry 26620: CONDITION_OBJECT_ENTRY_GUID + a negated CONDITION_ALIVE) pick the holder, and EFFECT_1 is a SEND_EVENT (event 17739 / 17740)
# with no target. Nothing reads either: spell_script_names has no row for them, Drakkari Guardian 26620's SmartAI rows hold no SPELLHIT, and
# event_scripts has no row 17739 / 17740 - the casts are inert, so the conditions filter nothing observable.
RAISE_DEAD_CASTS = {48597, 48605}  # carried by the generator's inert casts and the runtime's npcRaiseDead (see generate_npc_spell_profiles.RAISE_DEAD_CASTS)

# instance_black_temple.cpp spell_black_template_harpooners_mark_aura (Harpooner's Mark 40084, the Illidari Harpooner 22874's cast at a random enemy): HandleEffectApply
# of the PERIODIC_DUMMY - every Dragon Turtle (22885) within 80 yd of the holder gets 10000000 threat on it and AttackStart(holder); HandleEffectRemove takes the threat
# off again. The runtime's own work (local_npc_spell_impact.inc: kLocalHarpoonersMarkSpell). GERATEN: the removal reaches every turtle of the map, not only the ones
# the application reached.
RUNTIME_SCRIPTS['spell_black_template_harpooners_mark_aura'] = None
RUNTIME_PERIODIC_DUMMIES = {40084, 45205}  # the PERIODIC_DUMMY of Harpooner's Mark never ticks (HandlePeriodicDummyAuraTick: hunter family flags[1] 0x80000000 / ids 53511, 53512 - 40084 is family 9 with flags 0x400 - and death knight cases only): a marker for the runtime's script
# P14 F6 utgarde_pinnacle.cpp spell_utgarde_pinnacle_beast_mark (Beast's Mark 48876 normal / 59237 heroic, the Ymirjar Savage 26669's cast at its
# victim): the PROC_TRIGGER_SPELL (ProcFlags PROC_FLAG_TAKEN_DAMAGE 0x100000, no spell_proc row, no trigger spell of its own) - DoCheckProc:
# a damage event whose attacker is a beast (CREATURE_TYPE_BEAST) with damage above 0; HandleProc (PreventDefaultAction): the holder casts
# Beast's Mark damage 48877 (59233 for the heroic aura: m_scriptSpellId) at itself - SCHOOL_DAMAGE at TARGET_UNIT_TARGET_ANY, aimed at the
# holder by the row edit below. Written as the trigger edit of the aura; the runtime's character proc (npcPlayerSchoolProcs, the school proc
# of Curse of Burning Shadows) procs it on every typed damage taken of a creature of the beast type (kLocalNpcBeastMark, npcPlayerProcBeastOnly).
ROW_SCRIPTS['spell_utgarde_pinnacle_beast_mark'] = lambda row: [(116, 0, {48876: 48877, 59237: 59233}[row[0]])] \
    if row[0] in (48876, 59237) and (row[71], row[72], row[73], row[95], row[86], row[89], row[116]) == (EFFECT_APPLY_AURA, 0, 0, 42, 6, 0, 0) and \
    row[34] == 0x100000 else None
PLAIN_ROW_EDITS[48877] = lambda row: [(86, 0, 1)] if (row[71], row[72], row[73], row[86], row[89]) == (EFFECT_SCHOOL_DAMAGE, 0, 0, 25, 0) else None
PLAIN_ROW_EDITS[59233] = lambda row: [(86, 0, 1)] if (row[71], row[72], row[73], row[86], row[89]) == (EFFECT_SCHOOL_DAMAGE, 0, 0, 25, 0) else None
BEAST_MARK_SPELLS = {48876, 59237}  # the decoder's localNpcBeastMark

# P14 F7 Spotlight 29683 (the Spectral Performer's, SmartAI 16473): the SPELL_LINK_CAST row 29683 -> 32214 ("Spotlight 20% player buff")
# has Spell::_cast cast 32214, triggered, at the explicit unit or the caster - the creature casts it at itself, so its ground aura
# (PERSISTENT_AREA_AURA at TARGET_DEST_CASTER / TARGET_UNIT_DEST_AREA_ENEMY: +20 % damage done for the characters in the light) lands at the caster
# beside the spell's own +50 % ally ground aura - carried as the caster's self cast list of one (kLocalNpcSelfCastLists). Nothing else casts 32214.
LINKED_SELF_CASTS[29683] = ((32214,), 1)

# P14 F7 Vampiric Curse 70423 (SmartAI 37665) and its trigger 70426: HandleProcTriggerSpellAuraProc makes the cursed character (the aura's holder,
# triggerCaster = the target of the aura) cast 70426 - one PERIODIC_DAMAGE at TARGET_UNIT_CASTER, so it lands on the holder itself - whenever it takes a
# heal (spell_proc is absent: Spell.dbc ProcFlags 0x8800, TAKEN_SPELL_NONE / MAGIC_DMG_CLASS_POS). Carried as the aura caster's cast at the holder
# (npcPlayerProcSelfCastSpellId): the aura's explicit target (25, the character the SmartAI row names) and the DoT's caster target read as the unit target (6).
PLAIN_ROW_EDITS[70423] = lambda row: [(86, 0, 6)] if (row[71], row[72], row[73], row[95], row[86], row[89], row[116]) == \
    (EFFECT_APPLY_AURA, 0, 0, 42, 25, 0, 70426) else None
PLAIN_ROW_EDITS[70426] = lambda row: [(86, 0, 6)] if (row[71], row[72], row[73], row[95], row[86], row[89]) == \
    (EFFECT_APPLY_AURA, 0, 0, 3, 1, 0) else None

# P14 F5 (round 5) karazhan.cpp spell_karazhan_temptation (Temptation 29494, the Concubine 16461's cast at a random enemy): OnEffectProc of the
# PROC_TRIGGER_SPELL - PreventDefaultAction, the holder casts the effect's trigger spell (29495) at eventInfo.GetActionTarget(), triggered. The aura's
# ProcFlags (0x51154, no spell_proc row) are all DONE flags, so the holder is always the actor, and AuraEffect::HandleProcTriggerSpellAuraProc
# (triggerTarget = triggerCaster == GetActor() ? GetActionTarget() : GetActor()) casts the same spell at the same unit: the script changes nothing.
INERT_SCRIPTS['spell_karazhan_temptation'] = lambda row: (row[71], row[72], row[73], row[95], row[86], row[89]) == (EFFECT_APPLY_AURA, 0, 0, AURA_PROC_TRIGGER_SPELL, 6, 0) and \
    row[34] and not row[34] & ~0x51154

# P14 F5 (round 5) spell_quest.cpp spell_q11010_q11102_q11023_aggro_burst (Knockdown Fel Cannon: The Aggro Burst 40119, the dummy 23077's cast at the
# Legion Flak Cannon 23076): OnEffectPeriodic of EFFECT_0's PERIODIC_DUMMY (500 ms) - the holder casts Choose Loc 40056 at itself, not triggered.
# Written as a PERIODIC_TRIGGER_SPELL of 40056 (the holder's own cast at itself, npcPeriodicTriggerSelfHit's path).
ROW_SCRIPTS['spell_q11010_q11102_q11023_aggro_burst'] = lambda row: [(95, 0, AURA_PERIODIC_TRIGGER_SPELL), (116, 0, 40056)] \
    if row[0] == 40119 and (row[71], row[95], row[72], row[73], row[116]) == (EFFECT_APPLY_AURA, AURA_PERIODIC_DUMMY, 0, 0, 0) and row[98] else None
# spell_q11010_q11102_q11023_choose_loc (Choose Loc 40056, EFFECT_0's DUMMY at the caster): OnEffectHit - every character within 65 yd of the caster
# that flies (Unit::HasFlyAura or HasIncreaseMountedFlightSpeedAura) gets a Legion Flak Cannon bunny 23082 summoned at its spot
# (SummonCreature: TEMPSUMMON_MANUAL_DESPAWN) - LocalGameplay::Impl::chooseLocSummon (kLocalChooseLoc, npcSpellEffects).
RUNTIME_SCRIPTS['spell_q11010_q11102_q11023_choose_loc'] = None

# P14 F5 (round 5) spell_q13413_wyrmrest_skytalon_ride_periodic (Wyrmrest Skytalon Ride Periodic 61244): spell -> (the Skytalon entry 61245 boards, yards)
# - the generator's row rewrite of the gossip INVOKER_CAST (generate_npc_spell_profiles, AC_PLAYER_RIDE). 61245's CONTROL_VEHICLE has the entry condition 32535.
PLAYER_PERIODIC_RIDES = {61244: (32535, 20)}

# P14 F5 (round 5) instance_black_temple.cpp spell_black_temple_spell_absorption_aura (Spell Absorption 41034, the Shadowmoon Reaver 22879's cast at itself):
#   EFFECT_2 SCHOOL_ABSORB (misc 126: every magic school) - DoEffectCalcAmount makes the amount -1 and OnEffectAbsorb absorbs the whole hit: an absorb that
#     never runs out (Unit::CalcAbsorbResist: a negative amount is not spent) - written as a BasePoints of 999999 (the runtime amount cap 1000000: GERATEN, a fight that absorbs a million magic damage is not reached).
#   EFFECT_0 PROC_TRIGGER_SPELL of Chaotic Charge 41033 (spell_proc: SchoolMask 126, HitMask PROC_HIT_ABSORB; a DUMMY at the caster, no handler anywhere
#     but the tick below, which counts its auras): one charge per absorbed magic hit - dropped here, the runtime's buff counts the absorbed hits itself
#     (kLocalNpcAbsorbCharges, npcAbsorbDamage).
#   EFFECT_1 PERIODIC_TRIGGER_SPELL_WITH_VALUE (15 s) of Spell Absorption Explosion 41039: OnEffectPeriodic (PreventDefaultAction) - with charges the holder casts 41039
#     at itself with BasePoints0 = the effect's amount x the charges (CastCustomSpell) and loses the charges; without any nothing. Written as the
#     WITH_VALUE trigger the creature tick runs (value 2312-2686 per charge: the amount rolled at the application); the tick scales it by the counted
#     charges and casts nothing without one (kLocalNpcAbsorbCharges, the aura loop of npcTickBuffs).
# GERATEN: a hit absorbed by a periodic tick of a magic school also counts (AzerothCore's proc is the spell's own ProcFlags 0x22000: direct hits only).
ABSORB_CHARGES = {41034}  # the decoder's kLocalNpcAbsorbCharges
ROW_SCRIPTS['spell_black_temple_spell_absorption_aura'] = lambda row: [(71, 0, 0), (95, 0, 0), (116, 0, 0), (76, 0, 0), (82, 0, 999999)] \
    if row[0] == 41034 and (row[71], row[95], row[116], row[72], row[95 + 1], row[116 + 1], row[73], row[95 + 2]) == (EFFECT_APPLY_AURA, AURA_PROC_TRIGGER_SPELL, 41033, EFFECT_APPLY_AURA, 227, 41039, EFFECT_APPLY_AURA, 69) else None

# P14 F5 r6 Nether Charge 34303: the implicit-target condition of both effects (13,3: CONDITION_OBJECT_ENTRY_GUID mask 0x90 negated, "cannot
# target players") filters nothing the creature ally area (generator NON_PLAYER_ENTRY_AURA_AREAS) selects - it never holds a player.
CONDITION_MASKS[34303] = 3
