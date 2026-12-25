#pragma once
// guild and arena team charters (PetitionsHandler.cpp, PetitionMgr, Player::RemovePetitionsAndSigns).
//
// A guild or an arena team is founded only through a charter: the founder buys it at a petitioner
// (UNIT_NPC_FLAG_PETITIONER; a tabard designer sells the guild charter, any other petitioner the three
// arena charters), offers it to other players, they sign it, and the founder turns it in. The reference's
// HandleGuildCreateOpcode creates nothing ("Possible hacking-attempt"), and no opcode creates an arena team
// without a charter.
#include "game/local_arena_teams.hpp"
#include "game/local_social.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace wowee::game {

// SharedDefines.h CharterTypes / CharterItemIDs and the WorldConfig defaults.
inline constexpr uint8_t kLocalGuildCharterType = 9;
inline constexpr uint32_t kLocalGuildCharterItem = 5863, kLocalGuildCharterCost = 1000; // Guild.CharterCost
inline constexpr uint32_t kLocalMinPetitionSigns = 9;                                // MinPetitionSigns
inline constexpr uint32_t kLocalPetitionMaxPlayerLevel = 80;                         // CONFIG_MAX_PLAYER_LEVEL
inline constexpr uint32_t kLocalNpcFlagPetitioner = 0x00040000u, kLocalNpcFlagTabardDesigner = 0x00080000u;
inline constexpr size_t kLocalMaxPetitions = 256;

/// The charter item of a petition type (GUILD_CHARTER, ARENA_TEAM_CHARTER_2v2/3v3/5v5), 0 for none.
inline uint32_t localCharterItem(uint8_t type) {
    switch (type) {
        case kLocalGuildCharterType: return kLocalGuildCharterItem;
        case 2: return 23560; case 3: return 23561; case 5: return 23562;
        default: return 0;
    }
}
/// The arena charter a petitioner sells for the client's index 1-3 (arena slot + 1) and its price
/// (ArenaTeam.CharterCost.2v2/3v3/5v5).
inline uint8_t localArenaCharterType(uint32_t clientIndex) { return clientIndex == 1 ? 2 : clientIndex == 2 ? 3 : clientIndex == 3 ? 5 : 0; }
inline uint32_t localCharterCost(uint8_t type) {
    switch (type) {
        case kLocalGuildCharterType: return kLocalGuildCharterCost;
        case 2: return 800000; case 3: return 1200000; case 5: return 2000000;
        default: return 0;
    }
}
/// HandleTurnInPetitionOpcode: MinPetitionSigns for a guild, the team size less the founder for a team.
inline uint32_t localPetitionRequiredSigns(uint8_t type) { return type == kLocalGuildCharterType ? kLocalMinPetitionSigns : uint32_t(type) - 1; }
/// ObjectMgr::IsValidCharterName with the realm's own guild and arena team name rules.
inline bool localCharterNameValid(uint8_t type, const std::string& name) {
    return type == kLocalGuildCharterType ? validLocalGuildName(name) : localArenaTeamNameValid(name);
}
inline bool localPetitionType(uint8_t type) { return type == kLocalGuildCharterType || type == 2 || type == 3 || type == 5; }

struct LocalPetitionSignature {
    uint64_t guid = 0; std::string name;
    uint64_t accountA = 0, accountB = 0; // authority-only: the signer's account (one signature per account)
    bool operator==(const LocalPetitionSignature&) const = default;
};
struct LocalPetition {
    uint32_t id = 0; uint64_t owner = 0; std::string ownerName; uint8_t type = 0; std::string name;
    std::vector<LocalPetitionSignature> signs;
    bool operator==(const LocalPetition&) const = default;
};
/// PetitionMgr's store as the host keeps it: one petition per owner and type, at most `type` signatures
/// (HandlePetitionSignOpcode's "++signs > type"), none by the owner, one per signer and account.
inline bool validLocalPetition(const LocalPetition& p) {
    if (!p.id || !p.owner || !localPetitionType(p.type) || !localCharterNameValid(p.type, p.name) ||
        p.ownerName.empty() || p.ownerName.size() > 12 || p.signs.size() > p.type) return false;
    for (size_t i = 0; i < p.signs.size(); ++i) {
        const auto& s = p.signs[i];
        if (!s.guid || s.guid == p.owner || s.name.empty() || s.name.size() > 12) return false;
        for (size_t j = 0; j < i; ++j)
            if (p.signs[j].guid == s.guid || ((s.accountA || s.accountB) && p.signs[j].accountA == s.accountA && p.signs[j].accountB == s.accountB))
                return false;
    }
    return true;
}
inline bool validLocalPetitions(const std::vector<LocalPetition>& rows, uint32_t next) {
    if (rows.size() > kLocalMaxPetitions) return false;
    for (size_t i = 0; i < rows.size(); ++i) {
        if (!validLocalPetition(rows[i]) || rows[i].id > next) return false;
        for (size_t j = 0; j < i; ++j)
            if (rows[j].id == rows[i].id || (rows[j].owner == rows[i].owner && rows[j].type == rows[i].type)) return false;
    }
    return true;
}
/// What one player sees: the charters it carries (SMSG_PETITION_SHOW_SIGNATURES when it reads one) and the
/// last charter offered to it (CMSG_OFFER_PETITION), without the signers' accounts.
struct LocalPetitionView {
    std::vector<LocalPetition> own;
    LocalPetition offer; // id 0: none
    uint32_t declineSerial = 0; std::string decliner; // MSG_PETITION_DECLINE to the owner: the latest decline
    bool operator==(const LocalPetitionView&) const = default;
};
inline LocalPetition localPetitionPublic(LocalPetition p) { for (auto& s : p.signs) s.accountA = s.accountB = 0; return p; }
inline bool validLocalPetitionView(const LocalPetitionView& v, uint64_t self) {
    if (v.own.size() > 4) return false;
    for (const auto& p : v.own) if (!validLocalPetition(p) || p.owner != self) return false;
    if (v.offer.id && (!validLocalPetition(v.offer) || v.offer.owner == self)) return false;
    return v.decliner.size() <= 12 && (v.declineSerial != 0) == !v.decliner.empty();
}

} // namespace wowee::game
