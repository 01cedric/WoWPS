#pragma once
// P20: WotLK (build 12340) packets the client used to leave unsent or unread on the external-realm path,
// each in the field order AzerothCore 4e80596 reads or writes it. Header-only so the layout test needs nothing else.
#include "network/packet.hpp"
#include <array>
#include <cstdint>
#include <string>

namespace wowee {
namespace game {
namespace wotlk_misc {

/// MSG_PETITION_DECLINE (PetitionsHandler.cpp HandlePetitionDeclineOpcode: `recvData >> petitionguid`),
/// MSG_TABARDVENDOR_ACTIVATE (NPCHandler.cpp HandleTabardVendorActivateOpcode: `recvData >> guid`),
/// MSG_INSPECT_ARENA_TEAMS (ArenaTeamHandler.cpp HandleInspectArenaTeamsOpcode: `recvData >> guid`):
/// a single uint64 guid.
inline network::Packet buildGuid(uint16_t wireOpcode, uint64_t guid) {
    network::Packet p(wireOpcode);
    p.writeUInt64(guid);
    return p;
}

/// Requests whose AzerothCore handler reads nothing: MSG_GUILD_PERMISSIONS (GuildPermissionsQuery::Read is empty),
/// MSG_GUILD_BANK_MONEY_WITHDRAWN (GuildBankRemainingWithdrawMoneyQuery::Read is empty),
/// MSG_QUERY_NEXT_MAIL_TIME (MailHandler.cpp HandleQueryNextMailTime ignores recvData),
/// MSG_RAID_READY_CHECK_FINISHED (GroupHandler.cpp HandleRaidReadyCheckFinishedOpcode ignores recvData).
inline network::Packet buildEmpty(uint16_t wireOpcode) { return network::Packet(wireOpcode); }

/// MSG_SAVE_GUILD_EMBLEM request (GuildPackets.cpp SaveGuildEmblem::Read):
/// Vendor guid, EStyle, EColor, BStyle, BColor, Bg - all int32.
inline network::Packet buildSaveGuildEmblem(uint16_t wireOpcode, uint64_t vendor, int32_t emblemStyle, int32_t emblemColor,
                                            int32_t borderStyle, int32_t borderColor, int32_t background) {
    network::Packet p(wireOpcode);
    p.writeUInt64(vendor);
    p.writeUInt32(static_cast<uint32_t>(emblemStyle));
    p.writeUInt32(static_cast<uint32_t>(emblemColor));
    p.writeUInt32(static_cast<uint32_t>(borderStyle));
    p.writeUInt32(static_cast<uint32_t>(borderColor));
    p.writeUInt32(static_cast<uint32_t>(background));
    return p;
}

/// MSG_GUILD_PERMISSIONS reply (GuildPackets.cpp GuildPermissionsQueryResults::Write): uint32 RankID, int32 Flags,
/// int32 WithdrawGoldLimit, int8 NumTabs (purchased tabs), then GUILD_BANK_MAX_TABS (6, a std::array - always all six)
/// pairs of int32 Flags, int32 WithdrawItemLimit.
struct GuildPermissions {
    uint32_t rankId = 0;
    int32_t flags = 0;
    int32_t withdrawGoldLimit = 0;
    int8_t purchasedTabs = 0;
    struct Tab { int32_t flags = 0; int32_t withdrawItemLimit = 0; };
    std::array<Tab, 6> tabs{};
};
inline bool parseGuildPermissions(network::Packet& p, GuildPermissions& out) {
    if (!p.hasRemaining(13 + 6 * 8)) return false;
    out.rankId = p.readUInt32();
    out.flags = static_cast<int32_t>(p.readUInt32());
    out.withdrawGoldLimit = static_cast<int32_t>(p.readUInt32());
    out.purchasedTabs = static_cast<int8_t>(p.readUInt8());
    for (auto& t : out.tabs) {
        t.flags = static_cast<int32_t>(p.readUInt32());
        t.withdrawItemLimit = static_cast<int32_t>(p.readUInt32());
    }
    return true;
}

/// A single int32: MSG_GUILD_BANK_MONEY_WITHDRAWN reply (GuildBankRemainingWithdrawMoney::Write, RemainingWithdrawMoney)
/// and MSG_SAVE_GUILD_EMBLEM reply (PlayerSaveGuildEmblem::Write, int32 Error).
inline bool parseInt32(network::Packet& p, int32_t& out) {
    if (!p.hasRemaining(4)) return false;
    out = static_cast<int32_t>(p.readUInt32());
    return true;
}

/// A single uint64: MSG_TABARDVENDOR_ACTIVATE reply (NPCHandler.cpp SendTabardVendorActivate: `data << guid`) and
/// MSG_PETITION_DECLINE to the owner (PetitionsHandler.cpp: `data << _player->GetGUID()`).
inline bool parseGuid(network::Packet& p, uint64_t& out) {
    if (!p.hasRemaining(8)) return false;
    out = p.readUInt64();
    return true;
}

/// MSG_PETITION_RENAME reply (PetitionsHandler.cpp HandlePetitionRenameOpcode: `data << petitionGuid; data << newName;`).
inline bool parsePetitionRename(network::Packet& p, uint64_t& petitionGuid, std::string& newName) {
    if (!p.hasRemaining(9)) return false;
    petitionGuid = p.readUInt64();
    newName = p.readString();
    return true;
}

}  // namespace wotlk_misc
}  // namespace game
}  // namespace wowee
