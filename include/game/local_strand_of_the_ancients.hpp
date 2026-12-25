#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace wowee::game {

// Host-owned Strand of the Ancients rules, pinned to AzerothCore 4e80596
// BattlegroundSA.h/.cpp and GameObject::ModifyHealth / SetDestructibleState. Like
// LocalEyeOfTheStorm it holds the deterministic state alone: the two rounds and
// their warm-ups, the six destructible gates with their GO_DESTRUCTIBLE states and
// the modify-state chain, the capturable graveyards, the Titan Relic and the round
// scores. The host feeds it gate damage, flag and relic clicks and demolisher
// deaths, and runs objects, guides, vehicles, teleports and rewards from its events.
inline constexpr uint32_t kLocalStrandOfTheAncientsMap = 607;       // MAP_STRAND_OF_THE_ANCIENTS
inline constexpr uint32_t kLocalSaBoatStartMs = 60000;              // BG_SA_BOAT_START
inline constexpr uint32_t kLocalSaWarmupMs = 120000;                // BG_SA_WARMUPLENGTH
inline constexpr uint32_t kLocalSaRoundMs = 600000;                 // BG_SA_ROUNDLENGTH
inline constexpr uint32_t kLocalSaSecondWarmupMs = 60000;           // PostUpdateImpl: TotalTime >= 1min
inline constexpr uint32_t kLocalSaSecondWarmupHalfMs = 30000;       // ROUND_TWO_START_HALF_MINUTE
inline constexpr uint32_t kLocalSaRoundTwoWaitMs = 5000;            // UpdateWaitTimer
inline constexpr uint32_t kLocalSaDemolisherRespawnMs = 30000;      // UpdateDemolisherSpawns
inline constexpr uint32_t kLocalSaEndOfRoundSpell = 52459;          // SPELL_SA_END_OF_ROUND
inline constexpr uint32_t kLocalSaPreparationSpell = 44521;         // SPELL_PREPARATION
inline constexpr uint32_t kLocalSaSlowFallSpell = 12438;            // TeleportToEntrancePosition before the boats
inline constexpr std::array<uint32_t, 2> kLocalSaTimedAchievementEvent = {23748, 21702}; // by the attackers
inline constexpr std::array<uint32_t, 2> kLocalSaFactions = {1732, 1735}; // BG_SA_Factions

enum class LocalSaTeam : uint8_t { Alliance = 0, Horde = 1, Neutral = 2 };
inline constexpr LocalSaTeam localSaOther(LocalSaTeam t) {
    return t == LocalSaTeam::Alliance ? LocalSaTeam::Horde : t == LocalSaTeam::Horde ? LocalSaTeam::Alliance : LocalSaTeam::Neutral;
}
// BG_SA_Status.
enum class LocalSaStatus : uint8_t { NotStarted, Warmup, RoundOne, SecondWarmup, RoundTwo, BonusRound, Ended };

// BG_SA_Objects' gates, in BattlegroundSA's order.
enum class LocalSaGateId : uint8_t { Green, Yellow, Blue, Red, Purple, Ancient };
inline constexpr size_t kLocalSaGateCount = 6;
enum class LocalSaGateState : uint8_t { Ok = 1, Damaged = 2, Destroyed = 3 }; // BG_SA_GateState
struct LocalSaPosition { float x, y, z, orientation; };
struct LocalSaGateTemplate {
    uint32_t entry;          // gameobject_template (GAMEOBJECT_TYPE_DESTRUCTIBLE_BUILDING 33)
    uint32_t intactNumHits;  // building.intactNumHits (data0)
    uint32_t damagedNumHits; // building.damagedNumHits (data5)
    uint32_t damagedEvent;   // data9
    uint32_t destroyedEvent; // data14
    uint32_t worldState;     // GetWorldStateFromGateID
    LocalSaPosition at;      // BG_SA_ObjSpawnlocs
};
inline constexpr std::array<LocalSaGateTemplate, kLocalSaGateCount> kLocalSaGates = {{
    {190722, 2000, 9000, 19041, 19046, 3623, {1411.57f, 108.163f, 28.692f, 5.441f}},    // Gate of the Green Emerald
    {190727, 5000, 9000, 19044, 19049, 3638, {1055.452f, -108.1f, 82.134f, 0.034f}},     // Gate of the Yellow Moon
    {190724, 2000, 9000, 19040, 19045, 3620, {1431.3413f, -219.437f, 30.893f, 0.9736f}}, // Gate of the Blue Sapphire
    {190726, 4000, 9000, 19042, 19047, 3617, {1227.667f, -212.555f, 55.372f, 0.5023f}},  // Gate of the Red Sun
    {190723, 4000, 9000, 19043, 19048, 3614, {1214.681f, 81.21f, 53.413f, 5.745f}},      // Gate of the Purple Amethyst
    {192549, 5000, 5000, 19836, 19837, 3849, {878.555f, -108.2f, 117.845f, 0.0f}},       // Chamber of Ancient Relics
}};
// The sigils in front of the five coloured gates (BG_SA_SIGIL_1..5, DestroyGate's DelObject(i + 9)).
inline constexpr std::array<uint32_t, 5> kLocalSaSigilEntries = {192687, 192685, 192689, 192690, 192691};
inline constexpr std::array<LocalSaPosition, 5> kLocalSaSigils = {{
    {1414.054f, 106.72f, 41.442f, 5.441f}, {1060.63f, -107.8f, 94.7f, 0.034f}, {1433.383f, -216.4f, 43.642f, 0.9736f},
    {1230.75f, -210.724f, 67.611f, 0.5023f}, {1217.8f, 79.532f, 66.58f, 5.745f}}};
inline constexpr uint32_t kLocalSaTitanRelicEntry = 192834;
inline constexpr LocalSaPosition kLocalSaTitanRelic = {837.0653076171875f, -107.536727905273437f, 127.0248489379882812f, 4.468043327331542968f};
inline constexpr uint32_t kLocalSaChamberDestroyedEvent = 19837; // LANG_BG_SA_CHAMBER_BREACHED

// BG_SA_Graveyards: the beach, the defenders' last one, the right, left and central capturable ones.
enum class LocalSaGraveyardId : uint8_t { Beach, DefenderLast, Right, Left, Central };
inline constexpr size_t kLocalSaGraveyardCount = 5;
inline constexpr std::array<uint32_t, kLocalSaGraveyardCount> kLocalSaGraveyardEntries = {1350, 1349, 1347, 1346, 1348};
inline constexpr std::array<float, kLocalSaGraveyardCount> kLocalSaGraveyardOrientations = {6.202f, 1.926f, 3.917f, 3.104f, 6.148f};
// The capturable flags (BG_SA_CENTRAL/RIGHT/LEFT_FLAG): Alliance entry, Horde = Alliance - 1; their flagpoles 191311.
inline constexpr uint32_t kLocalSaFlagpoleEntry = 191311;
inline constexpr std::array<LocalSaPosition, 3> kLocalSaFlagpoles = {{
    {1215.114258f, -65.711861f, 70.084267f, -3.124123f}, {1338.863892f, -153.336533f, 30.895121f, -2.530723f},
    {1309.124268f, 9.410645f, 30.893402f, -1.623156f}}};
struct LocalSaFlagTemplate { LocalSaGraveyardId graveyard; uint32_t allianceEntry; LocalSaPosition at; };
inline constexpr std::array<LocalSaFlagTemplate, 3> kLocalSaFlags = {{
    {LocalSaGraveyardId::Central, 191310, {1215.108032f, -65.715767f, 70.084267f, -3.124123f}},
    {LocalSaGraveyardId::Right, 191306, {1338.859253f, -153.327316f, 30.895077f, -2.530723f}},
    {LocalSaGraveyardId::Left, 191308, {1309.192017f, 9.416233f, 30.893402f, 1.518436f}},
}};
// EventPlayerClickedOnFlag's entries (either team's banner) -> the graveyard.
inline constexpr int localSaFlagGraveyard(uint32_t entry) {
    switch (entry) {
        case 191307: case 191308: return int(LocalSaGraveyardId::Left);
        case 191305: case 191306: return int(LocalSaGraveyardId::Right);
        case 191309: case 191310: return int(LocalSaGraveyardId::Central);
        default: return -1;
    }
}
// The defenders' portals (192819) and their destinations, matched by the portal's truncated X
// as DefendersPortalTeleport does (1394, 1065, 1468, 1255, 1216 -> SOTADefPortalDest 0..4).
inline constexpr uint32_t kLocalSaDefenderPortalEntry = 192819;
inline constexpr std::array<LocalSaPosition, 5> kLocalSaDefenderPortals = {{
    {1468.380005f, -225.798996f, 30.896200f, 0.0f}, {1394.270020f, 72.551399f, 31.054300f, 0.0f},
    {1065.260010f, -89.79501f, 81.073402f, 0.0f}, {1216.069946f, 47.904301f, 54.278198f, 0.0f},
    {1255.569946f, -233.548996f, 56.43699f, 0.0f}}};
inline constexpr std::array<LocalSaPosition, 5> kLocalSaDefenderPortalDestinations = {{
    {1388.94f, 103.067f, 34.49f, 5.4571f}, {1043.69f, -87.95f, 87.12f, 0.003f}, {1441.0411f, -240.974f, 35.264f, 0.949f},
    {1228.342f, -235.234f, 60.03f, 0.4584f}, {1193.857f, 69.9f, 58.046f, 5.7245f}}};
inline constexpr int localSaDefenderPortalDestination(float portalX) {
    switch (portalX >= 0.0f && portalX < 4294967296.0f ? uint32_t(portalX) : 0u) { // (uint32)GetPositionX()
        case 1394: return 0;
        case 1065: return 1;
        case 1468: return 2;
        case 1255: return 3;
        case 1216: return 4;
        default: return 0; // portal_num stays 0
    }
}
// TeleportToEntrancePosition: defenders at the courtyard, attackers on the east / west boat
// before the ships start, on the beach after.
inline constexpr LocalSaPosition kLocalSaDefenderEntrance = {1209.7f, -65.16f, 70.1f, 0.0f};
inline constexpr LocalSaPosition kLocalSaEastBoatEntrance = {2682.936f, -830.368f, 15.0f, 2.895f};
inline constexpr LocalSaPosition kLocalSaWestBoatEntrance = {2577.003f, 980.261f, 15.0f, 0.807f};
inline constexpr LocalSaPosition kLocalSaBeachEntrance = {1600.381f, -106.263f, 8.8745f, 3.78f};

// BG_SA_NPCs: ten anti-personnel cannons, five triggers, eight demolishers, two salesmen.
inline constexpr uint32_t kLocalSaCannonEntry = 27894, kLocalSaDemolisherEntry = 28781;
inline constexpr uint32_t kLocalSaSparklightEntry = 29260, kLocalSaRigsparkEntry = 29262, kLocalSaTriggerEntry = 23472;
inline constexpr size_t kLocalSaCannonCount = 10, kLocalSaDemolisherCount = 8;
inline constexpr std::array<LocalSaPosition, kLocalSaCannonCount> kLocalSaCannons = {{
    {1436.429f, 110.05f, 41.407f, 5.4f}, {1404.9023f, 84.758f, 41.183f, 5.46f}, {1068.693f, -86.951f, 93.81f, 0.02f},
    {1068.83f, -127.56f, 96.45f, 0.0912f}, {1422.115f, -196.433f, 42.1825f, 1.0222f}, {1454.887f, -220.454f, 41.956f, 0.9627f},
    {1232.345f, -187.517f, 66.945f, 0.45f}, {1249.634f, -224.189f, 66.72f, 0.635f}, {1236.213f, 92.287f, 64.965f, 5.751f},
    {1215.11f, 57.772f, 64.739f, 5.78f}}};
// Demolishers 1-4 on the beach, 5-6 at the east (right) workshop, 7-8 at the west (left) one.
inline constexpr std::array<LocalSaPosition, kLocalSaDemolisherCount> kLocalSaDemolishers = {{
    {1611.597656f, -117.270073f, 8.719355f, 2.513274f}, {1575.562500f, -158.421875f, 5.024450f, 2.129302f},
    {1618.047729f, 61.424641f, 7.248210f, 3.979351f}, {1575.103149f, 98.873344f, 2.830360f, 3.752458f},
    {1371.055786f, -317.071136f, 35.007359f, 1.947460f}, {1424.034912f, -260.195190f, 31.084425f, 2.820013f},
    {1353.139893f, 223.745438f, 35.265411f, 4.343684f}, {1404.809570f, 197.027237f, 32.046032f, 3.605401f}}};
inline constexpr LocalSaPosition kLocalSaSparklight = {1348.644165f, -298.786469f, 31.080130f, 1.710423f};
inline constexpr LocalSaPosition kLocalSaRigspark = {1358.191040f, 195.527786f, 31.018187f, 4.171337f};

// World states (WorldStateDefines.h).
inline constexpr uint32_t kLocalSaWsTimerMinutes = 3559, kLocalSaWsTimerTens = 3560, kLocalSaWsTimerSeconds = 3561,
                          kLocalSaWsEnableTimer = 3564, kLocalSaWsBonusTimer = 3571,
                          kLocalSaWsLeftAttackTokenA = 3626, kLocalSaWsRightAttackTokenA = 3627,
                          kLocalSaWsRightAttackTokenH = 3628, kLocalSaWsLeftAttackTokenH = 3629,
                          kLocalSaWsAllianceDefenseToken = 3630, kLocalSaWsHordeDefenseToken = 3631,
                          kLocalSaWsRightGyH = 3632, kLocalSaWsLeftGyH = 3633, kLocalSaWsCenterGyH = 3634,
                          kLocalSaWsLeftGyA = 3635, kLocalSaWsRightGyA = 3636, kLocalSaWsCenterGyA = 3637,
                          kLocalSaWsAllianceAttacks = 4352, kLocalSaWsHordeAttacks = 4353;

// Spell::EffectGameObjectDamage of the spells that hit the gates at TARGET_GAMEOBJECT_DEST_AREA: the
// effect's BasePoints + DieSides (one die) within the effect's SpellRadius.dbc radius. The Demolisher's
// Hurl Boulder (52338) triggers Boulder 52339 (1000 within radius 13, 10 yd); the Seaforium Blast 52408
// deals 1250 within radius 9 (20 yd).
struct LocalSaBuildingDamage { uint32_t spellId, damage; float radius; };
// and the Demolisher's Ram 60206 (WMO_DAMAGE 1500 at its front point, 3 yd; local_vehicle_scenes.inc).
inline constexpr std::array<LocalSaBuildingDamage, 4> kLocalSaBuildingDamage = {{
    {52338, 1000, 10.0f}, {52339, 1000, 10.0f}, {52408, 1250, 20.0f}, {60206, 1500, 3.0f}}};
inline constexpr const LocalSaBuildingDamage* localSaBuildingDamage(uint32_t spellId) {
    for (const auto& row : kLocalSaBuildingDamage) if (row.spellId == spellId) return &row;
    return nullptr;
}
// GameObject::IsInRange3d: the point inside the GameObjectDisplayInfo box (scaled) grown by the radius, in the
// object's frame; the reference's own rotation (sinB = dx/dist, cosB = dy/dist) is kept. Without a display
// box, WorldObject::IsWithinDist3d with the GO's object size (0.389 x scale).
inline bool localSaGameObjectInRange3d(bool hasBounds, const std::array<float, 3>& minimum, const std::array<float, 3>& maximum,
                                       float scale, const LocalSaPosition& go, float x, float y, float z, float radius) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(radius) || !std::isfinite(scale)) return false;
    float dx = x - go.x, dy = y - go.y;
    const float dz = z - go.z;
    if (!hasBounds) {
        const float r = radius + 0.388999998569489f * scale;
        return dx * dx + dy * dy + dz * dz <= r * r;
    }
    const float sinA = std::sin(go.orientation), cosA = std::cos(go.orientation);
    const float dist = std::sqrt(dx * dx + dy * dy);
    if (std::fabs(dist) < 1e-5f) return true; // G3D::fuzzyEq(dist, 0)
    const float sinB = dx / dist, cosB = dy / dist;
    dx = dist * (cosA * cosB + sinA * sinB);
    dy = dist * (cosA * sinB - sinA * cosB);
    return dx < maximum[0] * scale + radius && dx > minimum[0] * scale - radius &&
           dy < maximum[1] * scale + radius && dy > minimum[1] * scale - radius &&
           dz < maximum[2] * scale + radius && dz > minimum[2] * scale - radius;
}

// the Seaforium bombs. BG_SA_BOMB .. BG_SA_MAXOBJ: 68 piles (GAMEOBJECT_TYPE_SPELLCASTER 190753, data0
// Retrieve Seaforium 52415 = SPELL_EFFECT_CREATE_ITEM of the Massive Seaforium Charge 39213, data1 one charge)
// in the attackers' faction, added once per round (RESPAWN_ONE_DAY). The item's on-use Place Seaforium Charge
// 52410 summons the trap 190752 at the caster (EffectTransmitted's Seaforium charge branch); a trap of
// type 2 (a bomb) arms for the hardcoded 10 s (GameObject::Update, GO_NOT_READY) and then casts its
// data3 Seaforium Blast 52408 and leaves (GO_ACTIVATED -> GO_JUST_DEACTIVATED): 1250 fire to the enemies
// within radius 37 (7 yd) of the charge and 1250 to the buildings within radius 9 (20 yd). The trap's lock
// 1819 opens with Disarm 1843 and go_massive_seaforium_charge despawns a used charge. Holding the item
// keeps Carrying Seaforium 52418 (ITEM_SPELLTRIGGER_ON_NO_DELAY_USE, Player::ApplyItemObtainSpells): its
// PROC_FLAG_DEATH casts Drop Seaforium Charge 52417, a new pile at the corpse for 30 s (SUMMON_OBJECT_WILD,
// SpellDuration 9).
inline constexpr uint32_t kLocalSaBombEntry = 190753, kLocalSaChargeEntry = 190752, kLocalSaChargeItem = 39213;
inline constexpr uint32_t kLocalSaRetrieveSpell = 52415, kLocalSaPlaceSpell = 52410, kLocalSaBlastSpell = 52408,
                          kLocalSaCarryingSpell = 52418, kLocalSaDropSpell = 52417, kLocalSaDisarmSpell = 1843;
inline constexpr uint32_t kLocalSaChargeArmMs = 10000, kLocalSaDroppedBombMs = 30000, kLocalSaBlastDamage = 1250;
inline constexpr float kLocalSaBlastRadius = 7.0f;
inline constexpr uint8_t kLocalSaBlastSchoolMask = 4; // SPELL_SCHOOL_MASK_FIRE
inline constexpr size_t kLocalSaBombCount = 68;
inline constexpr std::array<LocalSaPosition, kLocalSaBombCount> kLocalSaBombs = {{
    {1333.45f, 211.354f, 31.0538f, 5.03666f}, {1334.29f, 209.582f, 31.0532f, 1.28088f}, {1332.72f, 210.049f, 31.0532f, 1.28088f}, {1334.28f, 210.78f, 31.0538f, 3.85856f},
    {1332.64f, 211.39f, 31.0532f, 1.29266f}, {1371.41f, 194.028f, 31.5107f, 0.753095f}, {1372.39f, 194.951f, 31.4679f, 0.753095f}, {1371.58f, 196.942f, 30.9349f, 1.01777f},
    {1370.43f, 196.614f, 30.9349f, 0.957299f}, {1369.46f, 196.877f, 30.9351f, 2.45348f}, {1370.35f, 197.361f, 30.9349f, 1.08689f}, {1369.47f, 197.941f, 30.9349f, 0.984787f},
    {1592.49f, 47.5969f, 7.52271f, 4.63218f}, {1593.91f, 47.8036f, 7.65856f, 4.63218f}, {1593.13f, 46.8106f, 7.54073f, 4.63218f}, {1589.22f, 36.3616f, 7.45975f, 4.64396f},
    {1588.24f, 35.5842f, 7.55613f, 4.79564f}, {1588.14f, 36.7611f, 7.49675f, 4.79564f}, {1595.74f, 35.5278f, 7.46602f, 4.90246f}, {1596.0f, 36.6475f, 7.47991f, 4.90246f},
    {1597.03f, 36.2356f, 7.48631f, 4.90246f}, {1597.93f, 37.1214f, 7.51725f, 4.90246f}, {1598.16f, 35.888f, 7.50018f, 4.90246f}, {1579.6f, -98.0917f, 8.48478f, 1.37996f},
    {1581.2f, -98.401f, 8.47483f, 1.37996f}, {1580.38f, -98.9556f, 8.4772f, 1.38781f}, {1585.68f, -104.966f, 8.88551f, 0.493246f}, {1586.15f, -106.033f, 9.10616f, 0.493246f},
    {1584.88f, -105.394f, 8.82985f, 0.493246f}, {1581.87f, -100.899f, 8.46164f, 0.929142f}, {1581.48f, -99.4657f, 8.46926f, 0.929142f}, {1583.2f, -91.2291f, 8.49227f, 1.40038f},
    {1581.94f, -91.0119f, 8.49977f, 1.40038f}, {1582.33f, -91.951f, 8.49353f, 1.1844f}, {1342.06f, -304.049f, 30.9532f, 5.59507f}, {1340.96f, -304.536f, 30.9458f, 1.28323f},
    {1341.22f, -303.316f, 30.9413f, 0.486051f}, {1342.22f, -302.939f, 30.986f, 4.87643f}, {1382.16f, -287.466f, 32.3063f, 4.80968f}, {1381.0f, -287.58f, 32.2805f, 4.80968f},
    {1381.55f, -286.536f, 32.3929f, 2.84225f}, {1382.75f, -286.354f, 32.4099f, 1.00442f}, {1379.92f, -287.34f, 32.2872f, 3.81615f}, {1100.52f, -2.41391f, 70.2984f, 0.131054f},
    {1099.35f, -2.13851f, 70.3375f, 4.4586f}, {1099.59f, -1.00329f, 70.238f, 2.49903f}, {1097.79f, 0.571316f, 70.159f, 4.00307f}, {1098.74f, -7.23252f, 70.7972f, 4.1523f},
    {1098.46f, -5.91443f, 70.6715f, 4.1523f}, {1097.53f, -7.39704f, 70.7959f, 4.1523f}, {1097.32f, -6.64233f, 70.7424f, 4.1523f}, {1096.45f, -5.96664f, 70.7242f, 4.1523f},
    {971.725f, 0.496763f, 86.8467f, 2.09233f}, {973.589f, 0.119518f, 86.7985f, 3.17225f}, {972.524f, 1.25333f, 86.8351f, 5.28497f}, {971.993f, 2.05668f, 86.8584f, 5.28497f},
    {973.635f, 2.11805f, 86.8197f, 2.36722f}, {974.791f, 1.74679f, 86.7942f, 1.5936f}, {974.771f, 3.0445f, 86.8125f, 0.647199f}, {979.554f, 3.6037f, 86.7923f, 1.69178f},
    {979.758f, 2.57519f, 86.7748f, 1.76639f}, {980.769f, 3.48904f, 86.7939f, 1.76639f}, {979.122f, 2.87109f, 86.7794f, 1.76639f}, {986.167f, 4.85363f, 86.8439f, 1.5779f},
    {986.176f, 3.50367f, 86.8217f, 1.5779f}, {987.33f, 4.67389f, 86.8486f, 1.5779f}, {985.23f, 4.65898f, 86.8368f, 1.5779f}, {984.556f, 3.54097f, 86.8137f, 1.5779f},
}};

enum class LocalSaEventKind : uint8_t {
    ShipsStarted,         // StartShips
    RoundStarted,         // ToggleTimer, DemolisherStartState(false), the timed achievement event
    RoundOneEnded,        // the attackers switch, ResetObjs, the 5 s wait (team = round one's attackers)
    RoundTwoOneMinute,    // BG_SA_TEXT_ROUND_TWO_START_ONE_MINUTE
    RoundTwoHalfMinute,   // BG_SA_TEXT_ROUND_TWO_START_HALF_MINUTE
    EndOfRoundCast,       // SPELL_SA_END_OF_ROUND at every player (a round's timer ran out)
    GateDamaged,          // GO_DESTRUCTIBLE_DAMAGED (damagedEvent)
    GateDestroyed,        // GO_DESTRUCTIBLE_DESTROYED (destroyedEvent + DestroyGate)
    GraveyardCaptured,    // CaptureGraveyard
    RelicCaptured,        // EventPlayerUsedGO by an attacker
    DemolisherRespawn,    // UpdateDemolisherSpawns
    MatchEnded,           // EndBattleground (team = winner, Neutral a draw)
};
struct LocalSaEvent {
    LocalSaEventKind kind;
    uint8_t index = 0;      // gate, graveyard or demolisher slot
    LocalSaTeam team = LocalSaTeam::Neutral;
    bool honor = false;     // GateDestroyed: DestroyGate's rewardHonor
};
struct LocalSaRoundScore { LocalSaTeam winner = LocalSaTeam::Alliance; uint32_t timeMs = 0; };
struct LocalSaGate {
    uint32_t health = 0, maxHealth = 0;
    LocalSaGateState state = LocalSaGateState::Ok;
    bool modifiable = false; // SetDestructibleBuildingModifyState
    bool operator==(const LocalSaGate&) const = default;
};

class LocalStrandOfTheAncients {
public:
    // Init + SetupBattleground: the random first attackers, the warm-up from the battleground's creation.
    bool start(uint64_t match, LocalSaTeam firstAttackers) {
        if (!match || active_ || (firstAttackers != LocalSaTeam::Alliance && firstAttackers != LocalSaTeam::Horde)) return false;
        match_ = match; active_ = true; inProgress_ = false; attackers_ = firstAttackers; status_ = LocalSaStatus::Warmup;
        totalMs_ = 0; endRoundMs_ = kLocalSaRoundMs; shipsStarted_ = false; timerEnabled_ = false; relicClicked_ = false;
        waitMs_ = 0; initSecondRound_ = false; signaledTwo_ = false; signaledTwoHalf_ = false; nextShipIsEast_ = true;
        rounds_ = {}; winner_ = LocalSaTeam::Neutral; notEvenAScratch_ = {true, true};
        demolisherDead_ = {}; demolisherRespawnMs_ = {}; demolisherArmed_ = {}; events_.clear();
        resetObjects();
        return true;
    }
    // The battleground's STATUS_IN_PROGRESS (the 2 minute start delay): round one ends only after it.
    void setInProgress(bool inProgress) { inProgress_ = inProgress; }

    // PostUpdateImpl with the elapsed time; one step per call, the host ticks it at its update rate.
    bool advance(uint32_t diffMs) {
        if (!active_ || status_ == LocalSaStatus::Ended) return false;
        if (initSecondRound_) {
            if (waitMs_ < diffMs) {
                if (!signaledTwo_) { signaledTwo_ = true; initSecondRound_ = false; push(LocalSaEventKind::RoundTwoOneMinute); }
            } else { waitMs_ -= diffMs; return true; }
        }
        totalMs_ += diffMs;
        if (status_ == LocalSaStatus::Warmup) {
            endRoundMs_ = kLocalSaRoundMs;
            if (totalMs_ >= kLocalSaWarmupMs) {
                totalMs_ = 0; toggleTimer(); demolisherStartState(false); status_ = LocalSaStatus::RoundOne;
                push(LocalSaEventKind::RoundStarted, 0, attackers_);
            }
            if (totalMs_ >= kLocalSaBoatStartMs) startShips();
            return true;
        }
        if (status_ == LocalSaStatus::SecondWarmup) {
            endRoundMs_ = rounds_[0].timeMs < kLocalSaRoundMs ? rounds_[0].timeMs : kLocalSaRoundMs;
            if (totalMs_ >= kLocalSaSecondWarmupMs) {
                totalMs_ = 0; toggleTimer(); demolisherStartState(false); status_ = LocalSaStatus::RoundTwo;
                inProgress_ = true; // SetStatus(STATUS_IN_PROGRESS), Preparation removed
                push(LocalSaEventKind::RoundStarted, 1, attackers_);
            }
            if (totalMs_ >= kLocalSaSecondWarmupHalfMs && !signaledTwoHalf_) {
                signaledTwoHalf_ = true; push(LocalSaEventKind::RoundTwoHalfMinute);
            }
            startShips();
            return true;
        }
        if (!inProgress_) return true;
        if (status_ == LocalSaStatus::RoundOne && (totalMs_ >= kLocalSaRoundMs || relicClicked_)) {
            if (relicClicked_) { rounds_[0].winner = attackers_; rounds_[0].timeMs = totalMs_; }
            else {
                push(LocalSaEventKind::EndOfRoundCast);
                rounds_[0].winner = attackers_; // as the reference: the attackers, also on the timer
                rounds_[0].timeMs = kLocalSaRoundMs;
            }
            push(LocalSaEventKind::RoundOneEnded, 0, attackers_);
            relicClicked_ = false; attackers_ = localSaOther(attackers_); status_ = LocalSaStatus::SecondWarmup;
            totalMs_ = 0; toggleTimer(); waitMs_ = kLocalSaRoundTwoWaitMs; signaledTwo_ = false; signaledTwoHalf_ = false;
            initSecondRound_ = true; inProgress_ = false; // ResetObjs sets STATUS_WAIT_JOIN for the Preparation
            resetObjects();
            return true;
        }
        if (status_ == LocalSaStatus::RoundTwo && totalMs_ >= endRoundMs_) {
            push(LocalSaEventKind::EndOfRoundCast);
            rounds_[1].timeMs = kLocalSaRoundMs; rounds_[1].winner = localSaOther(attackers_);
            endByScores();
            return true;
        }
        if (status_ == LocalSaStatus::RoundOne || status_ == LocalSaStatus::RoundTwo) updateDemolishers(diffMs);
        return true;
    }

    // GameObject::ModifyHealth(-damage) on a gate (Spell::EffectGameObjectDamage; the caster's faction
    // hostile to the gate's, i.e. an attacker). Returns whether the health changed.
    bool damageGate(size_t gate, uint32_t damage, LocalSaTeam source) {
        if (!active_ || gate >= kLocalSaGateCount || !damage || source != attackers_) return false;
        auto& g = gates_[gate];
        if (!g.maxHealth) return false;
        const int64_t change = g.modifiable ? -int64_t(damage) : 0;
        if (change < 0 && !g.health) return false;
        const uint32_t before = g.health;
        const int64_t next = int64_t(g.health) + change;
        g.health = next <= 0 ? 0 : next >= int64_t(g.maxHealth) ? g.maxHealth : uint32_t(next);
        auto state = g.state;
        if (!g.health) state = LocalSaGateState::Destroyed;
        else if (g.health <= kLocalSaGates[gate].damagedNumHits) state = LocalSaGateState::Damaged;
        else if (g.health == g.maxHealth) state = LocalSaGateState::Ok;
        if (state != g.state) setGateState(gate, state);
        return g.health != before;
    }

    // EventPlayerClickedOnFlag -> CaptureGraveyard: an attacker at an interactable flag of a graveyard
    // the attackers do not hold yet.
    bool clickFlag(uint32_t entry, LocalSaTeam team) {
        if (!active_ || status_ == LocalSaStatus::Ended) return false;
        const int gy = localSaFlagGraveyard(entry);
        if (gy < 0 || !canInteractWithFlag(LocalSaGraveyardId(gy))) return false;
        if (graveyards_[gy] == attackers_ || team != attackers_) return false;
        graveyards_[gy] = team;
        push(LocalSaEventKind::GraveyardCaptured, uint8_t(gy), team);
        return true;
    }
    // EventPlayerUsedGO on the Titan Relic by an attacker once both inner gates are down.
    bool useRelic(LocalSaTeam team) {
        if (!active_ || status_ == LocalSaStatus::Ended || !canInteractWithRelic() || team != attackers_) return false;
        push(LocalSaEventKind::RelicCaptured, 0, team);
        if (status_ == LocalSaStatus::RoundOne) relicClicked_ = true;
        else if (status_ == LocalSaStatus::RoundTwo) {
            rounds_[1].winner = attackers_; rounds_[1].timeMs = totalMs_; toggleTimer();
            endByScores();
        }
        return true;
    }
    // HandleKillUnit of a demolisher: Not Even a Scratch is lost for the attackers; the host scores the kill.
    void demolisherKilled(size_t slot) {
        if (!active_ || slot >= kLocalSaDemolisherCount) return;
        notEvenAScratch_[index(attackers_)] = false;
        demolisherDead_[slot] = true;
    }
    // A demolisher the host saw die otherwise (no killer): only the respawn timer.
    void demolisherDied(size_t slot) { if (active_ && slot < kLocalSaDemolisherCount) demolisherDead_[slot] = true; }
    // BattlegroundSA::EndBattleground on a premature end.
    void endPrematurely(LocalSaTeam winner) { if (active_ && status_ != LocalSaStatus::Ended) finish(winner); }

    // CanInteractWithObject.
    bool canInteractWithFlag(LocalSaGraveyardId gy) const {
        if (gy == LocalSaGraveyardId::Central && !eitherDestroyed(LocalSaGateId::Red, LocalSaGateId::Purple)) return false;
        if (gy != LocalSaGraveyardId::Central && gy != LocalSaGraveyardId::Left && gy != LocalSaGraveyardId::Right) return false;
        return eitherDestroyed(LocalSaGateId::Green, LocalSaGateId::Blue);
    }
    bool canInteractWithRelic() const {
        return gateState(LocalSaGateId::Ancient) == LocalSaGateState::Destroyed && gateState(LocalSaGateId::Yellow) == LocalSaGateState::Destroyed &&
               canInteractWithFlag(LocalSaGraveyardId::Central);
    }
    // AllowDefenseOfTheAncients: a defender while no gate is destroyed.
    bool defenseOfTheAncients(LocalSaTeam team) const {
        if (team == attackers_) return false;
        return std::none_of(gates_.begin(), gates_.end(), [](const auto& g) { return g.state == LocalSaGateState::Destroyed; });
    }
    // TeleportToEntrancePosition: the position for a member of `team`; alternates the boats.
    LocalSaPosition entrance(LocalSaTeam team) {
        if (team != attackers_) return kLocalSaDefenderEntrance;
        if (shipsStarted_) return kLocalSaBeachEntrance;
        const auto at = nextShipIsEast_ ? kLocalSaEastBoatEntrance : kLocalSaWestBoatEntrance;
        nextShipIsEast_ = !nextShipIsEast_;
        return at;
    }
    // GetClosestGraveyard with the graveyards' WorldSafeLocs positions (BG_SA_Graveyards order); -1 none.
    // The reference's distance multiplies the squares (sqrt(dx^2 * dy^2)); kept as is.
    int closestGraveyard(LocalSaTeam team, float x, float y, const std::array<LocalSaPosition, kLocalSaGraveyardCount>& at) const {
        int closest = -1; float mindist = 999999.0f;
        for (size_t i = 0; i < kLocalSaGraveyardCount; ++i) {
            if (graveyards_[i] != team) continue;
            if (i == size_t(LocalSaGraveyardId::Beach)) { if (x > 1400) return int(i); continue; }
            const float dist = std::sqrt(std::pow(at[i].x - x, 2.0f) * std::pow(at[i].y - y, 2.0f));
            if (dist < mindist) { mindist = dist; closest = int(i); }
        }
        if (closest < 0 && graveyards_[size_t(LocalSaGraveyardId::Beach)] == team) return int(LocalSaGraveyardId::Beach);
        return closest;
    }
    // SendTime: minutes, tens of seconds, seconds of the round's remaining time.
    std::array<uint32_t, 3> timer() const {
        const uint32_t left = endRoundMs_ > totalMs_ ? endRoundMs_ - totalMs_ : 0;
        return {left / 60000, (left % 60000) / 10000, ((left % 60000) % 10000) / 1000};
    }

    std::vector<LocalSaEvent> drainEvents() { auto out = std::move(events_); events_.clear(); return out; }

    bool active() const { return active_; }
    bool finished() const { return status_ == LocalSaStatus::Ended; }
    uint64_t match() const { return match_; }
    LocalSaStatus status() const { return status_; }
    LocalSaTeam attackers() const { return attackers_; }
    LocalSaTeam defenders() const { return localSaOther(attackers_); }
    LocalSaTeam winner() const { return winner_; }
    bool shipsStarted() const { return shipsStarted_; }
    bool timerEnabled() const { return timerEnabled_; }
    bool inProgress() const { return inProgress_; }
    uint32_t totalMs() const { return totalMs_; }
    uint32_t endRoundMs() const { return endRoundMs_; }
    const std::array<LocalSaGate, kLocalSaGateCount>& gates() const { return gates_; }
    LocalSaGateState gateState(LocalSaGateId g) const { return gates_[size_t(g)].state; }
    const std::array<LocalSaTeam, kLocalSaGraveyardCount>& graveyards() const { return graveyards_; }
    const std::array<LocalSaRoundScore, 2>& rounds() const { return rounds_; }
    bool notEvenAScratch(LocalSaTeam team) const { return team != LocalSaTeam::Neutral && notEvenAScratch_[index(team)]; }
    bool demolisherDead(size_t slot) const { return slot < kLocalSaDemolisherCount && demolisherDead_[slot]; }

private:
    static size_t index(LocalSaTeam t) { return size_t(t) & 1u; }
    void push(LocalSaEventKind kind, uint8_t i = 0, LocalSaTeam team = LocalSaTeam::Neutral, bool honor = false) {
        events_.push_back({kind, i, team, honor});
    }
    bool eitherDestroyed(LocalSaGateId a, LocalSaGateId b) const {
        return gateState(a) == LocalSaGateState::Destroyed || gateState(b) == LocalSaGateState::Destroyed;
    }
    // ResetObjs: every gate whole and locked, the beach the attackers', the rest the defenders'.
    void resetObjects() {
        for (size_t i = 0; i < kLocalSaGateCount; ++i) {
            const auto& t = kLocalSaGates[i];
            gates_[i] = {t.intactNumHits + t.damagedNumHits, t.intactNumHits + t.damagedNumHits, LocalSaGateState::Ok, false};
        }
        for (size_t i = 0; i < kLocalSaGraveyardCount; ++i)
            graveyards_[i] = i == size_t(LocalSaGraveyardId::Beach) ? attackers_ : localSaOther(attackers_);
        shipsStarted_ = false; nextShipIsEast_ = true; totalMs_ = 0;
        demolisherDead_ = {}; demolisherRespawnMs_ = {}; demolisherArmed_ = {};
    }
    void startShips() { if (!shipsStarted_) { shipsStarted_ = true; push(LocalSaEventKind::ShipsStarted); } }
    void toggleTimer() { timerEnabled_ = !timerEnabled_; }
    // DemolisherStartState(false): the first two gates take damage from the round's start.
    void demolisherStartState(bool start) {
        if (!start) { gates_[size_t(LocalSaGateId::Green)].modifiable = true; gates_[size_t(LocalSaGateId::Blue)].modifiable = true; }
    }
    // SetDestructibleState (setHealth false) -> EventPlayerDamagedGO / DestroyGate.
    void setGateState(size_t gate, LocalSaGateState state) {
        auto& g = gates_[gate];
        g.state = state;
        if (state == LocalSaGateState::Damaged) { push(LocalSaEventKind::GateDamaged, uint8_t(gate), attackers_); return; }
        if (state != LocalSaGateState::Destroyed) return;
        switch (LocalSaGateId(gate)) { // EventPlayerDamagedGO(destroyedEvent): the next ring takes damage
            case LocalSaGateId::Blue: case LocalSaGateId::Green:
                gates_[size_t(LocalSaGateId::Red)].modifiable = true; gates_[size_t(LocalSaGateId::Purple)].modifiable = true; break;
            case LocalSaGateId::Red: case LocalSaGateId::Purple:
                gates_[size_t(LocalSaGateId::Yellow)].modifiable = true; break;
            case LocalSaGateId::Yellow:
                gates_[size_t(LocalSaGateId::Ancient)].modifiable = true; break;
            default: break;
        }
        bool honor = true; // DestroyGate: no honor for the second gate of a ring
        switch (LocalSaGateId(gate)) {
            case LocalSaGateId::Green: honor = gateState(LocalSaGateId::Blue) != LocalSaGateState::Destroyed; break;
            case LocalSaGateId::Blue: honor = gateState(LocalSaGateId::Green) != LocalSaGateState::Destroyed; break;
            case LocalSaGateId::Red: honor = gateState(LocalSaGateId::Purple) != LocalSaGateState::Destroyed; break;
            case LocalSaGateId::Purple: honor = gateState(LocalSaGateId::Red) != LocalSaGateState::Destroyed; break;
            default: break;
        }
        push(LocalSaEventKind::GateDestroyed, uint8_t(gate), attackers_, honor);
    }
    // UpdateDemolisherSpawns: 30 s after a demolisher is first seen dead it returns to its spawn.
    void updateDemolishers(uint32_t diffMs) {
        for (size_t i = 0; i < kLocalSaDemolisherCount; ++i) {
            if (!demolisherDead_[i]) continue;
            if (!demolisherArmed_[i]) { demolisherArmed_[i] = true; demolisherRespawnMs_[i] = kLocalSaDemolisherRespawnMs; continue; }
            demolisherRespawnMs_[i] = demolisherRespawnMs_[i] > diffMs ? demolisherRespawnMs_[i] - diffMs : 0;
            if (!demolisherRespawnMs_[i]) {
                demolisherDead_[i] = false; demolisherArmed_[i] = false;
                push(LocalSaEventKind::DemolisherRespawn, uint8_t(i), attackers_);
            }
        }
    }
    // The round with the shorter time wins; equal times are a draw.
    void endByScores() {
        if (rounds_[0].timeMs == rounds_[1].timeMs) finish(LocalSaTeam::Neutral);
        else if (rounds_[0].timeMs < rounds_[1].timeMs) finish(rounds_[0].winner);
        else finish(rounds_[1].winner);
    }
    void finish(LocalSaTeam w) {
        winner_ = w; status_ = LocalSaStatus::Ended; timerEnabled_ = false;
        push(LocalSaEventKind::MatchEnded, 0, w);
    }

    uint64_t match_ = 0;
    bool active_ = false, inProgress_ = false, shipsStarted_ = false, timerEnabled_ = false, relicClicked_ = false;
    bool initSecondRound_ = false, signaledTwo_ = false, signaledTwoHalf_ = false, nextShipIsEast_ = true;
    LocalSaTeam attackers_ = LocalSaTeam::Alliance, winner_ = LocalSaTeam::Neutral;
    LocalSaStatus status_ = LocalSaStatus::NotStarted;
    uint32_t totalMs_ = 0, endRoundMs_ = kLocalSaRoundMs, waitMs_ = 0;
    std::array<LocalSaGate, kLocalSaGateCount> gates_{};
    std::array<LocalSaTeam, kLocalSaGraveyardCount> graveyards_{};
    std::array<LocalSaRoundScore, 2> rounds_{};
    std::array<bool, 2> notEvenAScratch_{true, true};
    std::array<bool, kLocalSaDemolisherCount> demolisherDead_{}, demolisherArmed_{};
    std::array<uint32_t, kLocalSaDemolisherCount> demolisherRespawnMs_{};
    std::vector<LocalSaEvent> events_;
};

} // namespace wowee::game
