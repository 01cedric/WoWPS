#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace wowee::game {

// Host-owned Isle of Conquest rules, pinned to AzerothCore 4e80596 BattlegroundIC.h/.cpp and
// GameObject::ModifyHealth / SetDestructibleState. Like LocalStrandOfTheAncients it holds the deterministic
// state alone: the seven node points with their banner chain (EventPlayerClickedOnFlag, GetNextBanner and the
// one-minute change of PostUpdateImpl), the two reinforcement pools, the resource timer, the six keep gates
// with their destructible states and the twenty-second door close, and the bosses' end. The host feeds it
// banner clicks, gate damage, player and boss deaths and runs objects, guides, vehicles and rewards from its
// events.
inline constexpr uint32_t kLocalIsleOfConquestMap = 628;          // MAP_ISLE_OF_CONQUEST
inline constexpr uint16_t kLocalIcMaxReinforcements = 300;        // MAX_REINFORCEMENTS
inline constexpr uint32_t kLocalIcWorkshopUpdateMs = 10000;       // WORKSHOP_UPDATE_TIME
inline constexpr uint32_t kLocalIcDocksUpdateMs = 10000;          // DOCKS_UPDATE_TIME
inline constexpr uint32_t kLocalIcVehicleRespawnSeconds = 180;    // VEHICLE_RESPAWN_TIME
inline constexpr uint32_t kLocalIcResourceMs = 45000;             // IC_RESOURCE_TIME
inline constexpr uint32_t kLocalIcCloseDoorsMs = 20000;           // CLOSE_DOORS_TIME
inline constexpr uint32_t kLocalIcBannerChangeMs = 60000;         // BANNER_STATE_CHANGE_TIME
inline constexpr uint32_t kLocalIcReviveRelocateMs = 500;         // the _reviveEvents offset of an assault
inline constexpr uint32_t kLocalIcResourceHonor = 12, kLocalIcWinnerHonor = 500; // HonorRewards
inline constexpr uint32_t kLocalIcOilRefinerySpell = 68719, kLocalIcQuarrySpell = 68720;
inline constexpr std::array<uint32_t, 2> kLocalIcFactions = {1732, 1735}; // BG_IC_Factions
inline constexpr uint32_t kLocalIcAllianceBoss = 34924, kLocalIcHordeBoss = 34922; // Halford Wyrmbane, Overlord Agmar

enum class LocalIcTeam : uint8_t { Alliance = 0, Horde = 1, Neutral = 2 };
inline constexpr LocalIcTeam localIcOther(LocalIcTeam t) {
    return t == LocalIcTeam::Alliance ? LocalIcTeam::Horde : t == LocalIcTeam::Horde ? LocalIcTeam::Alliance : LocalIcTeam::Neutral;
}
// ICNodePointType and ICNodeState.
inline constexpr size_t kLocalIcNodeCount = 7;
enum class LocalIcNodeId : uint8_t { Refinery, Quarry, Docks, Hangar, Workshop, GraveyardA, GraveyardH };
enum class LocalIcNodeState : uint8_t { Uncontrolled, ConflictA, ConflictH, ControlledA, ControlledH };
// BannersTypes: BANNER_A_CONTROLLED, BANNER_A_CONTESTED, BANNER_H_CONTROLLED, BANNER_H_CONTESTED.
struct LocalIcPosition { float x, y, z, orientation; };
struct LocalIcNodeTemplate {
    uint32_t initialEntry;                      // the neutral (or keep) banner of SetupBattleground
    LocalIcTeam initialFaction;
    LocalIcNodeState initialState;
    std::array<uint32_t, 4> banners;
    std::array<uint32_t, 5> worldStates;        // by LocalIcNodeState
    LocalIcPosition at;                         // BG_IC_ObjSpawnlocs
};
inline constexpr std::array<LocalIcNodeTemplate, kLocalIcNodeCount> kLocalIcNodes = {{
    {195343, LocalIcTeam::Neutral, LocalIcNodeState::Uncontrolled, {195339, 195340, 195341, 195342}, {4311, 4315, 4312, 4314, 4313},
     {1269.5f, -400.809f, 37.6253f, -1.76278f}},   // Refinery
    {195338, LocalIcTeam::Neutral, LocalIcNodeState::Uncontrolled, {195334, 195335, 195336, 195337}, {4306, 4310, 4307, 4309, 4308},
     {251.016f, -1159.32f, 17.2376f, -2.25147f}},  // Quarry
    {195157, LocalIcTeam::Neutral, LocalIcNodeState::Uncontrolled, {195153, 195154, 195155, 195156}, {4301, 4305, 4302, 4304, 4303},
     {726.385f, -360.205f, 17.8153f, -1.62316f}},  // Docks
    {195158, LocalIcTeam::Neutral, LocalIcNodeState::Uncontrolled, {195132, 195144, 195130, 195145}, {4296, 4300, 4297, 4299, 4298},
     {807.78f, -1000.07f, 132.381f, -1.93732f}},   // Hangar
    {195133, LocalIcTeam::Neutral, LocalIcNodeState::Uncontrolled, {195149, 195150, 195151, 195152}, {4294, 4228, 4293, 4229, 4230},
     {776.229f, -804.283f, 6.45052f, 1.6057f}},    // Workshop
    {195396, LocalIcTeam::Alliance, LocalIcNodeState::ControlledA, {195396, 195397, 195398, 195399}, {4341, 4342, 4343, 4339, 4340},
     {299.153f, -784.589f, 48.9162f, -0.157079f}}, // Alliance keep
    {195393, LocalIcTeam::Horde, LocalIcNodeState::ControlledH, {195391, 195392, 195393, 195394}, {4346, 4347, 4348, 4344, 4345},
     {1284.76f, -705.668f, 48.9163f, -3.08918f}},  // Horde keep
}};
// ICDoorList and the six gates (GAMEOBJECT_TYPE_DESTRUCTIBLE_BUILDING: intactNumHits 1, damagedNumHits
// 600000) with GetGateIDFromEntry's slot and GetWorldStateFromGateEntry's closed / open states.
inline constexpr size_t kLocalIcGateCount = 6;
enum class LocalIcGateId : uint8_t { HFront, HWest, HEast, AFront, AWest, AEast };
enum class LocalIcGateState : uint8_t { Ok = 1, Damaged = 2, Destroyed = 3 }; // BG_IC_GateState
struct LocalIcGateTemplate { uint32_t entry; LocalIcGateId slot; uint32_t intactNumHits, damagedNumHits, closedWs, openWs; LocalIcPosition at; };
// BG_IC_ObjSpawnlocs order (Alliance gates 1-3, Horde gates 1-3).
inline constexpr std::array<LocalIcGateTemplate, kLocalIcGateCount> kLocalIcGates = {{
    {195699, LocalIcGateId::AWest, 1, 600000, 4327, 4324, {351.615f, -762.75f, 48.9162f, -1.5708f}},   // Alliance gate, left
    {195698, LocalIcGateId::AEast, 1, 600000, 4326, 4325, {351.024f, -903.326f, 48.9247f, 1.5708f}},   // Alliance gate, right
    {195700, LocalIcGateId::AFront, 1, 600000, 4328, 4323, {413.479f, -833.95f, 48.5238f, 3.14159f}},  // Alliance gate, front
    {195494, LocalIcGateId::HFront, 1, 600000, 4317, 4322, {1150.9f, -762.606f, 47.5077f, 3.14159f}},  // Horde gate, front
    {195496, LocalIcGateId::HEast, 1, 600000, 4319, 4320, {1218.74f, -851.155f, 48.2533f, -1.5708f}},  // Horde gate, left
    {195495, LocalIcGateId::HWest, 1, 600000, 4318, 4321, {1217.9f, -676.948f, 47.6341f, 1.5708f}},    // Horde gate, right
}};
// The team a gate belongs to (its GAMEOBJECT_FACTION is the friendly faction of its keep).
inline constexpr LocalIcTeam localIcGateTeam(size_t gate) { return gate < 3 ? LocalIcTeam::Alliance : LocalIcTeam::Horde; }
// BG_IC_GraveyardIds and BG_IC_SpiritGuidePos by node (refinery and quarry have none), then the last-resort
// graveyards of each team.
inline constexpr std::array<uint32_t, kLocalIcNodeCount + 2> kLocalIcGraveyardIds = {0, 0, 1480, 1481, 1482, 1485, 1486, 1483, 1484};
inline constexpr std::array<LocalIcPosition, kLocalIcNodeCount + 2> kLocalIcSpiritGuides = {{
    {0, 0, 0, 0}, {0, 0, 0, 0},
    {629.57f, -279.83f, 11.33f, 0.0f}, {780.729f, -1103.08f, 135.51f, 2.27f}, {775.74f, -652.77f, 9.31f, 4.27f},
    {278.42f, -883.20f, 49.89f, 1.53f}, {1300.91f, -834.04f, 48.91f, 1.69f},
    {438.86f, -310.04f, 51.81f, 5.87f}, {1148.65f, -1250.98f, 16.60f, 1.74f},
}};
inline constexpr uint32_t kLocalIcWsAllianceReinforcementSet = 4221, kLocalIcWsHordeReinforcementSet = 4222,
                          kLocalIcWsAllianceReinforcement = 4226, kLocalIcWsHordeReinforcement = 4227;

// the vehicles of BG_IC_NpcSpawnlocs and HandleCapturedNodes: the keep cannons (BG_IC_NPC_KEEP_CANNON_1..25,
// SetupBattleground's factions: 1..12 the Alliance's, 13..25 the Horde's; 23 repeats 21's spot as in the
// reference), the workshop's four demolishers and its siege engine (BG_IC_WorkshopVehicles), the docks' two glaive
// throwers and four catapults (BG_IC_DocksVehiclesGlaives / Catapults).
inline constexpr uint32_t kLocalIcKeepCannonEntry = 34944, kLocalIcDemolisherEntry = 34775, kLocalIcCatapultEntry = 34793;
inline constexpr std::array<uint32_t, 2> kLocalIcSiegeEngineEntries = {34776, 35069};   // NPC_SIEGE_ENGINE_A / _H
inline constexpr std::array<uint32_t, 2> kLocalIcGlaiveThrowerEntries = {34802, 35273}; // NPC_GLAIVE_THROWER_A / _H
inline constexpr size_t kLocalIcKeepCannonCount = 25, kLocalIcDemolisherCount = 4, kLocalIcGlaiveCount = 2, kLocalIcCatapultCount = 4;
inline constexpr std::array<LocalIcPosition, kLocalIcKeepCannonCount> kLocalIcKeepCannons = {{
    {415.825f, -754.634f, 87.799f, 1.78024f}, {410.142f, -755.332f, 87.7991f, 1.78024f}, {424.33f, -879.352f, 88.0446f, 0.436332f},
    {425.602f, -786.646f, 87.7991f, 5.74213f}, {426.743f, -884.939f, 87.9613f, 0.436332f}, {404.736f, -755.495f, 87.7989f, 1.78024f},
    {428.375f, -780.797f, 87.7991f, 5.79449f}, {429.175f, -890.436f, 88.0446f, 0.436332f}, {430.872f, -775.278f, 87.7991f, 5.88176f},
    {408.056f, -911.283f, 88.0445f, 4.64258f}, {413.609f, -911.566f, 88.0447f, 4.66003f}, {402.554f, -910.557f, 88.0446f, 4.57276f},
    {1158.91f, -660.144f, 87.9332f, 0.750492f}, {1156.22f, -866.809f, 87.8754f, 5.27089f}, {1163.74f, -663.67f, 88.3571f, 0.558505f},
    {1135.18f, -683.896f, 88.0409f, 3.9619f}, {1138.91f, -836.359f, 88.3728f, 2.18166f}, {1162.08f, -863.717f, 88.358f, 5.48033f},
    {1167.13f, -669.212f, 87.9682f, 0.383972f}, {1137.72f, -688.517f, 88.4023f, 3.9619f}, {1135.29f, -840.878f, 88.0252f, 2.30383f},
    {1144.33f, -833.309f, 87.9268f, 2.14675f}, {1135.29f, -840.878f, 88.0252f, 2.30383f}, {1142.59f, -691.946f, 87.9756f, 3.9619f},
    {1166.13f, -858.391f, 87.9653f, 5.63741f},
}};
inline constexpr LocalIcTeam localIcKeepCannonTeam(size_t i) { return i < 12 ? LocalIcTeam::Alliance : LocalIcTeam::Horde; }
inline constexpr std::array<LocalIcPosition, kLocalIcDemolisherCount + 1> kLocalIcWorkshopVehicles = {{
    {751.8281f, -852.732666f, 12.5250978f, 1.46607661f}, {761.809f, -854.2274f, 12.5263243f, 1.46607661f},
    {783.4722f, -853.9601f, 12.54775f, 1.71042264f}, {793.055542f, -852.71875f, 12.5671329f, 1.71042264f},
    {773.680542f, -884.092041f, 16.8090363f, 1.58824956f}, // the siege engine
}};
inline constexpr std::array<LocalIcPosition, kLocalIcGlaiveCount> kLocalIcDocksGlaives = {{
    {779.3125f, -342.972229f, 12.2104874f, 4.712389f}, {790.029541f, -342.899323f, 12.2128582f, 4.71238f}}};
inline constexpr std::array<LocalIcPosition, kLocalIcCatapultCount> kLocalIcDocksCatapults = {{
    {757.283f, -341.7795f, 12.2113762f, 4.729842f}, {766.947937f, -342.053833f, 12.2009945f, 4.694f},
    {800.3785f, -342.607635f, 12.1669979f, 4.6774f}, {810.7257f, -342.083344f, 12.1675768f, 4.6600f}}};
inline constexpr bool localIcVehicleEntry(uint32_t entry) {
    return entry == kLocalIcKeepCannonEntry || entry == kLocalIcDemolisherEntry || entry == kLocalIcCatapultEntry ||
        entry == kLocalIcSiegeEngineEntries[0] || entry == kLocalIcSiegeEngineEntries[1] ||
        entry == kLocalIcGlaiveThrowerEntries[0] || entry == kLocalIcGlaiveThrowerEntries[1];
}
inline constexpr uint64_t kLocalIcVehicleRespawnMs = uint64_t(kLocalIcVehicleRespawnSeconds) * 1000;

// Seaforium: the workshop's two Seaforium Bombs piles (GO_SEAFORIUM_BOMBS 195237, workshopBombs, in the
// workshop owner's faction) and the keeps' Huge Seaforium Bombs (195332 in the Alliance keep, faction 1995 the
// Horde's friend; 195333 in the Horde keep, faction 1997 the Alliance's), consumable GOOBERs that come back 10 s
// after use (SetRespawnTime(10)); their spells give Seaforium Bombs 46847 / Huge Seaforium Bombs 47030, whose
// Place (Huge) Seaforium Bomb 66268 / 66674 sets the charge 195235 / 195331 5 yd in front (TARGET_DEST_CASTER_FRONT,
// radius 8) that blows after the bomb trap's 10 s: Seaforium Blast 66676 (250 fire, 5000 building damage) or
// Huge Seaforium Blast 66672 (500 fire, 10000 building damage), both in 10 yd. Carrying Seaforium 66271 / 68377
// trigger no drop.
inline constexpr uint32_t kLocalIcBombsEntry = 195237, kLocalIcHugeBombsAllianceKeep = 195332, kLocalIcHugeBombsHordeKeep = 195333;
inline constexpr uint32_t kLocalIcChargeEntry = 195235, kLocalIcHugeChargeEntry = 195331;
inline constexpr uint32_t kLocalIcBombItem = 46847, kLocalIcHugeBombItem = 47030;
inline constexpr uint32_t kLocalIcBlastSpell = 66676, kLocalIcHugeBlastSpell = 66672;
inline constexpr uint32_t kLocalIcBlastDamage = 250, kLocalIcHugeBlastDamage = 500, kLocalIcBlastSchoolMask = 4;
inline constexpr float kLocalIcBlastRadius = 10.0f, kLocalIcChargeDistance = 5.0f;
inline constexpr uint32_t kLocalIcChargeArmMs = 10000, kLocalIcPileRespawnMs = 10000;
inline constexpr size_t kLocalIcWorkshopPileCount = 2, kLocalIcHugePileCount = 8;
inline constexpr std::array<LocalIcPosition, kLocalIcWorkshopPileCount> kLocalIcWorkshopPiles = {{
    {750.601f, -864.597f, 13.4754f, 1.93731f}, {785.509f, -864.715f, 13.3993f, 2.47837f}}};
inline constexpr std::array<LocalIcPosition, kLocalIcHugePileCount> kLocalIcHugePiles = {{
    {297.3212f, -851.321167f, 48.91627f, -0.94247663f}, {298.104156f, -861.026062f, 48.916275f, -2.75761318f},
    {300.371521f, -818.732666f, 48.91625f, 0.785396755f}, {302.1354f, -810.7083f, 48.91625f, -1.04719758f},
    {1268.30908f, -745.783f, 48.9187775f, 0.785396755f}, {1268.50867f, -738.1215f, 48.9175f, -1.04719758f},
    {1273.066f, -786.572937f, 48.9419174f, -0.94247663f}, {1273.849f, -796.2778f, 48.9364281f, -2.75761318f}}};
// The first four piles stand in the Alliance keep for the Horde, the others in the Horde keep for the Alliance.
inline constexpr uint32_t localIcHugePileEntry(size_t i) { return i < 4 ? kLocalIcHugeBombsAllianceKeep : kLocalIcHugeBombsHordeKeep; }
inline constexpr LocalIcTeam localIcHugePileTeam(size_t i) { return i < 4 ? LocalIcTeam::Horde : LocalIcTeam::Alliance; }

// Spell::EffectGameObjectDamage at the keep gates (TARGET_GAMEOBJECT_DEST_AREA): the middle of the effect's
// BasePoints + 1 .. + DieSides, as the vehicle weapons' damage, within its SpellRadius.dbc radius. The
// demolisher's Hurl Boulder 67440 -> Boulder 67439 (1414..1586, 10 yd), the glaive throwers' Glaive Throw
// 66456 / 67034 -> Glaive 66289 (4242..4758, 5 yd), the Seaforium Blasts.
struct LocalIcBuildingDamage { uint32_t spellId, damage; float radius; };
// and the Rams (local_vehicle_scenes.inc): the Siege Engines' 67796 / 67816 (WMO_DAMAGE 1500 at the front point,
// 5 yd) and the Demolishers' 67441 / 67442 (1885..2115 at TARGET_GAMEOBJECT_CONE, 7 yd: taken as half the radius
// around the point half the radius ahead). 4.1663 the Siege Engines' Steam Rush 67797 -> 67798 (WMO_DAMAGE 1885..2115 at
// TARGET_DEST_CASTER_FRONT + GAMEOBJECT_DEST_AREA, 25 yd ahead and 25 yd around it).
inline constexpr std::array<LocalIcBuildingDamage, 12> kLocalIcBuildingDamage = {{
    {67440, 1500, 10.0f}, {67439, 1500, 10.0f}, {66456, 4500, 5.0f}, {67034, 4500, 5.0f}, {66289, 4500, 5.0f},
    {kLocalIcBlastSpell, 5000, 10.0f}, {kLocalIcHugeBlastSpell, 10000, 10.0f},
    {67796, 1500, 5.0f}, {67816, 1500, 5.0f}, {67441, 2000, 3.5f}, {67442, 2000, 3.5f}, {67798, 2000, 25.0f}}};
inline constexpr const LocalIcBuildingDamage* localIcBuildingDamage(uint32_t spellId) {
    for (const auto& row : kLocalIcBuildingDamage) if (row.spellId == spellId) return &row;
    return nullptr;
}

enum class LocalIcStatus : uint8_t { NotStarted, InProgress, Ended };
enum class LocalIcEventKind : uint8_t {
    DoorsClosed,          // PostUpdateImpl's closeFortressDoorsTimer: the gate effects leave, every gate DAMAGED
    NodeAssaulted,        // a contested banner: SCORE_BASES_ASSAULTED, HandleContestedNodes (team = assaulter)
    NodeDefended,         // the owner's banner again: SCORE_BASES_DEFENDED, HandleCapturedNodes(recapture)
    NodeCaptured,         // the minute passed: HandleCapturedNodes(false) for the node's faction
    ReviveRelocate,       // 500 ms after an assault: RelocateDeadPlayers and the guide removed (not refinery/quarry)
    ResourceTick,         // a controlled refinery or quarry: +1 reinforcement and RESOURCE_HONOR_AMOUNT
    DocksRespawnCheck,    // the docks' vehicles may respawn
    WorkshopRespawnCheck, // the workshop's vehicles may respawn
    GateDamaged,          // GO_DESTRUCTIBLE_DAMAGED by damage (index = gate)
    GateDestroyed,        // DestroyGate: the keep's portcullis opens, its banner selectable, the bosses active
    ReinforcementsChanged,
    MatchEnded,           // EndBattleground (team = winner)
};
struct LocalIcEvent {
    LocalIcEventKind kind;
    uint8_t index = 0;      // node or gate
    LocalIcTeam team = LocalIcTeam::Neutral;
    bool recapture = false; // NodeDefended / NodeCaptured: HandleCapturedNodes' recapture
    bool boss = false;      // MatchEnded by a boss's death: WINNER_HONOR_AMOUNT to the winners first
};
struct LocalIcNode {
    uint32_t entry = 0, lastEntry = 0, timer = 0;
    LocalIcTeam faction = LocalIcTeam::Neutral;
    LocalIcNodeState state = LocalIcNodeState::Uncontrolled;
    bool needChange = false;
    bool operator==(const LocalIcNode&) const = default;
};
struct LocalIcGate {
    uint32_t health = 0, maxHealth = 0;
    LocalIcGateState state = LocalIcGateState::Ok;
    bool operator==(const LocalIcGate&) const = default;
};

class LocalIsleOfConquest {
public:
    // The battleground's constructor and SetupBattleground: full reinforcements, intact gates, the initial banners.
    bool start(uint64_t match) {
        if (!match) return false;
        *this = LocalIsleOfConquest{};
        match_ = match; active_ = true; status_ = LocalIcStatus::NotStarted;
        reinforcements_ = {kLocalIcMaxReinforcements, kLocalIcMaxReinforcements};
        for (size_t i = 0; i < kLocalIcNodeCount; ++i) {
            auto& n = nodes_[i]; const auto& t = kLocalIcNodes[i];
            n.entry = t.initialEntry; n.faction = t.initialFaction; n.state = t.initialState;
        }
        for (size_t i = 0; i < kLocalIcGateCount; ++i) {
            gates_[i].maxHealth = gates_[i].health = kLocalIcGates[i].intactNumHits + kLocalIcGates[i].damagedNumHits;
            gates_[i].state = LocalIcGateState::Ok;
        }
        return true;
    }
    // STATUS_IN_PROGRESS (StartingEventOpenDoors): PostUpdateImpl runs from now on.
    bool setInProgress() {
        if (!active_ || status_ != LocalIcStatus::NotStarted) return false;
        status_ = LocalIcStatus::InProgress; return true;
    }
    // PostUpdateImpl.
    bool advance(uint32_t diff) {
        if (!active_ || status_ != LocalIcStatus::InProgress) return false;
        if (!doorsClosed_) {
            if (closeDoorsMs_ <= diff) {
                // SetDestructibleState(GO_DESTRUCTIBLE_DAMAGED) without setHealth: the state alone.
                for (auto& g : gates_) if (g.state == LocalIcGateState::Ok) g.state = LocalIcGateState::Damaged;
                doorsClosed_ = true;
                events_.push_back({LocalIcEventKind::DoorsClosed});
            } else closeDoorsMs_ -= diff;
        }
        for (size_t i = 0; i < kLocalIcNodeCount; ++i) {
            auto& n = nodes_[i];
            const bool controlled = n.state == LocalIcNodeState::ControlledA || n.state == LocalIcNodeState::ControlledH;
            if (i == size_t(LocalIcNodeId::Docks) && controlled) {
                // The node's own timer is checked and the docks timer reset (the reference's bookkeeping kept).
                if (n.timer <= diff) {
                    events_.push_back({LocalIcEventKind::DocksRespawnCheck, uint8_t(i), n.faction});
                    docksMs_ = kLocalIcDocksUpdateMs;
                } else n.timer -= diff;
            }
            if (i == size_t(LocalIcNodeId::Workshop) && controlled) {
                if (workshopMs_ <= diff) {
                    events_.push_back({LocalIcEventKind::WorkshopRespawnCheck, uint8_t(i), n.faction});
                    workshopMs_ = kLocalIcWorkshopUpdateMs;
                } else workshopMs_ -= diff;
            }
            if (n.needChange) {
                if (n.timer <= diff) {
                    n.lastEntry = n.entry;
                    n.entry = nextBanner(n, i, n.faction, true);
                    updateState(n, i);
                    events_.push_back({LocalIcEventKind::NodeCaptured, uint8_t(i), n.faction, false});
                    n.needChange = false;
                    n.timer = kLocalIcBannerChangeMs;
                } else n.timer -= diff;
            }
        }
        for (auto& r : relocations_) if (r.ms) {
            if (r.ms <= diff) { r.ms = 0; events_.push_back({LocalIcEventKind::ReviveRelocate, r.node, r.team}); }
            else r.ms -= diff;
        }
        std::erase_if(relocations_, [](const auto& r) { return !r.ms; });
        if (resourceMs_ <= diff) {
            for (size_t i = 0; i < size_t(LocalIcNodeId::Docks); ++i) {
                const auto& n = nodes_[i];
                if ((n.state == LocalIcNodeState::ControlledA || n.state == LocalIcNodeState::ControlledH) && n.faction != LocalIcTeam::Neutral) {
                    auto& pool = reinforcements_[size_t(n.faction)];
                    ++pool;
                    events_.push_back({LocalIcEventKind::ResourceTick, uint8_t(i), n.faction});
                    events_.push_back({LocalIcEventKind::ReinforcementsChanged, uint8_t(i), n.faction});
                }
            }
            resourceMs_ = kLocalIcResourceMs;
        } else resourceMs_ -= diff;
        return true;
    }
    // EventPlayerClickedOnFlag: a banner of another faction's point (a keep's only once one of its gates fell).
    bool clickFlag(uint32_t entry, LocalIcTeam team) {
        if (!active_ || status_ != LocalIcStatus::InProgress || (team != LocalIcTeam::Alliance && team != LocalIcTeam::Horde)) return false;
        for (size_t i = 0; i < kLocalIcNodeCount; ++i) {
            auto& n = nodes_[i];
            if (n.entry != entry) continue;
            if (n.faction == team) return false;
            if (!canInteract(i)) return false;
            const uint32_t next = nextBanner(n, i, team, false);
            n.faction = team; n.lastEntry = n.entry; n.entry = next;
            const auto& banners = kLocalIcNodes[i].banners;
            if (next == banners[1] || next == banners[3]) {
                n.timer = kLocalIcBannerChangeMs; n.needChange = true;
                relocations_.push_back({uint8_t(i), team, kLocalIcReviveRelocateMs});
                events_.push_back({LocalIcEventKind::NodeAssaulted, uint8_t(i), team});
            } else if (next == banners[0] || next == banners[2]) {
                n.timer = kLocalIcBannerChangeMs; n.needChange = false;
                events_.push_back({LocalIcEventKind::NodeDefended, uint8_t(i), team, true});
            }
            updateState(n, i);
            return true;
        }
        return false;
    }
    // Whether a banner may be clicked: a keep banner (GO_FLAG_NOT_SELECTABLE until DestroyGate) needs a fallen gate.
    bool canInteract(size_t node) const {
        if (node == size_t(LocalIcNodeId::GraveyardA))
            return gateDown(LocalIcGateId::AFront) || gateDown(LocalIcGateId::AWest) || gateDown(LocalIcGateId::AEast);
        if (node == size_t(LocalIcNodeId::GraveyardH))
            return gateDown(LocalIcGateId::HFront) || gateDown(LocalIcGateId::HWest) || gateDown(LocalIcGateId::HEast);
        return node < kLocalIcNodeCount;
    }
    // GameObject::ModifyHealth at a gate (Spell::EffectGameObjectDamage of a source hostile to the gate's faction):
    // the destructible state from the health, DestroyGate at 0.
    bool damageGate(size_t gate, uint32_t damage, LocalIcTeam source) {
        if (!active_ || gate >= kLocalIcGateCount || !damage || source == localIcGateTeam(gate) || source == LocalIcTeam::Neutral) return false;
        auto& g = gates_[gate];
        if (!g.health) return false;
        const uint32_t before = g.health;
        g.health = damage >= g.health ? 0 : g.health - damage;
        LocalIcGateState next = g.state;
        if (!g.health) next = LocalIcGateState::Destroyed;
        else if (g.health <= kLocalIcGates[gate].damagedNumHits) next = LocalIcGateState::Damaged;
        else if (g.health == g.maxHealth) next = LocalIcGateState::Ok;
        if (next != g.state) {
            g.state = next;
            if (next == LocalIcGateState::Damaged) events_.push_back({LocalIcEventKind::GateDamaged, uint8_t(gate), source});
            else if (next == LocalIcGateState::Destroyed) {
                bossesActive_ = true;
                events_.push_back({LocalIcEventKind::GateDestroyed, uint8_t(gate), source});
            }
        }
        return g.health != before;
    }
    // HandleKillPlayer: a death in progress costs its team one reinforcement; none left ends the match for the
    // killer's team.
    bool playerKilled(LocalIcTeam victim, LocalIcTeam killer) {
        if (!active_ || status_ != LocalIcStatus::InProgress || (victim != LocalIcTeam::Alliance && victim != LocalIcTeam::Horde)) return false;
        auto& pool = reinforcements_[size_t(victim)];
        pool = uint16_t(pool - 1); // uint16 arithmetic: the reference's 0 - 1 wraps
        events_.push_back({LocalIcEventKind::ReinforcementsChanged, 0, victim});
        if (pool < 1) end(killer);
        return true;
    }
    // HandleKillUnit: a boss's death ends the match for the other team.
    bool bossKilled(uint32_t entry) {
        if (!active_ || status_ != LocalIcStatus::InProgress) return false;
        if (entry == kLocalIcAllianceBoss) { end(LocalIcTeam::Horde, true); return true; }
        if (entry == kLocalIcHordeBoss) { end(LocalIcTeam::Alliance, true); return true; }
        return false;
    }
    void endPrematurely(LocalIcTeam winner) { if (active_ && status_ != LocalIcStatus::Ended) end(winner); }
    // GetClosestGraveyard: the nearest graveyard of a point the team holds and is not changing (by the squared
    // 2D distance), else the team's last-resort graveyard. `sites` are the graveyards by kLocalIcGraveyardIds.
    uint32_t closestGraveyard(LocalIcTeam team, float x, float y, const std::array<LocalIcPosition, kLocalIcNodeCount + 2>& sites) const {
        uint32_t best = 0; float distance = 999999.0f;
        for (size_t i = 0; i < kLocalIcNodeCount; ++i) {
            if (nodes_[i].faction != team || nodes_[i].needChange || !kLocalIcGraveyardIds[i]) continue;
            const float dx = sites[i].x - x, dy = sites[i].y - y, d = dx * dx + dy * dy;
            if (distance > d) { distance = d; best = kLocalIcGraveyardIds[i]; }
        }
        if (!best && (team == LocalIcTeam::Alliance || team == LocalIcTeam::Horde))
            best = kLocalIcGraveyardIds[size_t(team) + kLocalIcNodeCount];
        return best;
    }
    // AllNodesConrolledByTeam (refinery to hangar) and IsResourceGlutAllowed.
    bool allNodesControlledBy(LocalIcTeam team) const {
        const auto want = team == LocalIcTeam::Alliance ? LocalIcNodeState::ControlledA : LocalIcNodeState::ControlledH;
        for (size_t i = 0; i < size_t(LocalIcNodeId::Workshop); ++i) if (nodes_[i].state != want) return false;
        return true;
    }
    bool resourceGlutAllowed(LocalIcTeam team) const {
        const auto want = team == LocalIcTeam::Alliance ? LocalIcNodeState::ControlledA : LocalIcNodeState::ControlledH;
        return nodes_[size_t(LocalIcNodeId::Quarry)].state == want && nodes_[size_t(LocalIcNodeId::Refinery)].state == want;
    }
    // The siege buffs a team's resurrected / joining players get (HandlePlayerResurrect, AddPlayer).
    std::vector<uint32_t> teamBuffs(LocalIcTeam team) const {
        std::vector<uint32_t> out;
        const auto want = team == LocalIcTeam::Alliance ? LocalIcNodeState::ControlledA : LocalIcNodeState::ControlledH;
        if (nodes_[size_t(LocalIcNodeId::Quarry)].state == want) out.push_back(kLocalIcQuarrySpell);
        if (nodes_[size_t(LocalIcNodeId::Refinery)].state == want) out.push_back(kLocalIcOilRefinerySpell);
        return out;
    }
    std::vector<LocalIcEvent> drainEvents() { auto out = std::move(events_); events_.clear(); return out; }

    bool active() const { return active_; }
    bool finished() const { return status_ == LocalIcStatus::Ended; }
    uint64_t match() const { return match_; }
    LocalIcStatus status() const { return status_; }
    LocalIcTeam winner() const { return winner_; }
    bool doorsClosed() const { return doorsClosed_; }
    bool bossesActive() const { return bossesActive_; }
    const std::array<LocalIcNode, kLocalIcNodeCount>& nodes() const { return nodes_; }
    const std::array<LocalIcGate, kLocalIcGateCount>& gates() const { return gates_; }
    const std::array<uint16_t, 2>& reinforcements() const { return reinforcements_; }
    LocalIcGateState gateStatus(LocalIcGateId id) const { return gates_[gateIndex(id)].state; }

private:
    static size_t gateIndex(LocalIcGateId id) {
        for (size_t i = 0; i < kLocalIcGateCount; ++i) if (kLocalIcGates[i].slot == id) return i;
        return 0;
    }
    bool gateDown(LocalIcGateId id) const { return gates_[gateIndex(id)].state == LocalIcGateState::Destroyed; }
    // GetNextBanner, its last branch included: once the point holds no controlled banner it hands back the
    // previous one.
    static uint32_t nextBanner(const LocalIcNode& n, size_t i, LocalIcTeam team, bool definitive) {
        const auto& b = kLocalIcNodes[i].banners;
        if (definitive) return b[team == LocalIcTeam::Alliance ? 0 : 2];
        if (!n.lastEntry) return b[team == LocalIcTeam::Alliance ? 1 : 3];
        if (n.entry == b[0] || n.entry == b[2]) return b[team == LocalIcTeam::Alliance ? 1 : 3];
        return n.lastEntry;
    }
    // UpdateNodeWorldState.
    static void updateState(LocalIcNode& n, size_t i) {
        const auto& b = kLocalIcNodes[i].banners;
        if (n.entry == b[0]) n.state = LocalIcNodeState::ControlledA;
        else if (n.entry == b[1]) n.state = LocalIcNodeState::ConflictA;
        else if (n.entry == b[2]) n.state = LocalIcNodeState::ControlledH;
        else if (n.entry == b[3]) n.state = LocalIcNodeState::ConflictH;
    }
    void end(LocalIcTeam winner, bool boss = false) {
        status_ = LocalIcStatus::Ended; winner_ = winner;
        events_.push_back({LocalIcEventKind::MatchEnded, 0, winner, false, boss});
    }
    struct Relocation { uint8_t node = 0; LocalIcTeam team = LocalIcTeam::Neutral; uint32_t ms = 0; };
    uint64_t match_ = 0;
    bool active_ = false, doorsClosed_ = false, bossesActive_ = false;
    LocalIcStatus status_ = LocalIcStatus::NotStarted;
    LocalIcTeam winner_ = LocalIcTeam::Neutral;
    uint32_t closeDoorsMs_ = kLocalIcCloseDoorsMs, docksMs_ = kLocalIcDocksUpdateMs, resourceMs_ = kLocalIcResourceMs,
             workshopMs_ = kLocalIcWorkshopUpdateMs;
    std::array<uint16_t, 2> reinforcements_{};
    std::array<LocalIcNode, kLocalIcNodeCount> nodes_{};
    std::array<LocalIcGate, kLocalIcGateCount> gates_{};
    std::vector<Relocation> relocations_;
    std::vector<LocalIcEvent> events_;
};

} // namespace wowee::game
