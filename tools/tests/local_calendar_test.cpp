#include "game/local_calendar.hpp"
#include <cassert>
#include <cstdio>

using namespace wowee::game;

namespace {
struct Sent { uint64_t to; LocalCalendarPacket kind; std::vector<uint8_t> bytes; };
uint32_t u32At(const std::vector<uint8_t>& b, size_t at) {
    return uint32_t(b[at]) | uint32_t(b[at + 1]) << 8 | uint32_t(b[at + 2]) << 16 | uint32_t(b[at + 3]) << 24;
}
size_t count(const std::vector<Sent>& s, uint64_t to, LocalCalendarPacket k) {
    size_t n = 0;
    for (const auto& x : s) if (x.to == to && x.kind == k) ++n;
    return n;
}
const Sent* last(const std::vector<Sent>& s, uint64_t to, LocalCalendarPacket k) {
    for (auto it = s.rbegin(); it != s.rend(); ++it) if (it->to == to && it->kind == k) return &*it;
    return nullptr;
}
} // namespace

int main() {
    // Packed time round trip (ByteBuffer::AppendPackedTime/ReadPackedTime).
    std::tm t{}; t.tm_year = 108; t.tm_mon = 11; t.tm_mday = 24; t.tm_wday = 3; t.tm_hour = 20; t.tm_min = 15;
    const uint32_t packed = localCalendarPackTime(t);
    assert(packed == (8u << 24 | 11u << 20 | 23u << 14 | 3u << 11 | 20u << 6 | 15u));
    const auto back = localCalendarUnpackTime(packed);
    assert(back.tm_year == 108 && back.tm_mon == 11 && back.tm_mday == 24 && back.tm_hour == 20 && back.tm_min == 15);
    // Packed guids.
    LocalCalendarWriter w; w.packedGuid(0x0100000000000005ull);
    assert(w.bytes.size() == 3 && w.bytes[0] == 0x81 && w.bytes[1] == 5 && w.bytes[2] == 1);

    std::vector<Sent> sent;
    std::vector<std::pair<uint64_t, std::string>> mails;
    std::map<uint64_t, uint32_t> guild{{1, 7}, {2, 7}, {3, 0}, {4, 9}};
    LocalCalendarWorld world;
    world.online = [](uint64_t g) { return g >= 1 && g <= 4; };
    world.level = [](uint64_t) { return uint8_t(80); };
    world.guildOf = [&](uint64_t g) { return guild.count(g) ? guild[g] : 0u; };
    world.guildMembersOnline = [&](uint32_t id) {
        std::vector<uint64_t> out;
        for (auto [g, gi] : guild) if (gi == id && id) out.push_back(g);
        return out;
    };
    world.send = [&](uint64_t g, LocalCalendarPacket k, std::vector<uint8_t> b) { sent.push_back({g, k, std::move(b)}); };
    world.mail = [&](uint64_t g, const std::string& s, const std::string&) { mails.push_back({g, s}); };
    LocalCalendar cal(world);
    const int64_t now = 1230000000;

    // A player event with two invites: the creator's own and player 3's.
    const uint64_t e1 = cal.addEvent(1, now, "Naxx", "bring flasks", 3, 159, now + 3600, now + 3600, 0,
                                     {{1, kLocalCalendarStatusConfirmed, kLocalCalendarRankOwner}, {3, kLocalCalendarStatusInvited, kLocalCalendarRankPlayer}});
    assert(e1 == 1 && cal.events().size() == 1 && cal.invites().at(1).size() == 2);
    assert(count(sent, 1, LocalCalendarPacket::SendEvent) == 1);
    const auto* se = last(sent, 1, LocalCalendarPacket::SendEvent);
    assert(se->bytes[0] == kLocalCalendarSendAdd && se->bytes[1] == 0x01 && se->bytes[2] == 1);
    assert(count(sent, 3, LocalCalendarPacket::EventInviteAlert) == 1 && count(sent, 1, LocalCalendarPacket::EventInviteAlert) == 1);
    assert(count(sent, 1, LocalCalendarPacket::EventInvite) == 2 && count(sent, 3, LocalCalendarPacket::EventInvite) == 0);   // before AddEvent: to the creator alone
    assert(cal.playerNumPending(3) == 1 && cal.playerNumPending(1) == 0);

    // The 5 s creation cooldown.
    sent.clear();
    assert(cal.addEvent(1, now + 2, "Again", "", 4, -1, now + 7200, now + 7200, 0, {}) == 0);
    const auto* cr = last(sent, 1, LocalCalendarPacket::CommandResult);
    assert(cr && u32At(cr->bytes, cr->bytes.size() - 4) == kLocalCalendarErrInternal);
    // A passed event.
    assert(cal.addEvent(1, now + 10, "Old", "", 4, -1, now - 2 * 86400, now, 0, {}) == 0);
    cr = last(sent, 1, LocalCalendarPacket::CommandResult);
    assert(u32At(cr->bytes, cr->bytes.size() - 4) == kLocalCalendarErrEventPassed);
    // A guild event without a guild.
    assert(cal.addEvent(3, now + 10, "G", "", 4, -1, now + 600, now + 600, kLocalCalendarFlagGuildEvent, {}) == 0);
    cr = last(sent, 3, LocalCalendarPacket::CommandResult);
    assert(u32At(cr->bytes, cr->bytes.size() - 4) == kLocalCalendarErrGuildPlayerNotInGuild);

    // RSVP accept clears the pending action and tells every invitee.
    sent.clear();
    const uint64_t inv3 = cal.invites().at(1)[1].id;
    assert(cal.rsvp(3, now + 20, e1, inv3, kLocalCalendarStatusAccepted));
    assert(cal.invite(inv3)->status == kLocalCalendarStatusAccepted && cal.invite(inv3)->statusTime == now + 20);
    assert(count(sent, 3, LocalCalendarPacket::ClearPendingAction) == 1);
    assert(count(sent, 1, LocalCalendarPacket::EventStatus) == 1 && count(sent, 3, LocalCalendarPacket::EventStatus) == 1);
    assert(cal.playerNumPending(3) == 0);
    // A locked event refuses RSVPs but removal.
    assert(cal.updateEvent(1, now + 20, e1, "Naxx", "bring flasks", 3, 159, now + 3600, now + 3600, kLocalCalendarFlagInvitesLocked));
    assert(count(sent, 3, LocalCalendarPacket::EventUpdatedAlert) == 1);
    assert(!cal.rsvp(3, now + 21, e1, inv3, kLocalCalendarStatusDeclined));
    cr = last(sent, 3, LocalCalendarPacket::CommandResult);
    assert(u32At(cr->bytes, cr->bytes.size() - 4) == kLocalCalendarErrEventLocked);

    // Moderator status.
    sent.clear();
    assert(cal.setModerator(1, e1, inv3, kLocalCalendarRankModerator) && cal.invite(inv3)->rank == kLocalCalendarRankModerator);
    assert(count(sent, 3, LocalCalendarPacket::EventModeratorStatusAlert) == 1);
    // Invites: not found, then a real one.
    assert(!cal.inviteToEvent(1, e1, 0, 0, true, false, "Nobody", false, false));
    cr = last(sent, 1, LocalCalendarPacket::CommandResult);
    assert(u32At(cr->bytes, cr->bytes.size() - 4) == kLocalCalendarErrPlayerNotFound);
    assert(!cal.inviteToEvent(1, e1, 0, 4, true, true, "Ign", false, false));
    cr = last(sent, 1, LocalCalendarPacket::CommandResult);
    assert(cr->bytes[5] == 'I' && u32At(cr->bytes, cr->bytes.size() - 4) == kLocalCalendarErrIgnoringYou);
    assert(cal.inviteToEvent(1, e1, 0, 4, true, false, "Four", false, false));
    assert(cal.invites().at(1).size() == 3 && count(sent, 4, LocalCalendarPacket::EventInviteAlert) == 1);
    // The creator cannot be removed; another invitee can.
    const uint64_t inv4 = cal.invites().at(1)[2].id;
    assert(!cal.removeInvite(1, e1, cal.invites().at(1)[0].id, 1));
    assert(cal.removeInvite(1, e1, inv4, 4) && cal.invites().at(1).size() == 2);
    assert(count(sent, 4, LocalCalendarPacket::EventInviteRemovedAlert) == 1);

    // Copy keeps the invites with new ids.
    sent.clear();
    const uint64_t e2 = cal.copyEvent(1, now + 40, e1, now + 86400);
    assert(e2 == 2 && cal.event(e2)->eventTime == now + 86400 && cal.invites().at(2).size() == 2);
    assert(cal.invites().at(2)[1].id != inv3 && cal.invites().at(2)[1].invitee == 3);
    assert(last(sent, 1, LocalCalendarPacket::SendEvent)->bytes[0] == kLocalCalendarSendCopy);

    // The calendar: both events with their invites, the clock and lockouts.
    sent.clear();
    cal.getCalendar(3, now, {{533, 1, 3600, 0x1234}}, {{533, 604800, 0}}, 1135753200);
    const auto* sc = last(sent, 3, LocalCalendarPacket::SendCalendar);
    assert(sc && u32At(sc->bytes, 0) == 2);
    cal.getNumPending(3);
    assert(u32At(last(sent, 3, LocalCalendarPacket::SendNumPending)->bytes, 0) == 0);

    // A guild announcement: no invites kept, guild members alerted.
    sent.clear();
    const uint64_t e3 = cal.addEvent(2, now + 50, "Raid night", "", 4, -1, now + 600, now + 600, kLocalCalendarFlagWithoutInvites, {});
    assert(e3 == 3 && cal.event(e3)->guildId == 7 && !cal.invites().count(3));
    assert(count(sent, 1, LocalCalendarPacket::EventInviteAlert) == 1 && count(sent, 2, LocalCalendarPacket::EventInviteAlert) == 1);
    assert(cal.guildEvents(7).size() == 1 && cal.playerEvents(1).size() == 3);
    // A guild event: a guild member cannot be invited.
    const uint64_t e4 = cal.addEvent(2, now + 60, "Guild", "", 4, -1, now + 600, now + 600, kLocalCalendarFlagGuildEvent, {});
    assert(!cal.inviteToEvent(2, e4, 0, 1, true, false, "One", false, false));
    assert(cal.signup(1, now + 61, e4, true) && cal.invites().at(e4).back().status == kLocalCalendarStatusTentative);
    assert(!cal.signup(3, now + 61, e4, false));

    // Removal mails every other invitee and frees the id.
    sent.clear(); mails.clear();
    assert(cal.removeEvent(e1, 1));
    assert(mails.size() == 1 && mails[0].first == 3 && count(sent, 3, LocalCalendarPacket::EventRemovedAlert) == 1);
    assert(!cal.event(e1) && !cal.invites().count(e1));
    const uint64_t e5 = cal.addEvent(1, now + 100, "Reuse", "", 4, -1, now + 600, now + 600, 0, {});
    assert(e5 == 1);
    // Old events go after a month, without mail.
    mails.clear();
    assert(cal.deleteOldEvents(now + 86400 + kLocalCalendarOldEventsDeletion + 10) == 4 && cal.events().empty() && mails.empty());

    // Save and load keep ids and the free list.
    LocalCalendar a(world);
    a.addEvent(1, now, "A", "", 4, -1, now + 600, now + 600, 0, {{3, 0, 0}});
    a.addEvent(1, now + 6, "B", "", 4, -1, now + 600, now + 600, 0, {});
    a.removeEvent(1, 1);
    LocalCalendar b(world);
    assert(b.load(a.events(), a.allInvites()) && b.events() == a.events());
    assert(b.addEvent(2, now, "C", "", 4, -1, now + 600, now + 600, 0, {}) == 1);
    assert(!b.load({LocalCalendarEvent{}}, {}));

    // The CMSG bodies as the client writes them (localCalendarHandle).
    {
        std::vector<Sent>().swap(sent);
        LocalCalendar h(world);
        std::tm when{}; when.tm_year = 126; when.tm_mon = 11; when.tm_mday = 24; when.tm_hour = 20; when.tm_min = 0;
        const uint32_t packedWhen = localCalendarPackTime(when);
        const int64_t whenSeconds = localCalendarUnpackSeconds(packedWhen);
        assert(whenSeconds == localCalendarCivilDays(2026, 12, 24) * 86400 + 20 * 3600);
        LocalCalendarRequestContext ctx; ctx.now = whenSeconds - 7 * 86400; ctx.unixNow = 1790000000u;
        ctx.findByName = [](const std::string& name) {
            LocalCalendarInvitee who;
            if (name == "Three") who.guid = 3;
            if (name == "Horde") { who.guid = 4; who.sameTeam = false; }
            return who;
        };
        LocalCalendarWriter add;
        add.str("Karazhan"); add.str("ten"); add.u8(2); add.u8(0); add.u32(100); add.u32(uint32_t(-1));
        add.u32(packedWhen); add.u32(packedWhen); add.u32(0);
        add.u32(2); add.packedGuid(1); add.u8(kLocalCalendarStatusConfirmed); add.u8(kLocalCalendarRankOwner);
        add.packedGuid(3); add.u8(kLocalCalendarStatusInvited); add.u8(kLocalCalendarRankPlayer);
        assert(localCalendarHandle(h, 1, LocalCalendarRequest::AddEvent, add.bytes, ctx));
        assert(h.events().size() == 1 && h.events()[0].eventTime == whenSeconds && h.events()[0].type == 2 && h.invites().at(1).size() == 2);
        // Without the invite list the cooldown is spent and no event made.
        LocalCalendarWriter shortAdd;
        shortAdd.str("X"); shortAdd.str(""); shortAdd.u8(4); shortAdd.u8(0); shortAdd.u32(100); shortAdd.u32(0);
        shortAdd.u32(packedWhen); shortAdd.u32(packedWhen); shortAdd.u32(0);
        ctx.now += 10;
        assert(!localCalendarHandle(h, 1, LocalCalendarRequest::AddEvent, shortAdd.bytes, ctx) && h.events().size() == 1);
        ctx.now += 1;
        assert(!localCalendarHandle(h, 1, LocalCalendarRequest::AddEvent, add.bytes, ctx));   // cooldown
        // Invite by name, refused across factions.
        LocalCalendarWriter inv; inv.u64(1); inv.u64(0); inv.str("Horde"); inv.u8(0); inv.u8(0);
        assert(!localCalendarHandle(h, 1, LocalCalendarRequest::EventInvite, inv.bytes, ctx));
        const auto* res = last(sent, 1, LocalCalendarPacket::CommandResult);
        assert(u32At(res->bytes, res->bytes.size() - 4) == kLocalCalendarErrNotAllied);
        // RSVP, then the moderator rank.
        const uint64_t threeInvite = h.invites().at(1)[1].id;
        LocalCalendarWriter rsvp; rsvp.u64(1); rsvp.u64(threeInvite); rsvp.u32(kLocalCalendarStatusAccepted);
        assert(localCalendarHandle(h, 3, LocalCalendarRequest::EventRsvp, rsvp.bytes, ctx) && h.invite(threeInvite)->status == kLocalCalendarStatusAccepted);
        LocalCalendarWriter mod; mod.packedGuid(3); mod.u64(1); mod.u64(threeInvite); mod.u64(0); mod.u8(kLocalCalendarRankModerator);
        assert(localCalendarHandle(h, 1, LocalCalendarRequest::EventModeratorStatus, mod.bytes, ctx) && h.invite(threeInvite)->rank == 1);
        // A short body is dropped.
        assert(!localCalendarHandle(h, 1, LocalCalendarRequest::GetEvent, {1, 2, 3}, ctx));
        // The calendar carries the server's unix time.
        assert(localCalendarHandle(h, 3, LocalCalendarRequest::GetCalendar, {}, ctx));
        // Holiday rows close the calendar: 5 + 26 + 10 + 10 uint32s and the texture name.
        const size_t plain = last(sent, 3, LocalCalendarPacket::SendCalendar)->bytes.size();
        LocalCalendarHoliday fire; fire.id = 341; fire.dates[0] = packedWhen; fire.texture = "Calendar_Midsummer";
        ctx.holidays = {fire};
        assert(localCalendarHandle(h, 3, LocalCalendarRequest::GetCalendar, {}, ctx));
        const auto& withHoliday = last(sent, 3, LocalCalendarPacket::SendCalendar)->bytes;
        assert(withHoliday.size() == plain + 51 * 4 + 19 && u32At(withHoliday, plain - 4) == 1 && u32At(withHoliday, plain) == 341);
        ctx.holidays.clear();
        // Guild filter: the other members in range, rank 0..minRank.
        ctx.guildMembers = [] { return std::vector<LocalCalendar::MemberRow>{{1, 80, 0}, {2, 70, 3}, {5, 80, 4}}; };
        LocalCalendarWriter gf; gf.u32(1); gf.u32(80); gf.u32(3);
        assert(localCalendarHandle(h, 1, LocalCalendarRequest::GuildFilter, gf.bytes, ctx));
        const auto* filter = last(sent, 1, LocalCalendarPacket::FilterGuild);
        assert(filter && u32At(filter->bytes, 0) == 1 && filter->bytes[4] == 0x01 && filter->bytes[5] == 2);
        // Remove: the invitee is told and mailed.
        mails.clear();
        LocalCalendarWriter rm; rm.u64(1); rm.u64(0); rm.u32(0);
        assert(localCalendarHandle(h, 1, LocalCalendarRequest::RemoveEvent, rm.bytes, ctx) && h.events().empty());
        assert(mails.size() == 1 && mails[0].first == 3 && mails[0].second == "1:Karazhan");
    }
    std::puts("local calendar test passed");
}
