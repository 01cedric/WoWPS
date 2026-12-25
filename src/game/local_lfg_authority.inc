// Inside LocalRealm::Impl. 4.917 the Dungeon Finder host: LFGMgr around its
// queue (LocalLfgDirector) with the realm's parties, auras, teleports and
// quests, and the server packets of LFGHandler.cpp for each recipient. A
// recipient keeps the newest packet of each kind with a serial; the client
// feeds each new one to its own SMSG_LFG_* handler, so the finder's interface
// is the client's own. Guests receive the same records over LAN.
struct LfgPacketRecord { uint32_t serial = 0; uint8_t kind = 0; std::vector<uint8_t> bytes; double at = 0; };
LocalLfgDirector lfg;
std::map<uint64_t, std::vector<LfgPacketRecord>> lfgOutbox;
std::vector<LfgPacketRecord> lfgReceived;   // a guest's own records
uint32_t lfgSerial = 0;
double lfgQueueStatusAt = 0, lfgResendAt = 0;
std::map<uint64_t, LocalLfgState> lfgLastState;
std::map<uint64_t, uint32_t> lfgLastMap;
std::set<uint64_t> lfgTracked;                       // players and groups that used the finder
std::map<uint64_t, LocalLfgRoleCheck> lfgLastRoleChecks;
std::map<uint32_t, LocalLfgProposal> lfgLastProposals;
std::map<uint64_t, LocalLfgBoot> lfgLastBoots;
std::map<uint64_t, uint8_t> lfgRoleCheckFailures;    // group -> role check state of its last failure
static constexpr uint64_t kLfgGroupBase = 0x1F00000000000000ull;
static uint64_t lfgGroupGuid(uint32_t party) { return party ? kLfgGroupBase | party : 0; }
static uint32_t lfgPartyId(uint64_t group) { return (group & 0xFF00000000000000ull) == kLfgGroupBase ? uint32_t(group & 0xFFFFFFFFu) : 0; }

// the raid browser (local_raid_browser.hpp): RaidBrowserStore, RBSearchersStore and RBCacheStore, per team
// (0 Alliance, 1 Horde).
std::array<std::map<uint32_t, std::map<uint64_t, LocalRaidBrowserEntry>>, 2> raidBrowserStore;
std::array<std::map<uint64_t, uint32_t>, 2> raidBrowserSearchers;
std::array<std::map<uint32_t, std::vector<uint8_t>>, 2> raidBrowserCache;
uint64_t raidBrowserUpdateAtMs = 0;

void clearLfg() {
    pendingFinderBots.clear();
    finderSeats.clear();
    finderHelpers.clear();
    dungeonReturns.clear();
    finderOrigins.clear();
    guestReturnSerial = 0;
    lastScriptCheck = 0;
    lfg = LocalLfgDirector{}; lfgOutbox.clear(); lfgReceived.clear(); lfgLastState.clear(); lfgLastMap.clear();
    lfgTracked.clear(); lfgLastRoleChecks.clear(); lfgLastProposals.clear(); lfgLastBoots.clear(); lfgRoleCheckFailures.clear();
    for (auto& s : raidBrowserStore) s.clear();
    for (auto& s : raidBrowserSearchers) s.clear();
    for (auto& s : raidBrowserCache) s.clear();
    raidBrowserUpdateAtMs = 0;
}
uint64_t lfgNowMs() const { return battlegroundNow(); }

void lfgSend(uint64_t guid, LocalLfgPacket kind, std::vector<uint8_t> bytes) {
    if (!guid || localBotGuid(guid) || bytes.size() > 1300) return;
    auto& box = lfgOutbox[guid];
    std::erase_if(box, [&](const auto& r) { return r.kind == uint8_t(kind); });
    if (!++lfgSerial) ++lfgSerial;
    box.push_back({lfgSerial, uint8_t(kind), std::move(bytes), now});
    for (auto& peer : peers) if (peer.guid == guid) sendLfgRecord(peer, box.back());
}
void sendLfgRecord(Peer& peer, const LfgPacketRecord& r) {
    Writer w; w.u32(r.serial); w.u8(r.kind); w.u16(uint16_t(r.bytes.size()));
    for (const auto b : r.bytes) w.u8(b);
    send(Message::LfgPacket, peer.session, w, peer.address);
}
// Datagrams may be lost: the records of the last ten seconds go out again every second.
void resendLfgRecords() {
    if (now < lfgResendAt) return;
    lfgResendAt = now + 1.0;
    for (auto& [guid, box] : lfgOutbox) {
        std::erase_if(box, [&](const auto& r) { return now - r.at > 60.0; });
        for (auto& peer : peers) if (peer.guid == guid)
            for (const auto& r : box) if (now - r.at <= 10.0) sendLfgRecord(peer, r);
    }
}
void receiveLfgPacket(Reader& r) {
    LfgPacketRecord record;
    record.serial = r.u32(); record.kind = r.u8();
    const auto size = r.u16();
    if (size > 1300) return;
    for (unsigned i = 0; i < size; ++i) record.bytes.push_back(r.u8());
    if (!r.done() || !record.serial) return;
    // Optional presentation record. Never send it to a server opcode handler.
    if (record.kind==kReturnNotice) {
        if (record.serial<=guestReturnSerial || size!=9 || !self.instanceId) return;
        const auto read=[&](unsigned i){return uint32_t(record.bytes[i]) | (uint32_t(record.bytes[i+1])<<8) |
            (uint32_t(record.bytes[i+2])<<16) | (uint32_t(record.bytes[i+3])<<24);};
        const auto seconds=record.bytes[8];
        if (!seconds || seconds>30 || read(0)!=self.mapId || read(4)!=self.instanceId) return;
        guestReturnSerial=record.serial;
        dungeonReturns[self.guid]={self.mapId,self.instanceId,lfgNowMs()+seconds*1000u,0};
        return;
    }
    if (!validLocalLfgPacket(record.kind)) return;
    for (auto& old : lfgReceived) if (old.kind == record.kind) {
        if (old.serial >= record.serial) return;
        old = std::move(record); return;
    }
    lfgReceived.push_back(std::move(record));
}

// Who is who: online players, their party as the finder's group.
LocalRealmPlayer* lfgPlayer(uint64_t guid) {
    if (state==LocalRealmState::SinglePlayer && localBotGuid(guid)) {
        for (auto& bot:botPlayers) if (bot.guid==guid) return &bot;
        for (auto& bot:finderSeats) if (bot.guid==guid) return &bot;
    }
    return socialPlayer(guid);
}
const LocalParty* lfgParty(uint64_t guid) const { return partyDirector.party(guid); }
uint64_t lfgGroupOf(uint64_t guid) const { const auto* p = lfgParty(guid); return p ? lfgGroupGuid(p->id) : 0; }
bool lfgInBattleground(uint64_t guid) const {
    if (battlegroundDirector.match(guid)) return true;
    return std::any_of(battlegroundDirector.queues().begin(), battlegroundDirector.queues().end(),
        [&](const auto& q) { return std::find(q.members.begin(), q.members.end(), guid) != q.members.end(); });
}
// LFGMgr::IsSeasonActive: IsHolidayActive of the boss's holiday (a running game event of that holiday).
bool lfgSeasonActive(uint32_t dungeon) const {
    LocalLfgHoliday h{};
    if (!localLfgSeasonHoliday(dungeon, h)) return false;
    static constexpr uint32_t kHolidays[] = {324, 341, 372, 423};   // HALLOWS_END, FIRE_FESTIVAL, BREWFEST, LOVE_IS_IN_THE_AIR
    const auto& schedules = gameplay.content().worldEvents;
    for (size_t i = 0; i < worldEvents.size() && i < schedules.size(); ++i)
        if (schedules[i].holidayId == kHolidays[uint8_t(h)] && worldEvents[i].active) return true;
    return false;
}
static bool lfgQuestDone(const LocalRealmPlayer& p, uint32_t quest) {
    return std::binary_search(p.completedQuestIds.begin(), p.completedQuestIds.end(), quest);
}
// InitializeLockedDungeons for one dungeon.
uint32_t lfgLock(const LocalRealmPlayer& p, uint32_t dungeonId, bool leader) const {
    const auto* d = localLfgDungeon(dungeonId);
    if (!d) return kLocalLfgLockRaidLocked;
    LocalLfgLockFacts f;
    f.level = p.level; f.expansion = 2;
    f.raidMap = d->type == kLocalLfgTypeRaid;
    f.seasonActive = lfgSeasonActive(d->id);
    f.deathKnightWithoutQuest = p.classId == 6 && !lfgQuestDone(p, kLocalLfgDeathKnightQuestAlliance) &&
                                !lfgQuestDone(p, kLocalLfgDeathKnightQuestHorde);
    // a heroic dungeon: the permanent bind to its heroic save locks it.
    f.permBoundHeroic = d->difficulty > 0 && d->type != kLocalLfgTypeRandom && gameplay.permanentlyBound(p.guid, d->map, uint8_t(d->difficulty));
    if (d->type != kLocalLfgTypeRandom) {   // dungeon_access_requirements of the dungeon's difficulty (4.1053 heroic too)
        const bool alliance = p.race == 1 || p.race == 3 || p.race == 4 || p.race == 7 || p.race == 11;
        std::vector<LocalInstanceAccessRequirement> rows;
        if (d->difficulty) rows = localDifficultyAccessRequirements(d->map, d->difficulty);
        else { const auto [first, last] = localInstanceAccessRequirements(d->map); rows.assign(first, last); }
        for (const auto* req = rows.data(); req != rows.data() + rows.size(); ++req) {
            if (req->leaderOnly && !leader) continue;
            if (req->faction != 2 && req->faction != (alliance ? 0u : 1u)) continue;
            if (req->type == 2 && std::none_of(p.inventory.begin(), p.inventory.end(), [&](const auto& s) { return s.itemId == req->id && s.count; }))
                f.missingItem = true;
            else if (req->type == 1 && !lfgQuestDone(p, req->id)) f.missingQuest = true;
            else if (req->type == 0 && std::none_of(p.achievementsEarned.begin(), p.achievementsEarned.end(),
                                                    [&](const auto& a) { return a.achievement == req->id; }))
                f.missingAchievement = true;
        }
    }
    return localLfgLockStatus(*d, f);
}
LocalLfgQuestReward lfgShownReward(const LocalLfgQuest& q, uint32_t level) const {
    LocalLfgQuestReward out;
    const auto pay = localLfgQuestPayout(q, level);
    out.money = pay.money; out.xp = pay.xp;
    for (const auto& item : q.items) if (item[0]) {
        const auto* def = gameplay.content().item(item[0]);
        out.items.push_back({item[0], def ? def->displayId : 0, item[1]});
    }
    return out;
}
// SMSG_LFG_PLAYER_INFO (HandleLfgPlayerLockInfoRequestOpcode).
void lfgSendPlayerInfo(const LocalRealmPlayer& p) {
    std::vector<LocalLfgRandomInfo> randoms;
    for (const auto entry : localLfgRandomAndSeasonal(p.level, 2, [&](uint32_t id) { return lfgSeasonActive(id); })) {
        LocalLfgRandomInfo info; info.entry = entry;
        if (const auto* reward = localLfgRandomReward(entry, p.level)) {
            const LocalLfgQuest* q = localLfgQuest(reward->firstQuest);
            if (q) {
                info.done = gameplay.finderQuestDoneToday(p, reward->firstQuest);
                if (info.done) q = localLfgQuest(reward->otherQuest);
            }
            if (q) { info.hasQuest = true; info.reward = lfgShownReward(*q, p.level); }
        }
        randoms.push_back(std::move(info));
    }
    std::map<uint32_t, uint32_t> locks;
    const auto* party = lfgParty(p.guid);
    for (const auto& d : kLocalLfgDungeons)
        if (const auto lock = lfgLock(p, d.id, !party || party->members.front() == p.guid)) locks[d.id] = lock;
    lfgSend(p.guid, LocalLfgPacket::PlayerInfo, localLfgPlayerInfo(randoms, locks));
}

// ---- 4.1898 the raid browser ----
static int raidBrowserTeam(const LocalRealmPlayer& p) { return localChatTeam(p.race) == 2 ? 1 : 0; }
bool inRaidBrowser(uint64_t guid) const {
    for (const auto& team : raidBrowserStore) for (const auto& [dungeon, entries] : team) if (entries.count(guid)) return true;
    return false;
}
// LFGMgr::LeaveRaidBrowser.
void leaveRaidBrowser(uint64_t guid) {
    for (auto& team : raidBrowserStore) for (auto& [dungeon, entries] : team) entries.erase(guid);
}
// LFGMgr::SendRaidBrowserJoinedPacket: the join result, then the update of the player (or its party).
void raidBrowserJoinedPacket(const LocalRealmPlayer& p, const LocalLfgDungeons& dungeons, const std::string& comment) {
    lfgSend(p.guid, LocalLfgPacket::JoinResult, localLfgJoinResult(kLocalLfgJoinOk, 0, {}));
    if (lfgParty(p.guid)) lfgSend(p.guid, LocalLfgPacket::UpdateParty, localLfgUpdateParty(kLocalLfgUpdateJoinRaidBrowser, LocalLfgState::None, dungeons, comment));
    else lfgSend(p.guid, LocalLfgPacket::UpdatePlayer, localLfgUpdatePlayer(kLocalLfgUpdateJoinRaidBrowser, LocalLfgState::None, dungeons, comment));
}
// LFGMgr::JoinLfg for raids alone (isRaid): only the player is checked; a party is listed by its leader.
bool raidBrowserJoin(LocalRealmPlayer& player, const LocalParty* party, uint64_t gguid, uint8_t roles, LocalLfgDungeons dungeons,
                     const std::string& comment, std::string& result) {
    const uint64_t qguid = gguid ? gguid : player.guid;
    const auto state = lfg.queue().state(qguid);
    if (state == LocalLfgState::Proposal) {
        lfgSend(player.guid, LocalLfgPacket::JoinResult, localLfgJoinResult(kLocalLfgJoinInternalError, 0, {}));
        result = "You can't join the raid browser now"; return false;
    }
    // "if (isRaid && grp && (grp->isLFGGroup() || guid != grp->GetLeaderGUID())) return;" - no answer at all.
    if (party && (lfg.isLfgGroup(gguid) || party->members.front() != player.guid)) { result = "Only the party leader may list the party"; return false; }
    if (state == LocalLfgState::Queued || state == LocalLfgState::RoleCheck) { lfg.leave(player.guid, gguid); lfgPump(); }
    // GetCompatibleDungeons for the player: a locked raid leaves the list; none left names the locks.
    std::map<uint64_t, std::map<uint32_t, uint32_t>> lockMap;
    for (auto it = dungeons.begin(); it != dungeons.end();) {
        if (const auto lock = lfgLock(player, *it, !party || party->members.front() == player.guid)) { lockMap[player.guid][*it] = lock; it = dungeons.erase(it); }
        else ++it;
    }
    if (dungeons.empty()) {
        lfgSend(player.guid, LocalLfgPacket::JoinResult, localLfgJoinResult(party ? kLocalLfgJoinPartyNotMeetReqs : kLocalLfgJoinNotMeetReqs, 0, lockMap));
        result = "You can't join the raid browser"; return false;
    }
    roles = party ? kLocalLfgRoleLeader : uint8_t(roles & (kLocalLfgRoleTank | kLocalLfgRoleHealer | kLocalLfgRoleDamage));
    if (!roles) { result = "Choose a role"; return false; }
    leaveRaidBrowser(player.guid);
    auto& store = raidBrowserStore[raidBrowserTeam(player)];
    for (const auto d : dungeons) if (localLfgDungeon(d)) store[d][player.guid] = {roles, comment.substr(0, kLocalRaidBrowserCommentMax)};
    raidBrowserJoinedPacket(player, dungeons, comment.substr(0, kLocalRaidBrowserCommentMax));
    result = "Listed in the raid browser";
    return true;
}
// P20 LAN268 LFGPlayerScript::OnPlayerLogout: a character outside an LFG group is told the raid browser search ended
// (SendLfgLfrList(false): SMSG_LFG_UPDATE_SEARCH 0); every character leaves the searchers (LfrSearchRemove). Its listings
// and queues go with its session at the next UpdateRaidBrowser, as before. SendLfgDisabled is never called in AzerothCore
// 4e80596 (LFGHandler.cpp defines it, nothing sends it), so SMSG_LFG_DISABLED never arises.
void lfgLogout(const LocalRealmPlayer& p) {
    if (!lfg.isLfgGroup(lfgGroupOf(p.guid))) lfgSend(p.guid, LocalLfgPacket::UpdateSearch, {0});
    raidBrowserSearchers[raidBrowserTeam(p)].erase(p.guid);
}
// LeaveLfg in LFG_STATE_RAIDBROWSER.
void raidBrowserLeave(const LocalRealmPlayer& p) {
    leaveRaidBrowser(p.guid);
    lfgSend(p.guid, LocalLfgPacket::UpdatePlayer, localLfgUpdatePlayer(kLocalLfgUpdateLeaveRaidBrowser, LocalLfgState::None, {}, ""));
    if (lfgParty(p.guid)) lfgSend(p.guid, LocalLfgPacket::UpdateParty, localLfgUpdateParty(kLocalLfgUpdateLeaveRaidBrowser, LocalLfgState::None, {}, ""));
}
// LFGMgr::SendRaidBrowserCachedList.
void raidBrowserSendCached(const LocalRealmPlayer& p, uint32_t dungeon) {
    const auto& cache = raidBrowserCache[raidBrowserTeam(p)];
    const auto it = cache.find(dungeon);
    lfgSend(p.guid, LocalLfgPacket::UpdateLfgList, it != cache.end() ? it->second : localRaidBrowserFullList(dungeon, {}));
}
// RBInternalInfo of a listed character (UpdateRaidBrowser): what this realm keeps of it. Talent tree points,
// combat ratings, spell power and armor are not modelled here and stay 0.
LocalRaidBrowserInfo raidBrowserInfo(const LocalRealmPlayer& p, const LocalRaidBrowserEntry& entry, uint32_t dungeon) const {
    LocalRaidBrowserInfo i;
    i.guid = p.guid; i.comment = entry.comment; i.roles = entry.roles;
    if (entry.roles == kLocalLfgRoleLeader) if (const auto* party = lfgParty(p.guid)) { i.groupGuid = lfgGroupGuid(party->id); i.isGroupLeader = true; }
    if (const auto* d = localLfgDungeon(dungeon)) {
        uint32_t instance = 0, mask = 0;
        if (gameplay.permanentBind(p.guid, d->map, d->difficulty, instance, mask)) { i.instanceGuid = (uint64_t(0x1F40) << 48) | instance; i.encounterMask = mask; }
    }
    i.level = p.level; i.classId = p.classId; i.race = p.race; i.area = p.zoneId; i.health = p.maxHealth;
    // GetMaxPower: mana (a druid's too); rage and runic power in tenths' tens (1000 / 10), energy 100.
    i.mana = (p.classId == 1 || p.classId == 4 || p.classId == 6) ? 100u : p.maxMana;
    return i;
}
// LFGMgr::UpdateRaidBrowser, every five seconds: each team's lists rebuilt; a searcher gets a list that changed.
void updateRaidBrowser() {
    const uint64_t nowMs = lfgNowMs();
    if (nowMs < raidBrowserUpdateAtMs) return;
    raidBrowserUpdateAtMs = nowMs + kLocalRaidBrowserUpdateMs;
    for (int team = 0; team < 2; ++team) {
        auto& store = raidBrowserStore[team];
        // LeaveAllLfgQueues at logout, and a leader's listing once the party is gone.
        for (auto& [dungeon, entries] : store)
            std::erase_if(entries, [&](const auto& e) { return !lfgPlayer(e.first) || (e.second.roles == kLocalLfgRoleLeader && !lfgParty(e.first)); });
        std::erase_if(store, [](const auto& d) { return d.second.empty(); });
        std::erase_if(raidBrowserSearchers[team], [&](const auto& s) { return !lfgPlayer(s.first); });
        std::set<uint32_t> dungeons;
        for (const auto& [dungeon, entries] : store) dungeons.insert(dungeon);
        for (const auto& [guid, dungeon] : raidBrowserSearchers[team]) dungeons.insert(dungeon);
        for (const auto& [dungeon, bytes] : raidBrowserCache[team]) dungeons.insert(dungeon);
        for (const auto dungeon : dungeons) {
            std::map<uint64_t, LocalRaidBrowserInfo> infos;
            if (const auto it = store.find(dungeon); it != store.end())
                for (const auto& [guid, entry] : it->second) {
                    const auto* p = lfgPlayer(guid);
                    if (!p) continue;
                    const auto info = raidBrowserInfo(*p, entry, dungeon);
                    infos[guid] = info;
                    if (!info.isGroupLeader) continue;
                    // The party's other members: level, class and race, and whether they are online.
                    for (const auto member : lfgParty(guid)->members) {
                        if (member == guid) continue;
                        LocalRaidBrowserInfo m; m.guid = member; m.groupGuid = info.groupGuid; m.level = 1;
                        const auto* online = lfgPlayer(member);
                        const LocalRealmPlayer* known = online;
                        if (!known) if (auto* s = findSaved(member)) known = &s->player;
                        m.online = online ? 1 : 0;
                        if (known) { m.level = known->level; m.classId = known->classId; m.race = known->race; }
                        infos[member] = m;
                    }
                }
            auto bytes = localRaidBrowserFullList(dungeon, infos);
            auto& cached = raidBrowserCache[team][dungeon];
            if (cached == bytes) continue;
            cached = std::move(bytes);
            for (const auto& [guid, searched] : raidBrowserSearchers[team])
                if (searched == dungeon) lfgSend(guid, LocalLfgPacket::UpdateLfgList, cached);
        }
    }
}

// Reserved seats participate in matchmaking but have no actor in the world.
std::vector<uint64_t> pendingFinderBots, finderHelpers;
std::vector<LocalRealmPlayer> finderSeats;

void releaseFinderBots() {
    for (const auto guid:pendingFinderBots) {
        if (lfgParty(guid)) continue;
        lfg.leave(guid);
        lfgTracked.erase(guid);lfgLastState.erase(guid);lfgLastMap.erase(guid);
        botDirector.dismiss(guid,finderSeats);
    }
    finderSeats.clear();
    pendingFinderBots.clear();
}

// Real queue entries, one per missing role. Only the solo player answers
// their own proposal; bots never answer for a human or a LAN participant.
bool completeSoloQueue(const LocalLfgJoinRequest& request,uint64_t nowMs,std::string& why) {
    if (self.instanceId || self.dead || self.ghost || self.flight.active) {
        why="Join the Dungeon Finder while alive and on the ground outside an instance";
        return false;
    }
    finderSeats.reserve(4);
    const uint8_t selected=request.roles & 14;
    const auto human=(selected & kLocalLfgRoleTank)?LocalBotRole::Tank:
        (selected & kLocalLfgRoleHealer)?LocalBotRole::Healer:LocalBotRole::Dps;
    bool skipped=false;
    for (const auto& seat : std::array<std::pair<uint8_t,LocalBotRole>,5>{{
            {1,LocalBotRole::Tank},{5,LocalBotRole::Healer},{8,LocalBotRole::Dps},
            {4,LocalBotRole::Dps},{3,LocalBotRole::Dps}}}) {
        if (!skipped && seat.second==human) {skipped=true;continue;}
        const uint64_t guid=botDirector.addCompanion(self,finderSeats,seat.first,seat.second,true);
        if (!guid) {why="Not enough free companion slots for this dungeon";return false;}
        gameplay.initializePlayer(finderSeats.back(),false);
        pendingFinderBots.push_back(guid);
        const auto* member=lfgPlayer(guid);
        if (!member) {why="Dungeon companion unavailable";return false;}
        LocalLfgJoinRequest bot;
        bot.player=guid;bot.dungeons=request.dungeons;bot.groupMembers=1;
        bot.roles=seat.second==LocalBotRole::Tank?kLocalLfgRoleTank:
            seat.second==LocalBotRole::Healer?kLocalLfgRoleHealer:kLocalLfgRoleDamage;
        bot.members.push_back({guid});
        std::map<uint64_t,std::map<uint32_t,uint32_t>> locks;
        const auto value=lfg.join(bot,nowMs,[&](uint64_t,uint32_t id){return lfgLock(*member,id,false);},locks);
        if (value || !lfg.queue().queued(guid)) {
            why="No eligible dungeon for the selected companions";
            return false;
        }
        lfgTracked.insert(guid);
    }
    LOG_INFO("[LOCAL_LFG] reserved seats roles=",int(selected)," helpers=",pendingFinderBots.size());
    return true;
}
void answerFinderBots(uint64_t nowMs) {
    if (state!=LocalRealmState::SinglePlayer) return;
    std::vector<std::pair<uint32_t,uint64_t>> answers;
    for (const auto& [id,proposal]:lfg.queue().proposals()) {
        if (!proposal.players.count(self.guid)) continue;
        for (const auto& [guid,seat]:proposal.players)
            if (localBotGuid(guid) && seat.accept==LocalLfgAnswer::Pending && botDirector.state(guid) && lfgPlayer(guid)) answers.emplace_back(id,guid);
    }
    for (const auto& [id,guid]:answers) lfg.answerProposal(id,guid,true,nowMs);
}

bool executeLfg(LocalRealmPlayer& player, const LocalRealmCommand& cmd, std::string& result) {
    const auto reject = [&](const char* why) { result = why; return false; };
    if (!authoritative()) return reject("The Dungeon Finder runs on the realm host");
    if (cmd.bid || cmd.buyout || cmd.durationMinutes || cmd.serviceNpcGuid) return reject("Malformed Dungeon Finder command");
    const uint64_t nowMs = lfgNowMs();
    const auto* party = lfgParty(player.guid);
    const uint64_t gguid = party ? lfgGroupGuid(party->id) : 0;
    lfgTracked.insert(player.guid);
    if (gguid) lfgTracked.insert(gguid);
    switch (cmd.action) {
    case LocalAction::LfgJoin: {
        if (cmd.target || cmd.id > 0xF) return reject("Malformed Dungeon Finder join");
        if (state==LocalRealmState::SinglePlayer && !pendingFinderBots.empty())
            return reject("A Dungeon Finder search is already active");
        // raids alone go to the raid browser (JoinLfg's isRaid path); a mix stays the finder's error.
        {
            LocalLfgDungeons raids; bool onlyRaids = true;
            size_t at = 0;
            while (at < cmd.guildText.size() && raids.size() < 50) {
                const auto end = cmd.guildText.find(',', at);
                const auto token = cmd.guildText.substr(at, end == std::string::npos ? std::string::npos : end - at);
                if (!token.empty() && token.size() <= 10 && std::all_of(token.begin(), token.end(), [](char c) { return c >= '0' && c <= '9'; })) {
                    const uint32_t id = uint32_t(std::stoul(token) & 0x00FFFFFF);
                    if (localLfgDungeonType(id) == kLocalLfgTypeRaid) raids.insert(id); else onlyRaids = false;
                }
                if (end == std::string::npos) break;
                at = end + 1;
            }
            if (onlyRaids && !raids.empty()) return raidBrowserJoin(player, party, gguid, uint8_t(cmd.id), raids, "", result);
        }
        // HandleLfgJoinOpcode: a member who is not the leader may only rejoin an LFG group's dungeon.
        if (party && party->members.front() != player.guid && (party->members.size() == 5 || !lfg.isLfgGroup(gguid)))
            return reject("Only the party leader may queue the party");
        LocalLfgJoinRequest r;
        r.player = player.guid; r.roles = uint8_t(cmd.id); r.group = gguid;
        size_t start = 0;
        while (start < cmd.guildText.size() && r.dungeons.size() < 50) {
            const auto end = cmd.guildText.find(',', start);
            const auto token = cmd.guildText.substr(start, end == std::string::npos ? std::string::npos : end - start);
            if (!token.empty() && token.size() <= 10 && std::all_of(token.begin(), token.end(), [](char c) { return c >= '0' && c <= '9'; }))
                r.dungeons.insert(uint32_t(std::stoul(token) & 0x00FFFFFF));
            if (end == std::string::npos) break;
            start = end + 1;
        }
        if (r.dungeons.empty()) return reject("Choose a dungeon");
        if (!(r.roles & 14u)) return reject("Select Tank, Healer or Damage before joining");
        if (state==LocalRealmState::SinglePlayer && player.guid==self.guid && !party &&
            (self.dead || self.instanceId || self.flight.active || gameplay.combatActive(self)))
            return reject("Queue from the open world while alive and out of combat");
        const std::vector<uint64_t> members = party ? party->members : std::vector<uint64_t>{player.guid};
        for (const auto guid : members) {
            LocalLfgMemberFacts m; m.guid = guid;
            const auto* p = lfgPlayer(guid);
            m.online = p != nullptr;
            if (p) {
                m.deserter = LocalGameplay::hasAura(*p, kLocalLfgSpellDungeonDeserter);
                m.randomCooldown = LocalGameplay::hasAura(*p, kLocalLfgSpellDungeonCooldown);
                m.inBattleground = lfgInBattleground(guid);
            }
            r.members.push_back(m);
            lfgTracked.insert(guid);
        }
        r.groupMembers = members.size();
        std::map<uint64_t, std::map<uint32_t, uint32_t>> lockMap;
        const auto code = lfg.join(r, nowMs, [&](uint64_t guid, uint32_t dungeon) -> uint32_t {
            const auto* p = lfgPlayer(guid);
            return p ? lfgLock(*p, dungeon, !party || party->members.front() == guid) : 0;
        }, lockMap);
        // The join result names the locks; the queue updates follow from the state change.
        for (auto& a : lfg.drainActions())
            if (a.kind == LocalLfgActionKind::JoinResult && a.guid == player.guid && (code || !gguid))
                lfgSend(player.guid, LocalLfgPacket::JoinResult, localLfgJoinResult(a.value, 0, code ? lockMap : decltype(lockMap){}));
            else lfgApply(a);
        if (!code && state==LocalRealmState::SinglePlayer && player.guid==self.guid) {
            if (!party) {
                if (!lfg.queue().queued(player.guid))return reject("Dungeon Finder is already active");
                if (!completeSoloQueue(r,nowMs,result)) {
                    lfg.leave(player.guid);releaseFinderBots();lfgPump();return false;
                }
            } else {
                for (const auto guid:members) if (const auto* bot=botDirector.state(guid)) {
                    const auto role=bot->role==LocalBotRole::Tank?kLocalLfgRoleTank:
                        bot->role==LocalBotRole::Healer?kLocalLfgRoleHealer:kLocalLfgRoleDamage;
                    lfg.chooseRoles(gguid,guid,role);
                }
            }
        }
        lfgPump();
        if (code==kLocalLfgJoinRandomCooldown) return reject("Random Dungeon cooldown is still active");
        if (code==kLocalLfgJoinDeserter) return reject("Dungeon Deserter is still active");
        if (code==kLocalLfgJoinNotMeetReqs || code==kLocalLfgJoinPartyNotMeetReqs)
            return reject("No eligible dungeon. Check level, gear and instance locks");
        result = code ? "You can't join the Dungeon Finder" : "Joined the Dungeon Finder";
        return code == kLocalLfgJoinOk;
    }
    case LocalAction::LfgLeave:
        if (cmd.target || cmd.id) return reject("Malformed Dungeon Finder leave");
        // LeaveLfg in LFG_STATE_RAIDBROWSER leaves the raid browser.
        if (inRaidBrowser(player.guid)) { raidBrowserLeave(player); result = "Left the raid browser"; return true; }
        // HandleLfgLeaveOpcode: the leader leaves for the group, anyone leaves alone.
        lfg.leave(player.guid, gguid && party->members.front() == player.guid ? gguid : 0);
        if (player.guid==self.guid && !pendingFinderBots.empty()) releaseFinderBots();
        break;
    case LocalAction::LfrSearchJoin: { // 4.1898 HandleLfrSearchJoinOpcode: LfrSearchAdd, then the cached list
        const uint32_t dungeon = cmd.id & 0x00FFFFFF;
        if (cmd.target || !dungeon || localLfgDungeonType(dungeon) != kLocalLfgTypeRaid) return reject("Malformed raid browser search");
        raidBrowserSearchers[raidBrowserTeam(player)][player.guid] = dungeon;
        raidBrowserSendCached(player, dungeon);
        result = "Raid browser list sent";
        return true;
    }
    case LocalAction::LfrSearchLeave: // HandleLfrSearchLeaveOpcode: LfrSearchRemove
        if (cmd.target) return reject("Malformed raid browser search");
        raidBrowserSearchers[raidBrowserTeam(player)].erase(player.guid);
        result = "Raid browser search ended";
        return true;
    case LocalAction::LfgSetRoles:
        if (cmd.target || cmd.id > 0xF) return reject("Malformed Dungeon Finder roles");
        if (!gguid) return reject("You are not in a role check");
        // SendLfgRoleChosen to the party, then UpdateRoleCheck.
        for (const auto guid : party->members) lfgSend(guid, LocalLfgPacket::RoleChosen, localLfgRoleChosen(player.guid, uint8_t(cmd.id)));
        lfg.chooseRoles(gguid, player.guid, uint8_t(cmd.id));
        break;
    case LocalAction::LfgProposalResult: {
        if (!cmd.target || cmd.target > UINT32_MAX || cmd.id > 1) return reject("Malformed Dungeon Finder answer");
        const auto* offer=lfg.queue().proposal(uint32_t(cmd.target));
        if (!offer || offer->cancelMs < nowMs || !offer->players.count(player.guid) ||
            offer->players.at(player.guid).accept!=LocalLfgAnswer::Pending)
            return reject("This dungeon invitation is no longer active");
        if (cmd.id && state==LocalRealmState::SinglePlayer) {
            const auto* d=localLfgDungeon(offer->dungeon);
            if (!d || !d->hasPosition || !gameplay.instanceMap(d->map))
                return reject("Dungeon entrance unavailable. Check Map.dbc and client data.");
            if (player.dead || player.ghost || player.falling || player.flight.active ||
                player.transportEntry || player.vehicleGuid || gameplay.combatActive(player))
                return reject("You must be alive, on the ground and out of combat to enter");
            for (const auto guid : pendingFinderBots)
                if (!botDirector.state(guid) || !offer->players.count(guid))
                    return reject("Dungeon companion unavailable. Cancel and try again.");
        }
        if (cmd.id && !player.instanceId)
            finderOrigins[player.guid]={offer->id,player.mapId,player.x,player.y,player.z,player.orientation};
        LOG_INFO("[LOCAL_LFG] answer proposal=",cmd.target," accept=",cmd.id," dungeon=",offer->dungeon);
        lfg.answerProposal(uint32_t(cmd.target), player.guid, cmd.id != 0, nowMs);
        if (!cmd.id && player.guid==self.guid && !pendingFinderBots.empty()) releaseFinderBots();
        break;
    }
    case LocalAction::LfgBootVote:
        if (cmd.target || cmd.id > 1 || !gguid) return reject("Malformed kick vote");
        lfg.voteBoot(gguid, player.guid, cmd.id != 0, nowMs);
        break;
    case LocalAction::LfgTeleport: {
        if (cmd.target || cmd.id > 1) return reject("Malformed Dungeon Finder teleport");
        const uint8_t error = lfg.teleport(player.guid, cmd.id != 0, !player.dead && !player.ghost, player.falling,
                                           false, player.vehicleGuid != 0, gameplay.combatActive(player));
        if (error) lfgSend(player.guid, LocalLfgPacket::TeleportDenied, localLfgTeleportDenied(error));
        break;
    }
    case LocalAction::LfgLockInfo:
        if (cmd.target || cmd.id) return reject("Malformed lock request");
        lfgSendPlayerInfo(player);
        result = "Dungeon Finder information sent";
        return true;
    case LocalAction::LfgPartyLockInfo: { // P20 LAN268 HandleLfgPartyLockInfoRequestOpcode: no group, no answer
        if (cmd.target || cmd.id) return reject("Malformed lock request");
        if (!party) { result = "Not in a group"; return true; }
        // The other members' locks (InitializeLockedDungeons for the group, GetLockedDungeons), as lfgSendPlayerInfo reads them.
        std::map<uint64_t, std::map<uint32_t, uint32_t>> lockMap;
        for (const auto guid : party->members) {
            if (guid == player.guid || lockMap.size() >= 39) continue;
            const auto* member = lfgPlayer(guid);
            if (!member) continue;
            auto& locks = lockMap[guid];
            for (const auto& d : kLocalLfgDungeons)
                if (const auto lock = lfgLock(*member, d.id, party->members.front() == guid)) locks[d.id] = lock;
        }
        // Deviation: one LAN record holds 1300 bytes; a member with more locks than its share keeps the first ones.
        if (!lockMap.empty()) {
            const size_t share = (1300 - 1 - lockMap.size() * 12) / 8 / lockMap.size();
            for (auto& [guid, locks] : lockMap) while (locks.size() > share) locks.erase(std::prev(locks.end()));
        }
        lfgSend(player.guid, LocalLfgPacket::PartyInfo, localLfgPartyInfo(lockMap));
        result = "Party lock information sent";
        return true;
    }
    default: return reject("Unsupported Dungeon Finder command");
    }
    lfgPump();
    if (cmd.action==LocalAction::LfgTeleport && cmd.id && !player.instanceId && player.guid==self.guid &&
        !finderHelpers.empty() && lfg.group(gguid) && lfg.group(gguid)->finished) {
        retireFinderParty(gguid);
        lfgPump();
    }
    result = "Dungeon Finder updated";
    return true;
}

// CMSG_GROUP_UNINVITE in an LFG group starts a kick vote (LFGMgr::InitBoot).
bool lfgKickVote(LocalRealmPlayer& player, uint64_t victim, std::string& result) {
    const auto* party = lfgParty(player.guid);
    const uint64_t gguid = party ? lfgGroupGuid(party->id) : 0;
    if (!gguid || !lfg.isLfgGroup(gguid)) return false;
    if (!lfg.initBoot(gguid, player.guid, victim, lfgNowMs())) { result = "You can't vote to kick right now"; return true; }
    lfgSync();
    result = "A vote to kick has begun";
    return true;
}

void lfgApply(const LocalLfgAction& a) {
    switch (a.kind) {
    case LocalLfgActionKind::JoinResult:
        if (a.value || !a.group) lfgSend(a.guid, LocalLfgPacket::JoinResult, localLfgJoinResult(a.value, a.reason, {}));
        if (a.group && a.value) lfgRoleCheckFailures[a.group] = a.reason;
        break;
    case LocalLfgActionKind::FormGroup: {
        const auto* proposal = lfg.queue().succeededProposal(a.proposal);
        if (!proposal) break;
        // The proposal's last update with LFG_PROPOSAL_SUCCESS to everyone in it.
        for (const auto& [guid, pl] : proposal->players)
            lfgSend(guid, LocalLfgPacket::ProposalUpdate, localLfgProposalUpdate(*proposal, guid, lfg.queue().selectedDungeons(guid)));
        lfgLastProposals.erase(a.proposal);
        std::map<uint64_t, uint64_t> previous;
        std::map<uint64_t, size_t> sizes;
        for (const auto guid : a.members) if (const auto* party = lfgParty(guid)) {
            previous[guid] = lfgGroupGuid(party->id);
            sizes[lfgGroupGuid(party->id)] = party->members.size();
        }
        const uint32_t made = partyDirector.formFinderGroup(a.members, lfgPartyId(proposal->group));
        if (!made) {LOG_WARNING("[LOCAL_LFG] could not form party for proposal=",a.proposal);break;}
        if (!pendingFinderBots.empty() && proposal->players.count(self.guid)) {
            finderHelpers=std::move(pendingFinderBots);
            pendingFinderBots.clear();
            botPlayers.reserve(botPlayers.size()+finderSeats.size());
            for (auto& bot:finderSeats) botPlayers.emplace_back(std::move(bot));
            finderSeats.clear();
        }
        syncParty(true);
        for (auto& recipient : peers) sendParty(recipient);
        const uint64_t gguid = lfgGroupGuid(made);
        lfgTracked.insert(gguid);
        lfg.groupFormed(a.proposal, gguid, previous, sizes);
        auto transfers=lfg.drainActions();
        // Bind the player's instance first. Temporary helpers must never
        // enter a different world or receive a cooldown on a failed entry.
        if (!finderHelpers.empty()) {
            std::stable_partition(transfers.begin(),transfers.end(),[&](const auto& row){
                return row.guid==self.guid && row.kind==LocalLfgActionKind::Teleport;
            });
        }
        for (const auto& next : transfers) {
            lfgApply(next);
            if (next.kind==LocalLfgActionKind::Teleport) {
                auto origin=finderOrigins.find(next.guid);
                if (origin!=finderOrigins.end() && origin->second.offer==a.proposal) {
                    if (auto* p=lfgPlayer(next.guid);p && p->instanceId && p->hasInstanceReturn) {
                        const auto& o=origin->second;
                        p->returnMapId=o.map;p->returnInstanceId=0;p->returnX=o.x;p->returnY=o.y;
                        p->returnZ=o.z;p->returnOrientation=o.facing;
                    }
                    finderOrigins.erase(origin);
                }
            }
            if (!finderHelpers.empty() && next.guid==self.guid && next.kind==LocalLfgActionKind::Teleport &&
                (!self.instanceId || !localLfgDungeon(next.dungeon) || self.mapId!=localLfgDungeon(next.dungeon)->map)) {
                retireFinderParty(gguid);
                break;
            }
        }
        refreshPlayers();
        break;
    }
    case LocalLfgActionKind::Teleport: {
        auto* p = lfgPlayer(a.guid);
        const auto* d = localLfgDungeon(a.dungeon);
        if (!p || !d) break;
        const uint8_t error = LocalLfgDirector::teleportError(!p->dead && !p->ghost, p->falling, false, p->vehicleGuid != 0, gameplay.combatActive(*p));
        std::string why;
        if (error || !gameplay.teleportToFinderDungeon(*p, d->map, d->x, d->y, d->z, d->o, activePlayers(), why, uint8_t(d->difficulty))) {
            LOG_WARNING("[LOCAL_LFG] entry denied map=",d->map," code=",unsigned(error)," ",why);
            lfgSend(a.guid, LocalLfgPacket::TeleportDenied, localLfgTeleportDenied(error ? error : kLocalLfgTeleportInvalidLocation));
        } else if (!localBotGuid(a.guid)) {
            LOG_INFO("[LOCAL_LFG] entered dungeon=",d->id," map=",p->mapId," instance=",p->instanceId,
                     " returnMap=",p->returnMapId," x=",p->returnX," y=",p->returnY," z=",p->returnZ);
        }
        dirty = true;
        break;
    }
    case LocalLfgActionKind::TeleportOut: {
        auto* p = lfgPlayer(a.guid);
        const auto* d = localLfgDungeon(a.dungeon);
        std::string why;
        if (p && d && p->mapId == d->map && gameplay.teleportToEntryPoint(*p, why)) {
            dungeonReturns.erase(a.guid);
            dirty = true;
        }
        break;
    }
    case LocalLfgActionKind::AddAura: {
        auto* p = lfgPlayer(a.guid);
        if (!p) break;
        const uint32_t duration = a.durationMs ? a.durationMs : a.spell == kLocalLfgSpellDungeonDeserter ? 1800000u :
                                  a.spell == kLocalLfgSpellLuckOfTheDraw ? kLocalIndefiniteStatAuraMs : 900000u;
        gameplay.addFinderAura(*p, a.spell, duration);
        dirty = true;
        break;
    }
    case LocalLfgActionKind::RemoveAura:
        if (auto* p = lfgPlayer(a.guid)) { gameplay.removeFinderAura(*p, a.spell); dirty = true; }
        break;
    case LocalLfgActionKind::RewardQuest: {
        auto* p = lfgPlayer(a.guid);
        const auto* q = localLfgQuest(a.quest);
        if (!p || !q) break;
        const auto shown = lfgShownReward(*q, p->level);
        const auto* reward = localLfgRandomReward(a.dungeon, p->level);
        const bool done = reward && reward->otherQuest == a.quest;
        std::string why;
        if (!gameplay.rewardFinderQuest(*p, a.quest, why)) break;
        const auto* group = lfg.group(a.group);
        lfgSend(a.guid, LocalLfgPacket::PlayerReward, localLfgPlayerReward(localLfgEntry(a.dungeon),
            group ? group->dungeon : 0, done, shown));
        dirty = true;
        break;
    }
    case LocalLfgActionKind::Kick: {
        if (!partyDirector.removeMember(a.guid)) break;
        syncParty(true);
        for (auto& recipient : peers) sendParty(recipient);
        lfgMemberLeft(a.group, a.guid, true);
        break;
    }
    case LocalLfgActionKind::OfferContinue:
        lfgSend(a.guid, LocalLfgPacket::OfferContinue, localLfgOfferContinue(localLfgEntry(a.dungeon)));
        break;
    }
}
void lfgMemberLeft(uint64_t gguid, uint64_t guid, bool kicked) {
    const auto* p = lfgPlayer(guid);
    const auto* group = lfg.group(gguid);
    const auto* d = group ? localLfgDungeon(group->dungeon) : nullptr;
    lfg.memberLeft(gguid, guid, kicked, p && LocalGameplay::hasAura(*p, kLocalLfgSpellDungeonCooldown), p && d && p->mapId == d->map);
    lfgSend(guid, LocalLfgPacket::UpdateParty, localLfgUpdateParty(kLocalLfgUpdateLeaderUnk1, LocalLfgState::None, {}, ""));
    for (const auto& next : lfg.drainActions()) lfgApply(next);
}
void lfgPump() {
    for (const auto& a : lfg.drainActions()) lfgApply(a);
    lfgSync();
}

// The packets a state change stands for, per player and per group.
void lfgSync() {
    const auto& q = lfg.queue();
    const auto updateFor = [&](uint64_t guid, uint8_t type, LocalLfgState state, const LocalLfgDungeons& dungeons) {
        if (lfgParty(guid)) lfgSend(guid, LocalLfgPacket::UpdateParty, localLfgUpdateParty(type, state, dungeons, lfg.comment(guid)));
        else lfgSend(guid, LocalLfgPacket::UpdatePlayer, localLfgUpdatePlayer(type, state, dungeons, lfg.comment(guid)));
    };
    for (const auto guid : lfgTracked) {
        if ((guid & 0xFF00000000000000ull) == kLfgGroupBase) continue;
        const auto state = q.state(guid);
        const auto last = lfgLastState.count(guid) ? lfgLastState[guid] : LocalLfgState::None;
        if (state == last) continue;
        lfgLastState[guid] = state;
        const auto& selected = q.selectedDungeons(guid);
        switch (state) {
        case LocalLfgState::RoleCheck: updateFor(guid, kLocalLfgUpdateJoinQueue, state, selected); break;
        case LocalLfgState::Queued:
            updateFor(guid, lfgParty(guid) ? kLocalLfgUpdateAddedToQueue : kLocalLfgUpdateJoinQueue, state, selected); break;
        case LocalLfgState::Proposal: updateFor(guid, kLocalLfgUpdateProposalBegin, state, selected); break;
        case LocalLfgState::Dungeon:
            if (last == LocalLfgState::Proposal) {
                // The outbox retains one record per type. Publish the final
                // party status instead of overwriting success with a leave.
                if (const auto* group=lfg.group(lfg.groupOf(guid)))
                    updateFor(guid, kLocalLfgUpdateStatus, state, {group->dungeon & 0x00FFFFFFu});
            }
            break;
        case LocalLfgState::None:
            if (last == LocalLfgState::RoleCheck) updateFor(guid, kLocalLfgUpdateRoleCheckFailed, state, {});
            else if (last != LocalLfgState::None) updateFor(guid, kLocalLfgUpdateRemovedFromQueue, state, {});
            break;
        default: break;
        }
    }
    // SMSG_LFG_ROLE_CHECK_UPDATE to the members at every change, and once more when it ends.
    const auto levelOf = [&](uint64_t guid) -> uint8_t { const auto* p = lfgPlayer(guid); return p ? uint8_t(p->level) : 0; };
    for (const auto& [group, check] : q.roleChecks()) {
        auto last = lfgLastRoleChecks.find(group);
        if (last != lfgLastRoleChecks.end() && last->second.roles == check.roles && last->second.state == check.state) continue;
        lfgLastRoleChecks[group] = check;
        for (const auto& member : check.roles) lfgSend(member.first, LocalLfgPacket::RoleCheckUpdate, localLfgRoleCheckUpdate(check, levelOf));
    }
    for (auto it = lfgLastRoleChecks.begin(); it != lfgLastRoleChecks.end();) {
        if (q.roleCheck(it->first)) { ++it; continue; }
        auto ended = it->second;
        const auto failure = lfgRoleCheckFailures.find(it->first);
        ended.state = q.state(it->first) == LocalLfgState::Queued ? LocalLfgRoleCheckState::Finished :
            failure != lfgRoleCheckFailures.end() ? LocalLfgRoleCheckState(failure->second) : LocalLfgRoleCheckState::Aborted;
        for (const auto& member : ended.roles) lfgSend(member.first, LocalLfgPacket::RoleCheckUpdate, localLfgRoleCheckUpdate(ended, levelOf));
        if (failure != lfgRoleCheckFailures.end()) lfgRoleCheckFailures.erase(failure);
        it = lfgLastRoleChecks.erase(it);
    }
    // SMSG_LFG_PROPOSAL_UPDATE at every answer; a failed one goes out once more with LFG_PROPOSAL_FAILED.
    for (const auto& [id, proposal] : q.proposals()) {
        auto last = lfgLastProposals.find(id);
        bool same = last != lfgLastProposals.end();
        if (same) for (const auto& [guid, pl] : proposal.players) same = same && last->second.players.count(guid) && last->second.players.at(guid).accept == pl.accept;
        if (same) continue;
        if (last==lfgLastProposals.end()) LOG_INFO("[LOCAL_LFG] proposal=",id," dungeon=",proposal.dungeon,
                                                   " members=",proposal.players.size());
        lfgLastProposals[id] = proposal;
        for (const auto& [guid, pl] : proposal.players) lfgSend(guid, LocalLfgPacket::ProposalUpdate, localLfgProposalUpdate(proposal, guid, q.selectedDungeons(guid)));
    }
    for (auto it = lfgLastProposals.begin(); it != lfgLastProposals.end();) {
        if (q.proposal(it->first)) { ++it; continue; }
        auto ended = it->second;
        std::erase_if(finderOrigins,[&](const auto& kv){return kv.second.offer==ended.id;});
        ended.state = LocalLfgProposalState::Failed;
        for (auto& [guid, pl] : ended.players) if (pl.accept == LocalLfgAnswer::Pending) pl.accept = LocalLfgAnswer::Deny;
        for (const auto& [guid, pl] : ended.players) lfgSend(guid, LocalLfgPacket::ProposalUpdate, localLfgProposalUpdate(ended, guid, q.selectedDungeons(guid)));
        it = lfgLastProposals.erase(it);
    }
    // SMSG_LFG_BOOT_PROPOSAL_UPDATE to everyone but the victim.
    const uint64_t nowMs = lfgNowMs();
    for (const auto& [group, boot] : q.boots()) {
        auto last = lfgLastBoots.find(group);
        if (last != lfgLastBoots.end() && last->second.votes == boot.votes) continue;
        lfgLastBoots[group] = boot;
        for (const auto& v : boot.votes) if (v.first != boot.victim)
            lfgSend(v.first, LocalLfgPacket::BootProposalUpdate, localLfgBootProposalUpdate(boot, v.first, nowMs, ""));
    }
    for (auto it = lfgLastBoots.begin(); it != lfgLastBoots.end();) {
        if (q.boot(it->first)) { ++it; continue; }
        auto ended = it->second; ended.inProgress = false;
        for (const auto& v : ended.votes) if (v.first != ended.victim)
            lfgSend(v.first, LocalLfgPacket::BootProposalUpdate, localLfgBootProposalUpdate(ended, v.first, nowMs, ""));
        it = lfgLastBoots.erase(it);
    }
}

// LFGQueue::UpdateQueueTimers' status every LFG_QUEUEUPDATE_INTERVAL.
void lfgQueueStatus() {
    const uint64_t nowMs = lfgNowMs();
    for (const auto& [guid, entry] : lfg.queue().queueEntries()) {
        if (lfg.queue().state(guid) != LocalLfgState::Queued || entry.dungeons.empty()) continue;
        LocalLfgQueueStatus s;
        s.dungeon = *entry.dungeons.begin();
        uint8_t role = 0, tanks = 0, healers = 0, dps = 0;
        for (const auto& r : entry.roles) {
            role |= r.second;
            const uint8_t mine = r.second & ~kLocalLfgRoleLeader;
            if (mine == kLocalLfgRoleTank) ++tanks; else if (mine == kLocalLfgRoleHealer) ++healers; else if (mine == kLocalLfgRoleDamage) ++dps;
        }
        role &= ~kLocalLfgRoleLeader;
        s.waitTank = lfg.queue().waitTime(kLocalLfgRoleTank, s.dungeon).time;
        s.waitHealer = lfg.queue().waitTime(kLocalLfgRoleHealer, s.dungeon).time;
        s.waitDps = lfg.queue().waitTime(kLocalLfgRoleDamage, s.dungeon).time;
        s.waitAvg = lfg.queue().waitTime(0, s.dungeon).time;
        s.wait = role == kLocalLfgRoleTank ? s.waitTank : role == kLocalLfgRoleHealer ? s.waitHealer :
                 role == kLocalLfgRoleDamage ? s.waitDps : s.waitAvg;
        s.tanks = uint8_t(tanks >= kLocalLfgTanksNeeded ? 0 : kLocalLfgTanksNeeded - tanks);
        s.healers = uint8_t(healers >= kLocalLfgHealersNeeded ? 0 : kLocalLfgHealersNeeded - healers);
        s.dps = uint8_t(dps >= kLocalLfgDpsNeeded ? 0 : kLocalLfgDpsNeeded - dps);
        s.queuedSeconds = uint32_t((nowMs - std::min(nowMs, entry.joinMs)) / 1000);
        for (const auto& r : entry.roles) lfgSend(r.first, LocalLfgPacket::QueueStatus, localLfgQueueStatus(s));
    }
}

// A return belongs to a character and a particular copy of the map.
// The host uses realm time. Guests only display the host's remaining time.
struct DungeonReturn {
    uint32_t map = 0, instance = 0;
    uint64_t deadline = 0;
    unsigned announced = 0;
};
struct FinderOrigin {
    uint32_t offer, map;
    float x, y, z, facing;
};
std::map<uint64_t,DungeonReturn> dungeonReturns;
std::map<uint64_t,FinderOrigin> finderOrigins;
static constexpr uint8_t kReturnNotice = 0xf0;
uint32_t guestReturnSerial = 0;
uint64_t lastScriptCheck = 0;

unsigned returnSeconds(const LocalRealmPlayer& p) const {
    auto it=dungeonReturns.find(p.guid);
    if (it==dungeonReturns.end() || !p.instanceId || it->second.map!=p.mapId ||
        it->second.instance!=p.instanceId) return 0;
    const uint64_t n=lfgNowMs();
    return it->second.deadline>n ? unsigned((it->second.deadline-n+999)/1000) : 0;
}

void retireFinderParty(uint64_t group) {
    if (finderHelpers.empty() || state!=LocalRealmState::SinglePlayer) return;
    for (const auto guid:finderHelpers) {
        if (lfgParty(guid)) partyDirector.removeMember(guid);
        lfg.leave(guid);
        lfgTracked.erase(guid);
        lfgLastState.erase(guid);
        lfgLastMap.erase(guid);
        dungeonReturns.erase(guid);
        botDirector.dismiss(guid,botPlayers);
    }
    finderHelpers.clear();
    if (group && lfg.groupOf(self.guid)==group) lfg.leave(self.guid);
    if (group) lfg.disband(group);
    lfgTracked.erase(group);
    gameplay.removeFinderAura(self,kLocalLfgSpellLuckOfTheDraw);
    syncParty(true);
    refreshPlayers();
    dirty=true;
}

void updateDungeonReturns() {
    if (dungeonReturns.empty()) return;
    uint64_t finishedParty=0;
    const auto ms=lfgNowMs();
    for (auto it=dungeonReturns.begin();it!=dungeonReturns.end();) {
        const auto guid=it->first;
        auto& timer=it->second;
        auto* p=lfgPlayer(guid);
        if (!p && ((guid==self.guid && worldLoading) ||
            std::any_of(peers.begin(),peers.end(),[&](const auto& peer){return peer.guid==guid && peer.loading;}))) {
            ++it; continue;
        }
        if (!p || !p->hasInstanceReturn || p->mapId!=timer.map || p->instanceId!=timer.instance) {
            it=dungeonReturns.erase(it);
            continue;
        }
        if (ms<timer.deadline) {
            const unsigned seconds=returnSeconds(*p);
            if (timer.announced!=seconds && guid!=self.guid && !localBotGuid(guid)) {
                timer.announced=seconds;
                LocalLfgPacketWriter body;
                body.u32(timer.map);body.u32(timer.instance);body.u8(uint8_t(seconds));
                if (!++lfgSerial) ++lfgSerial;
                for (auto& peer:peers) if (peer.guid==guid)
                    sendLfgRecord(peer,{lfgSerial,kReturnNotice,body.bytes,now});
            }
            ++it;continue;
        }
        std::string error;
        if (gameplay.teleportToEntryPoint(*p,error)) {
            if (guid==self.guid) finishedParty=lfg.groupOf(guid);
            if (!localBotGuid(guid)) LOG_INFO("[LOCAL_LFG] returned from instance=",timer.instance,
                " map=",p->mapId," x=",p->x," y=",p->y," z=",p->z);
            gameplay.removeFinderAura(*p,kLocalLfgSpellLuckOfTheDraw);
            dirty=true;
        } else LOG_WARNING("[LOCAL_LFG] return failed: ",error);
        it=dungeonReturns.erase(it);
    }
    if (finishedParty && !finderHelpers.empty()) retireFinderParty(finishedParty);
}

void finishLocalDungeon(uint32_t dungeon,uint32_t map,uint32_t instance) {
    const auto* d=localLfgDungeon(dungeon);
    if (!instance || !d || d->map!=map) return;
    std::set<uint64_t> present;
    uint64_t gguid=0;
    for (const auto* p:activePlayers()) if (p && p->mapId==map && p->instanceId==instance) {
        present.insert(p->guid);
        if (!gguid && lfg.isLfgGroup(lfg.groupOf(p->guid))) gguid=lfg.groupOf(p->guid);
    }
    if (present.empty()) return;
    if (const auto* group=lfg.group(gguid)) {
        if (group->finished || (group->dungeon&0x00ffffffu)!=dungeon) return;
        lfg.finishDungeon(gguid,dungeon,present,
            [&](uint64_t guid){const auto* p=lfgPlayer(guid);return p?p->level:0u;},
            [&](uint64_t guid,uint32_t quest){const auto* p=lfgPlayer(guid);return p && gameplay.finderQuestDoneToday(*p,quest);});
    }
    const auto deadline=lfgNowMs()+30000;
    for (auto guid:present) {
        const auto* p=lfgPlayer(guid);
        if (!p || !p->hasInstanceReturn || (gguid && lfg.groupOf(guid)!=gguid)) continue;
        auto& timer=dungeonReturns[guid];
        if (timer.instance==instance && timer.map==map) continue;
        timer={map,instance,deadline,0};
        if (!localBotGuid(guid)) LOG_INFO("[LOCAL_LFG] final encounter dungeon=",dungeon,
                                         " instance=",instance," return in 30 seconds");
    }
}

// Some finales are credited by an achievement spell rather than a kill.
// Check the corresponding script state when the spell is not cast locally.
// Seasonal bosses share a map with ordinary dungeons, so key by queue ID.
void checkScriptedFinales(uint64_t nowMs) {
    if (nowMs<lastScriptCheck || lfgTracked.empty()) return;
    lastScriptCheck=nowMs+100;
    for (const auto guid:lfgTracked) {
        if ((guid&0xFF00000000000000ull)!=kLfgGroupBase) continue;
        const auto* group=lfg.group(guid);
        if (!group || group->finished) continue;
        const auto* d=localLfgDungeon(group->dungeon);
        if (!d) continue;
        uint32_t entry=0;
        switch (d->id) {
        case kLocalLfgHeadlessHorseman:entry=23682;break;
        case kLocalLfgFrostLordAhune:entry=25740;break;
        case kLocalLfgCorenDirebrew:entry=23872;break;
        case kLocalLfgCrownChemicalCo:entry=36296;break;
        case 214:case 215:entry=26632;break; // Tharon'ja
        case 245:case 249:entry=35451;break; // The Black Knight
        case 255:case 256:break; // Escape from the Lich King
        default:continue;
        }
        uint32_t instance=0;
        for (const auto member:group->players) {
            const auto* p=lfgPlayer(member);
            if (p && p->instanceId && p->mapId==d->map) {instance=p->instanceId;break;}
        }
        if (!instance) continue;
        if (!entry) {
            if (gameplay.instanceBossState(instance,2)==kLocalBossDone) finishLocalDungeon(d->id,d->map,instance);
            continue;
        }
        for (const auto& npc:gameplay.npcs()) {
            if (npc.instanceId!=instance || npc.mapId!=d->map || npc.entry!=entry || !npc.dead) continue;
            finishLocalDungeon(d->id,d->map,instance);
            break;
        }
    }
}

// Each frame on the host: LFGMgr::Update, the group hooks and FinishDungeon.
void maintainLfg() {
    if (!authoritative()) return;
    const uint64_t nowMs = lfgNowMs();
    lfg.update(nowMs);
    answerFinderBots(nowMs);
    lfgPump();
    if (!finderHelpers.empty() && !lfgParty(self.guid)) {
        const auto group=lfg.groupOf(self.guid);
        if (group) lfgMemberLeft(group,self.guid,false);
        retireFinderParty(group);
    }
    if (!pendingFinderBots.empty()) {
        const auto step=lfg.queue().state(self.guid);
        if (lfgParty(self.guid) || (step!=LocalLfgState::Queued && step!=LocalLfgState::Proposal)) {
            if (lfgParty(self.guid)) lfg.leave(self.guid);
            releaseFinderBots();lfgPump();
        }
    }
    // LFGGroupScript::OnRemoveMember: someone left the party of an LFG group.
    std::vector<std::pair<uint64_t, uint64_t>> left;
    for (const auto guid : lfgTracked) {
        if ((guid & 0xFF00000000000000ull) != kLfgGroupBase) continue;
        const auto* group = lfg.group(guid);
        if (!group) continue;
        const auto* party = partyDirector.partyById(lfgPartyId(guid));
        for (const auto member : group->players)
            if (!party || std::find(party->members.begin(), party->members.end(), member) == party->members.end()) left.push_back({guid, member});
    }
    for (const auto& [group, member] : left) lfgMemberLeft(group, member, false);
    // LFGMgr::GetDungeon(group) for each character in an LFG group (npc_coren_direbrew::CanBeSeen).
    {
        std::vector<std::pair<uint64_t, uint32_t>> dungeons;
        for (const auto* p : activePlayers()) {
            if (!p) continue;
            const uint64_t gguid = lfg.groupOf(p->guid);
            if (!gguid || !lfg.isLfgGroup(gguid)) continue;
            if (const auto* group = lfg.group(gguid)) dungeons.emplace_back(p->guid, group->dungeon);
        }
        gameplay.setLfgDungeons(std::move(dungeons));
    }
    // LFGPlayerScript::OnPlayerMapChanged: Luck of the Draw inside the dungeon.
    for (const auto guid : lfgTracked) {
        if ((guid & 0xFF00000000000000ull) == kLfgGroupBase || !lfg.groupOf(guid)) continue;
        const auto* p = lfgPlayer(guid);
        if (!p) continue;
        auto& last = lfgLastMap[guid];
        if (last == p->mapId + 1) continue;
        last = p->mapId + 1;
        lfg.mapChanged(guid, p->mapId);
    }
    // Map::UpdateEncounterState -> LFGMgr::FinishDungeon for an LFG group inside.
    for (const auto& credit : gameplay.takeEncounterCredits()) {
        const uint32_t dungeon = localLfgFinalEncounterDungeon(credit.encounter);
        if (dungeon) finishLocalDungeon(dungeon,credit.mapId,credit.instanceId);
    }
    checkScriptedFinales(nowMs);
    updateDungeonReturns();
    lfgPump();
    if (now >= lfgQueueStatusAt) { lfgQueueStatusAt = now + double(kLocalLfgQueueUpdateMs) / 1000.0; lfgQueueStatus(); }
    updateRaidBrowser(); // 4.1898
    resendLfgRecords();
}
// The records for the realm's own client (host) or the ones a guest received.
std::vector<LocalLfgPacketRecordView> lfgRecordsForSelf(uint32_t after=0) const {
    std::vector<LocalLfgPacketRecordView> out;
    const std::vector<LfgPacketRecord>* box = nullptr;
    if (authoritative()) { auto it = lfgOutbox.find(self.guid); if (it != lfgOutbox.end()) box = &it->second; }
    else box = &lfgReceived;
    if (!box || box->empty()) return out;
    if (after && std::all_of(box->begin(),box->end(),[&](const auto& r){return r.serial<after;})) after=0;
    for (const auto& r : *box) if (r.serial>after) out.push_back({r.serial, r.kind, r.bytes});
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.serial < b.serial; });
    return out;
}
