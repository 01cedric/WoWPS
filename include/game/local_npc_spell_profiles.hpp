#pragma once
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <cmath>
#include <utility>
#include <tuple>
#include <climits>
#include <cstring>
#include <unordered_map>
#include <vector>
#include "game/local_creature_levels.hpp"

namespace wowee::game {
// Whole-owner SmartAI scripts generated from the pinned source by
// tools/local_realm/generate_npc_spell_profiles.py: one row per smart_scripts
// row the runtime reproduces (the creature-talk companion keeps its own rows).
// A script owner is a creature entry or, for a spawn whose guid script replaces
// the entry script, the negated spawn guid. Timed action lists (source_type 9)
// are a second table keyed by list id.
inline constexpr uint32_t kLocalSmartCastInterruptPrevious=1, kLocalSmartCastTriggered=2, kLocalSmartCastAuraNotPresent=32,
    kLocalSmartCastCombatMove=64, kLocalSmartCastMainSpell=0x400,
    // 2.41: SMARTCAST_THREATLIST_NOT_SINGLE, SMARTCAST_TARGET_POWER_MANA.
    kLocalSmartCastThreatListNotSingle=0x80, kLocalSmartCastTargetPowerMana=0x100;
inline constexpr uint32_t kLocalSmartFlagNotRepeatable=1, kLocalSmartFlagDontReset=0x100;
inline constexpr uint32_t kLocalSmartFlagDungeonOnly=0x10000; // P14 f7 a mixed-map owner's normal-mode row: loads only in a dungeon map (generator DUNGEON_ONLY_ROWS)
// SMART_EVENT ids.
inline constexpr uint32_t kLocalSmartEventUpdateIc=0, kLocalSmartEventUpdateOoc=1, kLocalSmartEventHealthPct=2, kLocalSmartEventManaPct=3,
    kLocalSmartEventAggro=4, kLocalSmartEventKill=5, kLocalSmartEventDeath=6, kLocalSmartEventEvade=7, kLocalSmartEventSpellHit=8,
    kLocalSmartEventRange=9, kLocalSmartEventOocLos=10, kLocalSmartEventRespawn=11, kLocalSmartEventTargetHealthPct=12,
    kLocalSmartEventVictimCasting=13, kLocalSmartEventFriendlyHealth=14, kLocalSmartEventFriendlyMissingBuff=16,
    kLocalSmartEventTargetManaPct=18, kLocalSmartEventAcceptedQuest=19, kLocalSmartEventRewardQuest=20, kLocalSmartEventReachedHome=21,
    kLocalSmartEventHasAura=23, kLocalSmartEventTargetBuffed=24, kLocalSmartEventReset=25, kLocalSmartEventIcLos=26,
    kLocalSmartEventSpellHitTarget=31, kLocalSmartEventDamaged=32, kLocalSmartEventDamagedTarget=33, kLocalSmartEventCorpseRemoved=36,
    kLocalSmartEventAiInit=37, kLocalSmartEventDataSet=38, kLocalSmartEventReceiveHeal=53, kLocalSmartEventTimedEventTriggered=59,
    kLocalSmartEventUpdate=60, kLocalSmartEventLink=61, kLocalSmartEventJustCreated=63, kLocalSmartEventEventPhaseChange=66,
    kLocalSmartEventIsBehindTarget=67, kLocalSmartEventFriendlyHealthPct=74, kLocalSmartEventCounterSet=77,
    kLocalSmartEventNearPlayers=101, kLocalSmartEventNearPlayersNegation=102, kLocalSmartEventNearUnit=103, kLocalSmartEventNearUnitNegation=104, kLocalSmartEventAreaCasting=105, kLocalSmartEventAreaRange=106,
    // 2.38: summons, escort paths, point movement, the text timer, follow.
    kLocalSmartEventSummonedUnit=17, kLocalSmartEventMovementInform=34, kLocalSmartEventSummonDespawned=35, kLocalSmartEventEscortStart=39,
    kLocalSmartEventEscortReached=40, kLocalSmartEventTextOver=52, kLocalSmartEventJustSummoned=54, kLocalSmartEventEscortPaused=55,
    kLocalSmartEventEscortResumed=56, kLocalSmartEventEscortStopped=57, kLocalSmartEventEscortEnded=58, kLocalSmartEventFollowCompleted=65,
    kLocalSmartEventSummonedUnitDies=82, kLocalSmartEventSummonedUnitEvade=107,
    // 2.39: waypoint_data patrols, DO_ACTION, emotes, vehicle passengers, game events, distances.
    kLocalSmartEventWaypointReached=108, kLocalSmartEventWaypointEnded=109, kLocalSmartEventActionDone=72, kLocalSmartEventReceiveEmote=22,
    kLocalSmartEventPassengerBoarded=27, kLocalSmartEventPassengerRemoved=28, kLocalSmartEventGameEventStart=68, kLocalSmartEventGameEventEnd=69,
    kLocalSmartEventDistanceCreature=75, kLocalSmartEventFriendlyIsCc=15, kLocalSmartEventDistanceGameObject=76 /* P15 */,
    kLocalSmartEventCharmed=29; // 4.1668 SMART_EVENT_CHARMED: SmartAI::OnCharmed, a character taking a vehicle's controlling seat (CHARM_TYPE_VEHICLE)
// SMARTAI_TARGETS ids.
inline constexpr uint32_t kLocalSmartTargetNone=0, kLocalSmartTargetSelf=1, kLocalSmartTargetVictim=2, kLocalSmartTargetHostileSecond=3,
    kLocalSmartTargetHostileLast=4, kLocalSmartTargetHostileRandom=5, kLocalSmartTargetHostileRandomNotTop=6, kLocalSmartTargetInvoker=7,
    kLocalSmartTargetCreatureRange=9, kLocalSmartTargetCreatureGuid=10, kLocalSmartTargetCreatureDistance=11, kLocalSmartTargetStored=12,
    kLocalSmartTargetInvokerParty=16, kLocalSmartTargetPlayerRange=17, kLocalSmartTargetPlayerDistance=18, kLocalSmartTargetClosestCreature=19,
    kLocalSmartTargetClosestPlayer=21,kLocalSmartTargetInvokerVehicle=22, kLocalSmartTargetThreatList=24, kLocalSmartTargetClosestEnemy=25, kLocalSmartTargetClosestFriendly=26,
    kLocalSmartTargetLootRecipients=27, kLocalSmartTargetFarthest=28, kLocalSmartTargetVehiclePassenger=29 /* 4.1436 */, kLocalSmartTargetPlayerWithAura=201,
    kLocalSmartTargetPosition=8, kLocalSmartTargetOwnerOrSummoner=23, kLocalSmartTargetRandomPoint=202, kLocalSmartTargetSummonedCreatures=204,
    // 2.47
    kLocalSmartTargetClosestGameObject=20,
    // 2.97: an object by spawn guid (and entry), objects of an entry within a distance.
    kLocalSmartTargetGameObjectGuid=14, kLocalSmartTargetGameObjectDistance=15,
    // 3.16: the creature the instance script's object data stores under an index.
    kLocalSmartTargetInstanceStorage=205;
// SMART_ACTION ids.
inline constexpr uint32_t kLocalSmartActionTalk=1, kLocalSmartActionSetFaction=2, kLocalSmartActionSound=4, kLocalSmartActionPlayEmote=5,
    kLocalSmartActionSetReactState=8, kLocalSmartActionRandomEmote=10, kLocalSmartActionCast=11, kLocalSmartActionThreatSinglePct=13,
    kLocalSmartActionThreatAllPct=14, kLocalSmartActionSetEmoteState=17, kLocalSmartActionSetUnitFlag=18, kLocalSmartActionRemoveUnitFlag=19,
    kLocalSmartActionAutoAttack=20, kLocalSmartActionCombatMove=21, kLocalSmartActionSetPhase=22, kLocalSmartActionIncPhase=23,
    kLocalSmartActionEvade=24, kLocalSmartActionFlee=25, kLocalSmartActionFleeTimed=122 /* 4.1245 */, kLocalSmartActionCombatStop=27, kLocalSmartActionRemoveAuras=28,
    kLocalSmartActionRandomPhase=30, kLocalSmartActionRandomPhaseRange=31, kLocalSmartActionCallKilledMonster=33, kLocalSmartActionDie=37,
    kLocalSmartActionCallForHelp=39, kLocalSmartActionSetSheath=40, kLocalSmartActionForceDespawn=41, kLocalSmartActionSetInvincibilityHp=42,
    kLocalSmartActionSetData=45, kLocalSmartActionIncData=242, kLocalSmartActionSetActive=48, kLocalSmartActionAttackStart=49, kLocalSmartActionKillUnit=51,
    kLocalSmartActionSetRun=59, kLocalSmartActionSetIngamePhaseMask=44, kLocalSmartActionActivateTaxi=52, kLocalSmartActionRemoveAllGameobjects=126, kLocalSmartActionSetOrientationTarget=231, kLocalSmartActionSetCounter=63, kLocalSmartActionStoreTargetList=64, kLocalSmartActionSetOrientation=66,
    kLocalSmartActionCreateTimedEvent=67, kLocalSmartActionTriggerTimedEvent=73, kLocalSmartActionRemoveTimedEvent=74, kLocalSmartActionAddAura=75,
    kLocalSmartActionCallScriptReset=78, kLocalSmartActionSetRangedMovement=79, kLocalSmartActionTimedList=80, kLocalSmartActionSelfCast=85,
    kLocalSmartActionSetUnitBytes1=90, kLocalSmartActionRemoveUnitBytes1=91, kLocalSmartActionInterrupt=92, kLocalSmartActionSetDynamicFlag=94,
    kLocalSmartActionAddDynamicFlag=95, kLocalSmartActionRemoveDynamicFlag=96, kLocalSmartActionSetHealthRegen=102, kLocalSmartActionSetPower=108,
    kLocalSmartActionAddPower=109, kLocalSmartActionRemovePower=110, kLocalSmartActionRandomSound=115, kLocalSmartActionSetCorpseDelay=116,
    kLocalSmartActionDisableEvade=117, kLocalSmartActionGoSetGoState=118,
    // instance objects: GameObject::UseDoorOrButton, GAMEOBJECT_FLAGS, the loot state.
    kLocalSmartActionActivateGameObject=9, kLocalSmartActionResetGameObject=32, kLocalSmartActionSetGoFlag=104, kLocalSmartActionAddGoFlag=105, kLocalSmartActionRemoveGoFlag=106,
    kLocalSmartActionSetGoLootState=99, kLocalSmartActionRemoveAurasByType=120, kLocalSmartActionSetSightDist=121, kLocalSmartActionAddThreat=123,
    kLocalSmartActionTriggerRandomTimedEvent=125, kLocalSmartActionSetHealthPct=142, kLocalSmartActionSpawnSpawnGroup=131, kLocalSmartActionDespawnSpawnGroup=132 /* 4.1677 */, kLocalSmartActionSetCombatDistance=205,
    kLocalSmartActionAddImmunity=208, kLocalSmartActionRemoveImmunity=209, kLocalSmartActionSetEventFlagReset=211, kLocalSmartActionAttackStop=224,
    kLocalSmartActionSetScale=227, kLocalSmartActionPlaySpellVisual=229, kLocalSmartActionFollowGroup=230 /* P14 */, kLocalSmartActionPlayMovie=68 /* P20 LAN272 */,
    // 2.62
    kLocalSmartActionCallAreaExploredOrEventHappens=15, kLocalSmartActionCallGroupEventHappens=26,
    // 2.63
    kLocalSmartActionUpdateTemplate=36,
    // 2.38
    kLocalSmartActionSummonCreature=12, kLocalSmartActionFollow=29, kLocalSmartActionSetInCombatWithZone=38, kLocalSmartActionMount=43,kLocalSmartActionDismount=206,
    kLocalSmartActionMoveForward=46, kLocalSmartActionSetVisibility=47, kLocalSmartActionEscortStart=53, kLocalSmartActionEscortPause=54,
    kLocalSmartActionEscortStop=55, kLocalSmartActionSetFly=60, kLocalSmartActionSetSwim=61, kLocalSmartActionEscortResume=65,
    kLocalSmartActionMoveToPos=69, kLocalSmartActionEquip=71, kLocalSmartActionSimpleTalk=84, kLocalSmartActionTeleport=62, kLocalSmartActionGameEventStop=111, kLocalSmartActionGameEventStart=112, kLocalSmartActionWorldScript=237 /* F8 */, kLocalSmartActionRiseUp=114, kLocalSmartActionFall=210, kLocalSmartActionRespawnTarget=70, kLocalSmartActionLoadEquipment=124, kLocalSmartActionNoEnvironmentUpdate=213, kLocalSmartActionZoneUnderAttack=214 /* 4.1380 */, kLocalSmartActionCallRandomTimedList=87, kLocalSmartActionCallRandomRangeTimedList=88,
    kLocalSmartActionRandomMove=89, kLocalSmartActionJumpToPos=97, kLocalSmartActionSetHomePos=101, kLocalSmartActionSetRoot=103,
    kLocalSmartActionSetMovementFlags=204, kLocalSmartActionExitVehicle=203, kLocalSmartActionSetHover=207, kLocalSmartActionRideVehicle=900 /* 4.1336 synthetic: a ride-vehicle cast */,
    kLocalSmartActionPlayerRide=901 /* 4.1364 synthetic: the invoker's ride-vehicle cast at the creature */,
    kLocalSmartActionGoSpellHit=902 /* 4.1803 synthetic: a cast whose cast link activates and hits the nearest object of entries */,
    kLocalSmartActionPlayerScriptCast=903 /* P15 synthetic: characters' cross cast of a runtime-carried spell at the creature */,
    // 2.39
    kLocalSmartActionWaypointStart=232, kLocalSmartActionWaypointDataRandom=233, kLocalSmartActionMovementStop=234,
    kLocalSmartActionMovementPause=235, kLocalSmartActionMovementResume=236, kLocalSmartActionDoAction=223, kLocalSmartActionSetGuid=225 /* 4.1687 */, kLocalSmartActionSetInstData=34,
    kLocalSmartActionSetInstData64=35, kLocalSmartActionSetNpcFlag=81, kLocalSmartActionAddNpcFlag=82, kLocalSmartActionRemoveNpcFlag=83,
    kLocalSmartActionCrossCast=86, kLocalSmartActionSendTargetToTarget=100, kLocalSmartActionSetMovementSpeed=136, kLocalSmartActionStopMotion=212,
    kLocalSmartActionMoveToPosTarget=201, kLocalSmartActionStartClosestWaypoint=113 /* P14 */;
// 2.40: the gossip family, the quest actions and the emote event.
inline constexpr uint32_t kLocalSmartEventGossipSelect=62,kLocalSmartEventGossipHello=64;
inline constexpr uint32_t kLocalSmartEventOnSpellClick=73; // 4.1311 SmartAI::OnSpellClick
inline constexpr uint32_t kLocalSmartEventIsInMeleeRange=110; // 4.1312
inline constexpr uint32_t kLocalSmartActionCloseGossip=72,kLocalSmartActionSendGossipMenu=98,kLocalSmartActionSetGossipMenu=240,
    kLocalSmartActionFailQuest=6,kLocalSmartActionOfferQuest=7,kLocalSmartActionAddItem=56,kLocalSmartActionRemoveItem=57;
// 2.41: the invoker's cast, the summoned game objects.
inline constexpr uint32_t kLocalSmartActionInvokerCast=134,kLocalSmartActionSummonGo=50,kLocalSmartActionSummonCreatureGroup=107;
inline constexpr uint32_t kLocalSmartActionSummonGameObjectGroup=241; // 4.1281
inline constexpr uint32_t kLocalCreatureGoGroupBit=0x80000000u; // P14 a creature summoner's kLocalGoSummonGroups key (entry | bit)
// the casts kLocalSmartActionGoSpellHit carries (generate_npc_spell_profiles.py go_creature_spell_hits): the linked
// spell, the phase bits a target object must not have (the negated CONDITION_PHASEMASK), the ACTIVATE_OBJECT action, the
// search's yards and the object entries; sentinel spell 0xffffffff.
struct LocalGoCreatureSpellHit{uint32_t spell,notPhaseMask,activation,yards;uint32_t entries[8];};
inline constexpr LocalGoCreatureSpellHit kLocalGoCreatureSpellHits[]={
#include "game/local_go_creature_spell_hits_generated.inc"
};
// 2.42: the display morph, the totem's health override (SUMMON_TYPE_TOTEM).
inline constexpr uint32_t kLocalSmartActionMorph=3;
// TempSummonType (Object.h): the eight the generator admits.
inline constexpr uint8_t kLocalSummonTimedOrDead=1, kLocalSummonTimedOrCorpse=2, kLocalSummonTimed=3, kLocalSummonTimedOutOfCombat=4,
    kLocalSummonCorpse=5, kLocalSummonCorpseTimed=6, kLocalSummonDead=7, kLocalSummonManual=8;
// SummonProperties.dbc: SUMMON_CATEGORY_PET (Control 2) and SUMMON_TYPE_PET (Title 1) - a controllable guardian
// (Guardian::Guardian), the summoner's pet slot (TARGET_UNIT_PET).
inline constexpr uint8_t kLocalSummonCategoryPet=2, kLocalSummonTypePet=1;
// the entry-hit table's mode 4: TARGET_UNIT_PET, the caster's guardian pet (no entry list, no range).
inline constexpr uint32_t kLocalEntryHitModePet=4;
// mode 5: a cone enemy target limited to the entries (TARGET_UNIT_CONE_ENEMY_24 / _54 / _104 with implicit-target
// conditions); the cone's degrees in the mode's bits 8 and up.
inline constexpr uint32_t kLocalEntryHitModeCone=5;
// P14 modes 6 / 7: an ally / enemy area around the caster limited to the entries (TARGET_UNIT_SRC_AREA_ALLY, SRC_AREA_ENEMY,
// DEST_CASTER + DEST_AREA_ENEMY with implicit-target conditions): the named creatures within the radius (exact 3D distance) that
// pass the area's selection check (an ally of the caster / one it may fight).
inline constexpr uint32_t kLocalEntryHitModeAllyArea=6,kLocalEntryHitModeEnemyArea=7;
// P14 mode 8: the unconditioned "any unit" area (TARGET_UNIT_SRC_AREA_ENTRY around the caster or its spot, no implicit-target
// condition): every creature within the radius (2D, TARGET_CHECK_ENTRY's range; no faction check), the caster too unless bit 8
// (SPELL_ATTR1_EXCLUDE_CASTER), bit 9 the listed entries left out (negated CONDITION_OBJECT_ENTRY_GUID rows), bit 10 around the
// spell's TARGET_DEST_DB row instead of the caster; the characters through
// the enemy area's path (npcAreaAnyUnit).
inline constexpr uint32_t kLocalEntryHitModeAnyUnit=8;
// 2.38: destination codes of the destination-only creature effects (a summon,
// a persistent area aura): Spell::SelectImplicitCasterDestTargets /
// TargetDestTargets / DestDestTargets. The caster itself, the summon spot
// (PET_FOLLOW_DIST in front-left), a direction from the caster at the effect
// radius, a random point within / at the radius, the explicit target's position.
inline constexpr uint8_t kLocalNpcDestCaster=1, kLocalNpcDestSummon=2, kLocalNpcDestFront=3, kLocalNpcDestBack=4, kLocalNpcDestRight=5,
    kLocalNpcDestLeft=6, kLocalNpcDestFrontRight=7, kLocalNpcDestBackRight=8, kLocalNpcDestBackLeft=9, kLocalNpcDestFrontLeft=10,
    kLocalNpcDestRandom=11, kLocalNpcDestRadius=12, kLocalNpcDestTarget=13,
    // 2.67: TARGET_DEST_DB and the explicit target's front / back / right /
    // left / random point / radius.
    kLocalNpcDestDb=14, kLocalNpcDestTargetFront=15, kLocalNpcDestTargetBack=16, kLocalNpcDestTargetRight=17,
    kLocalNpcDestTargetLeft=18, kLocalNpcDestTargetRandom=19, kLocalNpcDestTargetRadius=20,
    // 2.67: TARGET_DEST_DEST_FRONT .. _RADIUS (78-87) from the caster.
    kLocalNpcDestDestFirst=21, kLocalNpcDestDestLast=30,
    // 3.29: TARGET_DEST_NEARBY_ENTRY with its SPELL_IMPLICIT_TARGET rows (the
    // nearest creature they name, localNpcEntryHitDummies' mode 2) and
    // spell_gen_random_target32's GetNearPosition (the effect radius at a
    // random angle from the caster, MovePosition: no object size).
    kLocalNpcDestNearbyEntry=31, kLocalNpcDestNear=32,
    // P14 TARGET_DEST_NEARBY_ENTRY + DEST_DEST_RANDOM whose implicit-target conditions select players alone: the nearest
    // enemy player's spot (none: the caster's, Spell::CheckDst) moved by a random share of the radius at a random angle.
    kLocalNpcDestNearestPlayerRandom=33,
    // the explicit target's diagonals (TARGET_DEST_TARGET_FRONT_RIGHT .. _FRONT_LEFT, 68-71).
    kLocalNpcDestTargetFrontRight=34, kLocalNpcDestTargetBackRight=35, kLocalNpcDestTargetBackLeft=36, kLocalNpcDestTargetFrontLeft=37;
inline constexpr bool localNpcDestTargetRelative(uint8_t dest){
    return (dest>=kLocalNpcDestTargetFront&&dest<=kLocalNpcDestTargetRadius)||(dest>=kLocalNpcDestTargetFrontRight&&dest<=kLocalNpcDestTargetFrontLeft);}
/// P14 a further SUMMON effect's destination (the generator's PLAIN_SUMMON_DESTS): the caster, its summon spot, a direction from it,
/// a random point within / at the radius, or the explicit target's position (npcDestPosition reads each).
inline constexpr bool localNpcDestPlainSummon(uint8_t dest){return dest>=kLocalNpcDestCaster&&dest<=kLocalNpcDestTarget;}
/// Spell::EffectSummonType's SummonProperties ids whose BasePoints give the number of summons (numSummons).
inline constexpr bool localSummonCountProperties(uint32_t id){
    switch(id){case 64:case 61:case 1101:case 66:case 648:case 2301:case 1061:case 1261:case 629:case 181:case 715:case 1562:case 833:case 1161:case 713:return true;
        default:return false;}}
/// 4.1965 SpellImplicitTargetInfo::CalcDirectionAngle of a target-relative destination (random ones: 0, the caller rolls).
inline constexpr float localNpcDestTargetAngle(uint8_t dest){
    constexpr float pi=3.14159265f;
    switch(dest){case kLocalNpcDestTargetBack:return pi;case kLocalNpcDestTargetRight:return -pi/2;case kLocalNpcDestTargetLeft:return pi/2;
        case kLocalNpcDestTargetFrontRight:return -pi/4;case kLocalNpcDestTargetBackRight:return -3*pi/4;case kLocalNpcDestTargetBackLeft:return 3*pi/4;
        case kLocalNpcDestTargetFrontLeft:return pi/4;default:return 0.f;}}
// 2.90: the caster's own movement effect of a creature spell
// (LocalSpellDefinition::npcMovement).
inline constexpr uint8_t kLocalNpcMoveJump=1, kLocalNpcMoveJumpDest=2, kLocalNpcMoveLeap=3, kLocalNpcMoveTeleport=4;
// MovementGeneratorType ids MOVEMENTINFORM carries (MotionMaster.h).
inline constexpr uint32_t kLocalMotionWaypoint=2, kLocalMotionPoint=8, kLocalMotionFollow=14, kLocalMotionEffect=16, kLocalMotionEscort=17;
// SmartAI's escort target list id and its point movement id.
inline constexpr uint32_t kLocalSmartEscortTargets=0xFFFFFFu, kLocalSmartRandomPoint=0xFFFFFEu;
// UNIT_FIELD_FLAGS bits the runtime honours (SET/REMOVE_UNIT_FLAG).
inline constexpr uint32_t kLocalFixateSpell=12021, kLocalUldamanStonedSpell=10255; // 4.1113
inline constexpr uint32_t kLocalSoulDeflectionSpell=51009, kLocalSoulDeflectionDamageSpell=51011; // 4.1717 spell_soul_deflection
/// 4.1578 spell_midnight_fixate (boss_midnight.cpp): the caster's FixateTarget(aura target) while EFFECT_0's DUMMY lasts and
/// ClearFixate at its removal - the same hooks as spell_scholomance_fixate_aura, on Fixate 34719 (the same columns as 12021).
inline constexpr uint32_t kLocalMidnightFixateSpell=34719;
inline constexpr uint32_t kLocalHealTakenRemovalTrigger=30023; // 4.1435 the proc placeholder whose REMOVE_AURA ends Rotting Flesh
/// 4.1435 the creature spell mechanisms' script ports (tools/local_realm/npc_spell_scripts.py MECHANISM_SCRIPTS, the same
/// table): kind 1 a cast at the holder at the aura's removal (flags: 1 unless the holder has it, 2 at the expiry alone),
/// kind 2 a cast at the holder at the aura's StackAmount, kind 3 a buff's melee cleave with that extra attack; 4.1461 kind 4
/// the aura caster's own cast once the absorb aura has absorbed its EFFECT_0 BasePoints + 1; 4.1454 kind 5
/// a buff whose holder's damage of the DONE proc flags in `flags` heals it for half (the cast's BP0); 4.1470 kind 6 the aura
/// caster's cast at the holder by the stack count; 4.1482 kind 20 the aura caster's cast at a holder whose mana is below
/// EFFECT_0's BasePoints + 1 at a tick, the aura ending (flags 1: the area keeps the units whose power is mana).
struct LocalNpcMechanismScript { uint32_t spell, cast; uint8_t kind, flags; };
inline constexpr LocalNpcMechanismScript kLocalNpcMechanismScripts[] = {
    {25371u,25383u,22,2},  // P14 F5r5 spell_consume_aq20: Consume Spit Out at the expiry, Consume Leech Heal 25378 by the caster at the holder's death
    {25281u,25285u,21,15},  // P14 F5r5 spell_gen_turkey_marker: Turkey Vengeance 25285 once at 15 stacks (flags = the threshold), the marker stays
    {18765u,26654u,3,0},  // spell_warr_sweeping_strikes: Sweeping Strikes Extra Attack
    {33735u,22482u,3,0},  // spell_rog_blade_flurry: Blade Flurry Extra Attack
    {35201u,35202u,1,2},  // spell_gen_paralytic_poison: Paralysis at the expiry
    {26180u,26233u,1,4},  // 4.1526 spell_huhuran_wyvern_sting: Wyvern Sting 26233 at the holder after a dispel
    {35244u,35247u,2,0},  // spell_gen_choking_vines: Choking Wound at five stacks
    {35429u,26654u,3,0},  // spell_warr_sweeping_strikes
    {41186u,24336u,1,0},  // spell_black_temple_wyvern_sting_aura: the caster's Wyvern Sting
    {42783u,42787u,1,2},  // 4.1524 spell_astromancer_wrath_of_the_astromancer: Wrath of the Astromancer at the expiry
    {51211u,22482u,3,0},  // spell_rog_blade_flurry
    {50380u,50396u,2,0},  // 4.1450 spell_bloodspore_haze: Psychosis at five stacks
    {52723u,52724u,5,0x14},  // spell_gen_vampiric_touch: half of the melee damage done as Vampiric Touch 52724
    {28832u,28836u,6,0},  // 4.1470 spell_four_horsemen_mark_aura: Mark of Korth'azz, the stack's Mark of the Horsemen damage
    {28833u,28836u,6,0},  // 4.1470 spell_four_horsemen_mark_aura: Mark of Blaumeux
    {28834u,28836u,6,0},  // 4.1470 spell_four_horsemen_mark_aura: Mark of Rivendare
    {28835u,28836u,6,0},  // 4.1470 spell_four_horsemen_mark_aura: Mark of Zeliek
    {52086u,52087u,1,1},  // spell_azjol_nerub_web_wrap_aura: Web Wrap unless held
    {69069u,69642u,4,0},  // 4.1461 spell_shield_of_bones_aura: Shield of Bones once the absorbed damage reaches BasePoints + 1
    {52708u,52711u,7,0},  // 4.1479 spell_boss_salramm_steal_flesh_aura: Steal Flesh 52711 at the holder, 52712 at the caster
    {31447u,31463u,20,1}, // 4.1482 spell_mark_of_kazrogal: mana users alone; Mark of Kaz'rogal at the holder once its mana is below 600
    {25185u,25187u,1,2},  // 4.1578 spell_itch_aq20: Hive'Zara Catalyst at the holder at the expiry
    {26077u,26078u,1,2},  // 4.1578 spell_itch_aq40: Vekniss Catalyst at the holder at the expiry
    {60501u,52724u,5,0x14},  // 4.1578 spell_gen_vampiric_touch: half of the melee damage done as Vampiric Touch 52724
    {40846u,40898u,1,2},  // 4.1583 spell_npc22275_crystal_prison_aura: Crystal Shatter around the holder at the first tick (the expiry)
    {55093u,55126u,2,0},  // 4.1583 spell_sladran_grip_of_sladran_aura: Snake Wrap at five stacks
    {33493u,33494u,1,8},  // 4.1588 spell_mark_of_malice: Mark of Malice 33494 at the holder when its five charges are spent
    {53094u,53095u,2,0},  // P14 spell_infected_worgen_bite_aura: Worgen's Call at the holder at three stacks
    {69603u,69604u,1,2},  // P14 spell_pos_blight_aura: Blight 69604 around the holder at the last tick (the expiry)
    {69604u,69604u,1,2},  // P14 spell_pos_blight_aura: and 69604's own holders again
    {39032u,39042u,1,2}, // P14 F6 spell_serpentshrine_cavern_infection: Rampant Infection around the holder at the expiry
    {39042u,39042u,1,2}, // P14 F6 and Rampant Infection's own holder again
    {39044u,39045u,1,32}, // P14 F6 spell_serpentshrine_cavern_serpentshrine_parasite: the holder's Summon Serpentshrine Parasite at any removal (flags 32)
    {33401u,32830u,1,2}, // P14 F6 spell_auchenai_possess: the channel's expiry casts the Possess charm 32830 at the holder
    {41171u,41174u,1,16}, // P14 F6 spell_black_temple_skeleton_shot_aura: Summon Skeleton at the holder's corpse at its death (flags 16)
    {12479u,12480u,1,0},  // P14 F5 spell_temple_of_atal_hakkar_hex_of_jammal_an_aura: Hex of Jammal'an 12480 (with the charm on its row) at the holder at the removal
};
/// P14 F6 the proc auras whose whole work is an inert script (npc_spell_scripts.py INERT_PROC_SPELLS, the same ids): Lil' Phylactery 69732
/// (spell_item_lil_phylactery casts an unheard DUMMY at the owner's critter) - no proc definition is read for them.
inline bool localNpcInertProcSpell(uint32_t spell){return spell==69732u||spell==43593u;} // P14 F6 r5 Cold Stare 43593 (RAID_PROC_FROM_CHARGE: the generator's INERT_PROC_SPELLS)
/// P14 F6 spell_utgarde_pinnacle_beast_mark (npc_spell_scripts.py BEAST_MARK_SPELLS, the same ids): Beast's Mark 48876 / 59237 - the holder's
/// PROC_FLAG_TAKEN_DAMAGE proc (every typed damage taken) whose attacker must be a beast (CREATURE_TYPE_BEAST) casts the trigger at itself.
inline bool localNpcBeastMark(uint32_t spell){return spell==48876u||spell==59237u;}
inline const LocalNpcMechanismScript* localNpcMechanismScript(uint32_t spell) {
    for(const auto& m:kLocalNpcMechanismScripts)if(m.spell==spell)return &m;
    return nullptr;
}
/// 4.1454 the area spells whose OnObjectAreaTargetSelect takes the caster's victim out before RandomResize
/// (tools/local_realm/npc_spell_scripts.py VICTIM_EXCLUDED, the same spells; the count rides MaxAffectedTargets):
/// spell_anetheron_sleep (Sleep 31298, three of the others).
inline constexpr uint32_t kLocalNpcVictimExcludedSpells[]={31298u,30843u}; // 4.1514 Enfeeble
/// 4.1526 the scripted areas that keep the nearest MaxAffectedTargets units instead of a random resize
/// (npc_spell_scripts.py NEAREST_TARGET_SPELLS: spell_huhuran_poison_bolt).
inline constexpr uint32_t kLocalNpcNearestTargetSpells[]={26052u,26180u};
/// P14 the scripted areas whose pick leaves out the units under the spell's own aura (npc_spell_scripts.py OWN_AURA_EXCLUDED, the
/// same spells): Axe Flurry 24019 (zulgurub.cpp:27 spell_axe_flurry: remove_if UnitAuraCheck(true, 24020), written with 24020's stun).
inline constexpr uint32_t kLocalNpcOwnAuraExcludedSpells[]={24019u};
/// P14 the area dummies whose cast sets the caster's aura to as many stacks as the area's allies, the caster included
/// (npc_spell_scripts.py ALLY_COUNT_STACKS, the same pairs): Swarm 56159 -> Swarm 56281 (boss_elder_nadox.cpp:304
/// spell_ahn_kahet_swarmer_aura).
/// P14 recast: the script removes and recasts the aura only when the count differs from its stacks (ALLY_COUNT_RECAST) - Rallying
/// Shout 75415 -> Rally 75416 (instance_ruby_sanctum.cpp:249 spell_ruby_sanctum_rallying_shout).
struct LocalNpcAllyCountStack {uint32_t spell,aura;bool recast;};
inline constexpr LocalNpcAllyCountStack kLocalNpcAllyCountStackSpells[]={{56159u,56281u,false},{75415u,75416u,true}};
/// P14 the area dummies whose hit creatures of one entry attack the caster's victim (npc_spell_scripts.py ALLY_ATTACK_VICTIM, the
/// same pairs): Agro Drones Effect 25153 -> the Vekniss Drone 15300 (temple_of_ahnqiraj.cpp:499 spell_aggro_drones).
struct LocalNpcAllyAttackVictim {uint32_t spell,entry;};
inline constexpr LocalNpcAllyAttackVictim kLocalNpcAllyAttackVictimSpells[]={{25153u,15300u}};
/// P14 the scripted spells whose hit resets the caster's threat (npc_spell_scripts.py THREAT_RESET_SPELLS, the same ids): Blink 29883
/// (instance_karazhan.cpp spell_karazhan_blink: ThreatMgr::ResetAllThreat).
inline constexpr uint32_t kLocalNpcThreatResetSpells[]={29883u};
/// F6 the scripted spells whose hit gives one random enemy character 1000000 threat unless the caster's victim holds 100000 already (npc_spell_scripts.py
/// THREAT_TOP_SPELLS, the same ids): Water Globule New Target 39848 (boss_morogrim_tidewalker.cpp spell_morogrim_tidewalker_water_globule_new_target).
inline constexpr uint32_t kLocalNpcThreatTopSpells[]={39848u};
/// 4.1670 a creature's school damage at TARGET_UNIT_CASTER with no enemy hit beside it (Spell::EffectSchoolDMG on the caster
/// itself, beside at most self auras): the creature takes its own hit (npcSelfDamage, the 4.1128 path) - reviewed spells
/// (generate_npc_spell_profiles.py SELF_DAMAGE_ALONE, the same ids): the Collapsing Voidwalker's Collapse 34233, the
/// Reanimated Abomination's Burst at the Seams 59580. Kept to these, as
/// a periodic trigger's school damage at the caster is the character's self harm (SelfHarm) instead.
/// P14 and Leviroth Self-Impale 49882: spell_gen_default_count_pct_from_max_hp - 93 % of its maximum health (npcPctMaxHealthDamage).
inline constexpr uint32_t kLocalNpcSelfDamageAloneSpells[]={34233u,52255u,59580u,49882u,36662u,51742u}; // P14 52255 (beside its holder periodic below)
inline bool localNpcSelfDamageAlone(uint32_t spell){return std::find(std::begin(kLocalNpcSelfDamageAloneSpells),std::end(kLocalNpcSelfDamageAloneSpells),spell)!=std::end(kLocalNpcSelfDamageAloneSpells);}
/// P14 reviewed lone stuns at TARGET_UNIT_CASTER cast only by the holder of a creature's PERIODIC_TRIGGER_SPELL (NeedsToBeTriggeredByCaster
/// false: the holder casts the tick at itself) - the character's own stun, the SelfHarm shape (generate_npc_spell_profiles.py
/// HOLDER_SELF_CONTROL_TICKS, the same ids): the Techbot's Lag 10855 -> 10856.
inline constexpr uint32_t kLocalNpcHolderSelfControlTicks[]={10856u};
inline bool localNpcHolderSelfControlTick(uint32_t spell){return std::find(std::begin(kLocalNpcHolderSelfControlTicks),std::end(kLocalNpcHolderSelfControlTicks),spell)!=std::end(kLocalNpcHolderSelfControlTicks);}
/// P14 the same reading for a lone SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN at TARGET_UNIT_CASTER (HOLDER_SELF_DEBUFF_TICKS, the same ids):
/// the Iron Rune-Smith's Smelt Rune 52699 -> 52698, +50 % nature damage taken on the character holding the aura.
inline constexpr uint32_t kLocalNpcHolderSelfDebuffTicks[]={52698u};
/// P14 reviewed PERSISTENT_AREA_AURAs of SPELL_AURA_DUMMY nothing reads (no script, no spell_scripts row, no HAS_AURA reader, no
/// HandleAuraDummy case): the dynamic object only shows itself - no ground (generate_npc_spell_profiles.py INERT_GROUND_DUMMIES,
/// the same ids): the Deathforge Mine Explosion 38108, Negatron's Earthquake 35565.
inline constexpr uint32_t kLocalNpcInertGroundDummies[]={38108u,35565u,59686u,54955u,34378u}; // P14 Ticking Time Bomb 59686: a PERIODIC_DUMMY ground (generic family: no tick)
/// P14 reviewed spells whose PERIODIC_TRIGGER_SPELL at the caster ticks one unheard DUMMY at the caster: no aura (generate_npc_spell_profiles.py
/// INERT_SELF_TICK_SPELLS, the same ids): the Sun Beam's Unstable Sun 62451 -> 62454.
/// P14 spell_voa_overcharge_aura (boss_emalon.cpp:213-238): Overcharge 64217's PERIODIC_DUMMY tick - at 10 stacks or more a creature
/// holder casts Overcharged Blast 64219 at itself, triggered, and dies (Unit::Kill(target, target)). The generator's OVERCHARGE_*.
struct LocalNpcStackBlast { uint32_t aura, blast; uint16_t stacks; };
inline constexpr LocalNpcStackBlast kLocalNpcStackBlasts[]={{64217u,64219u,10u}};
inline const LocalNpcStackBlast* localNpcStackBlast(uint32_t aura){for(const auto& s:kLocalNpcStackBlasts)if(s.aura==aura)return &s;return nullptr;}
inline constexpr uint32_t kLocalNpcInertSelfTickSpells[]={62451u,52791u}; // P14 Birthing Flame 52791: a zero self damage tick
inline bool localNpcInertSelfTick(uint32_t spell){return std::find(std::begin(kLocalNpcInertSelfTickSpells),std::end(kLocalNpcInertSelfTickSpells),spell)!=std::end(kLocalNpcInertSelfTickSpells);}
inline bool localNpcInertGroundDummy(uint32_t spell){return std::find(std::begin(kLocalNpcInertGroundDummies),std::end(kLocalNpcInertGroundDummies),spell)!=std::end(kLocalNpcInertGroundDummies);}
inline bool localNpcHolderSelfDebuffTick(uint32_t spell){return std::find(std::begin(kLocalNpcHolderSelfDebuffTicks),std::end(kLocalNpcHolderSelfDebuffTicks),spell)!=std::end(kLocalNpcHolderSelfDebuffTicks);}
/// P14 reviewed spells whose SCHOOL_DAMAGE at TARGET_UNIT_NEARBY_ENTRY has no implicit-target condition: Spell::
/// SelectImplicitNearbyTargets' nearest unit is the caster itself (Spell.cpp:1142-1172, 9161), so the creature takes its own
/// hit (npcSelfDamage); a KNOCK_BACK without an implicit target beside it knocks back the explicit target (SpellInfo.cpp:717)
/// - generate_npc_spell_profiles.py NEARBY_ENTRY_SELF_DAMAGE, the same ids: the Iron Sentinel's Throw Boulder 55811; alone (a self
/// cast, as kLocalNpcSelfDamageAloneSpells) the Frosthowl Screecher's Shadow Bolt 52257.
inline constexpr uint32_t kLocalNpcNearbyEntrySelfDamageSpells[]={55811u,52257u,55715u}; // P14 Torn Earth 55715: its knockback at 38 is the caster's own
/// P14 reviewed spells whose KNOCK_BACK at the conditionless TARGET_UNIT_NEARBY_ENTRY (no SPELL_ATTR1_EXCLUDE_CASTER) finds the
/// caster itself: Spell::EffectKnockBack knocks it back from its own position (npcSelfKnockback) - generate_npc_spell_profiles.py
/// NEARBY_ENTRY_SELF_KNOCKBACK, the same ids: Torn Earth 55715, Knockback 15 54899, Lightning Fury 56694.
inline constexpr uint32_t kLocalNpcNearbyEntrySelfKnockbackSpells[]={55715u,54899u,56694u};
inline bool localNpcNearbyEntrySelfKnockback(uint32_t spell){return std::find(std::begin(kLocalNpcNearbyEntrySelfKnockbackSpells),std::end(kLocalNpcNearbyEntrySelfKnockbackSpells),spell)!=std::end(kLocalNpcNearbyEntrySelfKnockbackSpells);}
/// P14 reviewed spells whose conditionless TARGET_UNIT_NEARBY_ENTRY effects (no SPELL_ATTR1_EXCLUDE_CASTER) find the caster
/// itself, read as TARGET_UNIT_CASTER (generate_npc_spell_profiles.py NEARBY_ENTRY_CASTER, the same ids): Backhand 52908 (the
/// Venture Co. Ruffian stuns itself), Renewing Beam 52011 (the Snowplain Disciple's channel on itself), Crystalline Growth 51805
/// (the Dark Rune Controller's own scale and damage buff); Har'koa's Challenge 53029 (its THREAT on Har'koa: Spell::EffectThreat
/// returns at IsFriendlyTo - nothing).
inline constexpr uint32_t kLocalNpcNearbyEntryCasterSpells[]={52908u,52011u,51805u,53029u,52791u,34200u,34187u,10732u,35599u,51742u}; // P14 Birthing Flame 52791's channel at itself; Crystal Channel 34200's own aura and its tick 34187 (generator NEARBY_ENTRY_CASTER_TICKS); Supercharge 10732
inline bool localNpcNearbyEntryCaster(uint32_t spell){return std::find(std::begin(kLocalNpcNearbyEntryCasterSpells),std::end(kLocalNpcNearbyEntryCasterSpells),spell)!=std::end(kLocalNpcNearbyEntryCasterSpells);}
inline bool localNpcNearbyEntrySelfDamage(uint32_t spell){return std::find(std::begin(kLocalNpcNearbyEntrySelfDamageSpells),std::end(kLocalNpcNearbyEntrySelfDamageSpells),spell)!=std::end(kLocalNpcNearbyEntrySelfDamageSpells);}
/// P14 reviewed spells whose PERIODIC_DAMAGE / _PERCENT at TARGET_UNIT_CASTER stands alone and is the creature's own aura
/// (generate_npc_spell_profiles.py HOLDER_PERIODIC_ALONE, the same ids): HandlePeriodicDamageAurasTick hurts the holder
/// (npcHolderPeriodic) - Blood Heal 37487 after its full heal 36476, Instability 34114 and Engine on Fire 52255.
/// Kept to a list: elsewhere such a spell is the self harm a character's periodic trigger casts (SelfHarm).
inline constexpr uint32_t kLocalNpcHolderPeriodicAloneSpells[]={34114u,37487u,52255u,36519u}; // GERATEN: P15 36519 Toxic Burst: the self tick beside its two area damage-over-time effects (generator HOLDER_PERIODIC_BESIDE)
inline bool localNpcHolderPeriodicAlone(uint32_t spell){return std::find(std::begin(kLocalNpcHolderPeriodicAloneSpells),std::end(kLocalNpcHolderPeriodicAloneSpells),spell)!=std::end(kLocalNpcHolderPeriodicAloneSpells);}
/// 4.1454 the spells whose OnObjectTargetSelect replaces the explicit target with the creature caster's
/// SelectTarget(Random, 0, 100) (npc_spell_scripts.py RANDOM_TARGET_SPELLS): spell_tsh_shadow_bolt (30505); 4.1746 Shadow Sickle 56701.
inline constexpr uint32_t kLocalNpcRandomThreatTargetSpells[]={30505u,56701u}; // 4.1746 Shadow Sickle (spell_shadow_sickle_periodic_damage)
/// P14 F6 the MOD_CHARM auras that end themselves once the charmed character is at or below the health percent, checked every 2 s
/// (boss_shirrak_the_dead_watcher.cpp spell_auchenai_possess: CalcPeriodic isPeriodic / amplitude 2000, Update: GetHealthPct() <= 50 -> SetDuration(0)).
inline constexpr uint32_t kLocalNpcEndsBelowHealthIntervalMs=2000u;
inline uint8_t localNpcEndsBelowHealthPct(uint32_t spell){return spell==32830u?uint8_t(50):uint8_t(0);}
/// P14 F6 the triggers a creature's periodic trigger casts at a random unit within the yards, its victim left out (npc_spell_scripts.py
/// RANDOM_NEARBY_SPELLS): Charge 39574 under Charge Rage 39575 (spell_black_temple_charge_rage_aura: SelectNearbyNoTotemTarget(nullptr, 50)).
struct LocalNpcRandomNearby { uint32_t spell; float yards; };
inline constexpr LocalNpcRandomNearby kLocalNpcRandomNearbySpells[]={{39574u,50.f}};
inline float localNpcRandomNearbyYards(uint32_t spell){for(const auto& r:kLocalNpcRandomNearbySpells)if(r.spell==spell)return r.yards;return 0.f;}
/// 4.1470 the spells of SPELL_ATTR0_CU_SHARE_DAMAGE a creature casts (npc_spell_scripts.py SHARE_DAMAGE): Spell::DoAllEffectOnTarget
/// divides the hit's damage by the units the effect hits (Korth'azz's Meteor 28884).
inline constexpr uint32_t kLocalNpcShareDamageSpells[]={28884u,31436u,42384u,40810u,45150u,36837u,41276u}; // 4.1765 Meteor 36837 / 41276; // 4.1482 Malevolent Cleave, 4.1494 Brutal Swipe, 4.1525 Saber Lash, 4.1529 Meteor Slash
/// 4.1479 kind 7 mechanisms: the spell the aura's caster casts at itself at the removal, before the cast at the holder
/// (npc_spell_scripts.py REMOVAL_CASTER_CASTS): Salramm's Steal Flesh 52708 -> 52712.
struct LocalNpcRemovalCasterCast { uint32_t aura, cast; };
inline constexpr LocalNpcRemovalCasterCast kLocalNpcRemovalCasterCasts[]={{52708u,52712u},{25371u,25378u}};
/// 4.1479 the area spells whose script wipes the hit units' threat when the area selected fewer units than the caster's
/// threat list holds (npc_spell_scripts.py THREAT_WIPE_FEW): spell_gahzranka_slam (Gahz'ranka's Slam 24326).
inline constexpr uint32_t kLocalNpcThreatWipeFewSpells[]={24326u};
/// 4.1479 the (spell, effect) aura effects read as cosmetic for a creature's cast (npc_spell_scripts.py COSMETIC_EFFECTS):
/// Web Wrap's (28622) SPELL_AURA_FLY on the webbed player - the client's hover (the fly move flag is not sent); Salramm's
/// Steal Flesh (52708) PERIODIC_DUMMY channel, whose ticks no script hears (its removal is the kind 7 mechanism); the
/// green Netherspite portal's visual (30490: an APPLY_AURA of no aura type on the portal itself).
struct LocalNpcCosmeticEffect { uint32_t spell; uint8_t effect; };
inline constexpr LocalNpcCosmeticEffect kLocalNpcCosmeticEffects[]={{28622u,0},{52708u,0},{30490u,0},{57403u,0},{51808u,2}}; // 4.1537 the hull's FLY; P14F2 GERATEN Fury of the Blue's FLY on the character (the fly flag is not sent)
inline bool localNpcCosmeticEffect(uint32_t spell,int effect) {
    for(const auto& c:kLocalNpcCosmeticEffects)if(c.spell==spell&&c.effect==effect)return true;
    return false;
}
/// 4.1454 the self-cast list scripts (npc_spell_scripts.py SELF_CAST_LISTS, the same table): after the spell the caster
/// casts the listed spells at itself, triggered - each in order when count is the list's length, else count random picks.
struct LocalNpcSelfCastList { uint32_t spell; uint8_t count; std::array<uint32_t,8> spells; };
inline constexpr LocalNpcSelfCastList kLocalNpcSelfCastLists[] = {
    {21108u,8,{21117u,21110u,21111u,21112u,21113u,21114u,21115u,21116u}},  // spell_ragnaros_summon_sons_of_flame
    {21908u,3,{21886u,21900u,21901u,21902u,21903u,21905u,21906u,21907u}},  // spell_ragnaros_lava_burst_randomizer
    {27687u,4,{27690u,27691u,27692u,27693u,0u,0u,0u,0u}},  // spell_kormok_summon_bone_minions
    {27695u,2,{27696u,27697u,27698u,27699u,0u,0u,0u,0u}},  // spell_kormok_summon_bone_mages
    {54581u,4,{54627u,54628u,54623u,57444u,0u,0u,0u,0u}},  // P14 F5 spell_mammoth_explosion: the gore summons and the meat at itself
    {36778u,1,{36782u,0u,0u,0u,0u,0u,0u,0u}},  // 4.1578 spell_arcatraz_soul_steal_aura
    {49960u,1,{49958u,49959u,0u,0u,0u,0u,0u,0u}},  // 4.1746 spell_dtk_summon_random_drakkari
    {36574u,1,{36650u,0u,0u,0u,0u,0u,0u,0u}},  // P14 f7 SPELL_LINK_CAST: Phase Slip -> Phase Slip Vulnerability on the caster
    {57635u,1,{57636u,0u,0u,0u,0u,0u,0u,0u}},  // P14 f7 SPELL_LINK_CAST: Disengage -> its leap back
    {60932u,1,{60934u,0u,0u,0u,0u,0u,0u,0u}},  // P14 f7 SPELL_LINK_CAST: Disengage -> its leap back
    {47311u,3,{47309u,47924u,47925u,0u,0u,0u,0u,0u}},  // P14 f7 spell_linked_spell SPELL_LINK_CAST: Jormungar Explosion Spell Spawner -> its three summons
    {3204u,1,{8329u,0u,0u,0u,0u,0u,0u,0u}},  // 4.1765 spell_linked_spell SPELL_LINK_CAST: Sapper Explode -> Suicide (Spell::_cast)
    {54314u,0,{54315u,0u,0u,0u,0u,0u,0u,0u}},  // P14 spell_azjol_drain_power: one Drain Power stack per enemy hit (count 0)
    {22276u,1,{22277u,22278u,22279u,22280u,22281u,0u,0u,0u}},  // P14 spell_gen_elemental_shield
    {22282u,1,{22283u,22285u,22286u,22287u,22288u,0u,0u,0u}},  // P14 spell_gen_brood_power
    {39649u,11,{41159u,0u,0u,0u,0u,0u,0u,0u}},  // P14 spell_black_temple_summon_shadowfiends: eleven Summon Shadowfiends
    {642u,3,{25771u,61987u,61988u,0u,0u,0u,0u,0u}},  // P14 spell_pal_immunities: Forbearance and the two markers at the caster
};
/// P14 the self-cast lists whose caster loses its earlier picks first (RemoveAurasDueToSpell of every listed spell: the generator's
/// SELF_CAST_REPLACE - Elemental Shield 22276, Brood Power 22282).
inline constexpr uint32_t kLocalNpcSelfCastReplace[]={22276u,22282u};
inline bool localNpcSelfCastReplaces(uint32_t spell){for(const auto s:kLocalNpcSelfCastReplace)if(s==spell)return true;return false;}
/// P14 the trigger-with-value auras whose value doubles with each tick number (npc_spell_scripts.TICK_VALUE_DOUBLES -
/// spell_karazhan_overload_aura: Overload 29768's 200 x 2^tick).
inline constexpr uint32_t kLocalNpcTickValueDoubles[]={29768u};
inline bool localNpcTickValueDoubles(uint32_t spell){for(const auto s:kLocalNpcTickValueDoubles)if(s==spell)return true;return false;}
/// P14 F5 the absorb auras that count the hits they absorb and scale their periodic trigger's value by the count (npc_spell_scripts.ABSORB_CHARGES -
/// spell_black_temple_spell_absorption_aura: Spell Absorption 41034's Chaotic Charge stacks, the 15 s explosion 41039 at amount x charges).
// P14 F5r5 spell_q12730_quenching_mist (generator PLAYER_PERIODIC_HEAL): the Flickering Flames each tick of Quenching Mist takes off its holder
inline constexpr uint32_t kLocalQuenchingFlamesSpell=53504u;
inline constexpr uint32_t kLocalNpcAbsorbCharges[]={41034u};
inline bool localNpcAbsorbCharges(uint32_t spell){for(const auto s:kLocalNpcAbsorbCharges)if(s==spell)return true;return false;}
/// P14 the trigger-with-value auras whose value grows by a step after each tick (npc_spell_scripts.TICK_VALUE_STEPS, the same pairs -
/// spell_black_temple_shadow_inferno_aura: Shadow Inferno 39645's amount + 500, instance_black_temple.cpp:355-356).
struct LocalNpcTickValueStep {uint32_t spell;int32_t step;};
inline constexpr LocalNpcTickValueStep kLocalNpcTickValueSteps[]={{39645u,500}};
inline int32_t localNpcTickValueStep(uint32_t spell){for(const auto& s:kLocalNpcTickValueSteps)if(s.spell==spell)return s.step;return 0;}
inline const LocalNpcSelfCastList* localNpcSelfCastList(uint32_t spell) {
    for(const auto& m:kLocalNpcSelfCastLists)if(m.spell==spell)return &m;
    return nullptr;
}
/// 4.1583 the list cast scripts (npc_spell_scripts.py TICK_CAST_LISTS / TARGET_CAST_LISTS, the same tables): a pick of the list
/// (a spell listed twice is twice as likely). Tick lists: at each tick of the aura the caster casts one pick at the holder
/// (the holder's own cast at itself, carried; flags 1: a pick at the application too, 2: the previous pick's aura goes
/// first). Target lists: after the spell the caster casts `count` picks at the explicit unit target, triggered.
struct LocalNpcCastList { uint32_t spell; uint8_t count, flags; std::array<uint32_t,16> spells; };
inline constexpr LocalNpcCastList kLocalNpcTickCastLists[] = {
    {41404u,1,0,{41406u,41409u}},  // spell_item_dementia: Dementia 41406 or 41409 every 5 s
    {7054u,1,3,{7038u,7039u,7040u,7041u,7042u,7043u,7044u,7045u,7046u,7047u,7048u,7049u,7050u,7051u,7053u,7053u}},  // spell_shadowfang_keep_forsaken_skills_aura
    {31427u,1,0,{31428u}},  // 4.1588 spell_allergies: Sneeze every urand(10 s, 60 s)
    {7057u,1,0,{7067u}},  // P14 spell_shadowfang_keep_haunting_spirits_aura: the holder's Summon Haunting Spirit, urand(30 s, 90 s) redrawn
    {32441u,1,0,{32437u}},  // 4.1588 spell_karazhan_brittle_bones_aura: Rattled at 35 % every 5 s
    {41170u,1,0,{41356u}},  // P14 F6 spell_black_temple_curse_of_the_bleakheart_aura: Chest Pains at 20 % every 5 s
    {45271u,1,8,{45347u}},  // P14 F5 spell_eredar_twins_handle_dark_touched_periodic: Dark Touched 45347 each tick; flag 8 keeps the periodic damage's own tick
    {25285u,1,0,{25301u}},  // P14 F5r5 Turkey Vengeance 25285 (aura 227 of the summon 25301, the holder's own): an Angry Turkey per 500 ms tick
    {55937u,1,0,{55938u}},  // F2 Fishy Scent 55937 (aura 227 of the summon 55938, the holder's own): a Hungry Penguin per tick
    {36414u,1,5,{36415u,36416u,36417u}},  // 4.1779 Focused Bursts (spell_gen_focused_bursts on its triggers): a burst per tick and per application
};
/// 4.1588 the tick timing of the DUMMY auras a script makes periodic (npc_spell_scripts.py TICK_TIMINGS, the same table): the
/// amplitude drawn once per aura in [minMs, maxMs] (DoEffectCalcPeriodic at its application) and the pick's chance in percent.
struct LocalNpcTickTiming { uint32_t spell, minMs, maxMs; uint8_t chance; bool redraw=false; }; // P14 redraw: a new amplitude after every tick
inline constexpr LocalNpcTickTiming kLocalNpcTickTimings[] = {
    {31427u,10000u,60000u,100},  // spell_allergies
    {7057u,30000u,90000u,100,true},  // P14 spell_shadowfang_keep_haunting_spirits_aura (redrawn after every tick)
    {32441u,5000u,5000u,35},     // spell_karazhan_brittle_bones_aura
    {41170u,5000u,5000u,20},     // P14 F6 spell_black_temple_curse_of_the_bleakheart_aura
};
inline const LocalNpcTickTiming* localNpcTickTiming(uint32_t spell) {
    for(const auto& m:kLocalNpcTickTimings)if(m.spell==spell)return &m;
    return nullptr;
}
/// 4.1588 the stack decay scripts (npc_spell_scripts.py STACK_DECAY_SCRIPTS, the same table): the stacks ModStackAmount adds at
/// the aura's first application (up to its StackAmount); each periodic tick takes one before the default tick, and the tick
/// that finds one stack removes the aura after landing.
struct LocalNpcStackDecay { uint32_t spell; uint8_t stacks; };
inline constexpr LocalNpcStackDecay kLocalNpcStackDecays[] = {
    {32065u,5},   // spell_fungal_decay
    {37589u,20},  // spell_gen_shriveling_gaze (its ticking EFFECT_0 is dropped: no decay)
};
inline uint8_t localNpcStackDecay(uint32_t spell) {
    for(const auto& m:kLocalNpcStackDecays)if(m.spell==spell)return m.stacks;
    return 0;
}
inline constexpr LocalNpcCastList kLocalNpcTargetCastLists[] = {
    // spell_voodoo: RAND(Brew, Ghostly, RAND(Hex x3), Grow, Launch) - Brew, Grow and Launch are never cast (no creature-cast reading).
    {17009u,1,0,{16712u,16712u,16712u,16713u,16713u,16713u,16707u,16708u,16709u,16711u,16711u,16711u,16716u,16716u,16716u}},
    {46292u,4,0,{46293u,46294u,46295u,46296u,46297u,46298u,46299u,46300u}},  // spell_cataclysm_breath: four random breaths
    {26218u,1,0,{26207u,26206u,45036u}},  // spell_winter_veil_mistletoe: holly, mistletoe or snowflakes
    {29883u,1,0,{29884u}},  // P14 spell_karazhan_blink: the caster's Blink 29884 at the hit unit
    {20271u,1,0,{20185u}},  // P14 F5 spell_pal_judgement_of_light: the judgement debuff 20185 (the damage 54158 is the row's own trigger)
    {56565u,1,0,{56566u,56569u}},  // P14f spell_q13011_bear_flank_master: Create Bear Flank 56566 or (RAND 50 %) Bear Flank Fail 56569 (never cast: nothing to do)
};
inline const LocalNpcCastList* localNpcTickCastList(uint32_t spell) {
    for(const auto& m:kLocalNpcTickCastLists)if(m.spell==spell)return &m;
    return nullptr;
}
inline const LocalNpcCastList* localNpcTargetCastList(uint32_t spell) {
    for(const auto& m:kLocalNpcTargetCastLists)if(m.spell==spell)return &m;
    return nullptr;
}
inline constexpr uint32_t kLocalIccStoneformSpell=70733; // 4.1368 spell_icc_stoneform_aura
inline constexpr uint32_t kLocalForceShieldPurpleSpell=43874; // P14 spell_q11396_11399_force_shield_arcane_purple_x3
// the summons whose script raises their destination (generate_npc_spell_profiles.py SUMMON_DEST_LIFTS):
// spell_q13291_q13292_q13239_q13261_armored_decoy_summon_skytalon's Summon Frost Wyrm 59303 (20 yd), P14
// spell_q12641_rain_of_darkness's Rain of Darkness 51761 (15 yd).
struct LocalSummonDestLift { uint32_t spell; float lift; };
inline constexpr LocalSummonDestLift kLocalSummonDestLifts[]={{59303u,20.f},{51761u,15.f}};
inline float localSummonDestLift(uint32_t spell) {
    for(const auto& l:kLocalSummonDestLifts)if(l.spell==spell)return l.lift;
    return 0.f;
}
inline constexpr uint32_t kLocalManaBurnScriptSpell=8129; // 4.1115
// spell_sha_lightning_shield: EFFECT_0's proc casts the rank's Lightning Shield damage
// (GetSpellWithRank(26364, rank), spell_ranks) from the holder at the attacker, not its 26545.
inline constexpr uint32_t localLightningShieldDamage(uint32_t spell) {
    switch(spell){case 324:return 26364;case 325:return 26365;case 905:return 26366;case 945:return 26367;case 8134:return 26369;
        case 10431:return 26370;case 10432:return 26363;case 25469:return 26371;case 25472:return 26372;case 49280:return 49278;case 49281:return 49279;default:return 0;}
}
inline constexpr uint32_t kLocalUnitFlagNonAttackable=0x2, kLocalUnitFlagDisableMove=0x4, kLocalUnitFlagImmuneToPc=0x100,
    kLocalUnitFlagImmuneToNpc=0x200, kLocalUnitFlagSilenced=0x2000, kLocalUnitFlagPacified=0x20000, kLocalUnitFlagStunned=0x40000,
    kLocalUnitFlagInCombat=0x80000, kLocalUnitFlagNotSelectable=0x2000000;
/// 2.81: the generator's inert casts - a SmartAI cast at a vehicle creature's
/// spawn guid (a rider boarding its mount; local_npc_inert_casts_generated.inc).
/// Creature passengers are not modelled: nothing is cast, so the spell need
/// not be decodable and the owner's other rows run. 3.23: also an ADD_AURA
/// row whose spell has no unit-owned aura effect (the reference creates no
/// aura: Aura::BuildEffectMaskForOwner).
inline bool localNpcInertCast(int64_t owner,uint32_t row) {
    struct Key { int64_t owner; uint32_t row; };
    static constexpr Key keys[]={
#include "game/local_npc_inert_casts_generated.inc"
    };
    return std::binary_search(std::begin(keys),std::end(keys),Key{owner,row},[](const Key& a,const Key& b){return a.owner!=b.owner?a.owner<b.owner:a.row<b.row;});
}

struct LocalNpcSpellProfile {
    int64_t owner;
    uint32_t row, entry, event, p1, p2, p3, p4, p5, p6, chance, flags, phaseMask, link, action, a1, a2, a3, a4, a5, a6, target,
        t1, t2, t3, t4, unitClass, expansion, scales, spellLevel, costScales, regenMana;
    float manaModifier;
    // 2.38: the row's own coordinates (target_x..target_o): a summon or move
    // destination, an offset from a unit target, a home position, a facing.
    float x, y, z, o;
    constexpr bool casts() const { return action==kLocalSmartActionCast||action==kLocalSmartActionSelfCast; }
    /// The spell a row casts, has the invoker cast (2.41) or adds as an aura (SMART_ACTION_ADD_AURA).
    constexpr uint32_t spellId() const { return casts()||action==kLocalSmartActionAddAura||action==kLocalSmartActionInvokerCast?a1:0; }
    constexpr uint32_t castFlags() const { return casts()||action==kLocalSmartActionInvokerCast?a2:0; }
    constexpr bool once() const { return (flags&kLocalSmartFlagNotRepeatable)!=0; }
    constexpr bool dontReset() const { return (flags&kLocalSmartFlagDontReset)!=0; }
};
// Both tables end with a sentinel owner no script can have, so an empty
// generated table still forms an array and every search stops before it.
#if defined(WOWEE_PS4) && !defined(WOWPS_DEFINE_NPC_SPELL_PROFILES)
extern const LocalNpcSpellProfile kLocalNpcSpellProfiles[39841];
#else
#if defined(WOWEE_PS4)
extern constexpr LocalNpcSpellProfile kLocalNpcSpellProfiles[] = {
#else
inline constexpr LocalNpcSpellProfile kLocalNpcSpellProfiles[] = {
#endif
#include "game/local_npc_spell_profiles_generated.inc"
    {INT64_MAX,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0.f,0.f,0.f,0.f,0.f}
};
static_assert(sizeof(kLocalNpcSpellProfiles) / sizeof(kLocalNpcSpellProfiles[0]) == 39841);
#endif
#if defined(WOWEE_PS4) && !defined(WOWPS_DEFINE_NPC_SPELL_PROFILES)
extern const LocalNpcSpellProfile kLocalNpcSmartLists[12435];
#else
#if defined(WOWEE_PS4)
extern constexpr LocalNpcSpellProfile kLocalNpcSmartLists[] = {
#else
inline constexpr LocalNpcSpellProfile kLocalNpcSmartLists[] = {
#endif
#include "game/local_npc_spell_lists_generated.inc"
    {INT64_MAX,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0.f,0.f,0.f,0.f,0.f}
};
static_assert(sizeof(kLocalNpcSmartLists) / sizeof(kLocalNpcSmartLists[0]) == 12435);
#endif
/// 3.03: the creatures whose C++ script runs as a hand-port
/// (local_creature_ports.inc), admitted by the generator from
/// creature_ports.json: one stats row each (owner = entry; the template's
/// unit_class, exp, ModMana and REGENERATE_POWER as a SmartAI owner's first
/// row carries them), sorted by entry; and every spell a port casts, sorted.
inline constexpr LocalNpcSpellProfile kLocalCreaturePorts[] = {
#include "game/local_creature_ports_generated.inc"
    {INT64_MAX,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0.f,0.f,0.f,0.f,0.f}
};
inline const LocalNpcSpellProfile* localCreaturePort(uint32_t entry) {
    const auto* end=std::end(kLocalCreaturePorts)-1;
    const auto* it=std::lower_bound(std::begin(kLocalCreaturePorts),end,int64_t(entry),[](const auto& r,int64_t k){return r.owner<k;});
    return it!=end&&it->owner==int64_t(entry)?it:nullptr;
}
inline constexpr uint32_t kLocalCreaturePortSpells[] = {
#include "game/local_creature_port_spells_generated.inc"
    0xffffffffu
};
/// 4.1336 the seats of the vehicles installed ride-vehicle rows board (Vehicle.dbc, VehicleSeat.dbc attachment offsets).
struct LocalRideVehicleSeat { uint32_t entry; uint32_t seat; float x, y, z; };
inline constexpr LocalRideVehicleSeat kLocalRideVehicleSeats[] = {
#include "game/local_ride_vehicle_seats_generated.inc"
    {0xffffffffu, 0, 0, 0, 0}
};
/// 3.04: the ported AreaTriggerScripts (areatrigger_scripts ids), sorted.
inline constexpr uint32_t kLocalAreaTriggerPorts[] = {
#include "game/local_area_trigger_ports_generated.inc"
    0xffffffffu
};
/// 4.1304 the areatrigger_scripts SmartTrigger ids whose smart_scripts (source_type 2) are installed, sorted; their rows
/// are the object scripts' rows of the pseudo owner kLocalSmartTriggerOwnerBase + id.
inline constexpr uint32_t kLocalSmartTriggers[] = {
#include "game/local_smart_triggers_generated.inc"
    0xffffffffu
};
inline constexpr int64_t kLocalSmartTriggerOwnerBase=0x40000000;
/// 3.05: the maps whose ported InstanceScript parts are admitted, sorted.
inline constexpr uint32_t kLocalInstancePorts[] = {
#include "game/local_instance_ports_generated.inc"
    0xffffffffu
};
inline bool localInstancePort(uint32_t mapId) {
    return std::binary_search(std::begin(kLocalInstancePorts),std::end(kLocalInstancePorts)-1,mapId);
}
inline constexpr size_t kLocalMaxNpcSpellProfilesPerEntry = 128; // 2.75: MAX_ROWS_PER_OWNER; 4.1726 128 (Legoso's 71 rows), LocalSmartRowMask
static_assert(kLocalMaxNpcSpellProfilesPerEntry<=128,"4.1726 LocalSmartRowMask (local_smart_row_mask.hpp) holds 128 rows");
/// 2.63: a timed action list runs row after row (smartListIndex is a uint8)
/// and keeps no per-row mask: the generator's MAX_ROWS_PER_LIST.
inline constexpr size_t kLocalMaxNpcSmartListRows = 255;
/// 2.38: the SmartAI escort paths (waypoints table, SmartWaypointMgr) the
/// installed ESCORT_START rows start; sorted by path then point (1-based).
struct LocalNpcWaypoint { uint32_t path, point; float x, y, z; };
#if defined(WOWEE_PS4) && !defined(WOWPS_DEFINE_NPC_SPELL_PROFILES)
extern const LocalNpcWaypoint kLocalNpcWaypoints[13024];
#else
#if defined(WOWEE_PS4)
extern constexpr LocalNpcWaypoint kLocalNpcWaypoints[] = {
#else
inline constexpr LocalNpcWaypoint kLocalNpcWaypoints[] = {
#endif
#include "game/local_npc_waypoints_generated.inc"
    {0xffffffffu,0u,0.f,0.f,0.f}
};
static_assert(sizeof(kLocalNpcWaypoints) / sizeof(kLocalNpcWaypoints[0]) == 13024);
#endif
using LocalNpcWaypointRange=std::pair<const LocalNpcWaypoint*,const LocalNpcWaypoint*>;
/// Every point of one path in order (empty when the path is unknown).
inline LocalNpcWaypointRange localNpcWaypointPath(uint32_t path) {
    if(!path||path==0xffffffffu)return {std::end(kLocalNpcWaypoints),std::end(kLocalNpcWaypoints)};
    const auto* begin=std::lower_bound(std::begin(kLocalNpcWaypoints),std::end(kLocalNpcWaypoints),path,
        [](const auto& w,uint32_t id){return w.path<id;});
    const auto* end=begin;
    while(end!=std::end(kLocalNpcWaypoints)&&end->path==path)++end;
    return {begin,end};
}
/// 2.39: the creature_template entries with CREATURE_FLAG_EXTRA_NO_PLAYER_DAMAGE_REQ
/// (Creature::IsDamageEnoughForLootingAndReward): their deaths reward without
/// half the health dealt by players.
inline constexpr uint32_t kLocalNpcNoPlayerDamageReqEntries[] = {
#include "game/local_npc_reward_flags_generated.inc"
    0xffffffffu
};
inline bool localNpcNoPlayerDamageReq(uint32_t entry) {
    return entry&&entry!=0xffffffffu&&std::binary_search(std::begin(kLocalNpcNoPlayerDamageReqEntries),std::end(kLocalNpcNoPlayerDamageReqEntries),entry);
}
/// 2.41: the SmartAI conditions of the installed rows (conditions.sql source
/// type 22): ConditionSourceInfo(invoker, creature, victim) - target 0 the
/// invoker, 1 the creature, 2 its victim. Sorted by (source, owner, row);
/// source 0 is an entry row, 9 a timed list row. Type 255 never holds (an
/// AREAID on the creature the generator resolved false).
struct LocalNpcSmartCondition { uint8_t source; int64_t owner; uint32_t row; uint8_t elseGroup, type, target, negative; uint32_t v1, v2, v3; };
inline constexpr uint8_t kLocalSmartConditionNever=255;
inline constexpr LocalNpcSmartCondition kLocalNpcSmartConditions[] = {
#ifdef WOWPS_TEST_GO_SMART_CONDITIONS
#include WOWPS_TEST_GO_SMART_CONDITIONS
#else
#include "game/local_npc_smart_conditions_generated.inc"
#endif
    {255u,INT64_MAX,0u,0u,0u,0u,0u,0u,0u,0u}
};
/// SQL-only GO SmartAI profiles and their conditions, generated without Spell.dbc.
inline constexpr LocalNpcSmartCondition kLocalGoSmartDynamicConditions[] = {
#include "game/local_go_smart_dynamic_conditions_generated.inc"
    {255u,INT64_MAX,0u,0u,0u,0u,0u,0u,0u,0u}
};
using LocalNpcSmartConditionRange=std::pair<const LocalNpcSmartCondition*,const LocalNpcSmartCondition*>;
inline LocalNpcSmartConditionRange localNpcSmartConditions(uint8_t source,int64_t owner,uint32_t row) {
    const auto key=std::make_tuple(source,owner,row);
    const auto* begin=std::lower_bound(std::begin(kLocalNpcSmartConditions),std::end(kLocalNpcSmartConditions),key,
        [](const auto& c,const auto& k){return std::make_tuple(c.source,c.owner,c.row)<k;});
    const auto* end=begin;
    while(end!=std::end(kLocalNpcSmartConditions)&&end->source==source&&end->owner==owner&&end->row==row)++end;
    if(begin!=end)return {begin,end};
    begin=std::lower_bound(std::begin(kLocalGoSmartDynamicConditions),std::end(kLocalGoSmartDynamicConditions),key,
        [](const auto& c,const auto& k){return std::make_tuple(c.source,c.owner,c.row)<k;});
    end=begin;
    while(end!=std::end(kLocalGoSmartDynamicConditions)&&end->source==source&&end->owner==owner&&end->row==row)++end;
    return {begin,end};
}
/// 4.1281 the gameobject_summon_groups rows (WorldObject::SummonGameObjectGroup) the installed
/// SUMMON_GAMEOBJECT_GROUP rows call; sorted by (summoner entry, group).
struct LocalGoSummonGroupMember { uint32_t summoner, group, entry; float x, y, z, o; uint32_t respawnSec; };
inline constexpr LocalGoSummonGroupMember kLocalGoSummonGroups[] = {
#include "game/local_go_summon_groups_generated.inc"
    {0xffffffffu,0u,0u,0.f,0.f,0.f,0.f,0u}
};
/// 4.1677 the creature spawns of the SPAWNGROUP_FLAG_MANUAL_SPAWN spawn groups (spawn_group / spawn_group_template):
/// GridObjectLoader leaves them out while Map::IsSpawnGroupActive is false - until SMART_ACTION_SPAWN_SPAWNGROUP toggles
/// the group on, and again after DESPAWN_SPAWNGROUP; sorted by spawn guid.
struct LocalNpcSpawnGroupMember { uint32_t spawnGuid, group; };
inline constexpr LocalNpcSpawnGroupMember kLocalNpcSpawnGroups[] = {
#include "game/local_npc_spawn_groups_generated.inc"
    {0xffffffffu,0u}
};
/// 4.1677 the manual spawn group of a spawn guid, 0 for none.
inline uint32_t localNpcSpawnGroup(uint32_t spawnGuid) {
    const auto* it=std::lower_bound(std::begin(kLocalNpcSpawnGroups),std::end(kLocalNpcSpawnGroups),spawnGuid,
        [](const auto& m,uint32_t g){return m.spawnGuid<g;});
    return it!=std::end(kLocalNpcSpawnGroups)&&it->spawnGuid==spawnGuid?it->group:0u;
}
/// 2.41: the creature_summon_groups rows (Map::SummonCreatureGroup) the
/// installed SUMMON_CREATURE_GROUP rows call; sorted by (summoner entry, group).
struct LocalNpcSummonGroupMember { uint32_t summoner, group, entry; float x, y, z, o; uint32_t type, timeMs; };
inline constexpr LocalNpcSummonGroupMember kLocalNpcSummonGroups[] = {
#include "game/local_npc_summon_groups_generated.inc"
    {0xffffffffu,0u,0u,0.f,0.f,0.f,0.f,0u,0u}
};
using LocalNpcSummonGroupRange=std::pair<const LocalNpcSummonGroupMember*,const LocalNpcSummonGroupMember*>;
inline LocalNpcSummonGroupRange localNpcSummonGroup(uint32_t summoner,uint32_t group) {
    const auto key=std::make_pair(summoner,group);
    const auto* begin=std::lower_bound(std::begin(kLocalNpcSummonGroups),std::end(kLocalNpcSummonGroups),key,
        [](const auto& m,const auto& k){return std::make_pair(m.summoner,m.group)<k;});
    const auto* end=begin;
    while(end!=std::end(kLocalNpcSummonGroups)&&end->summoner==summoner&&end->group==group)++end;
    return {begin,end};
}
/// 4.1477 the creature_summon_groups rows of SUMMONER_TYPE_MAP (Map::SummonCreatureGroup of an admitted instance
/// script: instance_hyjal's waves); `summoner` is the map. Sorted by (map, group).
inline constexpr LocalNpcSummonGroupMember kLocalMapSummonGroups[] = {
#include "game/local_map_summon_groups_generated.inc"
    {0xffffffffu,0u,0u,0.f,0.f,0.f,0.f,0u,0u}
};
inline LocalNpcSummonGroupRange localMapSummonGroup(uint32_t map,uint32_t group) {
    const auto key=std::make_pair(map,group);
    const auto* begin=std::lower_bound(std::begin(kLocalMapSummonGroups),std::end(kLocalMapSummonGroups),key,
        [](const auto& m,const auto& k){return std::make_pair(m.summoner,m.group)<k;});
    const auto* end=begin;
    while(end!=std::end(kLocalMapSummonGroups)&&end->summoner==map&&end->group==group)++end;
    return {begin,end};
}
/// SQL-only Go SmartAI overlays can carry summon groups without Spell.dbc.
inline constexpr LocalNpcSummonGroupMember kLocalGoSmartSummonGroups[] = {
#include "game/local_go_smart_dynamic_summon_groups_generated.inc"
    {0xffffffffu,0u,0u,0.f,0.f,0.f,0.f,0u,0u}
};
inline LocalNpcSummonGroupRange localGoSmartSummonGroup(uint32_t summoner,uint32_t group) {
    const auto key=std::make_pair(summoner,group);
    const auto* begin=std::lower_bound(std::begin(kLocalGoSmartSummonGroups),std::end(kLocalGoSmartSummonGroups),key,
        [](const auto& m,const auto& k){return std::make_pair(m.summoner,m.group)<k;});
    const auto* end=begin;
    while(end!=std::end(kLocalGoSmartSummonGroups)&&end->summoner==summoner&&end->group==group)++end;
    return {begin,end};
}
/// 2.41: the trap spells (gameobject_template data3) of the objects the
/// installed rows and spells summon; the client imports them like the rows'
/// own spells (the summoner casts them from the object's place).
inline constexpr uint32_t kLocalNpcObjectSpells[] = {
#include "game/local_npc_object_spells_generated.inc"
    0xffffffffu
};
/// spell_cone degrees and spell_jump_distance yards of installed spells.
struct LocalNpcSpellGeometry { uint32_t spellId; int32_t coneDegrees; uint32_t jumpDistance; };
inline constexpr LocalNpcSpellGeometry kLocalNpcSpellGeometry[] = {
#include "game/local_npc_spell_geometry_generated.inc"
    {0u,0,0u}
};
inline const LocalNpcSpellGeometry* localNpcSpellGeometry(uint32_t spellId) {
    for(const auto& g:kLocalNpcSpellGeometry)if(g.spellId==spellId)return &g;
    return nullptr;
}
/// P14 the reviewed spells a script casts only at its caster, whose TARGET_UNIT_TARGET_ANY is the caster (the generator's
/// SELF_CAST_TARGET_ANY: Drain Power 54315).
inline constexpr uint32_t kLocalSelfCastTargetAny[]={54315u};
inline bool localSelfCastTargetAny(uint32_t id){for(const auto s:kLocalSelfCastTargetAny)if(s==id)return true;return false;}
/// P14 the spells a channelled periodic trigger at the enemy ticks whose TARGET_UNIT_CHANNEL_TARGET is that channel's enemy
/// (the generator's CHANNEL_TARGET_TRIGGERS: Wildly Flailing 50189, Power Sap 50535) - cast by the channeller at it.
inline constexpr uint32_t kLocalChannelTargetTriggers[]={50189u,50535u,54520u,55072u,58381u}; // P14 Penance's / Flame Spit's / Mind Flay's ticks (kLocalNpcChannelSelfTicks)
inline bool localChannelTargetTrigger(uint32_t id){for(const auto s:kLocalChannelTargetTriggers)if(s==id)return true;return false;}
/// P14 the channels whose own PERIODIC_TRIGGER_SPELL aura (TARGET_UNIT_CASTER) ticks a spell at TARGET_UNIT_CHANNEL_TARGET (the generator's
/// CHANNEL_SELF_TICKS): SpellInfo::NeedsToBeTriggeredByCaster (a channelled trigger with a unit target) makes the channeller cast it,
/// and Spell::SelectImplicitChannelTargets resolves 77 to its current channel's target - the channel's enemy. The Priest of Rhunok's
/// Penance 54518 -> 54520 (also in kLocalChannelTargetTriggers). {channel, tick}.
inline constexpr std::pair<uint32_t,uint32_t> kLocalNpcChannelSelfTicks[]={{54518u,54520u},{55071u,55072u},{17313u,58381u},{17314u,58381u}}; // P14 and Flame Spit 55071 -> 55072, Mind Flay 17313 / 17314 -> 58381
inline uint32_t localNpcChannelSelfTick(uint32_t id){for(const auto& [c,t]:kLocalNpcChannelSelfTicks)if(c==id)return t;return 0;}
/// 4.1091 the effects whose entry targets select players alone (the generator's PLAYER_ENTRY_TARGETS).
struct LocalNpcPlayerEntrySpell { uint32_t spellId, effectMask; };
inline constexpr LocalNpcPlayerEntrySpell kLocalNpcPlayerEntrySpells[] = {
#include "game/local_npc_player_entry_spells_generated.inc"
    {0u,0u}
};
inline uint32_t localNpcPlayerEntryMask(uint32_t spellId) {
    for(const auto& s:kLocalNpcPlayerEntrySpells)if(s.spellId==spellId)return s.effectMask;
    return 0;
}
/// 4.1130 the spells whose cast condition wants a player explicit target (the generator's PLAYER_TARGET_CASTS).
inline constexpr uint32_t kLocalNpcPlayerTargetCasts[] = {
#include "game/local_npc_player_target_casts_generated.inc"
    0u
};
inline bool localNpcPlayerTargetCast(uint32_t spellId) {
    for(const auto s:kLocalNpcPlayerTargetCasts)if(s&&s==spellId)return true;
    return false;
}
/// 4.1711 the spells whose cast condition names the explicit target's creature entries (the generator's ENTRY_TARGET_CASTS;
/// entry 0: any creature): ConditionMgr's CONDITION_SOURCE_TYPE_SPELL in Spell::CheckCast, SPELL_FAILED_BAD_TARGETS at any
/// other unit.
struct LocalNpcEntryTargetCast{uint32_t spellId,entry;};
inline constexpr LocalNpcEntryTargetCast kLocalNpcEntryTargetCasts[] = {
#include "game/local_npc_entry_target_casts_generated.inc"
    {0u,0u}
};
/// 0: the spell has no entry cast condition; 1: the creature entry passes; 2: it fails.
inline int localNpcEntryTargetCast(uint32_t spellId,uint32_t creatureEntry) {
    bool listed=false;
    for(const auto& c:kLocalNpcEntryTargetCasts) {
        if(!c.spellId||c.spellId!=spellId)continue;
        listed=true;
        if(creatureEntry&&(!c.entry||c.entry==creatureEntry))return 1;
    }
    return listed?2:0;
}
/// P14 F5 spell_black_template_harpooners_mark_aura (instance_black_temple.cpp): Harpooner's Mark 40084 sends the Dragon Turtles 22885 within 80 yd after its holder.
inline constexpr uint32_t kLocalHarpoonersMarkSpell=40084;
inline constexpr uint32_t kLocalDragonTurtleEntry=22885;
/// P14 F5 the ally areas (TARGET_UNIT_SRC_AREA_ALLY) whose implicit-target condition is CONDITION_LEVEL <= n (npc_spell_scripts.py ALLY_MAX_LEVELS, the
/// same ids): only the allies of that level or below take the effect (Spirit of Zandalar 24425: 63).
struct LocalNpcAllyMaxLevel{uint32_t spellId;uint8_t level;};
inline constexpr LocalNpcAllyMaxLevel kLocalNpcAllyMaxLevels[]={{24425u,63}};
inline uint8_t localNpcAllyMaxLevel(uint32_t spellId) {
    for(const auto& c:kLocalNpcAllyMaxLevels)if(c.spellId==spellId)return c.level;
    return 0;
}
/// P14 F5 the ally areas whose implicit-target conditions list creature entries (npc_spell_scripts.py ALLY_ENTRIES, the same ids): only the allies
/// of those entries take the effect (Fordragon's Resolve 49765, Icemist's Blessing 47379; the player clauses are not reached - GERATEN there).
struct LocalNpcAllyEntry{uint32_t spellId,entry;};
inline constexpr LocalNpcAllyEntry kLocalNpcAllyEntries[]={{49765u,27713u},{49765u,26780u},{49765u,27587u},{49765u,27858u},{47379u,26654u},{47379u,26772u},{0u,0u}};
inline bool localNpcAllyEntryOk(uint32_t spellId,uint32_t entry) {
    bool listed=false;
    for(const auto& c:kLocalNpcAllyEntries){if(!c.spellId||c.spellId!=spellId)continue;listed=true;if(c.entry==entry)return true;}
    return !listed;
}
/// P14 F5 the spells whose cast condition is a CONDITION_HP_PCT on the explicit target (the generator's HP_CASTS): Spell::CheckCast fails the cast at
/// a unit whose health percent does not compare (ComparisonType 0 ==, 1 >, 2 <, 3 >=, 4 <=; Lifebloom 52551: 4, 80).
struct LocalNpcHpCast{uint32_t spellId,compare,percent;};
inline constexpr LocalNpcHpCast kLocalNpcHpCasts[] = {
#include "game/local_npc_hp_casts_generated.inc"
    {0u,0u,0u}
};
inline const LocalNpcHpCast* localNpcHpCast(uint32_t spellId) {
    for(const auto& c:kLocalNpcHpCasts)if(c.spellId&&c.spellId==spellId)return &c;
    return nullptr;
}
inline bool localNpcHpCastOk(const LocalNpcHpCast& c,uint64_t health,uint64_t maxHealth) {
    if(!maxHealth)return false;
    const double pct=double(health)*100.0/double(maxHealth);
    switch(c.compare){case 0:return pct==double(c.percent);case 1:return pct>c.percent;case 2:return pct<c.percent;case 3:return pct>=c.percent;default:return pct<=c.percent;}
}
/// P14 F5 the spells whose cast condition is a negated CONDITION_NEAR_CREATURE (the generator's NO_NEAR_CASTS): Spell::CheckCast fails
/// them while a live creature of the entry stands within the yards of the caster (Netherwing Egg Dummy 40111: no egg 23077 within 10 yd).
struct LocalNpcNoNearCast{uint32_t spellId,entry,yards;};
inline constexpr LocalNpcNoNearCast kLocalNpcNoNearCasts[] = {
#include "game/local_npc_no_near_casts_generated.inc"
    {0u,0u,0u}
};
inline const LocalNpcNoNearCast* localNpcNoNearCast(uint32_t spellId) {
    for(const auto& c:kLocalNpcNoNearCasts)if(c.spellId&&c.spellId==spellId)return &c;
    return nullptr;
}
using LocalNpcSmartRange=std::pair<const LocalNpcSpellProfile*,const LocalNpcSpellProfile*>;
/// The script owner of a creature: its guid script when the spawn has one, else the entry.
inline int64_t localNpcSmartOwner(uint32_t entry,uint32_t spawnId,bool guidScripted) {
    return guidScripted&&spawnId?-int64_t(spawnId):int64_t(entry);
}
/// Every row of one script owner, in SmartAI row order.
inline LocalNpcSmartRange localNpcSmartRows(int64_t owner) {
    const auto* begin=std::lower_bound(std::begin(kLocalNpcSpellProfiles),std::end(kLocalNpcSpellProfiles),owner,
        [](const auto& profile,int64_t id){return profile.owner<id;});
    const auto* end=begin;
    while(end!=std::end(kLocalNpcSpellProfiles)&&end->owner==owner)++end;
    return {begin,end};
}
/// Every row of one creature entry's own script (older callers).
inline LocalNpcSmartRange localNpcSpellProfiles(uint32_t entry) { return localNpcSmartRows(int64_t(entry)); }
/// Every row of one timed action list, in row order.
inline LocalNpcSmartRange localNpcSmartList(uint32_t listId) {
    const auto* begin=std::lower_bound(std::begin(kLocalNpcSmartLists),std::end(kLocalNpcSmartLists),int64_t(listId),
        [](const auto& profile,int64_t id){return profile.owner<id;});
    const auto* end=begin;
    while(end!=std::end(kLocalNpcSmartLists)&&end->owner==int64_t(listId))++end;
    return {begin,end};
}
/// 3.07: the installed SmartGameObjectAI rows of the instance objects (owner:
/// the object entry, or -spawn guid) and the timed action lists they run.
inline constexpr LocalNpcSpellProfile kLocalGoSmartProfiles[] = {
#ifdef WOWPS_TEST_GO_SMART_PROFILES
#include WOWPS_TEST_GO_SMART_PROFILES
#else
#include "game/local_go_smart_profiles_generated.inc"
#endif
    {INT64_MAX,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0.f,0.f,0.f,0.f,0.f}
};
/// SQL-only closure rows for scripted transient GameObject templates.
inline constexpr LocalNpcSpellProfile kLocalGoSmartDynamicProfiles[] = {
#include "game/local_go_smart_dynamic_profiles_generated.inc"
    kLocalGoSmartProfiles[std::size(kLocalGoSmartProfiles)-1]
};
/// Optional synthetic-only overlay for tests that exercise hand-built GO rows.
#ifdef WOWPS_TEST_GO_SMART_FIXTURE_PROFILES
inline constexpr LocalNpcSpellProfile kLocalGoSmartFixtureProfiles[] = {
#include WOWPS_TEST_GO_SMART_FIXTURE_PROFILES
    kLocalGoSmartProfiles[std::size(kLocalGoSmartProfiles)-1]
};
#endif
inline constexpr LocalNpcSpellProfile kLocalGoSmartLists[] = {
#ifdef WOWPS_TEST_GO_SMART_LISTS
#include WOWPS_TEST_GO_SMART_LISTS
#else
#include "game/local_go_smart_lists_generated.inc"
#endif
    {INT64_MAX,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0.f,0.f,0.f,0.f,0.f}
};
inline constexpr LocalNpcSpellProfile kLocalGoSmartDynamicLists[] = {
#include "game/local_go_smart_dynamic_lists_generated.inc"
    kLocalGoSmartLists[std::size(kLocalGoSmartLists)-1]
};
#ifdef WOWPS_TEST_GO_SMART_FIXTURE_LISTS
inline constexpr LocalNpcSpellProfile kLocalGoSmartFixtureLists[] = {
#include WOWPS_TEST_GO_SMART_FIXTURE_LISTS
    kLocalGoSmartLists[std::size(kLocalGoSmartLists)-1]
};
#endif
inline LocalNpcSmartRange localGoSmartRows(int64_t owner) {
    const auto* begin=std::lower_bound(std::begin(kLocalGoSmartProfiles),std::end(kLocalGoSmartProfiles),owner,
        [](const auto& profile,int64_t id){return profile.owner<id;});
    const auto* end=begin;
    while(end!=std::end(kLocalGoSmartProfiles)&&end->owner==owner)++end;
    if(begin!=end)return {begin,end};
    begin=std::lower_bound(std::begin(kLocalGoSmartDynamicProfiles),std::end(kLocalGoSmartDynamicProfiles),owner,
        [](const auto& profile,int64_t id){return profile.owner<id;});
    end=begin;
    while(end!=std::end(kLocalGoSmartDynamicProfiles)&&end->owner==owner)++end;
    if(begin!=end)return {begin,end};
#ifdef WOWPS_TEST_GO_SMART_FIXTURE_PROFILES
    begin=std::lower_bound(std::begin(kLocalGoSmartFixtureProfiles),std::end(kLocalGoSmartFixtureProfiles),owner,
        [](const auto& profile,int64_t id){return profile.owner<id;});
    end=begin;
    while(end!=std::end(kLocalGoSmartFixtureProfiles)&&end->owner==owner)++end;
    return {begin,end};
#else
    return {begin,end};
#endif
}
inline LocalNpcSmartRange localGoSmartList(uint32_t listId) {
    const auto* begin=std::lower_bound(std::begin(kLocalGoSmartLists),std::end(kLocalGoSmartLists),int64_t(listId),
        [](const auto& profile,int64_t id){return profile.owner<id;});
    const auto* end=begin;
    while(end!=std::end(kLocalGoSmartLists)&&end->owner==int64_t(listId))++end;
    if(begin!=end)return {begin,end};
    begin=std::lower_bound(std::begin(kLocalGoSmartDynamicLists),std::end(kLocalGoSmartDynamicLists),int64_t(listId),
        [](const auto& profile,int64_t id){return profile.owner<id;});
    end=begin;
    while(end!=std::end(kLocalGoSmartDynamicLists)&&end->owner==int64_t(listId))++end;
    if(begin!=end)return {begin,end};
#ifdef WOWPS_TEST_GO_SMART_FIXTURE_LISTS
    begin=std::lower_bound(std::begin(kLocalGoSmartFixtureLists),std::end(kLocalGoSmartFixtureLists),int64_t(listId),
        [](const auto& profile,int64_t id){return profile.owner<id;});
    end=begin;
    while(end!=std::end(kLocalGoSmartFixtureLists)&&end->owner==int64_t(listId))++end;
    return {begin,end};
#else
    return {begin,end};
#endif
}
/// SmartScript::GetScript for an object: its spawn's guid script, else its entry script.
inline int64_t localGoSmartOwner(uint32_t entry,uint32_t spawnGuid) {
    if(spawnGuid){const auto rows=localGoSmartRows(-int64_t(spawnGuid));if(rows.first!=rows.second)return -int64_t(spawnGuid);}
    const auto rows=localGoSmartRows(int64_t(entry));
    return rows.first!=rows.second?int64_t(entry):0;
}
/// P14 R5 F8 whether the entry's own script has a SMART_EVENT_CHARMED row (a player's charm or possession of it fires them).
inline bool localNpcHasSmartCharmEvent(uint32_t entry) {
    const auto rows=localNpcSmartRows(int64_t(entry));
    for(const auto* r=rows.first;r!=rows.second;++r)if(r->event==kLocalSmartEventCharmed)return true;
    return false;
}
/// The first row of an owner (creature class, mana modifier, regeneration).
inline const LocalNpcSpellProfile* localNpcSpellProfile(int64_t owner) {
    const auto range=localNpcSmartRows(owner);
    return range.first!=range.second?range.first:nullptr;
}
/// The first cast row of an owner naming a spell (scaling and cost metadata);
/// a spell reached only through a list or a trigger falls back to any row of
/// the owner naming it, then to the owner's first row.
inline const LocalNpcSpellProfile* localNpcSpellRow(int64_t owner,uint32_t spellId) {
    const auto range=localNpcSmartRows(owner);
    for(const auto* r=range.first;r!=range.second;++r)if(r->spellId()==spellId)return r;
    for(const auto* r=range.first;r!=range.second;++r)if(r->action==kLocalSmartActionTimedList) {
        const auto list=localNpcSmartList(r->a1);
        for(const auto* l=list.first;l!=list.second;++l)if(l->spellId()==spellId)return l;
    }
    return nullptr;
}
// SpellEffectInfo::CalcValue: SCALES_WITH_CREATURE_LEVEL multiplies by
// creature_classlevelstats BaseDamage at the creature's level over the value
// at SpellLevel, for the creature's own class and expansion. No player SP term.
// The caller applies it only to an effect without RealPointsPerLevel.
inline float localNpcSpellDamageScaleRow(const LocalNpcSpellProfile& profile,uint32_t level,bool scales,uint32_t spellLevel) {
    if(level<1||level>83)return 0.f;
    if(!scales||spellLevel==level)return 1.f;
    static constexpr float baseDamage[4][3][84]={
#include "game/local_npc_spell_scaling_generated.inc"
    };
    const int classIndex=profile.unitClass==1?0:profile.unitClass==2?1:profile.unitClass==4?2:profile.unitClass==8?3:-1;
    if(classIndex<0||profile.expansion>2||spellLevel<1||spellLevel>83)return 0.f;
    const auto& table=baseDamage[classIndex][profile.expansion];
    return table[level]/table[spellLevel];
}
/// The scale for a spell definition cast by an owner's creature: the class and
/// expansion come from the owner's first row, SCALES_WITH_CREATURE_LEVEL and
/// SpellLevel from the spell itself (a triggered spell has no row of its own).
inline float localNpcSpellDamageScale(int64_t owner,uint32_t level,bool scales,uint32_t spellLevel) {
    const auto* row=localNpcSpellProfile(owner);
    if(!row)return 0.f;
    return localNpcSpellDamageScaleRow(*row,level,scales,spellLevel);
}
/// Creature::InitStatsForLevel: max mana = ceil(BaseMana(level,class) * ModMana).
inline uint32_t localNpcMaxMana(uint32_t unitClass,float manaModifier,uint32_t level) {
    static constexpr uint32_t baseMana[4][84]={
#include "game/local_npc_spell_mana_generated.inc"
    };
    const int classIndex=unitClass==1?0:unitClass==2?1:unitClass==4?2:unitClass==8?3:-1;
    if(classIndex<0||level<1||level>83||!(manaModifier>=0.f))return 0;
    const float mana=float(baseMana[classIndex][level])*manaModifier;
    return mana>0?uint32_t(std::ceil(double(mana))):0;
}
inline uint32_t localNpcMaxMana(const LocalNpcSpellProfile& profile,uint32_t level) {return localNpcMaxMana(profile.unitClass,profile.manaModifier,level);}
/// 4.1132 the class and mana modifier an UPDATE_TEMPLATE gives (Creature::UpdateEntry).
struct LocalNpcTemplateMana { uint32_t entry,unitClass;float manaModifier; };
inline constexpr LocalNpcTemplateMana kLocalNpcTemplateMana[] = {
#include "game/local_npc_template_mana_generated.inc"
    {0u,0u,0.f}
};
inline const LocalNpcTemplateMana* localNpcTemplateMana(uint32_t entry) {
    for(const auto& t:kLocalNpcTemplateMana)if(t.entry&&t.entry==entry)return &t;
    return nullptr;
}
/// 4.1138 the pool an UPDATE_TEMPLATE entry has at a level its creature keeps (no updateLevel).
inline const LocalCreatureLevelRow* localNpcTemplateLevel(uint32_t entry,uint32_t level) {
    static constexpr LocalCreatureLevelRow rows[]={
#include "game/local_npc_template_levels_generated.inc"
    };
    for(const auto& r:rows)if(r.entry==entry&&r.level==level)return &r;
    return nullptr;
}
inline const LocalCreatureLevelRow* localCreatureLevelOrTemplate(uint32_t entry,uint32_t level) {
    if(const auto* r=localCreatureLevel(entry,level))return r;
    return localNpcTemplateLevel(entry,level);
}
/// The creature's mana pool: the SmartAI owner's class and modifier, or after an
/// UPDATE_TEMPLATE (a script entry beside another current one) the new template's.
template<class Npc> inline uint32_t localNpcMaxManaOf(const Npc& n,const LocalNpcSpellProfile& profile) {
    if(n.smartScriptEntry&&n.smartScriptEntry!=n.entry)if(const auto* t=localNpcTemplateMana(n.entry))return localNpcMaxMana(t->unitClass,t->manaModifier,n.level);
    return localNpcMaxMana(profile,n.level);
}
/// SpellInfo::CalcPowerCost for a creature caster: flat plus percentage of
/// its create mana, scaled by gtNPCManaCostScaler for SCALES_WITH_CREATURE_LEVEL.
inline uint32_t localNpcSpellManaCostScaled(bool costScales,uint32_t spellLevel,uint32_t level,uint32_t flat,uint32_t percent,uint32_t createMana) {
    static constexpr float scaler[100]={
#include "game/local_npc_spell_mana_scaler_generated.inc"
    };
    float cost=float(int32_t(flat)+int32_t(uint64_t(createMana)*percent/100));
    if(costScales&&spellLevel>=1&&spellLevel<=100&&level>=1&&level<=100)
        cost=float(int32_t(cost*(scaler[level-1]/scaler[spellLevel-1])));
    return cost>0?uint32_t(cost):0;
}
inline uint32_t localNpcSpellManaCost(const LocalNpcSpellProfile& profile,uint32_t level,uint32_t flat,uint32_t percent,uint32_t createMana) {
    return localNpcSpellManaCostScaled(profile.costScales!=0,profile.spellLevel,level,flat,percent,createMana);
}
/// 2.69: an entry-selected dummy effect the creature caster resolves:
/// TARGET_UNIT_NEARBY_ENTRY (mode 0: the nearest living creature of the
/// entries, 2D distance below `yards`, the caster included) or
/// TARGET_SRC_CASTER + TARGET_UNIT_SRC_AREA_ENTRY (mode 1: every living one
/// within `yards`, 2D). Spell::EffectDummy there only runs the target's
/// SmartAI SpellHit (the generator admits unscripted creatures only).
/// 3.29: mode 2 is TARGET_DEST_NEARBY_ENTRY's search for a summon destination
/// (the nearest, as mode 0); it hits nothing.
struct LocalNpcEntryHitDummy {uint32_t effect=0,mode=0;float yards=0;std::vector<uint32_t> entries;
    // the implicit-target conditions beside the entry rows (local_npc_entry_hit_filters_generated.inc), evaluated on
    // each candidate: CONDITION_OBJECT_ENTRY_GUID's spawn guids, CONDITION_AURA (carried / lacking), CONDITION_DISTANCE_TO the
    // caster (yards, ComparisonType 0 =, 1 >, 2 <, 3 >=, 4 <=).
    // P14 CONDITION_CREATURE_TYPE (0 none): the candidate's creature type; with no entries, any creature of the type.
    // P14 CONDITION_RELATION_TO the caster RELATION_OWNED_BY (the filter's type column bit 8): the caster's owned summon.
    std::vector<uint32_t> spawnGuids;uint32_t auraSpell=0,auraNegated=0,distYards=0,distCmp=0,creatureType=0;bool ownedByCaster=false;
    uint32_t aura2Spell=0,aura2Negated=0; // P14F2 a second CONDITION_AURA row (Incite Rage 29612: neither its own aura nor Exhausted 29650)
};
inline const std::vector<LocalNpcEntryHitDummy>* localNpcEntryHitDummies(uint32_t spell) {
    static const std::unordered_map<uint32_t,std::vector<LocalNpcEntryHitDummy>> table=[]{
        static constexpr uint32_t data[]={
#include "game/local_npc_entry_hit_dummies_generated.inc"
        };
        std::unordered_map<uint32_t,std::vector<LocalNpcEntryHitDummy>> out;
        for(size_t i=0;i+4<std::size(data)&&data[i]!=0xffffffffu;) {
            LocalNpcEntryHitDummy e;e.effect=data[i+1];e.mode=data[i+2];std::memcpy(&e.yards,&data[i+3],4);
            const uint32_t count=data[i+4];const uint32_t spell=data[i];i+=5;
            for(uint32_t k=0;k<count&&i<std::size(data);++k)e.entries.push_back(data[i++]);
            out[spell].push_back(std::move(e));
        }
        static constexpr uint32_t filters[]={ // 4.1714
#include "game/local_npc_entry_hit_filters_generated.inc"
        };
        for(size_t i=0;i+7<std::size(filters)&&filters[i]!=0xffffffffu;) {
            const uint32_t spell=filters[i],effect=filters[i+1],count=filters[i+7];
            std::vector<uint32_t> guids;
            for(uint32_t k=0;k<count&&i+8+k<std::size(filters);++k)guids.push_back(filters[i+8+k]);
            if(auto it=out.find(spell);it!=out.end())for(auto& e:it->second)if(e.effect==effect&&e.mode!=2) {
                e.auraSpell=filters[i+2];e.auraNegated=filters[i+3];e.distYards=filters[i+4];e.distCmp=filters[i+5];e.creatureType=filters[i+6]&0xffu;e.ownedByCaster=(filters[i+6]>>8)&1u;e.aura2Negated=(filters[i+6]>>9)&1u;e.aura2Spell=filters[i+6]>>16;e.spawnGuids=guids;
            }
            i+=8+count;
        }
        return out;
    }();
    const auto it=table.find(spell);
    return it==table.end()?nullptr:&it->second;
}
/// 4.1377 spell_linked_spell SPELL_LINK_HIT rows of the admitted creature spells (Spell::DoTriggersOnSpellHit):
/// every unit the spell hits loses the aura of a negative entry or casts a positive one on itself.
inline const std::vector<int32_t>* localNpcHitLinks(uint32_t spell) {
    static const std::unordered_map<uint32_t,std::vector<int32_t>> table=[]{
        static constexpr int32_t data[]={
#include "game/local_npc_hit_links_generated.inc"
        };
        std::unordered_map<uint32_t,std::vector<int32_t>> out;
        for(size_t i=0;i+1<std::size(data)&&data[i]!=0;) {
            const uint32_t spell=uint32_t(data[i]);const int32_t count=data[i+1];i+=2;
            for(int32_t k=0;k<count&&i<std::size(data);++k)out[spell].push_back(data[i++]);
        }
        return out;
    }();
    const auto it=table.find(spell);
    return it==table.end()?nullptr:&it->second;
}
/// P14 f7 spell_linked_spell SPELL_LINK_AURA self links of the admitted creature self buffs (Aura::HandleAuraSpecificMods): the aura
/// the holder casts on itself with the spell and loses with it - read as the spell's linked aura (npcLinkedSpellId).
inline uint32_t localNpcAuraLink(uint32_t spell) {
    static constexpr uint32_t data[]={
#include "game/local_npc_aura_links_generated.inc"
    };
    for(size_t i=0;i+1<std::size(data)&&data[i];i+=2)if(data[i]==spell)return data[i+1];
    return 0;
}
/// P14 f7 spell_linked_spell removal links of the admitted creature buffs: the self buff the holder casts when the aura goes.
inline uint32_t localNpcRemovalCast(uint32_t spell) {
    static constexpr uint32_t data[]={
#include "game/local_npc_removal_casts_generated.inc"
    };
    for(size_t i=0;i+1<std::size(data)&&data[i];i+=2)if(data[i]==spell)return data[i+1];
    return 0;
}
/// 3.29: the spell's entry-selected hits (modes 0 and 1; mode 2 selects a destination).
inline bool localNpcEntryHitsAny(uint32_t spell) {
    const auto* list=localNpcEntryHitDummies(spell);
    return list&&std::any_of(list->begin(),list->end(),[](const LocalNpcEntryHitDummy& e){return e.mode!=2;});
}
/// 4.1499 the spell carries an effect at TARGET_UNIT_PET (mode 4): Spell::CheckCast fails it without a pet.
inline bool localNpcEntryHitNeedsPet(uint32_t spell) {
    const auto* list=localNpcEntryHitDummies(spell);
    return list&&std::any_of(list->begin(),list->end(),[](const LocalNpcEntryHitDummy& e){return e.mode==kLocalEntryHitModePet;});
}
/// 3.29: the mode 2 row of the spell's effect `k`, if any.
inline const LocalNpcEntryHitDummy* localNpcEntryDest(uint32_t spell,uint32_t k) {
    const auto* list=localNpcEntryHitDummies(spell);
    if(!list)return nullptr;
    for(const auto& e:*list)if(e.mode==2&&e.effect==k)return &e;
    return nullptr;
}

}
