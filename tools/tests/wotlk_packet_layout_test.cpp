// 4.1551 WotLK readers against the layouts AzerothCore 4e80596 writes:
// SMSG_LOG_XPGAIN (Player::SendLogXPGain) and the SpellCastTargets block of
// SMSG_SPELL_START (SpellCastTargets::Write, 3.3.5a TARGET_FLAG_* values).
// 4.1552 also SMSG_GUILD_BANK_LIST for a tab other than 0, SMSG_CALENDAR_SEND_CALENDAR's holiday count and the
// SMSG_MONSTER_MOVE path encoding of a Flying spline.
#include "game/calendar_data.hpp"
#include "game/local_instance_content.hpp"
#include "game/world_packets.hpp"
#include "network/packet.hpp"
#include <cassert>
#include <cstdio>
#include <string>

using namespace wowee;

namespace {
network::Packet xpKill(uint32_t total, uint32_t withoutRested) {
    network::Packet p(0x1D0);
    p.writeUInt64(0xF130000000001234ull); // victim
    p.writeUInt32(total);
    p.writeUInt8(0);                       // kill
    p.writeUInt32(withoutRested);
    p.writeFloat(1.0f);                    // group rate
    p.writeUInt8(0);                       // RaF
    p.setReadPos(0);
    return p;
}

network::Packet spellStart(uint32_t targetMask, uint64_t objectGuid, bool corpseString) {
    network::Packet p(0x131);
    p.writePackedGuid(0x0000000000000042ull);
    p.writePackedGuid(0x0000000000000042ull);
    p.writeUInt8(1);
    p.writeUInt32(133);       // spell
    p.writeUInt32(0x2);       // cast flags
    p.writeUInt32(1500);      // cast time
    p.writeUInt32(targetMask);
    if (targetMask & (0x2u | 0x200u | 0x800u | 0x8000u | 0x10000u)) p.writePackedGuid(objectGuid);
    if (corpseString) p.writeString("x");
    p.writeUInt32(0xDEADBEEF); // a trailing field the reader must not have consumed
    p.setReadPos(0);
    return p;
}
} // namespace

int main() {
    // A solo kill with rested bonus: 300 total, 200 without rest. The old reader
    // took the uint32 200 as the group rate and left four bytes unread.
    {
        auto p = xpKill(300, 200);
        game::XpGainData d;
        assert(game::XpGainParser::parse(p, d));
        assert(d.totalXp == 300);
        assert(d.type == 0);
        assert(d.groupBonus == 0);
        assert(!p.hasData());
    }
    // Unit target: TARGET_FLAG_UNIT 0x2 plus the not-sent UNIT_ENEMY 0x80 bit.
    {
        auto p = spellStart(0x2u | 0x80u, 0xF130000000005678ull, false);
        game::SpellStartData d;
        assert(game::SpellStartParser::parse(p, d));
        assert(d.targetGuid == 0xF130000000005678ull);
        assert(p.getRemainingSize() == 4 && p.readUInt32() == 0xDEADBEEF);
    }
    // TARGET_FLAG_CORPSE_ENEMY 0x200 carries a GUID, not a string (0x2000).
    {
        auto p = spellStart(0x200u, 0xF101000000000077ull, false);
        game::SpellStartData d;
        assert(game::SpellStartParser::parse(p, d));
        assert(d.targetGuid == 0xF101000000000077ull);
        assert(p.getRemainingSize() == 4 && p.readUInt32() == 0xDEADBEEF);
    }
    // TARGET_FLAG_UNIT_RAID 0x4 is never followed by a GUID.
    {
        auto p = spellStart(0x4u, 0, false);
        game::SpellStartData d;
        assert(game::SpellStartParser::parse(p, d));
        assert(d.targetGuid == 0);
        assert(p.getRemainingSize() == 4 && p.readUInt32() == 0xDEADBEEF);
    }
    // 4.1552 a full update of tab 2 carries no tab list (GuildBankQueryResults: `!Tab && FullUpdate`).
    {
        network::Packet p(0x3E7);
        p.writeUInt64(12345);   // money
        p.writeUInt8(2);        // tab
        p.writeUInt32(7);       // withdrawals remaining
        p.writeUInt8(1);        // full update
        p.writeUInt8(1);        // one item
        p.writeUInt8(5);        // slot
        p.writeUInt32(2589);    // Linen Cloth
        p.writeUInt32(0);       // flags
        p.writeUInt32(0);       // random property (no seed follows)
        p.writeUInt32(20);      // count
        p.writeUInt32(0);       // enchant
        p.writeUInt8(0);        // charges
        p.writeUInt8(0);        // sockets
        p.setReadPos(0);
        game::GuildBankData d;
        d.tabs.resize(3);
        assert(game::GuildBankListParser::parse(p, d, true));
        assert(!d.tabsIncluded && d.tabs.size() == 3);
        assert(d.tabItems.size() == 1 && d.tabItems[0].slotId == 5 && d.tabItems[0].itemEntry == 2589);
        assert(d.tabItems[0].stackCount == 20 && !p.hasData());
    }
    // 4.1552 a holiday count larger than the rows that follow (a disabled holiday is skipped by the server)
    // keeps the calendar instead of discarding it.
    {
        network::Packet p(0x436);
        p.writeUInt32(0);           // invites
        p.writeUInt32(0);           // events
        p.writeUInt32(1700000000);  // server time
        p.writeUInt32(0);           // zone time
        p.writeUInt32(0);           // lockouts
        p.writeUInt32(0);           // relation time
        p.writeUInt32(0);           // resets
        p.writeUInt32(2);           // two holidays promised
        p.writeUInt32(181);         // id
        for (int i = 0; i < 4; ++i) p.writeUInt32(0);
        for (int i = 0; i < 26 + 10 + 10; ++i) p.writeUInt32(0);
        p.writeString("Calendar_Noblegarden");
        p.setReadPos(0);
        game::CalendarData d;
        assert(game::parseCalendarSendCalendar(p, d));
        assert(d.serverTimeUnix == 1700000000u);
        assert(d.holidays.size() == 1 && d.holidays[0].id == 181);
    }
    // 4.1552 a Flying spline (0x2000) without Catmullrom is written whole by WriteMonsterMove (Mask_CatmullRom).
    {
        network::Packet p(0x0DD);
        p.writePackedGuid(0xF130000000001234ull);
        p.writeUInt8(0);                       // MOVEMENTFLAG2_UNK7 toggle
        p.writeFloat(10.f); p.writeFloat(20.f); p.writeFloat(30.f);
        p.writeUInt32(77);                     // spline id
        p.writeUInt8(0);                       // MonsterMoveNormal
        p.writeUInt32(0x00002000u);            // Flying
        p.writeUInt32(1000);                   // duration
        p.writeUInt32(3);                      // three points
        p.writeFloat(11.f); p.writeFloat(21.f); p.writeFloat(31.f);
        p.writeFloat(12.f); p.writeFloat(22.f); p.writeFloat(32.f);
        p.writeFloat(13.f); p.writeFloat(23.f); p.writeFloat(33.f);
        p.setReadPos(0);
        game::MonsterMoveData d;
        assert(game::MonsterMoveParser::parse(p, d));
        assert(d.hasDest && d.destX == 13.f && d.destY == 23.f && d.destZ == 33.f);
        assert(d.waypoints.size() == 2 && d.waypoints[0].x == 11.f && d.waypoints[1].z == 32.f);
        assert(!p.hasData());
    }
    // 4.1644 SMSG_SHOWTAXINODES (TaxiHandler: uint32 1, full npc guid, uint32 node, 12-word mask) and
    // SMSG_ACTIVATETAXIREPLY (uint32 reply).
    {
        network::Packet p(0x1A9);
        p.writeUInt32(1);
        p.writeUInt64(0xF130000000005678ull);
        p.writeUInt32(23);
        for (uint32_t i = 0; i < 12; ++i) p.writeUInt32(i == 0 ? 0x00400002u : 0u);
        p.setReadPos(0);
        game::ShowTaxiNodesData d;
        assert(game::ShowTaxiNodesParser::parse(p, d));
        assert(d.npcGuid == 0xF130000000005678ull && d.nearestNode == 23);
        assert(d.isNodeKnown(2) && d.isNodeKnown(23) && !d.isNodeKnown(3));
        assert(!p.hasData());
        network::Packet r(0x1AE);
        r.writeUInt32(3);
        r.setReadPos(0);
        game::ActivateTaxiReplyData a;
        assert(game::ActivateTaxiReplyParser::parse(r, a) && a.result == 3);
    }
    // 4.1644 lockout difficulty names: a raid's 1 is 25 normal (not heroic), a dungeon's 1 heroic, a
    // single-size raid names its size.
    {
        assert(std::string(game::lockoutDifficultyName(631, 1)) == "25 Player");          // ICC
        assert(std::string(game::lockoutDifficultyName(631, 2)) == "10 Player (Heroic)");
        assert(std::string(game::lockoutDifficultyName(565, 0)) == "25 Player");          // Gruul's Lair
        assert(game::lockoutDifficultyName(565, 1) == nullptr);
        assert(std::string(game::lockoutDifficultyName(574, 1)) == "Heroic");             // Utgarde Keep
        assert(game::lockoutDifficultyName(574, 2) == nullptr);
    }
    std::puts("wotlk packet layout tests passed");
    return 0;
}
