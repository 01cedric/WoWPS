// 4.1874 P20: include/game/wotlk_misc_packets.hpp against the field order AzerothCore 4e80596 reads and writes.
// Each server packet is built here byte for byte the way AzerothCore's writer emits it, then read by the client
// parser; each client packet is built by the client builder and read back in AzerothCore's Read() order.
//   MSG_GUILD_PERMISSIONS          GuildPackets.cpp GuildPermissionsQueryResults::Write (+ empty GuildPermissionsQuery)
//   MSG_GUILD_BANK_MONEY_WITHDRAWN GuildPackets.cpp GuildBankRemainingWithdrawMoney::Write (+ empty query)
//   MSG_SAVE_GUILD_EMBLEM          GuildPackets.cpp SaveGuildEmblem::Read / PlayerSaveGuildEmblem::Write
//   MSG_TABARDVENDOR_ACTIVATE      NPCHandler.cpp HandleTabardVendorActivateOpcode / SendTabardVendorActivate
//   MSG_PETITION_RENAME            PetitionsHandler.cpp HandlePetitionRenameOpcode (reply)
//   MSG_PETITION_DECLINE           PetitionsHandler.cpp HandlePetitionDeclineOpcode (request and owner notice)
//   MSG_INSPECT_ARENA_TEAMS        ArenaTeamHandler.cpp HandleInspectArenaTeamsOpcode (request)
//   MSG_QUERY_NEXT_MAIL_TIME       MailHandler.cpp HandleQueryNextMailTime (request reads nothing)
#include "game/wotlk_misc_packets.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace wowee;
using namespace wowee::game::wotlk_misc;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static network::Packet serverPacket(uint16_t op) { return network::Packet(op); }

int main() {
    {   // MSG_GUILD_PERMISSIONS reply: uint32 RankID, int32 Flags, int32 WithdrawGoldLimit, int8 NumTabs, 6 x (int32, int32)
        network::Packet p = serverPacket(0x3FD);
        p.writeUInt32(3);
        p.writeUInt32(0x00040000u | 0x1);
        p.writeUInt32(static_cast<uint32_t>(-1));
        p.writeUInt8(2);
        for (int t = 0; t < 6; ++t) { p.writeUInt32(t < 2 ? 0x7u : 0u); p.writeUInt32(static_cast<uint32_t>(t * 10 - 1)); }
        p.setReadPos(0);
        GuildPermissions g;
        CHECK(parseGuildPermissions(p, g));
        CHECK(g.rankId == 3);
        CHECK(g.flags == 0x00040001);
        CHECK(g.withdrawGoldLimit == -1);
        CHECK(g.purchasedTabs == 2);
        CHECK(g.tabs[0].flags == 7 && g.tabs[0].withdrawItemLimit == -1);
        CHECK(g.tabs[5].flags == 0 && g.tabs[5].withdrawItemLimit == 49);
        CHECK(!p.hasRemaining(1));
        network::Packet shortPkt = serverPacket(0x3FD);
        shortPkt.writeUInt32(1);
        shortPkt.setReadPos(0);
        CHECK(!parseGuildPermissions(shortPkt, g));
    }
    {   // MSG_GUILD_BANK_MONEY_WITHDRAWN reply: int32 RemainingWithdrawMoney; MSG_SAVE_GUILD_EMBLEM reply: int32 Error
        network::Packet p = serverPacket(0x3FE);
        p.writeUInt32(static_cast<uint32_t>(-1));
        p.setReadPos(0);
        int32_t v = 0;
        CHECK(parseInt32(p, v) && v == -1);
        network::Packet e = serverPacket(0x1F1);
        e.writeUInt32(4);   // ERR_GUILDEMBLEM_NOTENOUGHMONEY
        e.setReadPos(0);
        CHECK(parseInt32(e, v) && v == 4);
    }
    {   // MSG_SAVE_GUILD_EMBLEM request in SaveGuildEmblem::Read order: Vendor, EStyle, EColor, BStyle, BColor, Bg
        network::Packet p = buildSaveGuildEmblem(0x1F1, 0xF130000000001234ull, 11, 12, 3, 14, 50);
        p.setReadPos(0);
        CHECK(p.getSize() == 8 + 5 * 4);
        CHECK(p.readUInt64() == 0xF130000000001234ull);
        CHECK(p.readUInt32() == 11);   // EStyle
        CHECK(p.readUInt32() == 12);   // EColor
        CHECK(p.readUInt32() == 3);    // BStyle
        CHECK(p.readUInt32() == 14);   // BColor
        CHECK(p.readUInt32() == 50);   // Bg
    }
    {   // guid-only requests (MSG_TABARDVENDOR_ACTIVATE, MSG_PETITION_DECLINE, MSG_INSPECT_ARENA_TEAMS) and replies
        network::Packet p = buildGuid(0x1F2, 0x0000000000ABCDEFull);
        CHECK(p.getSize() == 8);
        p.setReadPos(0);
        uint64_t g = 0;
        CHECK(parseGuid(p, g) && g == 0x0000000000ABCDEFull);
        network::Packet empty = buildEmpty(0x284);   // MSG_QUERY_NEXT_MAIL_TIME request carries nothing
        CHECK(empty.getSize() == 0);
    }
    {   // MSG_PETITION_RENAME reply: `data << petitionGuid; data << newName;` (cstring)
        network::Packet p = serverPacket(0x2C1);
        p.writeUInt64(0x4000000000000077ull);
        p.writeString("Night Watch");
        p.setReadPos(0);
        uint64_t g = 0;
        std::string name;
        CHECK(parsePetitionRename(p, g, name));
        CHECK(g == 0x4000000000000077ull);
        CHECK(name == "Night Watch");
    }
    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::printf("wotlk misc packets: all passed\n");
    return 0;
}
