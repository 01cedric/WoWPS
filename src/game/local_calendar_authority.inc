// Inside LocalRealm::Impl. 4.920 the calendar host: CalendarMgr (LocalCalendar)
// with the realm's characters, guilds, arena teams, instance binds and mail,
// saved beside the guild registry. A client sends the body of its own
// CMSG_CALENDAR_* packet; the host answers with the SMSG_CALENDAR_* bodies of
// CalendarMgr::Send*, in order, which the client feeds to its own handlers.
// Guests send their requests and receive their packets over LAN.
struct CalendarRecord { uint32_t serial = 0; uint8_t kind = 0; std::vector<uint8_t> bytes; double at = 0; };
struct CalendarRequestOut { uint32_t id = 0; uint8_t kind = 0; std::vector<uint8_t> bytes; double lastSent = -1; };
LocalCalendar calendar;
bool calendarLoaded = false, calendarWritable = true, calendarDirty = false;
std::map<uint64_t, std::vector<CalendarRecord>> calendarOutbox;    // per recipient, oldest first
std::vector<CalendarRecord> calendarReceived;                      // a guest's own records
struct CalendarPartial { uint8_t kind = 0; std::vector<uint8_t> bytes; std::vector<bool> got; };
std::map<uint32_t, CalendarPartial> calendarPartial;               // a guest's records still arriving in pieces
std::deque<CalendarRequestOut> calendarPending;                    // a guest's requests until the host acknowledges them
std::map<uint64_t, uint32_t> calendarLastRequest;                  // host: the last request id of each guest
// P20 the permanent binds each online character was last seen with (instance id -> bind), for the RAID_LOCKOUT records.
struct CalendarLockSeen { uint32_t mapId = 0, difficulty = 0, resetDay = 0; bool extended = false; };
std::map<uint64_t, std::map<uint32_t, CalendarLockSeen>> calendarLocksSeen;
uint32_t calendarSerial = 0, calendarRequestId = 0;
double calendarResendAt = 0, calendarSweepAt = 0, calendarLockoutAt = 0;
static constexpr size_t kCalendarMaxRecord = 16384, kCalendarChunk = 1100, kCalendarMaxRequest = 1100, kCalendarKeep = 96;
static constexpr uint32_t kCalendarMagic = 0x57434C31;   // "WCL1"

void clearCalendar() {
    calendar = LocalCalendar{}; calendarLoaded = false; calendarWritable = true; calendarDirty = false;
    calendarOutbox.clear(); calendarReceived.clear(); calendarPartial.clear(); calendarPending.clear();
    calendarLastRequest.clear(); calendarLocksSeen.clear(); calendarSerial = calendarRequestId = 0; calendarResendAt = calendarSweepAt = calendarLockoutAt = 0;
}
// GameTime as the realm counts it: the local wall clock in seconds.
static int64_t calendarNow() {
    LocalCalendarTime t{};
    if (!readLocalCalendar(t)) return 0;
    return localDateSeconds(t.year, t.month, t.day, t.hour, t.minute, t.second);
}
std::string calendarPath() const { return directory + "/calendar.dat"; }

// ---- the world the calendar asks about ----
uint8_t calendarLevel(uint64_t guid) {
    if (auto* p = socialPlayer(guid)) return uint8_t(p->level);
    if (auto* s = findSaved(guid)) return uint8_t(s->player.level);   // sCharacterCache
    return 0;
}
void bindCalendarWorld() {
    LocalCalendarWorld w;
    w.online = [this](uint64_t g) { return socialPlayer(g) != nullptr; };
    w.level = [this](uint64_t g) { return calendarLevel(g); };
    w.guildOf = [this](uint64_t g) { const auto* guild = guildOf(g); return guild ? guild->id : 0u; };
    w.guildMembersOnline = [this](uint32_t id) {
        std::vector<uint64_t> out;
        for (const auto& g : guilds) if (g.id == id) for (const auto& m : g.members) if (socialPlayer(m.guid)) out.push_back(m.guid);
        return out;
    };
    w.send = [this](uint64_t g, LocalCalendarPacket kind, std::vector<uint8_t> bytes) { calendarSend(g, kind, std::move(bytes)); };
    w.mail = [this](uint64_t g, const std::string& subject, const std::string& body) { calendarMail(g, subject, body); };
    calendar.setWorld(std::move(w));
}
// CalendarMgr::RemoveEvent's MailDraft to each other invitee (MAIL_CHECK_MASK_COPIED), as a system letter.
void calendarMail(uint64_t guid, const std::string& subject, const std::string& body) {
    if (!findSaved(guid) && guid != self.guid) return;
    LocalMail mail; mail.recipient = guid; mail.system = true; mail.senderName = "Calendar";
    mail.subject = subject.substr(0, 64); mail.body = body.substr(0, 160);
    if (!localMailTextValid(mail.subject, 64) || !localMailTextValid(mail.body, 160)) return;
    if (mailbox.append(std::move(mail))) { ++mailRevision; dirty = true; }
}

// ---- persistence ----
void loadCalendar() {
    if (calendarLoaded || !authoritative()) return;
    calendarLoaded = true;
    bindCalendarWorld();
    std::error_code ec;
    if (!std::filesystem::exists(calendarPath(), ec)) { if (ec) calendarWritable = false; return; }
    std::vector<uint8_t> bytes;
    if (readFile(calendarPath(), bytes, 1 << 20) && bytes.size() >= 12) {
        Reader r(bytes.data(), bytes.size());
        const auto magic = r.u32();
        const auto eventCount = r.u16();
        std::vector<LocalCalendarEvent> events;
        for (unsigned i = 0; i < eventCount && r.valid; ++i) {
            LocalCalendarEvent e;
            e.id = r.u64(); e.creator = r.u64(); e.guildId = r.u32(); e.type = r.u8(); e.dungeonId = int32_t(r.u32());
            e.eventTime = int64_t(r.u64()); e.timezoneTime = int64_t(r.u64()); e.flags = r.u32();
            e.title = r.text(); e.description = r.text255();
            if (e.title.size() > 31) r.valid = false;
            events.push_back(std::move(e));
        }
        const auto inviteCount = r.u16();
        std::vector<LocalCalendarInvite> invites;
        for (unsigned i = 0; i < inviteCount && r.valid; ++i) {
            LocalCalendarInvite v;
            v.id = r.u64(); v.eventId = r.u64(); v.invitee = r.u64(); v.sender = r.u64(); v.statusTime = int64_t(r.u64());
            v.status = r.u8(); v.rank = r.u8(); v.text = r.text();
            if (v.status > kLocalCalendarStatusRemoved || v.rank > kLocalCalendarRankOwner) r.valid = false;
            invites.push_back(std::move(v));
        }
        const auto sum = r.u32();
        if (magic == kCalendarMagic && r.done() && sum == checksum(bytes.data(), bytes.size() - 4) &&
            calendar.load(std::move(events), std::move(invites))) {
            calendarSweepAt = 0;
            return;
        }
    }
    calendarWritable = false;
    LOG_WARNING("[LOCAL_CALENDAR] unreadable calendar preserved");
}
bool saveCalendar() {
    if (!calendarWritable) return false;
    Writer w; w.u32(kCalendarMagic);
    const auto& events = calendar.events();
    w.u16(uint16_t(events.size()));
    for (const auto& e : events) {
        w.u64(e.id); w.u64(e.creator); w.u32(e.guildId); w.u8(e.type); w.u32(uint32_t(e.dungeonId));
        w.u64(uint64_t(e.eventTime)); w.u64(uint64_t(e.timezoneTime)); w.u32(e.flags); w.text(e.title); w.text255(e.description);
    }
    const auto invites = calendar.allInvites();
    w.u16(uint16_t(invites.size()));
    for (const auto& v : invites) {
        w.u64(v.id); w.u64(v.eventId); w.u64(v.invitee); w.u64(v.sender); w.u64(uint64_t(v.statusTime));
        w.u8(v.status); w.u8(v.rank); w.text(v.text);
    }
    w.u32(checksum(w.bytes.data(), w.bytes.size()));
    return atomicWrite(calendarPath(), w.bytes, false);
}

// ---- packets to clients ----
void calendarSend(uint64_t guid, LocalCalendarPacket kind, std::vector<uint8_t> bytes) {
    if (!guid || bytes.size() > kCalendarMaxRecord) return;
    auto& box = calendarOutbox[guid];
    if (!++calendarSerial) ++calendarSerial;
    box.push_back({calendarSerial, uint8_t(kind), std::move(bytes), now});
    if (box.size() > kCalendarKeep) box.erase(box.begin());
    for (auto& peer : peers) if (peer.guid == guid) sendCalendarRecord(peer, box.back());
}
// One record in pieces below the datagram size: serial, kind, total size, offset, piece.
void sendCalendarRecord(Peer& peer, const CalendarRecord& r) {
    size_t offset = 0;
    do {
        const size_t n = std::min(kCalendarChunk, r.bytes.size() - offset);
        Writer w; w.u32(r.serial); w.u8(r.kind); w.u16(uint16_t(r.bytes.size())); w.u16(uint16_t(offset)); w.u16(uint16_t(n));
        for (size_t i = 0; i < n; ++i) w.u8(r.bytes[offset + i]);
        send(Message::CalendarPacket, peer.session, w, peer.address);
        offset += n;
    } while (offset < r.bytes.size());
}
// Datagrams may be lost: the records of the last ten seconds go out again every second.
void resendCalendarRecords() {
    if (now < calendarResendAt) return;
    calendarResendAt = now + 1.0;
    for (auto& [guid, box] : calendarOutbox) {
        std::erase_if(box, [&](const auto& r) { return now - r.at > 60.0; });
        for (auto& peer : peers) if (peer.guid == guid)
            for (const auto& r : box) if (now - r.at <= 10.0) sendCalendarRecord(peer, r);
    }
}
void receiveCalendarPacket(Reader& r) {
    const auto serial = r.u32(); const auto kind = r.u8();
    const auto total = r.u16(), offset = r.u16(), n = r.u16();
    if (n > kCalendarChunk || size_t(offset) + n > total || total > kCalendarMaxRecord) return;
    std::vector<uint8_t> piece(n);
    for (auto& b : piece) b = r.u8();
    if (!r.done() || !serial || !validLocalCalendarPacket(kind)) return;
    if (offset % kCalendarChunk || (n != std::min<size_t>(kCalendarChunk, total - offset))) return;
    for (const auto& old : calendarReceived) if (old.serial == serial) return;
    const size_t pieces = total ? (total + kCalendarChunk - 1) / kCalendarChunk : 1;
    auto& partial = calendarPartial[serial];
    if (partial.got.empty()) { partial.kind = kind; partial.bytes.assign(total, 0); partial.got.assign(pieces, false); }
    if (partial.kind != kind || partial.bytes.size() != total) { calendarPartial.erase(serial); return; }
    std::copy(piece.begin(), piece.end(), partial.bytes.begin() + offset);
    partial.got[offset / kCalendarChunk] = true;
    if (std::find(partial.got.begin(), partial.got.end(), false) != partial.got.end()) return;
    CalendarRecord done{serial, kind, std::move(partial.bytes), now};
    calendarPartial.erase(serial);
    calendarReceived.push_back(std::move(done));
    std::sort(calendarReceived.begin(), calendarReceived.end(), [](const auto& a, const auto& b) { return a.serial < b.serial; });
    if (calendarReceived.size() > kCalendarKeep) calendarReceived.erase(calendarReceived.begin());
    while (calendarPartial.size() > 16) calendarPartial.erase(calendarPartial.begin());
}

// ---- requests ----
// GameEventMgr::LoadHolidayDates: the rule holidays' Date[] for the current year and around it
// (Darkmoon Faire: sixteen dates from last year on, 168 hours if Duration[0] is empty).
std::vector<LocalCalendarHoliday> calendarHolidays(int currentYear) const {
    std::vector<LocalCalendarHoliday> out;
    for (const auto& rule : localHolidayRules()) {
        const auto* def = localHolidayDefinition(holidayCalendar, rule.holidayId);
        if (!def) continue;
        LocalCalendarHoliday h;
        h.id = def->id; h.region = def->region; h.looping = def->looping; h.priority = def->priority; h.filterType = def->filterType;
        h.dates = def->dates; h.durations = def->durationHours; h.flags = def->calendarFlags; h.texture = def->texture;
        if (rule.type == LocalHolidayCalc::DarkmoonFaire) {
            const auto dates = localHolidayDarkmoonDates(rule.month, currentYear - 1, 4, rule.offset);
            for (size_t i = 0; i < dates.size() && i < h.dates.size(); ++i) h.dates[i] = dates[i];
            if (!h.durations[0]) h.durations[0] = 168;
        } else {
            for (int yearOffset = -1; yearOffset <= 2; ++yearOffset) {
                const int year = currentYear + yearOffset;
                if (year > 2030) break;
                h.dates[size_t(yearOffset + 1)] = localHolidayPackedDate(rule.holidayId, year);
            }
        }
        auto at = std::lower_bound(out.begin(), out.end(), h.id, [](const auto& row, uint32_t id) { return row.id < id; });
        if (at == out.end() || at->id != h.id) out.insert(at, std::move(h));
    }
    return out;
}
LocalCalendarRequestContext calendarContext(uint64_t guid) {
    LocalCalendarRequestContext ctx;
    ctx.now = calendarNow();
    ctx.unixNow = uint32_t(std::time(nullptr));
    if (LocalCalendarTime t{}; readLocalCalendar(t)) ctx.holidays = calendarHolidays(t.year);
    auto* me = socialPlayer(guid);
    ctx.findByName = [this, me](const std::string& name) {
        LocalCalendarInvitee who;
        const LocalRealmPlayer* found = nullptr;
        if (auto* p = socialPlayer(self.guid); p && localChatNameEqual(p->name, name)) found = p;
        for (auto& peer : peers) if (!found && !peer.loading) if (auto* p = socialPlayer(peer.guid); p && localChatNameEqual(p->name, name)) found = p;
        for (const auto& s : saved) if (!found && localChatNameEqual(s.player.name, name)) found = &s.player;
        if (!found) return who;
        who.guid = found->guid;
        who.sameTeam = !me || localChatTeam(found->race) == localChatTeam(me->race);
        // character_social of the invitee: only the host's own ignore list is known here.
        who.ignoresYou = me && found->guid == self.guid && ignored(me->name);
        return who;
    };
    // Permanent binds of the player (InstanceSaveMgr::PlayerGetBoundInstances, perm).
    for (const auto& inst : gameplay.instances()) {
        if (!inst.resetDay || std::find(inst.permanentPlayers.begin(), inst.permanentPlayers.end(), guid) == inst.permanentPlayers.end()) continue;
        // HandleCalendarGetCalendar: the save's difficulty, and GetExtendedResetTime for an extended bind (P20).
        const bool extended = std::find(inst.extendedPlayers.begin(), inst.extendedPlayers.end(), guid) != inst.extendedPlayers.end();
        const int64_t resetAt = calendarResetAt(inst.mapId, inst.resetDay, extended);
        ctx.lockouts.push_back({inst.mapId, inst.difficulty, uint32_t(resetAt >= ctx.now ? resetAt - ctx.now : 0), (uint64_t(0x1F40) << 48) | inst.id});
    }
    // The raid maps with a reset period (ResetTimeByMapDifficultyMap, one row per map).
    for (const auto& rule : kLocalInstanceMapRules)
        if (rule.mapId != UINT32_MAX && rule.raid && rule.resetDays)
            ctx.resets.push_back({int32_t(rule.mapId), int32_t(rule.resetDays * 86400), 0});
    ctx.guildMembers = [this, guid] {
        std::vector<LocalCalendar::MemberRow> out;
        if (const auto* g = guildOf(guid)) for (const auto& m : g->members) out.push_back({m.guid, calendarLevel(m.guid), m.rank});
        return out;
    };
    ctx.arenaTeamMembers = [this](uint32_t id) {
        std::vector<uint64_t> out;
        if (const auto* team = arenaTeams.team(id)) for (const auto& m : team->members) out.push_back(m.guid);
        return out;
    };
    return ctx;
}
void handleCalendarRequest(uint64_t guid, uint8_t kind, const std::vector<uint8_t>& body) {
    if (!authoritative() || !validLocalCalendarRequest(kind) || !socialPlayer(guid)) return;
    loadCalendar();
    bindCalendarWorld();
    const auto eventsBefore = calendar.events();
    const auto invitesBefore = calendar.allInvites();
    localCalendarHandle(calendar, guid, LocalCalendarRequest(kind), body, calendarContext(guid));
    if (!(calendar.events() == eventsBefore) || !(calendar.allInvites() == invitesBefore)) calendarDirty = true;
}
// Guild::DeleteMember -> CalendarMgr::RemovePlayerGuildEventsAndSignups for everyone who left a guild.
void calendarGuildDepartures(const std::vector<LocalGuild>& before) {
    loadCalendar();
    bindCalendarWorld();
    for (const auto& g : before)
        for (const auto& m : g.members) {
            const auto* now_ = guildOf(m.guid);
            if (now_ && now_->id == g.id) continue;
            calendar.removePlayerGuildEventsAndSignups(m.guid, g.id);
            calendarDirty = true;
        }
}
// The client's own request: handled here when hosting, else sent to the host until acknowledged.
bool calendarRequest(uint8_t kind, const std::vector<uint8_t>& body) {
    if (!validLocalCalendarRequest(kind) || body.size() > kCalendarMaxRequest) return false;
    if (authoritative()) { handleCalendarRequest(self.guid, kind, body); return true; }
    if (state != LocalRealmState::Connected || calendarPending.size() >= 32) return false;
    if (!++calendarRequestId) ++calendarRequestId;
    calendarPending.push_back({calendarRequestId, kind, body, -1});
    return true;
}
void receiveCalendarRequest(Peer& peer, Reader& r) {
    const auto id = r.u32(); const auto kind = r.u8(); const auto n = r.u16();
    if (n > kCalendarMaxRequest) return;
    std::vector<uint8_t> body(n);
    for (auto& b : body) b = r.u8();
    if (!r.done() || !id) return;
    auto& last = calendarLastRequest[peer.guid];
    if (id != last) { last = id; handleCalendarRequest(peer.guid, kind, body); }
    Writer w; w.u32(id); send(Message::CalendarAck, peer.session, w, peer.address);
    peer.lastSeen = now;
}
void receiveCalendarAck(Reader& r) {
    const auto id = r.u32();
    if (!r.done() || calendarPending.empty() || calendarPending.front().id != id) return;
    calendarPending.pop_front(); lastSeen = now;
}
void pumpCalendarRequests() {
    if (state != LocalRealmState::Connected || calendarPending.empty()) return;
    auto& q = calendarPending.front();
    if (q.lastSent >= 0 && now - q.lastSent < 0.5) return;
    Writer w; w.u32(q.id); w.u8(q.kind); w.u16(uint16_t(q.bytes.size()));
    for (const auto b : q.bytes) w.u8(b);
    send(Message::CalendarRequest, session, w, host);
    q.lastSent = now;
}
void maintainCalendar() {
    pumpCalendarRequests();
    if (!authoritative()) return;
    loadCalendar();
    // CalendarMgr::DeleteOldEvents at start-up, then once an hour.
    if (now >= calendarSweepAt) {
        calendarSweepAt = now + 3600.0;
        if (const auto t = calendarNow()) {
            bindCalendarWorld();
            if (calendar.deleteOldEvents(t)) calendarDirty = true;
        }
    }
    if (calendarDirty && saveCalendar()) calendarDirty = false;
    if (now >= calendarLockoutAt) { calendarLockoutAt = now + 0.25; calendarRaidLockouts(); }   // four times a second
    resendCalendarRecords();
}
// InstanceSave::GetResetTime as the realm keeps it (the reset day at Instance.ResetTimeHour), and GetExtendedResetTime:
// the reset after it (InstanceSaveMgr::GetExtendedResetTimeFor - one reset period later).
int64_t calendarResetAt(uint32_t mapId, uint32_t resetDay, bool extended) const {
    int64_t at = int64_t(resetDay) * 86400 + int64_t(kLocalInstanceResetHour) * 3600;
    if (extended) if (const auto* rule = localInstanceMapRule(mapId)) at += int64_t(rule->resetDays) * 86400;
    return at;
}
// P20 the online characters' permanent binds against the last ones seen (a character coming online is only recorded:
// SMSG_CALENDAR_SEND_CALENDAR lists its binds). A new one is InstanceSaveMgr::PlayerBindToInstance's
// SendCalendarRaidLockout(save, true); a lost one PlayerUnbindInstance / PlayerUnbindInstanceNotExtended's
// SendCalendarRaidLockout(save, false); an extension toggled on the same save (the reset day unchanged - a global reset
// clears it silently, PlayerUnbindInstanceNotExtended) is HandleSetSavedInstanceExtend's SendCalendarRaidLockoutUpdated.
void calendarRaidLockouts() {
    const int64_t t = calendarNow();
    if (!t) return;
    std::tm tm{}; const std::time_t tt = std::time_t(t);
#if defined(_WIN32)
    gmtime_s(&tm, &tt);
#else
    gmtime_r(&tt, &tm);
#endif
    const uint32_t packedNow = localCalendarPackTime(tm);
    const auto secondsTo = [t](int64_t at) { return uint32_t(at >= t ? at - t : 0); };
    std::vector<uint64_t> online;
    if (socialPlayer(self.guid)) online.push_back(self.guid);
    for (const auto& peer : peers) if (peer.guid && socialPlayer(peer.guid)) online.push_back(peer.guid);
    std::erase_if(calendarLocksSeen, [&](const auto& e) { return std::find(online.begin(), online.end(), e.first) == online.end(); });
    for (const auto guid : online) {
        std::map<uint32_t, CalendarLockSeen> now;
        for (const auto& inst : gameplay.instances())
            if (inst.resetDay && std::find(inst.permanentPlayers.begin(), inst.permanentPlayers.end(), guid) != inst.permanentPlayers.end())
                now[inst.id] = {inst.mapId, inst.difficulty, inst.resetDay,
                                std::find(inst.extendedPlayers.begin(), inst.extendedPlayers.end(), guid) != inst.extendedPlayers.end()};
        const auto seen = calendarLocksSeen.find(guid);
        if (seen == calendarLocksSeen.end()) { calendarLocksSeen.emplace(guid, std::move(now)); continue; }
        const auto lockout = [&](LocalCalendarPacket kind, uint32_t id, const CalendarLockSeen& b) {
            LocalCalendarWriter d;
            if (kind == LocalCalendarPacket::RaidLockoutAdded) d.u32(packedNow);
            d.u32(b.mapId); d.u32(b.difficulty); d.u32(secondsTo(calendarResetAt(b.mapId, b.resetDay, false)));
            d.u64((uint64_t(0x1F40) << 48) | id);   // ObjectGuid::Create<HighGuid::Instance>
            calendarSend(guid, kind, std::move(d.bytes));
        };
        for (const auto& [id, b] : seen->second) if (!now.count(id)) lockout(LocalCalendarPacket::RaidLockoutRemoved, id, b);
        for (const auto& [id, b] : now) {
            const auto was = seen->second.find(id);
            if (was == seen->second.end()) { lockout(LocalCalendarPacket::RaidLockoutAdded, id, b); continue; }
            if (was->second.extended == b.extended || was->second.resetDay != b.resetDay) continue;
            // SendCalendarRaidLockoutUpdated: the old seconds (the other reset time, as the reference writes it) and the new.
            const int64_t resetTime = calendarResetAt(b.mapId, b.resetDay, b.extended), resetTimeOp = calendarResetAt(b.mapId, b.resetDay, !b.extended);
            LocalCalendarWriter d; d.u32(packedNow); d.u32(b.mapId); d.u32(b.difficulty);
            d.u32(uint32_t(resetTimeOp >= t ? resetTimeOp - t : resetTimeOp)); d.u32(secondsTo(resetTime));
            calendarSend(guid, LocalCalendarPacket::RaidLockoutUpdated, std::move(d.bytes));
        }
        seen->second = std::move(now);
    }
}
// The records for the realm's own client (host) or the ones a guest received.
std::vector<LocalCalendarPacketRecordView> calendarRecordsForSelf() const {
    std::vector<LocalCalendarPacketRecordView> out;
    const std::vector<CalendarRecord>* box = nullptr;
    if (authoritative()) { auto it = calendarOutbox.find(self.guid); if (it != calendarOutbox.end()) box = &it->second; }
    else box = &calendarReceived;
    if (box) for (const auto& r : *box) out.push_back({r.serial, r.kind, r.bytes});
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.serial < b.serial; });
    return out;
}
