#pragma once

#include "game/local_outdoor_pvp.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace wowee::game {

// Wintergrasp of AzerothCore 4e80596 (game/Battlefield/Battlefield.cpp, Zones/BattlefieldWG.cpp/.h): the
// battlefield's clock (Battlefield::Update with CONFIG_WINTERGRASP_BATTLETIME 30 and NOBATTLETIME 150 minutes,
// grouping 15 minutes before), the defending team, the 32 destructible buildings of WGGameObjectBuilding (walls,
// keep towers, the fortress gate, the last door and the three southern towers) with GameObject::ModifyHealth's
// states, the six workshops (four capturable by their factory banners' capture points, two in the keep), the seven
// graveyards, the Titan Relic, the tower counters and their rewards, the ranks of PromotePlayer, the tenacity of
// UpdateTenacity, the vehicle counters and FillInitialWorldStates. Never saved by this header.
inline constexpr uint32_t kLocalWgMap = 571, kLocalWgZone = 4197;           // MAP_NORTHREND, AREA_WINTERGRASP
inline constexpr uint32_t kLocalWgBattleMs = 30u * 60u * 1000u;            // CONFIG_WINTERGRASP_BATTLETIME
inline constexpr uint32_t kLocalWgNoWarMs = 150u * 60u * 1000u;            // CONFIG_WINTERGRASP_NOBATTLETIME
inline constexpr uint32_t kLocalWgGroupingMs = 15u * 60u * 1000u;          // StartGroupingTimer
inline constexpr uint32_t kLocalWgSouthTowersBonusMs = 600000;             // all three southern towers: -10 min
inline constexpr std::array<uint32_t, 3> kLocalWgFactions = {1, 2, 35};   // WintergraspFaction
enum class LocalWgTeam : uint8_t { Alliance = 0, Horde = 1, Neutral = 2 };
inline constexpr LocalWgTeam localWgOther(LocalWgTeam t) {
    return t == LocalWgTeam::Alliance ? LocalWgTeam::Horde : t == LocalWgTeam::Horde ? LocalWgTeam::Alliance : LocalWgTeam::Neutral;
}

// WintergraspSpells.
inline constexpr uint32_t kLocalWgSpellRecruit = 37795, kLocalWgSpellCorporal = 33280, kLocalWgSpellLieutenant = 55629,
    kLocalWgSpellTenacity = 58549, kLocalWgSpellTenacityVehicle = 59911, kLocalWgSpellTowerControl = 62064,
    kLocalWgSpellSpiritualImmunity = 58729, kLocalWgSpellGreatHonor = 58555, kLocalWgSpellGreaterHonor = 58556,
    kLocalWgSpellGreatestHonor = 58557, kLocalWgSpellVictoryReward = 56902, kLocalWgSpellDefeatReward = 58494,
    kLocalWgSpellDamagedTower = 59135, kLocalWgSpellDestroyedTower = 59136, kLocalWgSpellDamagedBuilding = 59201,
    kLocalWgSpellIntactBuilding = 59203, kLocalWgSpellEssence = 58045, kLocalWgSpellRestrictedFlight = 58730,
    kLocalWgSpellHordeFactoryPhase = 56618, kLocalWgSpellAllianceFactoryPhase = 56617,
    kLocalWgSpellHordeControlPhase = 55773, kLocalWgSpellAllianceControlPhase = 55774;

// zone_wintergrasp.cpp's workshop vehicles: the Demolisher Engineers (npc_wg_demolisher_engineer: the Goblin
// Mechanic builds for the Horde, the Gnomish Engineer for the Alliance), their gossip options (0 catapult, 1
// demolisher, 2 siege engine) and the Build spells the Force spells make the player cast (5 s, SpellCastTimes 6),
// which summon the vehicle at the Wintergrasp Control Arms within 12 yd (TARGET_DEST_NEARBY_ENTRY, conditions
// 13/1 -> 27852) and board the caster (spell_wintergrasp_create_vehicle).
inline constexpr uint32_t kLocalWgGoblinMechanic = 30400, kLocalWgGnomishEngineer = 30499;
inline constexpr uint32_t kLocalWgCatapult = 27881, kLocalWgDemolisher = 28094, kLocalWgSiegeEngineAlliance = 28312,
    kLocalWgSiegeEngineHorde = 32627;
inline constexpr uint32_t kLocalWgBuildCatapult = 56663, kLocalWgBuildDemolisher = 56575,
    kLocalWgBuildSiegeEngineAlliance = 56661, kLocalWgBuildSiegeEngineHorde = 61408;
inline constexpr uint32_t kLocalWgBuildCastMs = 5000;
inline constexpr float kLocalWgBuildRadius = 12.f;
struct LocalWgBuildSpell { uint32_t spell, vehicle; };
inline constexpr std::array<LocalWgBuildSpell, 4> kLocalWgBuildSpells = {{
    {kLocalWgBuildCatapult, kLocalWgCatapult}, {kLocalWgBuildDemolisher, kLocalWgDemolisher},
    {kLocalWgBuildSiegeEngineAlliance, kLocalWgSiegeEngineAlliance}, {kLocalWgBuildSiegeEngineHorde, kLocalWgSiegeEngineHorde}}};
inline constexpr const LocalWgBuildSpell* localWgBuildSpell(uint32_t spell) {
    for (const auto& b : kLocalWgBuildSpells) if (b.spell == spell) return &b;
    return nullptr;
}
inline constexpr bool localWgVehicleEntry(uint32_t entry) {
    return entry == kLocalWgCatapult || entry == kLocalWgDemolisher || entry == kLocalWgSiegeEngineAlliance ||
        entry == kLocalWgSiegeEngineHorde;
}
// npc_wg_demolisher_engineer::OnGossipSelect: the option's Build spell (the siege engine by the player's team).
inline constexpr uint32_t localWgBuildSpellFor(uint32_t option, LocalWgTeam team) {
    return option == 0 ? kLocalWgBuildCatapult : option == 1 ? kLocalWgBuildDemolisher :
        option == 2 ? (team == LocalWgTeam::Alliance ? kLocalWgBuildSiegeEngineAlliance : kLocalWgBuildSiegeEngineHorde) : 0;
}
// The six Wintergrasp Control Arms (creature 131742 .. 131747).
inline constexpr std::array<std::array<float, 3>, 6> kLocalWgControlArms = {{
    {5390.03f, 2986.35f, 420.02f}, {5388.67f, 2719.09f, 419.795f}, {4954.07f, 3384.55f, 387.608f},
    {4950.36f, 2390.4f, 330.928f}, {4355.35f, 3301.58f, 382.833f}, {4360.53f, 2347.42f, 386.68f}}};
// npc_wg_siege_machine::CanControlVehicle: a Lieutenant drives every vehicle, a Corporal the catapult.
inline constexpr bool localWgCanControl(uint32_t entry, bool corporal, bool lieutenant) {
    return lieutenant || (entry == kLocalWgCatapult && corporal);
}

// WorldStateDefines.h.
inline constexpr uint32_t kLocalWgWsVehicleH = 3490, kLocalWgWsMaxVehicleH = 3491, kLocalWgWsVehicleA = 3680,
    kLocalWgWsMaxVehicleA = 3681, kLocalWgWsShow = 3710, kLocalWgWsClock = 3781, kLocalWgWsActive = 3801,
    kLocalWgWsDefender = 3802, kLocalWgWsAttacker = 3803, kLocalWgWsControl = 3804, kLocalWgWsHordeKeepCaptured = 4022,
    kLocalWgWsAllianceKeepCaptured = 4023, kLocalWgWsHordeKeepDefended = 4024, kLocalWgWsAllianceKeepDefended = 4025,
    kLocalWgWsClockTexts = 4354, kLocalWgWsIconActive = 4375;

// WintergraspGameObjectState: the map icons of a building or workshop.
enum class LocalWgObjectState : uint8_t {
    None, NeutralIntact, NeutralDamage, NeutralDestroy, HordeIntact, HordeDamage, HordeDestroy,
    AllianceIntact, AllianceDamage, AllianceDestroy,
};
// WintergraspGameObjectBuildingType.
enum class LocalWgBuildingType : uint8_t { Door, TitanRelic, Wall, DoorLast, KeepTower, Tower };
struct LocalWgPosition { float x, y, z, orientation; };
// BattlefieldWG's script-spawned creatures (generated from BattlefieldWG.h): the keep's pairs (WGKeepNPC,
// the defenders' shown), the camps' (WGOutsideNPC, the attackers' shown), the southern towers' guards
// (AttackTowers, the attackers' shown), the keep's turrets (WGTurret) and the towers' cannons (TowerCannon), the
// Wintergrasp Tower Cannon 28366 shown in the war only. SpawnCreature gives a team's creature BattlefieldFactions.
struct LocalWgCreaturePair { float x, y, z, orientation; uint32_t horde, alliance; };
struct LocalWgTowerCreature { uint32_t tower; float x, y, z, orientation; uint32_t horde, alliance; };
struct LocalWgTowerCannon { uint32_t tower; float x, y, z, orientation; };
#include "game/local_wintergrasp_creatures_generated.inc"
// npc_wg_quest_giver's quests by side (zone_wintergrasp.cpp): {quest, team, attacker, the defenders' pooled
// quest an attackers' double needs spawned (sPoolMgr->IsSpawnedObject<Quest>) or 0}.
struct LocalWgSideQuest { uint32_t quest; LocalWgTeam team; bool attacker; uint32_t poolDouble; };
inline constexpr std::array<LocalWgSideQuest, 26> kLocalWgSideQuests = {{
    {13199, LocalWgTeam::Horde, true, 13193}, {13202, LocalWgTeam::Horde, true, 13192}, {13180, LocalWgTeam::Horde, true, 0},
    {13200, LocalWgTeam::Horde, true, 13191}, {13201, LocalWgTeam::Horde, true, 13194}, {13223, LocalWgTeam::Horde, true, 0},
    {13193, LocalWgTeam::Horde, false, 0}, {13192, LocalWgTeam::Horde, false, 0}, {13178, LocalWgTeam::Horde, false, 0},
    {13191, LocalWgTeam::Horde, false, 0}, {13194, LocalWgTeam::Horde, false, 0}, {13539, LocalWgTeam::Horde, false, 0},
    {13185, LocalWgTeam::Horde, false, 0},
    {13196, LocalWgTeam::Alliance, true, 13154}, {13198, LocalWgTeam::Alliance, true, 13153}, {13179, LocalWgTeam::Alliance, true, 0},
    {13222, LocalWgTeam::Alliance, true, 0}, {13195, LocalWgTeam::Alliance, true, 13156}, {13197, LocalWgTeam::Alliance, true, 236},
    {13154, LocalWgTeam::Alliance, false, 0}, {13153, LocalWgTeam::Alliance, false, 0}, {13177, LocalWgTeam::Alliance, false, 0},
    {13538, LocalWgTeam::Alliance, false, 0}, {13186, LocalWgTeam::Alliance, false, 0}, {13156, LocalWgTeam::Alliance, false, 0},
    {236, LocalWgTeam::Alliance, false, 0},
}};
// BattlefieldWG's quest credits (BattlefieldWG.h): Victory in Wintergrasp (OnBattleEnd's AreaExploredOrEventHappens for
// the defenders: Alliance 13181, Horde 13183) and the KilledMonsterCredit markers.
inline constexpr uint32_t kLocalWgQuestVictoryAlliance = 13181, kLocalWgQuestVictoryHorde = 13183,
    kLocalWgCreditSouthernTowerKill = 35074, kLocalWgCreditVehicleProtected = 31284, kLocalWgCreditPvpKillVehicle = 31093,
    kLocalWgCreditPvpKillHorde = 39019, kLocalWgCreditPvpKillAlliance = 31086;
inline constexpr uint32_t kLocalWgTowerCannonEntry = 28366;
// IsKeepNpc: the keep creatures whose death counts for HandleKill as a character's does.
inline constexpr bool localWgKeepNpc(uint32_t entry) {
    switch (entry) {
        case 30739: case 30740: case 31102: case 31052: case 32296: case 32294: case 31101: case 31051: case 39173:
        case 39172: case 31091: case 31036: case 31151: case 31153: case 15350: case 15351: case 31106: case 31108:
        case 31053: case 31054: case 31107: case 31109: return true;
        default: return false;
    }
}
// WGPortalDefenderData: the Defender's Portals (190763, a SPELLCASTER of 54640, which BattlefieldWG leaves
// without effect: Spell::EffectScriptEffect handles 54640 for Strand of the Ancients only) and the two Vehicle
// Teleporters (192951, go_wg_vehicle_teleporter), in the defenders' faction.
inline constexpr uint32_t kLocalWgDefenderPortalEntry = 190763, kLocalWgVehicleTeleporterEntry = 192951;
struct LocalWgTeleporter { uint32_t entry; LocalWgPosition at; };
inline constexpr std::array<LocalWgTeleporter, 12> kLocalWgTeleporters = {{
    {190763, {5153.41f, 2901.35f, 409.191f, -0.069f}}, {190763, {5268.70f, 2666.42f, 409.099f, -0.715f}},
    {190763, {5197.05f, 2944.81f, 409.191f, 2.3387f}}, {190763, {5196.67f, 2737.34f, 409.189f, -2.932f}},
    {190763, {5314.58f, 3055.85f, 408.862f, 0.5410f}}, {190763, {5391.28f, 2828.09f, 418.675f, -2.164f}},
    {190763, {5153.93f, 2781.67f, 409.246f, 1.6580f}}, {190763, {5311.44f, 2618.93f, 409.092f, -2.373f}},
    {190763, {5269.21f, 3013.84f, 408.828f, -1.762f}}, {190763, {5401.62f, 2853.66f, 418.674f, 2.6354f}},
    {192951, {5314.51f, 2703.69f, 408.550f, -0.890f}}, {192951, {5316.25f, 2977.04f, 408.539f, -0.820f}}}};
inline constexpr std::array<uint32_t, 2> kLocalWgBattlefieldFactions = {1732, 1735};  // BattlefieldFactions
// UpdateTurretAttack: the keep towers' cannons fire for the defenders, the southern towers' for the attackers.
inline constexpr bool localWgKeepTower(uint32_t entry) {
    return entry == 190221 || entry == 190373 || entry == 190377 || entry == 190378;
}
// WGGameObjectBuilding with GAMEOBJECT_TYPE_DESTRUCTIBLE_BUILDING's intactNumHits / damagedNumHits.
struct LocalWgBuildingTemplate {
    uint32_t entry, worldState; LocalWgPosition at; LocalWgBuildingType type; uint32_t intactNumHits, damagedNumHits;
};
inline constexpr size_t kLocalWgBuildingCount = 32;
inline constexpr std::array<LocalWgBuildingTemplate, kLocalWgBuildingCount> kLocalWgBuildings = {{
    {190219, 3749, {5371.46f, 3047.47f, 407.571f, 3.14159f}, LocalWgBuildingType::Wall, 50000, 50000},
    {190220, 3750, {5331.26f, 3047.1f, 407.923f, 0.052359f}, LocalWgBuildingType::Wall, 50000, 50000},
    {191795, 3764, {5385.84f, 2909.49f, 409.713f, 0.00872f}, LocalWgBuildingType::Wall, 50000, 50000},
    {191796, 3772, {5384.45f, 2771.84f, 410.27f, 3.14159f}, LocalWgBuildingType::Wall, 50000, 50000},
    {191799, 3762, {5371.44f, 2630.61f, 408.816f, 3.13286f}, LocalWgBuildingType::Wall, 50000, 50000},
    {191800, 3766, {5301.84f, 2909.09f, 409.866f, 0.008724f}, LocalWgBuildingType::Wall, 50000, 50000},
    {191801, 3770, {5301.06f, 2771.41f, 409.901f, 3.14159f}, LocalWgBuildingType::Wall, 50000, 50000},
    {191802, 3751, {5280.2f, 2995.58f, 408.825f, 1.61443f}, LocalWgBuildingType::Wall, 50000, 50000},
    {191803, 3752, {5279.14f, 2956.02f, 408.604f, 1.5708f}, LocalWgBuildingType::Wall, 50000, 50000},
    {191804, 3767, {5278.69f, 2882.51f, 409.539f, 1.5708f}, LocalWgBuildingType::Wall, 50000, 50000},
    {191806, 3769, {5279.5f, 2798.94f, 409.998f, 1.5708f}, LocalWgBuildingType::Wall, 50000, 50000},
    {191807, 3759, {5279.94f, 2724.77f, 409.945f, 1.56207f}, LocalWgBuildingType::Wall, 26000, 26000},
    {191808, 3760, {5279.6f, 2683.79f, 409.849f, 1.55334f}, LocalWgBuildingType::Wall, 50000, 50000},
    {191809, 3761, {5330.96f, 2630.78f, 409.283f, 3.13286f}, LocalWgBuildingType::Wall, 50000, 50000},
    {190369, 3753, {5256.08f, 2933.96f, 409.357f, 3.13286f}, LocalWgBuildingType::Wall, 50000, 50000},
    {190370, 3758, {5257.46f, 2747.33f, 409.743f, -3.13286f}, LocalWgBuildingType::Wall, 50000, 50000},
    {190371, 3754, {5214.96f, 2934.09f, 409.19f, -0.008724f}, LocalWgBuildingType::Wall, 50000, 50000},
    {190372, 3757, {5215.82f, 2747.57f, 409.188f, -3.13286f}, LocalWgBuildingType::Wall, 50000, 50000},
    {190374, 3755, {5162.27f, 2883.04f, 410.256f, 1.57952f}, LocalWgBuildingType::Wall, 50000, 50000},
    {190376, 3756, {5163.72f, 2799.84f, 409.227f, 1.57952f}, LocalWgBuildingType::Wall, 50000, 50000},
    {190221, 3711, {5281.15f, 3044.59f, 407.843f, 3.11539f}, LocalWgBuildingType::KeepTower, 40000, 40000},
    {190373, 3713, {5163.76f, 2932.23f, 409.19f, 3.12412f}, LocalWgBuildingType::KeepTower, 40000, 40000},
    {190377, 3714, {5166.4f, 2748.37f, 409.188f, -1.5708f}, LocalWgBuildingType::KeepTower, 40000, 40000},
    {190378, 3712, {5281.19f, 2632.48f, 409.099f, -1.58825f}, LocalWgBuildingType::KeepTower, 40000, 40000},
    {191797, 3765, {5343.29f, 2908.86f, 409.576f, 0.008724f}, LocalWgBuildingType::Wall, 50000, 50000},
    {191798, 3771, {5342.72f, 2771.39f, 409.625f, 3.14159f}, LocalWgBuildingType::Wall, 50000, 50000},
    {191805, 3768, {5279.13f, 2840.8f, 409.783f, 1.57952f}, LocalWgBuildingType::Wall, 50000, 50000},
    {190356, 3704, {4557.17f, 3623.94f, 395.883f, 1.67552f}, LocalWgBuildingType::Tower, 5000, 25000},
    {190357, 3705, {4398.17f, 2822.5f, 405.627f, -3.12412f}, LocalWgBuildingType::Tower, 5000, 25000},
    {190358, 3706, {4459.1f, 1944.33f, 434.991f, -2.00276f}, LocalWgBuildingType::Tower, 5000, 25000},
    {190375, 3763, {5162.99f, 2841.23f, 410.162f, -3.13286f}, LocalWgBuildingType::Door, 50000, 50000},
    {191810, 3773, {5397.11f, 2841.54f, 425.899f, 3.14159f}, LocalWgBuildingType::DoorLast, 15000, 15000},
}};
inline constexpr uint32_t kLocalWgTitanRelicEntry = 192829;
inline constexpr LocalWgPosition kLocalWgTitanRelic = {5440.37890625f, 2840.493408203125f, 430.2816162109375f, 4.45059061050415039f};
inline constexpr size_t kLocalWgAttackTowers = 3; // WG_MAX_ATTACKTOWERS

// WorkshopsData and the factory banners (GAMEOBJECT_TYPE_CAPTURE_POINT 29: radius 80, worldstates 3501 / 3502 /
// 3508, neutral 80 %, 60 / 120 s) of the four capturable workshops; the keep's two belong to the defenders.
inline constexpr size_t kLocalWgWorkshopCount = 6, kLocalWgCapturableWorkshops = 4;
enum class LocalWgWorkshopId : uint8_t { NE, NW, SE, SW, KeepEast, KeepWest };
struct LocalWgWorkshopTemplate { uint32_t worldState, bannerEntry; LocalWgPosition banner; };
inline constexpr std::array<LocalWgWorkshopTemplate, kLocalWgWorkshopCount> kLocalWgWorkshops = {{
    {3701, 190475, {4949.34f, 2432.59f, 320.177f, 1.38621f}},
    {3700, 190487, {4948.52f, 3342.34f, 376.875f, 4.40057f}},
    {3703, 194959, {4398.08f, 2356.5f, 376.19f, 0.525406f}},
    {3702, 194962, {4390.78f, 3304.09f, 372.429f, 6.09702f}},
    {3699, 0, {0, 0, 0, 0}},
    {3698, 0, {0, 0, 0, 0}},
}};
inline constexpr LocalOpvpCapturePointTemplate kLocalWgFactoryBanner = {0, kLocalWgMap, 0, 0, 0, 80, 3501, 3502, 3508, 80, 60, 120};
inline constexpr uint32_t kLocalWgVehiclesPerWorkshop = 4;

// WGGraveyard: the four workshops', the keep's and each team's own, their game_graveyard ids and the team that
// holds them before any war (NEUTRAL: the workshop's owner or the defenders).
inline constexpr size_t kLocalWgGraveyardCount = 7;
enum class LocalWgGraveyardId : uint8_t { WorkshopNE, WorkshopNW, WorkshopSE, WorkshopSW, Keep, Horde, Alliance };
struct LocalWgGraveyardTemplate { uint32_t id; LocalWgPosition at; LocalWgTeam startControl; };
inline constexpr std::array<LocalWgGraveyardTemplate, kLocalWgGraveyardCount> kLocalWgGraveyards = {{
    {1329, {5104.750f, 2300.940f, 368.579f, 0.733038f}, LocalWgTeam::Neutral},
    {1330, {5099.120f, 3466.036f, 368.484f, 5.317802f}, LocalWgTeam::Neutral},
    {1333, {4314.648f, 2408.522f, 392.642f, 6.268125f}, LocalWgTeam::Neutral},
    {1334, {4331.716f, 3235.695f, 390.251f, 0.008500f}, LocalWgTeam::Neutral},
    {1285, {5537.986f, 2897.493f, 517.057f, 4.819249f}, LocalWgTeam::Neutral},
    {1331, {5032.454f, 3711.382f, 372.468f, 3.971623f}, LocalWgTeam::Horde},
    {1332, {5140.790f, 2179.120f, 390.950f, 1.972220f}, LocalWgTeam::Alliance},
}};
// OnPlayerJoinWar's teleports: the defenders into the keep, the attackers to their team's camp.
inline constexpr LocalWgPosition kLocalWgDefenderEntrance = {5345.f, 2842.f, 410.f, 3.14f};
inline constexpr std::array<LocalWgPosition, 2> kLocalWgAttackerEntrances = {{
    {5101.284f, 2186.564f, 365.549f, 3.812f}, {5025.857422f, 3674.628906f, 362.737122f, 4.135169f}}};

enum class LocalWgRank : uint8_t { None, Recruit, Corporal, Lieutenant };
enum class LocalWgEventKind : uint8_t {
    GroupingStarted,      // OnStartGrouping: the war's invitations, 15 minutes before
    BattleStarted,        // StartBattle / OnBattleStart
    BattleEnded,          // EndBattle / OnBattleEnd (team = the new defenders, attackerVictory: by the relic)
    BuildingDamaged,      // BfWGGameObjectBuilding::Damaged (index = building)
    BuildingDestroyed,    // ::Destroyed
    SouthTowersFallen,    // all three: ten minutes off the clock
    RelicInteractable,    // the last door fell
    WorkshopChanged,      // WGWorkshop::GiveControlTo (index = workshop, team = new owner or Neutral)
    GraveyardChanged,     // BfGraveyard::GiveControlTo (index = graveyard)
    Promoted,             // PromotePlayer reached Corporal / Lieutenant (player, rank)
    TenacityChanged,      // UpdateTenacity's new stack (team, stack)
};
struct LocalWgEvent {
    LocalWgEventKind kind;
    uint8_t index = 0;
    LocalWgTeam team = LocalWgTeam::Neutral;
    bool attackerVictory = false;
    uint64_t player = 0;
    int32_t value = 0;
};
struct LocalWgBuilding {
    uint32_t health = 0, maxHealth = 0;
    LocalWgTeam team = LocalWgTeam::Neutral;
    LocalWgObjectState state = LocalWgObjectState::None;
    bool damaged = false, destroyed = false;
    bool operator==(const LocalWgBuilding&) const = default;
};
struct LocalWgWorkshop {
    LocalWgTeam team = LocalWgTeam::Neutral;
    LocalWgObjectState state = LocalWgObjectState::None;
    bool operator==(const LocalWgWorkshop&) const = default;
};
// The reward spells OnBattleEnd casts on one participant (each repeated `count` times).
struct LocalWgRewardSpell { uint32_t spellId; uint8_t count; };
struct LocalWgPlayerState {
    uint64_t guid = 0;
    LocalWgTeam team = LocalWgTeam::Neutral;
    LocalWgRank rank = LocalWgRank::None;
    uint8_t stacks = 0; // the rank aura's stacks
};

class LocalWintergrasp {
public:
    // SetupBattlefield: no war, the given defenders and clock; the graveyards and workshops as between wars.
    void setup(LocalWgTeam defender, uint32_t timerMs = kLocalWgNoWarMs) {
        *this = LocalWintergrasp();
        defender_ = defender == LocalWgTeam::Horde ? LocalWgTeam::Horde : LocalWgTeam::Alliance;
        timer_ = timerMs;
        for (size_t i = 0; i < kLocalWgGraveyardCount; ++i) {
            const auto start = kLocalWgGraveyards[i].startControl;
            graveyards_[i] = start != LocalWgTeam::Neutral ? start : workshopTemplateTeam(i);
        }
        for (size_t i = 0; i < kLocalWgWorkshopCount; ++i) giveWorkshop(i, workshopTemplateTeam(i), true);
        for (size_t i = 0; i < kLocalWgBuildingCount; ++i) {
            auto& b = buildings_[i];
            b.maxHealth = b.health = kLocalWgBuildings[i].intactNumHits + kLocalWgBuildings[i].damagedNumHits;
            b.team = buildingTeam(i);
        }
        for (size_t i = 0; i < kLocalWgCapturableWorkshops; ++i) resetBanner(i);
        updateVehicleMax();
        ready_ = true;
        events_.clear();
    }

    // Battlefield::Update: the clock starts and ends the wars; grouping 15 minutes before; the factory banners
    // move with the players at them during the war. `bannerPlayers[i]` counts {Alliance, Horde} in a banner's
    // radius (players with outdoor PvP active).
    bool advance(uint32_t diff, const std::array<std::array<uint32_t, 2>, kLocalWgCapturableWorkshops>& bannerPlayers = {}) {
        if (!ready_) return false;
        bool changed = false;
        if (timer_ <= diff) {
            if (active_) endBattle(true); else startBattle();
            changed = true;
        } else timer_ -= diff;
        if (!active_ && !startGrouping_ && timer_ <= kLocalWgGroupingMs) {
            startGrouping_ = true;
            events_.push_back({LocalWgEventKind::GroupingStarted});
            changed = true;
        }
        if (active_)
            for (size_t i = 0; i < kLocalWgCapturableWorkshops; ++i) {
                bool valueChanged = false, teamChanged = false;
                const auto oldTeam = banners_[i].team;
                if (banners_[i].update(diff, bannerPlayers[i][0], bannerPlayers[i][1], valueChanged, teamChanged)) changed = true;
                // WintergraspCapturePoint::ChangeTeam -> LinkedWorkshop->GiveControlTo(Team, false).
                if (teamChanged || banners_[i].team != oldTeam) { giveWorkshop(i, LocalWgTeam(banners_[i].team), false); changed = true; }
                changed = changed || valueChanged;
            }
        return changed;
    }

    // GameObject::ModifyHealth of a destructible building by a source of the other team during the war:
    // GO_DESTRUCTIBLE_DAMAGED at damagedNumHits, DESTROYED at 0, with their events (ProcessEvent).
    bool damageBuilding(size_t index, uint32_t damage, LocalWgTeam source) {
        if (!active_ || index >= kLocalWgBuildingCount || !damage || source == LocalWgTeam::Neutral) return false;
        auto& b = buildings_[index];
        if (source == b.team || !b.health) return false;
        b.health = damage >= b.health ? 0 : b.health - damage;
        if (!b.damaged && b.health <= kLocalWgBuildings[index].damagedNumHits) { b.damaged = true; damaged(index); }
        if (!b.destroyed && !b.health) { b.destroyed = true; destroyed(index); }
        return true;
    }

    // ProcessEvent on the Titan Relic: an attacker ends the war once the last door fell; before, the relic only
    // respawns.
    bool useRelic(LocalWgTeam team) {
        if (!active_ || team != attacker() || !relicInteractable_) return false;
        endBattle(false);
        return true;
    }

    // HandleKill: a kill of a player, a keep creature or a tower cannon promotes every member of the killer's
    // team in the war within 40 yd of the killer (`nearby`, the killer included).
    void handleKill(const std::vector<uint64_t>& nearby) { for (const auto guid : nearby) promote(guid); }
    // PromotePlayer: Recruit stacks to 5, then Corporal; Corporal stacks to 5, then Lieutenant.
    void promote(uint64_t guid) {
        if (!active_) return;
        auto* p = player(guid);
        if (!p) return;
        if (p->rank == LocalWgRank::Recruit) {
            if (p->stacks >= 5) { p->rank = LocalWgRank::Corporal; p->stacks = 1; events_.push_back({LocalWgEventKind::Promoted, 0, p->team, false, guid, 2}); }
            else ++p->stacks;
        } else if (p->rank == LocalWgRank::Corporal) {
            if (p->stacks >= 5) { p->rank = LocalWgRank::Lieutenant; p->stacks = 1; events_.push_back({LocalWgEventKind::Promoted, 0, p->team, false, guid, 3}); }
            else ++p->stacks;
        }
    }

    // OnPlayerJoinWar: the ranks start again at Recruit; the tower control stacks (attackers: 3 - broken
    // southern towers; defenders: the broken ones). Returns the tower control stack.
    uint8_t joinWar(uint64_t guid, LocalWgTeam team) {
        if (!active_ || !guid || team == LocalWgTeam::Neutral) return 0;
        leaveWar(guid);
        players_.push_back({guid, team, LocalWgRank::Recruit, 1});
        tenacityDirty_ = true;
        if (team == attacker()) return brokenTowersAtt_ < 3 ? uint8_t(3 - brokenTowersAtt_) : 0;
        return uint8_t(brokenTowersAtt_);
    }
    // OnPlayerLeaveWar.
    void leaveWar(uint64_t guid) {
        const auto before = players_.size();
        std::erase_if(players_, [&](const auto& p) { return p.guid == guid; });
        if (players_.size() != before) tenacityDirty_ = true;
    }
    // The war's 10 s tenacity pass (first after 20 s): only when someone joined or left.
    bool tenacityPassDue() const { return tenacityDirty_; }
    // UpdateTenacity: the stack of the outnumbered team ((more / fewer - 1) * 4, at most 20), positive for the
    // Alliance. Returns whether the stack changed.
    bool updateTenacity() {
        tenacityDirty_ = false;
        const auto a = count(LocalWgTeam::Alliance), h = count(LocalWgTeam::Horde);
        int32_t stack = 0;
        if (a && h) {
            if (a < h) stack = int32_t((float(h) / float(a) - 1.0f) * 4.0f);
            else if (a > h) stack = int32_t((1.0f - float(a) / float(h)) * 4.0f);
        }
        if (stack == tenacity_) return false;
        tenacity_ = stack;
        const auto team = stack > 0 ? LocalWgTeam::Alliance : stack < 0 ? LocalWgTeam::Horde : LocalWgTeam::Neutral;
        events_.push_back({LocalWgEventKind::TenacityChanged, 0, team, false, 0, std::min(std::abs(stack), 20)});
        return true;
    }
    // GetHonorBuff.
    static uint32_t honorBuff(int32_t stack) {
        if (stack < 5) return 0;
        if (stack < 10) return kLocalWgSpellGreatHonor;
        if (stack < 15) return kLocalWgSpellGreaterHonor;
        return kLocalWgSpellGreatestHonor;
    }

    // The vehicle counters (OnCreatureCreate / FindAndRemoveVehicleFromList): a team may build while its count
    // stays below 4 per workshop it holds.
    bool canBuildVehicle(LocalWgTeam team) const {
        if (team == LocalWgTeam::Neutral) return false;
        const auto t = size_t(team);
        return vehicles_[t] < maxVehicles_[t];
    }
    bool vehicleBuilt(LocalWgTeam team) { if (!canBuildVehicle(team)) return false; ++vehicles_[size_t(team)]; return true; }
    void vehicleLost(LocalWgTeam team) { if (team != LocalWgTeam::Neutral && vehicles_[size_t(team)]) --vehicles_[size_t(team)]; }

    // OnBattleEnd's rewards for one participant, from the counters as the reference reads them (the defenders'
    // damaged count is the attack towers' damaged one, the attackers' "broken" one the intact one).
    std::vector<LocalWgRewardSpell> rewards(LocalWgTeam team, bool endByTimer) const {
        std::vector<LocalWgRewardSpell> out;
        if (!lastEnd_.valid || team == LocalWgTeam::Neutral) return out;
        const auto& e = lastEnd_;
        if (team == e.defender) {
            out.push_back({kLocalWgSpellEssence, 1});
            out.push_back({kLocalWgSpellVictoryReward, 1});
            if (e.damagedDef) out.push_back({endByTimer ? kLocalWgSpellDamagedTower : kLocalWgSpellDamagedBuilding, e.damagedDef});
            if (e.brokenDef) out.push_back({endByTimer ? kLocalWgSpellDestroyedTower : kLocalWgSpellIntactBuilding, e.brokenDef});
        } else {
            out.push_back({kLocalWgSpellDefeatReward, 1});
            if (e.damagedAtt) out.push_back({endByTimer ? kLocalWgSpellDamagedBuilding : kLocalWgSpellDamagedTower, e.damagedAtt});
            if (e.brokenAtt) out.push_back({endByTimer ? kLocalWgSpellIntactBuilding : kLocalWgSpellDestroyedTower, e.brokenAtt});
        }
        return out;
    }

    // FillInitialWorldStates (the clocks as the game time of the end; `nowSeconds` is that game time).
    std::vector<std::pair<uint32_t, uint32_t>> worldStates(uint32_t nowSeconds, std::array<uint32_t, 4> keepCounts = {}) const {
        std::vector<std::pair<uint32_t, uint32_t>> out;
        if (!ready_) return out;
        const uint32_t timer = timer_ / 1000;
        const bool icon = timer < 15 * 60 || active_;
        out.push_back({kLocalWgWsAttacker, uint32_t(attacker())});
        out.push_back({kLocalWgWsDefender, uint32_t(defender_)});
        out.push_back({kLocalWgWsActive, active_ ? 0u : 1u});
        out.push_back({kLocalWgWsShow, active_ ? 1u : 0u});
        out.push_back({kLocalWgWsControl, defender_ == LocalWgTeam::Alliance ? 2u : 1u});
        out.push_back({kLocalWgWsIconActive, icon ? 1u : 0u});
        out.push_back({kLocalWgWsClock, nowSeconds + timer});
        out.push_back({kLocalWgWsClockTexts, nowSeconds + timer});
        out.push_back({kLocalWgWsVehicleH, vehicles_[1]});
        out.push_back({kLocalWgWsMaxVehicleH, maxVehicles_[1]});
        out.push_back({kLocalWgWsVehicleA, vehicles_[0]});
        out.push_back({kLocalWgWsMaxVehicleA, maxVehicles_[0]});
        out.push_back({kLocalWgWsAllianceKeepDefended, keepCounts[0]});
        out.push_back({kLocalWgWsHordeKeepCaptured, keepCounts[1]});
        out.push_back({kLocalWgWsHordeKeepDefended, keepCounts[2]});
        out.push_back({kLocalWgWsAllianceKeepCaptured, keepCounts[3]});
        for (size_t i = 0; i < kLocalWgBuildingCount; ++i) out.push_back({kLocalWgBuildings[i].worldState, uint32_t(buildings_[i].state)});
        for (size_t i = 0; i < kLocalWgWorkshopCount; ++i) out.push_back({kLocalWgWorkshops[i].worldState, uint32_t(workshops_[i].state)});
        return out;
    }

    // GetData(areaId) for SpellArea::IsFitToRequirements of the factory phase spells: the team of the
    // workshop graveyard of the Sunken Ring, the Broken Temple (and the Chilled Quagmire with it), Westspark and
    // Eastspark; Neutral elsewhere.
    LocalWgTeam areaControl(uint32_t area) const {
        if (area == 4589) area = 4539;  // AREA_THE_CHILLED_QUAGMIRE -> AREA_THE_BROKEN_TEMPLE
        switch (area) {
            case 4538: return graveyards_[size_t(LocalWgGraveyardId::WorkshopNE)];
            case 4539: return graveyards_[size_t(LocalWgGraveyardId::WorkshopNW)];
            case 4611: return graveyards_[size_t(LocalWgGraveyardId::WorkshopSW)];
            case 4612: return graveyards_[size_t(LocalWgGraveyardId::WorkshopSE)];
            default: return LocalWgTeam::Neutral;
        }
    }

    // GetClosestGraveyard (Battlefield::GetClosestGraveyard): the nearest graveyard the team controls.
    int closestGraveyard(LocalWgTeam team, float x, float y, float z) const {
        int best = -1; float bestDist = 0;
        for (size_t i = 0; i < kLocalWgGraveyardCount; ++i) {
            if (graveyards_[i] != team) continue;
            const auto& g = kLocalWgGraveyards[i].at;
            const float d = std::sqrt((g.x - x) * (g.x - x) + (g.y - y) * (g.y - y) + (g.z - z) * (g.z - z));
            if (best < 0 || d < bestDist) { best = int(i); bestDist = d; }
        }
        return best;
    }

    std::vector<LocalWgEvent> drainEvents() { auto out = std::move(events_); events_.clear(); return out; }
    bool ready() const { return ready_; }
    bool warTime() const { return active_; }
    bool grouping() const { return startGrouping_; }
    uint32_t timer() const { return timer_; }
    LocalWgTeam defender() const { return defender_; }
    LocalWgTeam attacker() const { return localWgOther(defender_); }
    bool relicInteractable() const { return relicInteractable_; }
    int32_t tenacity() const { return tenacity_; }
    uint32_t intactTowersAtt() const { return intactTowersAtt_; }
    uint32_t damagedTowersAtt() const { return damagedTowersAtt_; }
    uint32_t brokenTowersAtt() const { return brokenTowersAtt_; }
    std::array<uint32_t, 2> vehicles() const { return vehicles_; }
    std::array<uint32_t, 2> maxVehicles() const { return maxVehicles_; }
    const std::array<LocalWgBuilding, kLocalWgBuildingCount>& buildings() const { return buildings_; }
    const std::array<LocalWgWorkshop, kLocalWgWorkshopCount>& workshops() const { return workshops_; }
    const std::array<LocalWgTeam, kLocalWgGraveyardCount>& graveyards() const { return graveyards_; }
    const std::array<LocalOpvpCapturePoint, kLocalWgCapturableWorkshops>& banners() const { return banners_; }
    const std::vector<LocalWgPlayerState>& players() const { return players_; }
    const LocalWgPlayerState* playerState(uint64_t guid) const {
        for (const auto& p : players_) if (p.guid == guid) return &p;
        return nullptr;
    }

private:
    LocalWgTeam workshopTemplateTeam(size_t i) const {
        return i == size_t(LocalWgWorkshopId::SE) || i == size_t(LocalWgWorkshopId::SW) ? attacker() : defender_;
    }
    LocalWgTeam buildingTeam(size_t i) const {
        switch (kLocalWgBuildings[i].type) {
            case LocalWgBuildingType::KeepTower: case LocalWgBuildingType::DoorLast:
            case LocalWgBuildingType::Door: case LocalWgBuildingType::Wall: return defender_;
            case LocalWgBuildingType::Tower: return attacker();
            default: return LocalWgTeam::Neutral;
        }
    }
    static LocalWgObjectState teamState(LocalWgTeam team, int offset) {
        // BATTLEFIELD_WG_OBJECTSTATE_ALLIANCE_x - team * 3 (offset 0 intact, 1 damage, 2 destroy).
        return LocalWgObjectState(uint8_t(LocalWgObjectState::AllianceIntact) + offset - uint8_t(team) * 3);
    }
    LocalWgPlayerState* player(uint64_t guid) {
        for (auto& p : players_) if (p.guid == guid) return &p;
        return nullptr;
    }
    uint32_t count(LocalWgTeam team) const {
        return uint32_t(std::count_if(players_.begin(), players_.end(), [&](const auto& p) { return p.team == team; }));
    }
    // SetCapturePointData with the workshop's team.
    void resetBanner(size_t i) {
        banners_[i] = LocalOpvpCapturePoint(kLocalWgFactoryBanner);
        const auto team = workshops_[i].team;
        if (team == LocalWgTeam::Alliance) { banners_[i].value = banners_[i].maxValue; banners_[i].state = LocalOpvpState::Alliance; banners_[i].team = 0; }
        else { banners_[i].value = -banners_[i].maxValue; banners_[i].state = LocalOpvpState::Horde; banners_[i].team = 1; }
    }
    // WGWorkshop::GiveControlTo.
    void giveWorkshop(size_t i, LocalWgTeam team, bool init) {
        auto& w = workshops_[i];
        w.state = team == LocalWgTeam::Neutral ? LocalWgObjectState::NeutralIntact :
                  team == LocalWgTeam::Alliance ? LocalWgObjectState::AllianceIntact : LocalWgObjectState::HordeIntact;
        w.team = team;
        if (i < kLocalWgCapturableWorkshops) setGraveyard(i, team);
        if (!init) {
            updateVehicleMax();
            events_.push_back({LocalWgEventKind::WorkshopChanged, uint8_t(i), team});
        }
    }
    void setGraveyard(size_t i, LocalWgTeam team) {
        if (graveyards_[i] == team) return;
        graveyards_[i] = team;
        events_.push_back({LocalWgEventKind::GraveyardChanged, uint8_t(i), team});
    }
    // UpdateCounterVehicle (without init the built counts stay).
    void updateVehicleMax() {
        maxVehicles_ = {};
        for (const auto& w : workshops_) {
            if (w.team == LocalWgTeam::Alliance) maxVehicles_[0] += kLocalWgVehiclesPerWorkshop;
            else if (w.team == LocalWgTeam::Horde) maxVehicles_[1] += kLocalWgVehiclesPerWorkshop;
        }
    }
    // BfWGGameObjectBuilding::Rebuild.
    void rebuild(size_t i) {
        auto& b = buildings_[i];
        b.team = buildingTeam(i);
        b.health = b.maxHealth;
        b.damaged = b.destroyed = false;
        b.state = teamState(b.team, 0);
    }
    // ::Damaged.
    void damaged(size_t i) {
        auto& b = buildings_[i];
        b.state = teamState(b.team, 1);
        events_.push_back({LocalWgEventKind::BuildingDamaged, uint8_t(i), b.team});
        if (kLocalWgBuildings[i].type == LocalWgBuildingType::Tower) {
            // UpdateDamagedTowerCount(GetAttackerTeam()): always the attackers' counters.
            ++damagedTowersAtt_; if (intactTowersAtt_) --intactTowersAtt_;
        }
    }
    // ::Destroyed.
    void destroyed(size_t i) {
        auto& b = buildings_[i];
        b.state = teamState(b.team, 2);
        events_.push_back({LocalWgEventKind::BuildingDestroyed, uint8_t(i), b.team});
        switch (kLocalWgBuildings[i].type) {
            case LocalWgBuildingType::Tower: destroyedTower(b.team); break;
            case LocalWgBuildingType::DoorLast:
                relicInteractable_ = true;
                events_.push_back({LocalWgEventKind::RelicInteractable});
                break;
            case LocalWgBuildingType::Door: case LocalWgBuildingType::Wall: case LocalWgBuildingType::KeepTower:
                destroyedTower(b.team); break;
            default: break;
        }
    }
    // UpdatedDestroyedTowerCount: only an attack (southern) tower counts; all three take ten minutes.
    void destroyedTower(LocalWgTeam team) {
        if (team != attacker()) return;
        if (damagedTowersAtt_) --damagedTowersAtt_;
        ++brokenTowersAtt_;
        if (brokenTowersAtt_ == 3) {
            timer_ = timer_ < kLocalWgSouthTowersBonusMs ? 0 : timer_ - kLocalWgSouthTowersBonusMs;
            events_.push_back({LocalWgEventKind::SouthTowersFallen});
        }
    }
    // Battlefield::StartBattle + BattlefieldWG::OnBattleStart.
    void startBattle() {
        if (active_) return;
        players_.clear();
        timer_ = kLocalWgBattleMs;
        active_ = true;
        relicInteractable_ = false;
        for (size_t i = 0; i < kLocalWgBuildingCount; ++i) rebuild(i);
        intactTowersAtt_ = kLocalWgAttackTowers; brokenTowersAtt_ = 0; damagedTowersAtt_ = 0;
        // UpdateGraveyardAndWorkshop: the capturable workshops' graveyards follow their workshop, the keep's two
        // workshops go to the defenders.
        for (size_t i = 0; i < kLocalWgWorkshopCount; ++i) {
            if (i < kLocalWgCapturableWorkshops) setGraveyard(i, workshops_[i].team);
            else giveWorkshop(i, defender_, true);
        }
        // The sliders start at their owners: SE / SW the attackers', the others the defenders'.
        for (size_t i = 0; i < kLocalWgCapturableWorkshops; ++i) {
            workshops_[i].team = workshopTemplateTeam(i); // SetCapturePointData's team
            resetBanner(i);
        }
        vehicles_ = {};
        updateVehicleMax();
        tenacity_ = 0;
        tenacityDirty_ = false;
        events_.push_back({LocalWgEventKind::BattleStarted, 0, attacker()});
    }
    // Battlefield::EndBattle + BattlefieldWG::OnBattleEnd.
    void endBattle(bool endByTimer) {
        if (!active_) return;
        active_ = false;
        startGrouping_ = false;
        if (!endByTimer) defender_ = attacker();
        relicInteractable_ = false;
        // The reward counts, as the reference reads them.
        auto& e = lastEnd_;
        e = {};
        e.valid = true; e.defender = defender_;
        e.damagedDef = uint8_t(damagedTowersAtt_);
        e.brokenDef = uint8_t(brokenTowersAtt_);
        e.damagedAtt = uint8_t(damagedTowersAtt_);
        e.brokenAtt = uint8_t(intactTowersAtt_);
        if (!endByTimer) { e.brokenDef = uint8_t(intactTowersAtt_); e.brokenAtt = uint8_t(brokenTowersAtt_); }
        // The graveyards to the defenders but the southern workshops' to the attackers.
        for (size_t i = 0; i < size_t(LocalWgGraveyardId::Horde); ++i)
            setGraveyard(i, i == size_t(LocalWgGraveyardId::WorkshopSE) || i == size_t(LocalWgGraveyardId::WorkshopSW) ? attacker() : defender_);
        for (size_t i = 0; i < kLocalWgBuildingCount; ++i) rebuild(i);
        for (size_t i = 0; i < kLocalWgWorkshopCount; ++i) giveWorkshop(i, workshopTemplateTeam(i), true);
        vehicles_ = {};
        updateVehicleMax();
        events_.push_back({LocalWgEventKind::BattleEnded, 0, defender_, !endByTimer});
        players_.clear();
        timer_ = kLocalWgNoWarMs;
    }

    struct EndCounts {
        bool valid = false; LocalWgTeam defender = LocalWgTeam::Neutral;
        uint8_t damagedDef = 0, brokenDef = 0, damagedAtt = 0, brokenAtt = 0;
    };
    bool ready_ = false, active_ = false, startGrouping_ = false, relicInteractable_ = false, tenacityDirty_ = false;
    LocalWgTeam defender_ = LocalWgTeam::Alliance;
    uint32_t timer_ = 0;
    uint32_t intactTowersAtt_ = 0, damagedTowersAtt_ = 0, brokenTowersAtt_ = 0;
    std::array<uint32_t, 2> vehicles_{}, maxVehicles_{};
    int32_t tenacity_ = 0;
    std::array<LocalWgBuilding, kLocalWgBuildingCount> buildings_{};
    std::array<LocalWgWorkshop, kLocalWgWorkshopCount> workshops_{};
    std::array<LocalWgTeam, kLocalWgGraveyardCount> graveyards_{};
    std::array<LocalOpvpCapturePoint, kLocalWgCapturableWorkshops> banners_;
    std::vector<LocalWgPlayerState> players_;
    std::vector<LocalWgEvent> events_;
    EndCounts lastEnd_;
};

} // namespace wowee::game
