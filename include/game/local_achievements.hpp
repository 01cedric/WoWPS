#pragma once
// Achievements as AchievementMgr keeps them: each character's criteria progress (SetCriteriaProgress: set,
// accumulate or highest), CanUpdateCriteria (the achievement's map and faction, a BG_MAP requirement, a criteria not
// yet done), IsCompletedCriteria / IsCompletedAchievement (all criteria, Minimum_Criteria of them, the SUMM total,
// the shared criteria of Shares_Criteria; a COUNTER never completes) and CompletedAchievement (its date and the
// COMPLETE_ACHIEVEMENT criteria naming it). The rows come from tools/local_realm/generate_achievements.py.
#include "game/local_gameplay.hpp"
#include "game/local_exploration.hpp"
#include "game/local_bags.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <unordered_map>
#include <vector>

namespace wowee::game {

struct LocalAchievement { uint32_t id; int32_t faction, map; uint32_t category, points, flags, minCriteria, sharesCriteria; };
// difficulty: achievement_criteria_data MAP_DIFFICULTY (12, 0xff any); maxPlayers: MAP_PLAYER_COUNT (14, 0 any);
// instanceCheck: an INSTANCE_SCRIPT (18) row answered by localInstanceCriteriaMeet.
// timedType / timedMisc / timeLimit: Achievement_Criteria timedCriteriaStartType / timedCriteriaMiscId / timeLimit (seconds).
struct LocalAchievementCriteria { uint32_t id, achievement, type, asset, quantity, flags, dataKind, dataValue, followed, difficulty, maxPlayers, instanceCheck,
                                  timedType, timedMisc, timeLimit; };
struct LocalAchievementQuestZone { uint32_t quest, zone; };
inline constexpr LocalAchievement kLocalAchievements[] = {
#define LOCAL_ACHIEVEMENTS
#include "game/local_achievements_generated.inc"
#undef LOCAL_ACHIEVEMENTS
};
inline constexpr LocalAchievementCriteria kLocalAchievementCriteria[] = {
#define LOCAL_ACHIEVEMENT_CRITERIA
#include "game/local_achievements_generated.inc"
#undef LOCAL_ACHIEVEMENT_CRITERIA
};
// achievement_reward: the title (CharTitles bit_index by team) and the item mailed by the sender creature.
struct LocalAchievementReward { uint32_t achievement, titleAlliance, titleHorde, item, sender; const char* subject; const char* body; };
inline constexpr LocalAchievementReward kLocalAchievementRewards[] = {
#define LOCAL_ACHIEVEMENT_REWARDS
#include "game/local_achievements_generated.inc"
#undef LOCAL_ACHIEVEMENT_REWARDS
};
inline const LocalAchievementReward* localAchievementReward(uint32_t id) {
    const auto* end = std::end(kLocalAchievementRewards);
    const auto* it = std::lower_bound(std::begin(kLocalAchievementRewards), end, id, [](const LocalAchievementReward& r, uint32_t k) { return r.achievement < k; });
    return it != end && it->achievement == id ? it : nullptr;
}
inline constexpr uint32_t kLocalMaxTitleIndex = 6 * 32; // PLAYER__FIELD_KNOWN_TITLES (3 x uint64)
inline bool localHasTitle(const LocalRealmPlayer& p, uint32_t bit) { return bit && bit < kLocalMaxTitleIndex && (p.knownTitles[bit / 32] >> (bit % 32) & 1u); }
/// 4.1877 a SCRIPT (11) criteria answered by one creature AI's GetData (generate_achievements.py SCRIPT_CHECKS), sorted by
/// entry. op 0: the data set, 1: clear, 2: data >= value, 3: data <= value, 4: data == value.
struct LocalAchievementScriptCheck { uint32_t entry, criteria, data, op, value; };
inline constexpr LocalAchievementScriptCheck kLocalAchievementScriptChecks[] = {
#define LOCAL_ACHIEVEMENT_SCRIPT_CHECKS
#include "game/local_achievements_generated.inc"
#undef LOCAL_ACHIEVEMENT_SCRIPT_CHECKS
    {UINT32_MAX, 0u, 0u, 0u, 0u}
};
inline std::pair<const LocalAchievementScriptCheck*, const LocalAchievementScriptCheck*> localAchievementScriptChecks(uint32_t entry) {
    const auto* end = std::end(kLocalAchievementScriptChecks) - 1;
    const auto less = [](const LocalAchievementScriptCheck& r, uint32_t k) { return r.entry < k; };
    const auto* first = std::lower_bound(std::begin(kLocalAchievementScriptChecks), end, entry, less);
    const auto* last = first;
    while (last != end && last->entry == entry) ++last;
    return {first, last};
}
/// P15 a SCRIPT (11) criteria answered by the source character's equipment (generate_achievements.py EQUIP_CHECKS:
/// AchievementCriteriaScript::OnCheck's Player::HasItemOrGemWithIdEquipped), sorted by criteria: every group needs one of
/// its items worn.
struct LocalAchievementEquipCheck { uint32_t criteria, group, item; };
inline constexpr LocalAchievementEquipCheck kLocalAchievementEquipChecks[] = {
#define LOCAL_ACHIEVEMENT_EQUIP_CHECKS
#include "game/local_achievements_generated.inc"
#undef LOCAL_ACHIEVEMENT_EQUIP_CHECKS
    {UINT32_MAX, 0u, 0u}
};
inline bool localAchievementEquipMet(const LocalRealmPlayer& p, uint32_t criteria) {
    const auto* end = std::end(kLocalAchievementEquipChecks) - 1;
    const auto* it = std::lower_bound(std::begin(kLocalAchievementEquipChecks), end, criteria,
                                      [](const LocalAchievementEquipCheck& r, uint32_t k) { return r.criteria < k; });
    while (it != end && it->criteria == criteria) {
        const uint32_t group = it->group;
        bool worn = false;
        for (; it != end && it->criteria == criteria && it->group == group; ++it)
            if (std::find(p.equipment.begin(), p.equipment.end(), it->item) != p.equipment.end()) worn = true;
        if (!worn) return false;
    }
    return true;
}
/// P15 the HOLIDAY (16) data rows (generate_achievements.py): the criteria moves only while that holiday runs
/// (AchievementCriteriaData::Meets: IsHolidayActive(holiday.id)). Sorted by criteria.
struct LocalAchievementHolidayCheck { uint32_t criteria, holiday; };
inline constexpr LocalAchievementHolidayCheck kLocalAchievementHolidayChecks[] = {
#define LOCAL_ACHIEVEMENT_HOLIDAY_CHECKS
#include "game/local_achievements_generated.inc"
#undef LOCAL_ACHIEVEMENT_HOLIDAY_CHECKS
    {UINT32_MAX, 0u}
};
inline bool localAchievementHolidayMet(uint32_t criteria, const std::vector<uint32_t>& active) {
    const auto* end = std::end(kLocalAchievementHolidayChecks) - 1;
    for (auto* it = std::lower_bound(std::begin(kLocalAchievementHolidayChecks), end, criteria,
                                     [](const LocalAchievementHolidayCheck& r, uint32_t k) { return r.criteria < k; });
         it != end && it->criteria == criteria; ++it)
        if (std::find(active.begin(), active.end(), it->holiday) == active.end()) return false;
    return true;
}
inline bool localAchievementScriptCheckMet(const LocalAchievementScriptCheck& c, uint32_t data) {
    switch (c.op) {
    case 0: return data != 0;
    case 1: return data == 0;
    case 2: return data >= c.value;
    case 3: return data <= c.value;
    default: return data == c.value;
    }
}
inline constexpr LocalAchievementQuestZone kLocalAchievementQuestZones[] = {
#define LOCAL_ACHIEVEMENT_QUEST_ZONES
#include "game/local_achievements_generated.inc"
#undef LOCAL_ACHIEVEMENT_QUEST_ZONES
};

// AchievementFlags / AchievementCriteriaTypes the realm reads.
inline constexpr uint32_t kLocalAchievementFlagCounter = 0x1, kLocalAchievementFlagSumm = 0x8;
namespace LocalAchievementType {
inline constexpr uint32_t KillCreature = 0, WinBg = 1, ReachLevel = 5, ReachSkillLevel = 7, CompleteAchievement = 8, CompleteQuestCount = 9,
    CompleteQuestsInZone = 11, ExploreArea = 43, KilledByCreature = 20, CompleteQuest = 27, WinArena = 32, LearnSpell = 34, OwnItem = 36,
    LearnSkillLevel = 40, UseItem = 41, LootItem = 42, GainReputation = 46, GainExaltedReputation = 47, VisitBarberShop = 48,
    EquipItem = 57, MoneyFromQuestReward = 62, UseGameObject = 68, GoldSpentAtBarber = 65, LootMoney = 67, FishInGameObject = 72,
    WinDuel = 76, LoseDuel = 77, CriteriaTypeCount = 124,
    // 4.880
    DeathAtMap = 16, Death = 17, DeathsFrom = 26, DoEmote = 54, MoneyFromVendors = 59, GoldSpentForTalents = 60,
    NumberOfTalentResets = 61, GoldSpentForTravelling = 63, GoldSpentForMail = 66, HighestGoldValueOwned = 86,
    GainReveredReputation = 87, GainHonoredReputation = 88, KnownFactions = 89, RollNeed = 93, RollGreed = 94,
    QuestAbandoned = 107, FlightPathsTaken = 108, EarnAchievementPoints = 115,
    // 4.887
    HonorableKillAtArea = 31, HonorableKill = 35, HkClass = 52, HkRace = 53, EarnHonorableKill = 113,
    // Spell::DoAllEffectOnTarget / Spell::finish
    BeSpellTarget = 28, CastSpell = 29, BeSpellTarget2 = 69,
    CastSpell2 = 110, // P15 (only the runtime's RUNTIME_CAST_SPELLS2 are followed)
    // Player::HandleFall
    FallWithoutDying = 24,
    // Unit::Kill: GET_KILLING_BLOWS of the killer (its charmer or owner), counted only with a T_CREATURE row
    GetKillingBlows = 56;
}

inline const LocalAchievement* localAchievement(uint32_t id) {
    const auto* end = std::end(kLocalAchievements);
    const auto* it = std::lower_bound(std::begin(kLocalAchievements), end, id, [](const LocalAchievement& r, uint32_t k) { return r.id < k; });
    return it != end && it->id == id ? it : nullptr;
}
/// GetAchievementCriteriaByAchievement / ByType and GetAchievementByReferencedId, built once.
struct LocalAchievementIndex {
    std::unordered_map<uint32_t, std::vector<const LocalAchievementCriteria*>> byAchievement;
    std::array<std::vector<const LocalAchievementCriteria*>, LocalAchievementType::CriteriaTypeCount> byType;
    std::unordered_map<uint32_t, std::vector<const LocalAchievement*>> referencing;
    // GetTimedAchievementCriteriaByType: the followed timed criteria by (start type << 32 | start misc id).
    std::unordered_map<uint64_t, std::vector<const LocalAchievementCriteria*>> timedByStart;
};
inline const LocalAchievementIndex& localAchievementIndex() {
    static const LocalAchievementIndex index = [] {
        LocalAchievementIndex x;
        for (const auto& c : kLocalAchievementCriteria) {
            x.byAchievement[c.achievement].push_back(&c);
            if (c.followed && c.type < LocalAchievementType::CriteriaTypeCount) x.byType[c.type].push_back(&c);
            if (c.followed && c.timeLimit) x.timedByStart[uint64_t(c.timedType) << 32 | c.timedMisc].push_back(&c);
        }
        for (const auto& a : kLocalAchievements) if (a.sharesCriteria) x.referencing[a.sharesCriteria].push_back(&a);
        return x;
    }();
    return index;
}

inline bool localHasAchieved(const LocalRealmPlayer& p, uint32_t id) {
    const auto it = std::lower_bound(p.achievementsEarned.begin(), p.achievementsEarned.end(), id,
                                     [](const LocalAchievementEarned& e, uint32_t k) { return e.achievement < k; });
    return it != p.achievementsEarned.end() && it->achievement == id;
}
inline const LocalAchievementProgress* localAchievementProgress(const LocalRealmPlayer& p, uint32_t criteria) {
    const auto it = std::lower_bound(p.achievementProgress.begin(), p.achievementProgress.end(), criteria,
                                     [](const LocalAchievementProgress& e, uint32_t k) { return e.criteria < k; });
    return it != p.achievementProgress.end() && it->criteria == criteria ? &*it : nullptr;
}

/// 4.1895 AchievementMgr::_timedAchievements: the running timer of a timed criteria, if any.
inline const LocalAchievementTimer* localAchievementTimer(const LocalRealmPlayer& p, uint32_t criteria) {
    for (const auto& t : p.achievementTimers) if (t.criteria == criteria) return &t;
    return nullptr;
}
/// 4.1895 AchievementMgr::RemoveCriteriaProgress: the record goes (the client gets SMSG_CRITERIA_DELETED).
inline bool localAchievementRemoveProgress(LocalRealmPlayer& p, uint32_t criteria) {
    const auto it = std::lower_bound(p.achievementProgress.begin(), p.achievementProgress.end(), criteria,
                                     [](const LocalAchievementProgress& e, uint32_t k) { return e.criteria < k; });
    if (it == p.achievementProgress.end() || it->criteria != criteria) return false;
    p.achievementProgress.erase(it);
    return true;
}
inline bool localAchievementCompleted(const LocalRealmPlayer& p, const LocalAchievement& a);
/// AchievementMgr::IsCompletedCriteria for the types the realm counts (the others never complete).
inline bool localAchievementCriteriaDone(const LocalRealmPlayer& p, const LocalAchievementCriteria& c, const LocalAchievement& a) {
    using namespace LocalAchievementType;
    if (a.flags & kLocalAchievementFlagCounter) return false;
    if (localHasAchieved(p, a.id)) {
        bool all = true;
        if (const auto ref = localAchievementIndex().referencing.find(a.id); ref != localAchievementIndex().referencing.end())
            for (const auto* other : ref->second) if (!localAchievementCompleted(p, *other)) { all = false; break; }
        if (all) return true;
    }
    const auto* progress = localAchievementProgress(p, c.id);
    if (!progress) return false;
    switch (c.type) {
    case CompleteAchievement: case CompleteQuest: case LearnSpell: case ExploreArea: return progress->counter >= 1;
    case LearnSkillLevel: return progress->counter >= c.quantity * 75;
    case KilledByCreature: case GoldSpentAtBarber: case LoseDuel: return false;
    default: return progress->counter >= c.quantity;
    }
}
/// AchievementMgr::IsCompletedAchievement.
inline bool localAchievementCompleted(const LocalRealmPlayer& p, const LocalAchievement& a) {
    if (a.flags & kLocalAchievementFlagCounter) return false;
    const auto& index = localAchievementIndex();
    const auto list = index.byAchievement.find(a.sharesCriteria ? a.sharesCriteria : a.id);
    if (list == index.byAchievement.end() || list->second.empty()) return false;
    if (a.flags & kLocalAchievementFlagSumm) {
        uint64_t count = 0;
        for (const auto* c : list->second) {
            const auto* progress = localAchievementProgress(p, c->id);
            if (!progress) continue;
            count += progress->counter;
            if (count >= c->quantity) return true;
        }
        return false;
    }
    uint32_t count = 0;
    bool all = true;
    for (const auto* c : list->second) {
        if (localAchievementCriteriaDone(p, *c, a)) ++count; else all = false;
        if (a.minCriteria > 0 && a.minCriteria <= count) return true;
    }
    return all && a.minCriteria == 0;
}

/// Where the character is when a criteria updates: CanUpdateCriteria's map, S_AREA's area, the team, and the date.
// difficulty: the instance's (InstanceSave::GetDifficulty, 0 outside one); players: the characters in the map
// instance (Map::GetPlayersCountExceptGMs).
struct LocalAchievementContext { uint32_t mapId = 0, areaId = 0; bool horde = false; uint32_t now = 0; uint8_t difficulty = 0; uint32_t players = 0;
                                 // the instance script's runtime achievement flags now met (LocalGameplay::Impl::instanceCriteriaMet).
                                 std::vector<uint32_t> metCriteria;
                                 // the fail-once flags a death set (LocalGameplay::Impl::instanceCriteriaFailed) and
                                 // the instance's DONE boss ids (bit per InstanceScript boss id).
                                 std::vector<uint32_t> failedCriteria; uint64_t bossDoneMask = 0;
                                 // the update's target unit (UpdateAchievementCriteria's `unit`: the killed creature, a
                                 // spell's caster) for T_AURA (7): whether it holds an aura; empty when there is no target.
                                 std::function<bool(uint32_t)> targetHasAura;
                                 // S_AURA (5): whether the source character holds an aura (Player::HasAuraEffect).
                                 std::function<bool(uint32_t)> sourceHasAura;
                                 // P15 the holidays running now (IsHolidayActive: LocalGameplay::Impl::holidayActive).
                                 std::vector<uint32_t> activeHolidays;
                                 // the entry of the creature the character rides (Player::GetVehicleBase), 0 on foot.
                                 uint32_t vehicleEntry = 0;
                                 // the criteria a script's per-character list holds this character under
                                 // (LocalGameplay::Impl::instanceCharacterMarks).
                                 std::vector<uint32_t> characterMarks; };
/// 4.1637 InstanceScript::CheckAchievementCriteriaMeet for the INSTANCE_SCRIPT rows the realm answers (the generator's
/// INSTANCE_CHECKS): instance_naxxramas' The Dedicated Few and Subtraction, GetPlayersCountExceptGMs below 9 (10 player)
/// or 21 (25 player). Any other row stays false, as InstanceScript's default does.
inline bool localInstanceCriteriaMeet(uint32_t criteria, const LocalAchievementContext& ctx) {
    if (criteria == 6802 || criteria == 7608 || (criteria >= 7146 && criteria <= 7158)) return ctx.players < 9;
    if (criteria == 7609 || (criteria >= 7159 && criteria <= 7172)) return ctx.players < 21;
    // instance_obsidian_sanctum: Less Is More (10 player, 624) below 9, (25 player, 1877) below 21.
    if (criteria == 522 || (criteria >= 7189 && criteria <= 7191)) return ctx.players < 9;
    if (criteria >= 7185 && criteria <= 7188) return ctx.players < 21;
    const auto failed = [&](uint32_t c) { return std::find(ctx.failedCriteria.begin(), ctx.failedCriteria.end(), c) != ctx.failedCriteria.end(); };
    // instance_ulduar: Champion (10 player) / Conqueror (25 player) of Ulduar, the boss's C_OF_ULDUAR_MASK bit clear.
    switch (criteria) {
    case 10042: case 10352: case 10342: case 10355: case 10340: case 10353: case 10341: case 10354: case 10598: case 10599:
    case 10348: case 10357: case 10351: case 10363: case 10439: case 10719: case 10403: case 10404: case 10582: case 10583:
    case 10347: case 10361: case 10349: case 10362: case 10350: case 10364:
    case 10044: case 10045: // 4.1899 achievement_flame_leviathan_unbroken: PERSISTENT_DATA_UNBROKEN still set
        return !failed(criteria);
    default: break;
    }
    // instance_naxxramas: The Immortal (25) / The Undying (10) - every boss but the criteria's own DONE
    // (BOSS_PATCHWERK 0 .. BOSS_KELTHUZAD 14) and PERSISTENT_DATA_IMMORTAL_FAIL unset (kept under criteria 7616).
    {
        uint32_t current = UINT32_MAX;
        switch (criteria) {
        case 7616: case 7617: current = 14; break;  // Kel'Thuzad
        case 13233: case 13237: current = 12; break;  // The Four Horsemen
        case 13234: case 13238: current = 8; break;  // Maexxna
        case 13235: case 13239: current = 5; break;  // Loatheb
        case 13236: case 13240: current = 9; break;  // Thaddius
        default: break;
        }
        if (current != UINT32_MAX) {
            for (uint32_t i = 0; i < 15; ++i)
                if (i != current && !(ctx.bossDoneMask & (uint64_t(1) << i))) return false;
            return !failed(7616);
        }
    }
    // instance_icecrown_citadel CRITERIA_KILL_LANA_THEL_10M / _25M: GetMaxPlayers() == 10 / 25 (raid difficulty 0/2 vs 1/3).
    if (criteria == 13340) return ctx.difficulty % 2 == 0;
    if (criteria == 13360) return ctx.difficulty % 2 == 1;
    // the checks of the character's vehicle (Player::GetVehicleBase / GetVehicle): instance_oculus' Experienced Amber /
    // Emerald / Ruby Drake Rider and achievement_flame_leviathan_garage_* (a chopper, a siege engine or its turret, a
    // demolisher or its turret). 4.1900 instance_eye_of_eternity's Denyin' the Scion (10 / 25): the source's vehicle is a Hover
    // Disk (VehicleInfo 224).
    switch (criteria) {
    case 7573: case 7574: return ctx.vehicleEntry == 30248;
    case 7177: return ctx.vehicleEntry == 27755;
    case 7178: return ctx.vehicleEntry == 27692;
    case 7179: return ctx.vehicleEntry == 27756;
    case 10046: case 10049: return ctx.vehicleEntry == 33062;
    case 10047: case 10050: return ctx.vehicleEntry == 33060 || ctx.vehicleEntry == 33067;
    case 10048: case 10051: return ctx.vehicleEntry == 33109 || ctx.vehicleEntry == 33167;
    // instance_obsidian_sanctum's Gonna Go When the Volcano Blows (10 / 25 player): the source not in Sartharion's
    // volcanoBlows (kept under 7326).
    case 7326: case 7327:
        return std::find(ctx.characterMarks.begin(), ctx.characterMarks.end(), 7326u) == ctx.characterMarks.end();
    // achievement_staying_buffed_all_winter_10 / _25: the source holds Toasty Fire, Starlight and Storm Power
    // (Player::HasAllAuras; the Hodir helpers' buffs carried as the character's auras).
    case 10223: case 10240: case 10241:
        return ctx.sourceHasAura && ctx.sourceHasAura(62821) && ctx.sourceHasAura(62807) && ctx.sourceHasAura(63711);
    case 10229: case 10238: case 10239:
        return ctx.sourceHasAura && ctx.sourceHasAura(62821) && ctx.sourceHasAura(62807) && ctx.sourceHasAura(65134);
    // achievement_intense_cold: the source not in Keristrasza's aGuids.
    case 7315:
        return std::find(ctx.characterMarks.begin(), ctx.characterMarks.end(), 7315u) == ctx.characterMarks.end();
    // achievement_once_bitten_twice_shy_n_10 / _v_10 / _n_25 / _v_25: GetSpawnMode() % 2 and Lana'thel's
    // WasVampire(source) (her _vampires, kept under 12780).
    case 12780: case 13011: case 13012: case 13013: {
        const bool vampire = std::find(ctx.characterMarks.begin(), ctx.characterMarks.end(), 12780u) != ctx.characterMarks.end();
        const bool big = criteria == 13012 || criteria == 13013;
        return ctx.difficulty % 2 == (big ? 1 : 0) && vampire == (criteria == 13011 || criteria == 13013);
    }
    default: break;
    }
    // the flags the ported scripts keep (LocalCreatureAI::setInstanceCriteria).
    return std::find(ctx.metCriteria.begin(), ctx.metCriteria.end(), criteria) != ctx.metCriteria.end();
}
enum class LocalAchievementProgressMode : uint8_t { Set, Accumulate, Highest };

/// SetCriteriaProgress: no record for a zero value; the date of the latest change. True when the counter changed.
inline bool localAchievementSetProgress(LocalRealmPlayer& p, const LocalAchievementCriteria& c, uint64_t value,
                                        LocalAchievementProgressMode mode, uint32_t now) {
    auto it = std::lower_bound(p.achievementProgress.begin(), p.achievementProgress.end(), c.id,
                               [](const LocalAchievementProgress& e, uint32_t k) { return e.criteria < k; });
    const uint32_t change = uint32_t(std::min<uint64_t>(value, std::numeric_limits<uint32_t>::max()));
    if (it == p.achievementProgress.end() || it->criteria != c.id) {
        if (!change) return false;
        p.achievementProgress.insert(it, LocalAchievementProgress{c.id, change, now});
        return true;
    }
    uint32_t next = change;
    if (mode == LocalAchievementProgressMode::Accumulate)
        next = std::numeric_limits<uint32_t>::max() - it->counter > change ? it->counter + change : std::numeric_limits<uint32_t>::max();
    else if (mode == LocalAchievementProgressMode::Highest) next = std::max(it->counter, change);
    if (next == it->counter) return false;
    it->counter = next; it->date = now;
    return true;
}
/// CompletedAchievement: the date, then UpdateAchievementCriteria(COMPLETE_ACHIEVEMENT, id).
inline void localAchievementComplete(LocalRealmPlayer& p, const LocalAchievement& a, const LocalAchievementContext& ctx,
                                     std::vector<uint32_t>& earned, unsigned depth);
/// AchievementMgr::UpdateAchievementCriteria(type, miscValue1, miscValue2) for the counted types; the newly earned
/// achievements (CompletedAchievement, and the COMPLETE_ACHIEVEMENT criteria that follow) are appended to `earned`.
inline void localAchievementUpdate(LocalRealmPlayer& p, uint32_t type, uint32_t misc1, uint64_t misc2, const LocalAchievementContext& ctx,
                                   std::vector<uint32_t>& earned, unsigned depth = 0) {
    using namespace LocalAchievementType;
    if (type >= CriteriaTypeCount || depth > 8) return;
    const auto& index = localAchievementIndex();
    std::vector<const LocalAchievement*> touched;
    for (const auto* c : index.byType[type]) {
        const auto* a = localAchievement(c->achievement);
        if (!a) continue;
        // CanUpdateCriteria: the achievement's map and faction, BG_MAP / MAP_ID and S_AREA, a criteria not yet done.
        if (a->map != -1 && uint32_t(a->map) != ctx.mapId) continue;
        if ((a->faction == 0 && !ctx.horde) || (a->faction == 1 && ctx.horde)) continue;
        if ((c->dataKind == 1 && c->dataValue != ctx.mapId) || (c->dataKind == 2 && c->dataValue != ctx.areaId)) continue;
        // AchievementCriteriaData::Meets T_AURA: the target unit holds the aura (target && HasAuraEffect).
        if (c->dataKind == 3 && !(ctx.targetHasAura && ctx.targetHasAura(c->dataValue))) continue;
        // S_AURA: the source character holds the aura.
        if (c->dataKind == 4 && !(ctx.sourceHasAura && ctx.sourceHasAura(c->dataValue))) continue;
        // AchievementCriteriaData::Meets: MAP_DIFFICULTY, MAP_PLAYER_COUNT, INSTANCE_SCRIPT.
        if (c->difficulty != 0xff && c->difficulty != ctx.difficulty) continue;
        if (c->maxPlayers && ctx.players > c->maxPlayers) continue;
        if (c->instanceCheck && !localInstanceCriteriaMeet(c->id, ctx)) continue;
        if (!localAchievementEquipMet(p, c->id)) continue;  // P15 the equipment SCRIPT rows (EQUIP_CHECKS)
        if (!localAchievementHolidayMet(c->id, ctx.activeHolidays)) continue;  // P15 the HOLIDAY rows
        // SetCriteriaProgress: a timed criteria moves only while its timer runs.
        if (c->timeLimit && !localAchievementTimer(p, c->id)) continue;
        if (localAchievementCriteriaDone(p, *c, *a)) continue;
        uint64_t value = 0;
        auto mode = LocalAchievementProgressMode::Set;
        switch (type) {
        case KillCreature: case KilledByCreature: case LootItem: case FishInGameObject: case UseItem: case UseGameObject:
            if (!misc1 || misc1 != c->asset) continue;
            value = type == KillCreature || type == LootItem ? misc2 : 1; mode = LocalAchievementProgressMode::Accumulate; break;
        case WinBg: case WinArena:
            if (!misc1 || misc1 != c->asset || ctx.mapId != c->asset) continue;
            value = 1; mode = LocalAchievementProgressMode::Accumulate; break;
        case WinDuel: case LoseDuel: case Death: case NumberOfTalentResets: case RollNeed: case RollGreed:
        case QuestAbandoned: case FlightPathsTaken:
            if (!misc1) continue;
            value = 1; mode = LocalAchievementProgressMode::Accumulate; break;
        case DeathAtMap:
            if (!misc1 || ctx.mapId != c->asset) continue;
            value = 1; mode = LocalAchievementProgressMode::Accumulate; break;
        case DeathsFrom:
            if (!misc1 || misc2 != c->asset) continue;
            value = 1; mode = LocalAchievementProgressMode::Accumulate; break;
        case HkClass: case HkRace: case HonorableKillAtArea: // 4.887 Player::RewardHonor
            if (!misc1 || misc1 != c->asset) continue;
            value = 1; mode = LocalAchievementProgressMode::Accumulate; break;
        case CastSpell: // P15 the spell the character casts (only the runtime's RUNTIME_CAST_SPELLS are followed)
        case CastSpell2: // P15 likewise (RUNTIME_CAST_SPELLS2)
        case BeSpellTarget: case BeSpellTarget2: // 4.1637 the spell id
            if (!misc1 || misc1 != c->asset) continue;
            value = 1; mode = LocalAchievementProgressMode::Accumulate; break;
        case GetKillingBlows: // 4.1900 the killing blow; misc2 the victim's entry (T_CREATURE, dataKind 5)
            if (!misc1 || (c->dataKind == 5 && misc2 != c->dataValue)) continue;
            value = 1; mode = LocalAchievementProgressMode::Accumulate; break;
        case FallWithoutDying: // 4.1652 SetCriteriaProgress(criteria, miscValue1): the fall height x 100, the latest fall (PROGRESS_SET)
            if (!misc1) continue;
            value = misc1; break;
        case HonorableKill:
            if (!misc1) continue;
            value = 1; mode = LocalAchievementProgressMode::Accumulate; break;
        case EarnHonorableKill: value = p.lifetimeHonorableKills; break;
        case DoEmote:
            if (!misc1 || misc1 != c->asset) continue;
            value = 1; mode = LocalAchievementProgressMode::Accumulate; break;
        case HighestGoldValueOwned: value = p.money; mode = LocalAchievementProgressMode::Highest; break;
        case GainReveredReputation: case GainHonoredReputation: // ReputationMgr::UpdateRankCounters
            for (const auto& r : p.reputations) if (r.standing >= (type == GainReveredReputation ? 21000 : 9000)) ++value;
            break;
        case KnownFactions: value = p.reputations.size(); break;
        case EarnAchievementPoints:
            for (const auto& e : p.achievementsEarned) if (const auto* earned = localAchievement(e.achievement)) value += earned->points;
            break;
        case MoneyFromVendors: case GoldSpentForTalents: case GoldSpentForTravelling: case GoldSpentForMail:
        case MoneyFromQuestReward: case GoldSpentAtBarber: case LootMoney:
            if (!misc1) continue;
            value = misc1; mode = LocalAchievementProgressMode::Accumulate; break;
        case VisitBarberShop: case EquipItem:
            if (!misc1 || (type == EquipItem && misc1 != c->asset)) continue;
            value = 1; break;
        case ReachLevel: value = p.level; break;
        case ReachSkillLevel: case LearnSkillLevel: {
            if (misc1 && misc1 != c->asset) continue;
            uint32_t current = 0, max = 0;
            if (c->asset == 762) current = max = p.ridingSkill; // SKILL_RIDING
            for (const auto& s : p.professions) if (s.skillId == c->asset) { current = s.current; max = s.max; }
            value = type == ReachSkillLevel ? current : max;
            if (!value) continue;
            break;
        }
        case CompleteAchievement:
            if (misc1 ? misc1 != c->asset : !localHasAchieved(p, c->asset)) continue;
            value = 1; break;
        case CompleteQuestCount: value = p.completedQuestIds.size(); break;
        case CompleteQuestsInZone: {
            if (misc1 && misc1 != c->asset) continue;
            for (const auto q : p.completedQuestIds) {
                const auto* end = std::end(kLocalAchievementQuestZones);
                const auto* z = std::lower_bound(std::begin(kLocalAchievementQuestZones), end, q,
                                                 [](const LocalAchievementQuestZone& r, uint32_t k) { return r.quest < k; });
                if (z != end && z->quest == q && z->zone == c->asset) ++value;
            }
            break;
        }
        case CompleteQuest:
            if (misc1 ? misc1 != c->asset : !std::binary_search(p.completedQuestIds.begin(), p.completedQuestIds.end(), c->asset)) continue;
            value = 1; break;
        case LearnSpell:
            if (misc1 && misc1 != c->asset) continue;
            if (std::find(p.knownSpells.begin(), p.knownSpells.end(), c->asset) == p.knownSpells.end() &&
                std::find(p.knownRecipes.begin(), p.knownRecipes.end(), c->asset) == p.knownRecipes.end()) continue;
            value = 1; break;
        case OwnItem: {
            if (misc1 && misc1 != c->asset) continue;
            for (const auto& s : p.inventory) if (s.itemId == c->asset) value += s.count;
            localForEachBankStack(p, [&](const LocalItemStack& s) { if (s.itemId == c->asset) value += s.count; }); // 4.1006
            mode = LocalAchievementProgressMode::Highest; break;
        }
        case GainReputation: {
            if (misc1 && misc1 != c->asset) continue;
            const int32_t standing = localReputationStanding(p, c->asset);
            if (standing <= 0) continue;
            value = uint64_t(standing); break;
        }
        case GainExaltedReputation:
            for (const auto& r : p.reputations) if (r.standing >= 42000) ++value;
            break;
        case ExploreArea: { // 4.877 any of the WorldMapOverlay's areas explored
            const auto* overlay = localExploreOverlay(c->asset);
            if (!overlay || !std::any_of(std::begin(overlay->areas), std::end(overlay->areas),
                                         [&](uint32_t area) { return area && localAreaExplored(p.exploredZones, area); })) continue;
            value = 1; break;
        }
        default: continue;
        }
        if (localAchievementSetProgress(p, *c, value, mode, ctx.now) &&
            std::find(touched.begin(), touched.end(), a) == touched.end()) touched.push_back(a);
        // SetCriteriaProgress: a timed criteria done removes its timer.
        if (c->timeLimit && localAchievementCriteriaDone(p, *c, *a))
            std::erase_if(p.achievementTimers, [&](const LocalAchievementTimer& t) { return t.criteria == c->id; });
    }
    // AchievementMgr::CompletedCriteriaFor of the changed criteria's achievement and those sharing its criteria.
    for (const auto* a : touched) {
        std::vector<const LocalAchievement*> candidates{a};
        if (const auto ref = index.referencing.find(a->id); ref != index.referencing.end())
            candidates.insert(candidates.end(), ref->second.begin(), ref->second.end());
        for (const auto* candidate : candidates)
            if (!(candidate->flags & kLocalAchievementFlagCounter) && !localHasAchieved(p, candidate->id) && localAchievementCompleted(p, *candidate))
                localAchievementComplete(p, *candidate, ctx, earned, depth);
    }
}
inline void localAchievementComplete(LocalRealmPlayer& p, const LocalAchievement& a, const LocalAchievementContext& ctx,
                                     std::vector<uint32_t>& earned, unsigned depth) {
    if (localHasAchieved(p, a.id)) return;
    auto it = std::lower_bound(p.achievementsEarned.begin(), p.achievementsEarned.end(), a.id,
                               [](const LocalAchievementEarned& e, uint32_t k) { return e.achievement < k; });
    p.achievementsEarned.insert(it, LocalAchievementEarned{a.id, ctx.now});
    earned.push_back(a.id);
    localAchievementUpdate(p, LocalAchievementType::CompleteAchievement, a.id, 0, ctx, earned, depth + 1);
}
/// 4.1895 AchievementMgr::StartTimedAchievement(type, entry, timeLost): every followed timed criteria of that start
/// type and misc id, neither running nor done, starts its timer (timeLimit x 1000 - timeLost) at progress 0. True when
/// one started.
inline bool localAchievementStartTimed(LocalRealmPlayer& p, uint32_t type, uint32_t entry, uint32_t timeLostMs = 0) {
    const auto& index = localAchievementIndex();
    const auto list = index.timedByStart.find(uint64_t(type) << 32 | entry);
    if (list == index.timedByStart.end()) return false;
    bool started = false;
    for (const auto* c : list->second) {
        const auto* a = localAchievement(c->achievement);
        if (!a || localAchievementTimer(p, c->id) || localAchievementCriteriaDone(p, *c, *a)) continue;
        if (uint64_t(c->timeLimit) * 1000u <= timeLostMs) continue;
        p.achievementTimers.push_back(LocalAchievementTimer{c->id, c->timeLimit * 1000u - timeLostMs});
        localAchievementRemoveProgress(p, c->id); // SetCriteriaProgress(criteria, 0, PROGRESS_SET)
        started = true;
    }
    return started;
}
/// 4.1895 AchievementMgr::RemoveTimedAchievement(type, entry): the running timers of that start lose timer and progress.
inline bool localAchievementStopTimed(LocalRealmPlayer& p, uint32_t type, uint32_t entry) {
    const auto& index = localAchievementIndex();
    const auto list = index.timedByStart.find(uint64_t(type) << 32 | entry);
    if (list == index.timedByStart.end()) return false;
    bool stopped = false;
    for (const auto* c : list->second) {
        if (!localAchievementTimer(p, c->id)) continue;
        localAchievementRemoveProgress(p, c->id);
        std::erase_if(p.achievementTimers, [&](const LocalAchievementTimer& t) { return t.criteria == c->id; });
        stopped = true;
    }
    return stopped;
}
/// 4.1895 AchievementMgr::UpdateTimedAchievements: a timer that runs out goes and takes the criteria's progress with it.
/// True when one ran out.
inline bool localAchievementTimersTick(LocalRealmPlayer& p, uint32_t elapsedMs) {
    bool expired = false;
    for (auto it = p.achievementTimers.begin(); it != p.achievementTimers.end();) {
        if (it->remainingMs <= elapsedMs) {
            localAchievementRemoveProgress(p, it->criteria);
            it = p.achievementTimers.erase(it);
            expired = true;
        } else {
            it->remainingMs -= elapsedMs;
            ++it;
        }
    }
    return expired;
}
/// CheckAllAchievementCriteria's state types (as at login): level, skills, quests, spells, items, reputation.
inline void localAchievementSync(LocalRealmPlayer& p, const LocalAchievementContext& ctx, std::vector<uint32_t>& earned) {
    using namespace LocalAchievementType;
    for (const uint32_t type : {ReachLevel, ReachSkillLevel, LearnSkillLevel, CompleteQuestCount, CompleteQuestsInZone, CompleteQuest,
                                LearnSpell, OwnItem, GainReputation, GainExaltedReputation, ExploreArea, CompleteAchievement,
                                HighestGoldValueOwned, GainReveredReputation, GainHonoredReputation, KnownFactions, EarnAchievementPoints, EarnHonorableKill})
        localAchievementUpdate(p, type, 0, 0, ctx, earned);
}

} // namespace wowee::game
