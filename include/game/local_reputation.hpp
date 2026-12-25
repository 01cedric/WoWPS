#pragma once
// Reputation as AzerothCore 4e80596's ReputationMgr and
// Player::CalculateReputationGain keep it. The character's standing is stored
// absolute (base + gains) in LocalRealmPlayer::reputations; the Faction.dbc
// rows (LocalFactionReputationBase, sorted by faction) are the factions with a
// reputation list entry - the ones ReputationMgr::Initialize gives a state.

#include "game/local_gameplay.hpp"
#include "game/local_equipment.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

namespace wowee::game {

struct LocalRepSpilloverFaction { uint32_t faction = 0; float rate = 0.f; uint32_t rank = 0; };
struct LocalRepSpilloverRow { uint32_t faction = 0; LocalRepSpilloverFaction spill[6]{}; };
struct LocalRepRewardRateRow { uint32_t faction = 0; float rates[7]{}; };
struct LocalRepRacialRow { uint32_t spell = 0, raceMask = 0, classMask = 0; int32_t amount = 0; };
struct LocalRepOnKillRow { uint32_t creature = 0, faction1 = 0, faction2 = 0, maxStanding1 = 0, maxStanding2 = 0; float value1 = 0.f, value2 = 0.f; uint32_t teamDependent = 0; };

inline constexpr LocalRepSpilloverRow kLocalRepSpillover[] = {
#include "game/local_reputation_spillover_generated.inc"
};
inline constexpr LocalRepRewardRateRow kLocalRepRewardRates[] = {
#include "game/local_reputation_reward_rates_generated.inc"
};
inline constexpr LocalRepRacialRow kLocalRepRacial[] = {
#include "game/local_reputation_racial_generated.inc"
};
// creature_onkill_reputation, sorted by creature.
inline constexpr LocalRepOnKillRow kLocalRepOnKill[] = {
#include "game/local_reputation_onkill_generated.inc"
};
inline const LocalRepOnKillRow* localReputationOnKill(uint32_t creature) {
    const auto* end = std::end(kLocalRepOnKill);
    const auto* it = std::lower_bound(std::begin(kLocalRepOnKill), end, creature, [](const LocalRepOnKillRow& row, uint32_t id) { return row.creature < id; });
    return it != end && it->creature == creature ? it : nullptr;
}

/// ReputationSource; the index of the reward rate column.
enum class LocalReputationSource : uint8_t { Quest = 0, DailyQuest, WeeklyQuest, MonthlyQuest, RepeatableQuest, Kill, Spell };

inline constexpr int32_t kLocalReputationCap = 42999, kLocalReputationBottom = -42000;
inline constexpr int32_t kLocalPointsInRank[8] = {36000, 3000, 3000, 3000, 6000, 12000, 21000, 1000};
inline constexpr uint32_t kLocalFactionFlagSpecial = 0x80; // FACTION_FLAG_SPECIAL

/// ReputationMgr::ReputationToRank: 0 hated .. 7 exalted.
inline int localReputationToRank(int32_t standing) {
    int32_t limit = kLocalReputationCap + 1;
    for (int i = 7; i >= 0; --i) {
        limit -= kLocalPointsInRank[i];
        if (standing >= limit) return i;
    }
    return 0;
}
/// ReputationMgr::ReputationRankToStanding: the top of the rank.
inline int32_t localReputationRankToStanding(int rank) {
    int32_t standing = kLocalReputationBottom;
    for (int i = 0; i <= rank && i < 8; ++i) standing += kLocalPointsInRank[i];
    return std::max(standing - 1, kLocalReputationBottom);
}
inline const LocalFactionReputationBase* localReputationFaction(const std::vector<LocalFactionReputationBase>& factions, uint32_t id) {
    const auto it = std::lower_bound(factions.begin(), factions.end(), id, [](const auto& row, uint32_t v) { return row.factionId < v; });
    return it != factions.end() && it->factionId == id ? &*it : nullptr;
}
/// ReputationMgr::GetDefaultStateFlags: the flags of the first matching base
/// entry (GetBaseReputation's race / class test).
inline uint32_t localFactionDefaultFlags(const LocalFactionReputationBase& row, uint8_t race, uint8_t classId) {
    const uint32_t raceMask = race && race <= 32 ? (1u << (race - 1)) : 0;
    const uint32_t classMask = classId && classId <= 32 ? (1u << (classId - 1)) : 0;
    for (size_t i = 0; i < 4; ++i)
        if (((row.raceMasks[i] & raceMask) || (!row.raceMasks[i] && row.classMasks[i])) &&
            ((row.classMasks[i] & classMask) || !row.classMasks[i]))
            return row.flags[i];
    return 0;
}
// FactionFlags and ReputationMgr's flag state: the stored flags, else the default state flags.
inline constexpr uint16_t kLocalFactionFlagVisible=0x01,kLocalFactionFlagAtWar=0x02,kLocalFactionFlagHidden=0x04,
    kLocalFactionFlagInvisibleForced=0x08,kLocalFactionFlagPeaceForced=0x10,kLocalFactionFlagInactive=0x20;
inline uint16_t localReputationFlags(const LocalRealmPlayer& p, const std::vector<LocalFactionReputationBase>& factions, uint32_t faction) {
    const auto it = std::lower_bound(p.reputations.begin(), p.reputations.end(), faction,
        [](const LocalReputationEntry& row, uint32_t id) { return row.factionId < id; });
    if (it != p.reputations.end() && it->factionId == faction && it->flagsKnown) return it->flags;
    const auto* row = localReputationFaction(factions, faction);
    return row ? uint16_t(localFactionDefaultFlags(*row, p.race, p.classId)) : 0;
}
// The entry for the faction (made at its current standing when missing) with its flags known.
inline LocalReputationEntry* localReputationState(LocalRealmPlayer& p, const std::vector<LocalFactionReputationBase>& factions, uint32_t faction) {
    if (!localReputationFaction(factions, faction)) return nullptr;
    const auto flags = localReputationFlags(p, factions, faction);
    auto it = std::lower_bound(p.reputations.begin(), p.reputations.end(), faction,
        [](const LocalReputationEntry& row, uint32_t id) { return row.factionId < id; });
    if (it == p.reputations.end() || it->factionId != faction) {
        if (p.reputations.size() >= kLocalMaxReputations) return nullptr;
        it = p.reputations.insert(it, LocalReputationEntry{faction, 0});
    }
    if (!it->flagsKnown) { it->flags = flags; it->flagsKnown = true; }
    return &*it;
}
inline int localPlayerReputationRank(const LocalRealmPlayer& p, uint32_t faction) {
    return localReputationToRank(localReputationStanding(p, faction));
}
/// The racial traits' SPELL_AURA_MOD_REPUTATION_GAIN (Diplomacy): the race
/// learns them with its racial skill line.
inline int32_t localRacialReputationGain(const LocalRealmPlayer& p) {
    const uint32_t raceMask = p.race && p.race <= 32 ? (1u << (p.race - 1)) : 0;
    const uint32_t classMask = p.classId && p.classId <= 32 ? (1u << (p.classId - 1)) : 0;
    int32_t total = 0;
    for (const auto& row : kLocalRepRacial)
        if ((row.raceMask & raceMask) && (!row.classMask || (row.classMask & classMask))) total += row.amount;
    return total;
}
/// Player::CalculateReputationGain. The low-level rates (RATE_REPUTATION_LOWLEVEL_*)
/// are 1 in the reference configuration and change nothing; `factionBonus` is
/// SPELL_AURA_MOD_FACTION_REPUTATION_GAIN for the faction (kills only).
inline float localCalculateReputationGain(const LocalRealmPlayer& p, LocalReputationSource source, float rep, uint32_t faction,
                                          bool noQuestBonus = false, int32_t factionBonus = 0, int32_t gainAuras = 0) {
    float percent = 100.0f;
    // GetTotalAuraModifier(SPELL_AURA_MOD_REPUTATION_GAIN): the racial passive and, 4.224, timed auras.
    float repMod = noQuestBonus ? 0.0f : float(localRacialReputationGain(p) + gainAuras);
    if (source == LocalReputationSource::Kill) repMod += float(factionBonus);
    percent += rep > 0.f ? repMod : -repMod;
    if (percent <= 0.0f) return 0;
    for (const auto& row : kLocalRepRewardRates) if (row.faction == faction) {
        const float rate = row.rates[size_t(source)];
        if (rate <= 0.0f) return 0;
        percent *= rate;
    }
    return rep * percent / 100.0f;
}
/// ReputationMgr::SetOneFactionReputation. The reference rounds the fraction
/// up and down in turn per faction (FactionState::roundedUp, a session value):
/// `roundUp` holds the factions whose next rounding is up.
inline bool localSetOneFactionReputation(LocalRealmPlayer& p, const std::vector<LocalFactionReputationBase>& factions, uint32_t faction,
                                         float stand, bool incremental, std::optional<int> maxCap = std::nullopt) {
    if (!localReputationFaction(factions, faction)) return false; // no FactionState
    auto& round = p.reputationRoundUp;
    const auto up = std::lower_bound(round.begin(), round.end(), faction);
    int64_t standing = 0;
    if (up != round.end() && *up == faction) { standing = int64_t(std::ceil(stand)); round.erase(up); }
    else { standing = int64_t(stand); round.insert(up, faction); }
    const int32_t current = localReputationStanding(p, faction);
    if (incremental) standing += current;
    standing = std::clamp<int64_t>(standing, kLocalReputationBottom, kLocalReputationCap);
    if (maxCap && localReputationToRank(int32_t(standing)) > *maxCap) standing = localReputationRankToStanding(*maxCap);
    auto found = std::lower_bound(p.reputations.begin(), p.reputations.end(), faction,
        [](const LocalReputationEntry& row, uint32_t id) { return row.factionId < id; });
    const int oldRank = localReputationToRank(current);
    if (found != p.reputations.end() && found->factionId == faction) found->standing = int32_t(standing);
    else {
        if (p.reputations.size() >= kLocalMaxReputations) return false;
        p.reputations.insert(found, LocalReputationEntry{faction, int32_t(standing)});
    }
    // SetVisible, and SetAtWar at hostile or below; climbing out of hostile ends the war of a faction
    // that CanBeSetAtWar (a reputation row whose first base race mask is every race, 1791).
    if (auto* state = localReputationState(p, factions, faction)) {
        const int newRank = localReputationToRank(int32_t(standing));
        if (!(state->flags & (kLocalFactionFlagInvisibleForced | kLocalFactionFlagHidden))) state->flags |= kLocalFactionFlagVisible;
        if (newRank <= 1 && !(state->flags & kLocalFactionFlagPeaceForced)) state->flags |= kLocalFactionFlagAtWar;
        const auto* row = localReputationFaction(factions, faction);
        if (oldRank <= 1 && newRank >= 2 && row && row->raceMasks[0] == 1791) state->flags &= uint16_t(~kLocalFactionFlagAtWar);
    }
    return true;
}
/// 4.1001 ReputationMgr::SetAtWar / SetInactive from the reputation pane (CMSG_SET_FACTION_ATWAR / _INACTIVE).
inline bool localSetFactionFlag(LocalRealmPlayer& p, const std::vector<LocalFactionReputationBase>& factions, uint32_t faction,
                                uint16_t flag, bool on, std::string& error) {
    auto* state = localReputationState(p, factions, faction);
    if (!state) { error = "That faction has no reputation"; return false; }
    if (flag == kLocalFactionFlagAtWar) {
        if (state->flags & (kLocalFactionFlagInvisibleForced | kLocalFactionFlagHidden)) { error = "You can't change your war state with that faction"; return false; }
        if (on && (state->flags & kLocalFactionFlagPeaceForced)) { error = "You can't declare war on your own faction"; return false; }
    } else if (flag == kLocalFactionFlagInactive) {
        if (on && ((state->flags & (kLocalFactionFlagInvisibleForced | kLocalFactionFlagHidden)) || !(state->flags & kLocalFactionFlagVisible))) {
            error = "That faction can't be made inactive"; return false; }
    } else { error = "Invalid faction flag"; return false; }
    if (on) state->flags |= flag; else state->flags &= uint16_t(~flag);
    return true;
}
/// ReputationMgr::SetReputation (ModifyReputation: incremental): the spillover
/// of reputation_spillover_template, else Faction.dbc's team lists - the
/// faction's sub-factions, or with a parent and a spillover rate out its
/// sister factions (or the parent itself when it has FACTION_FLAG_SPECIAL) -
/// then the faction itself unless its rank passed the cap (spillover only).
inline bool localSetReputation(LocalRealmPlayer& p, const std::vector<LocalFactionReputationBase>& factions, uint32_t faction,
                               float standing, bool incremental, bool noSpillover, std::optional<int> maxCap = std::nullopt) {
    const auto* self = localReputationFaction(factions, faction);
    bool result = false;
    if (!noSpillover) {
        const LocalRepSpilloverRow* spill = nullptr;
        for (const auto& row : kLocalRepSpillover) if (row.faction == faction) spill = &row;
        if (spill) {
            for (const auto& s : spill->spill)
                if (s.faction && localPlayerReputationRank(p, s.faction) <= int(s.rank))
                    localSetOneFactionReputation(p, factions, s.faction, standing * s.rate, incremental);
        } else if (self) {
            float out = standing;
            uint32_t team = faction; // GetFactionTeamList: the faction's sub-factions (any Faction.dbc row)
            bool hasList = self->hasSubFactions;
            if (!hasList && self->parent && self->spilloverRateOut != 0.0f) {
                out *= self->spilloverRateOut;
                const auto* parent = localReputationFaction(factions, self->parent);
                if (parent && (localFactionDefaultFlags(*parent, p.race, p.classId) & kLocalFactionFlagSpecial))
                    localSetOneFactionReputation(p, factions, self->parent, out, incremental);
                else { team = self->parent; hasList = true; }
            }
            if (hasList)
                for (const auto& sister : factions) {
                    if (sister.parent != team || sister.factionId == faction ||
                        localPlayerReputationRank(p, sister.factionId) > int(sister.spilloverMaxRankIn)) continue;
                    const float rep = out * sister.spilloverRateIn;
                    if (rep != 0 || !incremental) result = localSetOneFactionReputation(p, factions, sister.factionId, rep, incremental);
                }
        }
    }
    const bool spilloverOnly = maxCap && localPlayerReputationRank(p, faction) > *maxCap;
    if (self && !spilloverOnly) result = localSetOneFactionReputation(p, factions, faction, standing, incremental, maxCap);
    return result;
}
/// 3.36 Player::RewardReputation(Unit*): the creature's creature_onkill_reputation
/// row - the first faction for the Alliance or both teams, the second for the
/// Horde or both (TeamDependent) - CalculateReputationGain for a kill, then
/// ModifyReputation up to the row's highest standing (spillover included).
/// Championing (a tabard's faction in a level-80 dungeon) and the creatures a
/// script marks reputation-free are not modelled.
// the timed auras' SPELL_AURA_MOD_REPUTATION_GAIN.
inline int32_t localReputationGainAuraBonus(const LocalRealmPlayer& p, const LocalWorldContent* c) {
    int32_t total = 0;
    if (!c) return 0;
    for (const auto& a : p.statAuras)
        if (a.remainingMs && a.mapId == p.mapId && a.instanceId == p.instanceId)
            if (const auto* d = c->spell(a.spellId)) total += d->buffRepAllPct;
    return total;
}
// GetTotalAuraModifierByMiscValue(SPELL_AURA_MOD_FACTION_REPUTATION_GAIN, faction).
inline int32_t localFactionReputationAuraBonus(const LocalRealmPlayer& p, const LocalWorldContent* c, uint32_t faction) {
    int32_t total = 0;
    if (!c) return 0;
    for (const auto& a : p.statAuras) {
        if (!a.remainingMs || a.mapId != p.mapId || a.instanceId != p.instanceId) continue;
        if (const auto* d = c->spell(a.spellId))
            for (size_t k = 0; k < 2; ++k) if (d->buffRepFactions[k] == faction) total += d->buffRepPct[k];
    }
    return total;
}
// Championing: the tabards whose ON_EQUIP DUMMY (57819-57822, AuraEffect::HandleAuraDummy) sets
// Player::SetChampioningFaction, and the non-raid dungeons Player::RewardReputation honours it in - the first
// LFGDungeons.dbc row of the map and difficulty (GetLFGDungeon) with TargetLevel 80.
struct LocalChampioningTabard { uint32_t item, spell, faction; };
inline constexpr LocalChampioningTabard kLocalChampioningTabards[] = {
    {43154, 57819, 1106}, {43155, 57820, 1098}, {43156, 57822, 1091}, {43157, 57821, 1090}};
struct LocalChampioningDungeon { uint16_t map; uint8_t difficulty; };
inline constexpr LocalChampioningDungeon kLocalChampioningDungeons[] = {
    {574, 1}, {575, 0}, {575, 1}, {576, 1}, {578, 0}, {578, 1}, {595, 0}, {595, 1}, {599, 1}, {600, 1}, {601, 1}, {602, 0}, {602, 1},
    {604, 1}, {608, 1}, {619, 1}, {632, 0}, {632, 1}, {650, 0}, {650, 1}, {658, 0}, {658, 1}, {668, 0}, {668, 1}};
inline uint32_t localChampioningFaction(const LocalRealmPlayer& p, uint8_t difficulty = 0) {
    const size_t slot = size_t(LocalEquipmentSlot::Tabard);
    if (!p.instanceId || slot >= p.equipment.size() || !p.equipment[slot]) return 0;
    const auto* tabard = std::find_if(std::begin(kLocalChampioningTabards), std::end(kLocalChampioningTabards),
                                      [&](const LocalChampioningTabard& t) { return t.item == p.equipment[slot]; });
    if (tabard == std::end(kLocalChampioningTabards)) return 0;
    const bool dungeon = std::any_of(std::begin(kLocalChampioningDungeons), std::end(kLocalChampioningDungeons),
                                     [&](const LocalChampioningDungeon& d) { return d.map == p.mapId && d.difficulty == difficulty; });
    return dungeon ? tabard->faction : 0;
}
inline bool localRewardKillReputation(LocalRealmPlayer& p, const std::vector<LocalFactionReputationBase>& factions, uint32_t creature,
                                      const LocalWorldContent* content = nullptr) {
    const auto* rep = localReputationOnKill(creature);
    if (!rep) return false;
    const bool alliance = p.race && p.race <= 32 && ((1u << (p.race - 1)) & kLocalRaceMaskAlliance);
    // a champion's kill reputation goes to the tabard's faction in place of each of the row's.
    const uint32_t champion = localChampioningFaction(p);
    bool changed = false;
    if (const uint32_t faction = champion ? champion : rep->faction1;
        rep->faction1 && (!rep->teamDependent || alliance) && localReputationFaction(factions, faction)) {
        const float done = localCalculateReputationGain(p, LocalReputationSource::Kill, rep->value1, faction, false, localFactionReputationAuraBonus(p, content, faction), localReputationGainAuraBonus(p, content));
        changed |= localSetReputation(p, factions, faction, done, true, false, int(rep->maxStanding1));
    }
    if (const uint32_t faction = champion ? champion : rep->faction2;
        rep->faction2 && (!rep->teamDependent || !alliance) && localReputationFaction(factions, faction)) {
        const float done = localCalculateReputationGain(p, LocalReputationSource::Kill, rep->value2, faction, false, localFactionReputationAuraBonus(p, content, faction), localReputationGainAuraBonus(p, content));
        changed |= localSetReputation(p, factions, faction, done, true, false, int(rep->maxStanding2));
    }
    return changed;
}
/// The first FactionTemplate of the faction (GetAnyFactionTemplateForFaction)
/// hostile to the character's team (FACTION_MASK_ALLIANCE 2 / HORDE 4).
inline bool localFactionHostileToTeam(const std::vector<LocalFactionTemplate>& templates, uint32_t faction, bool alliance) {
    for (const auto& t : templates) if (t.faction == faction) return (t.enemyGroup & (alliance ? 2u : 4u)) != 0;
    return false;
}

} // namespace wowee::game
