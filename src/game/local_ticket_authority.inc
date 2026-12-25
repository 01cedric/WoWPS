// Inside LocalRealm::Impl. P20 the GM ticket queue: AzerothCore 4e80596 TicketMgr (Tickets/TicketMgr.cpp) and
// Handlers/TicketHandler.cpp (and MiscHandler.cpp's HandleComplainOpcode, the complaint system SMSG_FEATURE_SYSTEM_STATUS
// announces) with AllowTickets = 1 and LevelReq.Ticket = 1 (worldserver.conf.dist). A client sends the
// body of its own CMSG_GMTICKET_CREATE / _UPDATETEXT / _DELETETICKET / _GETTICKET / _SYSTEMSTATUS; the host answers with
// the SMSG_GMTICKET_* bodies the handlers write, which the client feeds to its own packet handlers (as the calendar's).
// Guests send their requests over LAN (TicketRequest, repeated until a TicketPacket acknowledges its id) and receive the
// answers as TicketPacket records (repeated for ten seconds, taken once by serial). No one on a LAN realm holds a GM
// account, so no ticket is ever answered, escalated or viewed (SMSG_GMRESPONSE_RECEIVED never arises; a player's own
// CMSG_GMRESPONSE_RESOLVE of an open ticket is HandleGMResponseResolve's, answered below); the queue lives for the
// host's session (the reference keeps gm_ticket rows in the characters database).
struct GmTicketRow {
    uint32_t id = 0; uint64_t player = 0; std::string message; uint32_t mapId = 0; float x = 0, y = 0, z = 0;
    uint32_t needResponse = 0; bool needMoreHelp = false, closed = false; int64_t created = 0, modified = 0;
};
struct TicketRecord { uint32_t serial = 0, ack = 0; uint8_t kind = 0; std::vector<uint8_t> bytes; double at = 0; };
struct TicketRequestOut { uint32_t id = 0; uint8_t kind = 0; std::vector<uint8_t> bytes; double lastSent = -1; };
std::vector<GmTicketRow> gmTickets;
uint32_t gmTicketLastId = 0; int64_t gmTicketLastChange = 0;
std::map<uint64_t, std::vector<TicketRecord>> ticketOutbox;   // host: per recipient, oldest first
std::vector<TicketRecord> ticketReceived;                     // a guest's own records
std::map<uint64_t, uint32_t> ticketLastRequest;               // host: the last request id of each guest
std::deque<TicketRequestOut> ticketPending;                   // a guest's requests until acknowledged
uint32_t ticketSerial = 0, ticketRequestId = 0; double ticketResendAt = 0;
static constexpr size_t kTicketMaxRequest = 1100, kTicketMaxRecord = 1100, kTicketKeep = 32;
static constexpr uint32_t kTicketStatusHasText = 0x06, kTicketStatusDefault = 0x0A;   // GMTICKET_STATUS_*
static constexpr uint32_t kTicketCreateSuccess = 2, kTicketCreateError = 3, kTicketUpdateSuccess = 4, kTicketUpdateError = 5,
    kTicketDeleted = 9;   // GMTicketResponse

void clearTickets() {
    gmTickets.clear(); gmTicketLastId = 0; gmTicketLastChange = 0;
    ticketOutbox.clear(); ticketReceived.clear(); ticketLastRequest.clear(); ticketPending.clear();
    ticketSerial = ticketRequestId = 0; ticketResendAt = 0;
}
GmTicketRow* ticketByPlayer(uint64_t guid) {   // TicketMgr::GetTicketByPlayer: the player's ticket not closed
    for (auto& t : gmTickets) if (t.player == guid && !t.closed) return &t;
    return nullptr;
}
static float ticketAge(int64_t t) { return float(int64_t(std::time(nullptr)) - t) / 86400.f; }   // GetAge: days
void ticketSend(uint64_t guid, LocalTicketPacket kind, std::vector<uint8_t> bytes) {
    if (!guid || bytes.size() > kTicketMaxRecord) return;
    auto& box = ticketOutbox[guid];
    if (!++ticketSerial) ++ticketSerial;
    const auto last = ticketLastRequest.find(guid);
    box.push_back({ticketSerial, last == ticketLastRequest.end() ? 0u : last->second, uint8_t(kind), std::move(bytes), now});
    if (box.size() > kTicketKeep) box.erase(box.begin());
    for (auto& peer : peers) if (peer.guid == guid) sendTicketRecord(peer, box.back());
}
void sendTicketRecord(Peer& peer, const TicketRecord& r) {
    Writer w; w.u32(r.serial); w.u32(r.ack); w.u8(r.kind); w.u16(uint16_t(r.bytes.size()));
    for (const auto b : r.bytes) w.u8(b);
    send(Message::TicketPacket, peer.session, w, peer.address);
}
// TicketMgr::SendTicket: GMTICKET_STATUS_DEFAULT without a ticket; GmTicket::WritePacket with one.
void sendTicketState(uint64_t guid) {
    LocalCalendarWriter d;
    const auto* t = ticketByPlayer(guid);
    if (!t) d.u32(kTicketStatusDefault);
    else {
        const auto f32 = [&](float v) { uint32_t u; std::memcpy(&u, &v, 4); d.u32(u); };
        d.u32(kTicketStatusHasText); d.u32(t->id); d.str(t->message); d.u8(t->needMoreHelp ? 1 : 0);
        f32(ticketAge(t->modified));
        const GmTicketRow* oldest = nullptr;   // GetOldestOpenTicket (no ticket is ever completed here)
        for (const auto& o : gmTickets) if (!o.closed) { oldest = &o; break; }
        f32(oldest ? ticketAge(oldest->modified) : 0.f);
        f32(ticketAge(gmTicketLastChange));
        d.u8(0);   // TICKET_UNASSIGNED: never escalated
        d.u8(0);   // GMTICKET_OPENEDBYGM_STATUS_NOT_OPENED
    }
    ticketSend(guid, LocalTicketPacket::GetTicket, std::move(d.bytes));
}
void handleTicketRequest(uint64_t guid, uint8_t kind, const std::vector<uint8_t>& body) {
    LocalCalendarReader r(body);
    const auto result = [&](LocalTicketPacket k, uint32_t value) { LocalCalendarWriter d; d.u32(value); ticketSend(guid, k, std::move(d.bytes)); };
    switch (LocalTicketRequest(kind)) {
    case LocalTicketRequest::Create: {   // HandleGMTicketCreateOpcode
        uint32_t response = kTicketCreateError;
        if (!ticketByPlayer(guid)) {
            GmTicketRow t; t.mapId = r.u32();
            const auto f32 = [&] { const uint32_t u = r.u32(); float v; std::memcpy(&v, &u, 4); return v; };
            t.x = f32(); t.y = f32(); t.z = f32(); t.message = r.str(); t.needResponse = r.u32(); t.needMoreHelp = r.u8() != 0;
            const auto count = r.u32();
            for (uint32_t i = 0; i < count && r.ok; ++i) r.u32();   // the chat log's times; the log itself is GM-facing
            if (!r.ok || !std::isfinite(t.x) || !std::isfinite(t.y) || !std::isfinite(t.z)) return;   // a malformed packet: no answer
            t.id = ++gmTicketLastId; t.player = guid; t.created = t.modified = int64_t(std::time(nullptr));
            gmTickets.push_back(std::move(t)); gmTicketLastChange = int64_t(std::time(nullptr));   // UpdateLastChange
            response = kTicketCreateSuccess;
        }
        result(LocalTicketPacket::Create, response);
        return;
    }
    case LocalTicketRequest::UpdateText: {   // HandleGMTicketUpdateOpcode
        const auto message = r.str();
        if (!r.ok) return;
        uint32_t response = kTicketUpdateError;
        if (auto* t = ticketByPlayer(guid)) { t->message = message; t->modified = int64_t(std::time(nullptr)); response = kTicketUpdateSuccess; }
        result(LocalTicketPacket::UpdateText, response);
        return;
    }
    case LocalTicketRequest::Delete:   // HandleGMTicketDeleteOpcode: the answer, CloseTicket, then SendTicket(nullptr)
        if (auto* t = ticketByPlayer(guid)) {
            result(LocalTicketPacket::DeleteTicket, kTicketDeleted);
            t->closed = true;
            sendTicketState(guid);
        }
        return;
    // HandleGMTicketGetTicketOpcode (its SendTimeQueryResponse first is the Clock message's SMSG_QUERY_TIME_RESPONSE state;
    // IsCompleted's SendResponse needs a GM's answer, which no LAN ticket gets).
    case LocalTicketRequest::GetTicket: sendTicketState(guid); return;
    case LocalTicketRequest::SystemStatus: result(LocalTicketPacket::SystemStatus, 1); return;   // GMTICKET_QUEUE_STATUS_ENABLED
    case LocalTicketRequest::Resolve:   // HandleGMResponseResolve: the survey offer (GM.TicketSystem.ChanceOfGMSurvey 50), delete
        if (auto* t = ticketByPlayer(guid)) {
            LocalCalendarWriter d; d.u8(std::uniform_real_distribution<float>(0.f, 100.f)(rollRng) < 50.f ? 1 : 0);
            ticketSend(guid, LocalTicketPacket::ResponseStatus, std::move(d.bytes));
            result(LocalTicketPacket::DeleteTicket, kTicketDeleted);
            t->closed = true;
            sendTicketState(guid);
        }
        return;
    case LocalTicketRequest::Complain: {   // HandleComplainOpcode (Complain::Read): ComplainResult's uint8 0, nothing else kept
        const auto type = r.u8(); r.u64(); r.u32(); r.u32(); r.u32();
        if (type == 1) { r.u32(); r.str(); }
        if (!r.ok || type > 1) return;
        LocalCalendarWriter d; d.u8(0); ticketSend(guid, LocalTicketPacket::ComplainResult, std::move(d.bytes));
        return;
    }
    }
}
// The client's own request: handled here when hosting, else sent to the host until acknowledged.
bool ticketRequest(uint8_t kind, const std::vector<uint8_t>& body) {
    if (!validLocalTicketRequest(kind) || body.size() > kTicketMaxRequest) return false;
    if (authoritative()) { handleTicketRequest(self.guid, kind, body); return true; }
    if (state != LocalRealmState::Connected || ticketPending.size() >= 8) return false;
    if (!++ticketRequestId) ++ticketRequestId;
    ticketPending.push_back({ticketRequestId, kind, body, -1});
    return true;
}
void receiveTicketRequest(Peer& peer, Reader& r) {
    const auto id = r.u32(); const auto kind = r.u8(); const auto n = r.u16();
    if (n > kTicketMaxRequest) return;
    std::vector<uint8_t> body(n);
    for (auto& b : body) b = r.u8();
    if (!r.done() || !id || !validLocalTicketRequest(kind)) return;
    auto& last = ticketLastRequest[peer.guid];
    if (id == last) { auto& box = ticketOutbox[peer.guid]; if (!box.empty()) sendTicketRecord(peer, box.back()); peer.lastSeen = now; return; }
    last = id;
    const auto before = ticketSerial;
    handleTicketRequest(peer.guid, kind, body);
    // A request without an answer (a delete with no ticket, a malformed create) still needs its acknowledgement.
    if (ticketSerial == before) { Writer w; w.u32(0); w.u32(id); w.u8(0); w.u16(0); send(Message::TicketPacket, peer.session, w, peer.address); }
    peer.lastSeen = now;
}
void receiveTicketPacket(Reader& r) {
    const auto serial = r.u32(), ack = r.u32(); const auto kind = r.u8(); const auto n = r.u16();
    if (n > kTicketMaxRecord) return;
    std::vector<uint8_t> bytes(n);
    for (auto& b : bytes) b = r.u8();
    if (!r.done() || (!serial && (kind || n)) || (serial && !validLocalTicketPacket(kind))) return;
    if (ack && !ticketPending.empty() && ticketPending.front().id == ack) ticketPending.pop_front();
    lastSeen = now;
    if (!serial) return;
    for (const auto& old : ticketReceived) if (old.serial == serial) return;
    ticketReceived.push_back({serial, ack, kind, std::move(bytes), now});
    std::sort(ticketReceived.begin(), ticketReceived.end(), [](const auto& a, const auto& b) { return a.serial < b.serial; });
    if (ticketReceived.size() > kTicketKeep) ticketReceived.erase(ticketReceived.begin());
}
void maintainTickets() {
    if (state == LocalRealmState::Connected && !ticketPending.empty()) {
        auto& q = ticketPending.front();
        if (q.lastSent < 0 || now - q.lastSent >= 0.5) {
            Writer w; w.u32(q.id); w.u8(q.kind); w.u16(uint16_t(q.bytes.size()));
            for (const auto b : q.bytes) w.u8(b);
            send(Message::TicketRequest, session, w, host);
            q.lastSent = now;
        }
    }
    if (!authoritative() || now < ticketResendAt) return;
    ticketResendAt = now + 1.0;   // datagrams may be lost: the records of the last ten seconds go out again every second
    for (auto& [guid, box] : ticketOutbox) {
        std::erase_if(box, [&](const auto& r) { return now - r.at > 60.0; });
        for (auto& peer : peers) if (peer.guid == guid)
            for (const auto& r : box) if (now - r.at <= 10.0) sendTicketRecord(peer, r);
    }
}
// The records for the realm's own client (host) or the ones a guest received.
std::vector<LocalCalendarPacketRecordView> ticketRecordsForSelf() const {
    std::vector<LocalCalendarPacketRecordView> out;
    const std::vector<TicketRecord>* box = nullptr;
    if (authoritative()) { auto it = ticketOutbox.find(self.guid); if (it != ticketOutbox.end()) box = &it->second; }
    else box = &ticketReceived;
    if (box) for (const auto& r : *box) out.push_back({r.serial, r.kind, r.bytes});
    return out;
}
