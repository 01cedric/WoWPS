#pragma once
#include "game/local_battleground.hpp"

namespace wowee::game {
struct LocalBgQueueView {
    uint64_t ticket = 0, match = 0;
    uint32_t profile = 0, map = 0, remainingMs = 0;
    uint8_t bracket = 0, arenaSize = 0, phase = 1, team = 0, winner = 2;
    bool rated = false;
    uint32_t instanceId=0; // actual reserved world, never the match token
};
struct LocalBgOwnerView {
    uint64_t owner = 0, revision = 0;
    std::vector<LocalBgQueueView> slots;
    std::vector<LocalBgParticipant> players;
};
// Separate bounded message, NOT appended to the nearly full owner Progress
// writer. Session/address/owner/revision admission belongs to LocalRealm.
inline constexpr size_t kLocalBgQueueViewBytes = 38;
inline constexpr size_t kLocalBgParticipantViewBytes = 10;
inline constexpr size_t kLocalBgOwnerViewMaxBytes = 18 + 3 * kLocalBgQueueViewBytes + 80 * kLocalBgParticipantViewBytes;
static_assert(20 + kLocalBgOwnerViewMaxBytes <= 1400);

inline LocalBgOwnerView localBgOwnerView(const LocalBattlegroundDirector& director, uint64_t owner, uint64_t now) {
    LocalBgOwnerView out; out.owner = owner; out.revision = director.revision();
    const auto* match = director.match(owner);
    for (const auto& q : director.queues()) if (std::find(q.members.begin(), q.members.end(), owner) != q.members.end()) {
        LocalBgQueueView v; v.ticket = q.ticket; v.profile = q.key.profile; v.bracket = q.key.bracket;
        v.arenaSize = q.key.arenaSize; v.rated = q.key.rated; v.team = q.faction;
        for (const auto& d : director.profiles()) if (d.id == v.profile) v.map = d.map;
        out.slots.push_back(v);
    }
    if (match) {
        for (const auto& q : match->groups) if (std::find(q.members.begin(), q.members.end(), owner) != q.members.end()) {
            LocalBgQueueView v; v.ticket = q.ticket; v.match = match->id;
            v.profile = q.key.profile; v.bracket = q.key.bracket; v.arenaSize = q.key.arenaSize;
            v.rated = q.key.rated; v.phase = uint8_t(match->phase); v.winner = match->winner;
            if(const auto* d=director.venue(*match))v.map=d->map;
            for (const auto& p : match->players) if (p.guid == owner) v.team = p.team;
            const uint64_t deadline = match->phase == LocalBgPhase::Invited ? match->inviteUntil :
                match->phase == LocalBgPhase::Preparing ? match->startAt :
                match->phase == LocalBgPhase::Finished ? match->removeAt : now;
            v.remainingMs = uint32_t(std::min<uint64_t>(UINT32_MAX, deadline > now ? deadline - now : 0));
            out.slots.push_back(v); out.players = match->players; break;
        }
    }
    std::sort(out.slots.begin(), out.slots.end(), [](const auto& a, const auto& b) { return a.ticket < b.ticket; });
    return out;
}
inline bool validLocalBgOwnerView(const LocalBgOwnerView& view) {
    if (!view.owner || view.slots.size() > 3 || view.players.size() > 80) return false;
    const LocalBgQueueView* match = nullptr;
    uint64_t previous = 0;
    for (const auto& v : view.slots) {
        if (!v.ticket || v.ticket <= previous || !v.profile ||
            (!v.map && !(v.phase==1 && (v.arenaSize || v.profile==kLocalRandomBattlegroundProfile))) || v.bracket >= 16 || v.instanceId>65535 ||
            (v.instanceId && (v.phase<3 || !v.match)) ||
            v.team > 1 || v.winner > 2 || v.phase < 1 || v.phase > 5 ||
            (v.arenaSize ? (v.arenaSize != 2 && v.arenaSize != 3 && v.arenaSize != 5) : v.rated) ||
            (v.phase == 1 ? bool(v.match) || v.remainingMs || v.winner != 2 : !v.match) ||
            (v.phase != 5 && v.winner != 2) || (v.phase == 2 && v.remainingMs > 60000) ||
            ((v.phase == 3 || v.phase == 5) && v.remainingMs > 120000) || (v.phase == 4 && v.remainingMs)) return false;
        previous = v.ticket;
        if (v.match) { if (match) return false; match = &v; }
        for (const auto& other : view.slots) if (&v != &other && v.profile == other.profile) return false;
    }
    if (!match) return view.players.empty();
    bool own = false; std::array<size_t, 2> teams{};
    for (size_t i = 0; i < view.players.size(); ++i) {
        const auto& p = view.players[i];
        if (!p.guid || p.team > 1 || (p.entered && !p.accepted) ||
            (match->phase >= 3 && !p.accepted) || (match->phase >= 4 && !p.entered)) return false;
        for (size_t j = 0; j < i; ++j) if (p.guid == view.players[j].guid) return false;
        if (p.guid == view.owner) { own = true; if (p.team != match->team) return false; }
        ++teams[p.team];
    }
    return own && teams[0] && teams[0] == teams[1] && teams[0] <= 40 &&
        (!match->arenaSize || teams[0] == match->arenaSize);
}
// EndBattleground::BlockMovement applies only to the entered owner's actual
// finished venue/instance. A stale result view must not freeze the return world.
inline bool localBgMovementBlocked(const LocalBgOwnerView& view,uint64_t owner,uint32_t map,uint32_t instance) {
    if(!owner||!instance||view.owner!=owner||!validLocalBgOwnerView(view))return false;
    return std::any_of(view.slots.begin(),view.slots.end(),[&](const auto& slot){
        return slot.match&&slot.phase==uint8_t(LocalBgPhase::Finished)&&slot.map==map&&slot.instanceId==instance&&
            std::any_of(view.players.begin(),view.players.end(),[&](const auto& player){
                return player.guid==owner&&player.accepted&&player.entered&&!player.departed;});
    });
}
template<class Writer> bool writeLocalBgOwnerView(Writer& w, const LocalBgOwnerView& view) {
    if (!validLocalBgOwnerView(view)) return false;
    w.u64(view.owner); w.u64(view.revision); w.u8(uint8_t(view.slots.size()));
    for (const auto& v : view.slots) {
        w.u64(v.ticket); w.u64(v.match); w.u32(v.profile); w.u32(v.map); w.u32(v.remainingMs);
        w.u8(v.bracket); w.u8(v.arenaSize); w.u8(v.phase); w.u8(v.team); w.u8(v.winner); w.u8(v.rated ? 1 : 0);
        w.u32(v.instanceId);
    }
    w.u8(uint8_t(view.players.size()));
    for (const auto& p : view.players) { w.u64(p.guid); w.u8(p.team); w.u8(uint8_t((p.accepted ? 1 : 0) | (p.entered ? 2 : 0))); }
    return true;
}
template<class Reader> bool readLocalBgOwnerView(Reader& r, LocalBgOwnerView& view) {
    LocalBgOwnerView parsed; parsed.owner = r.u64(); parsed.revision = r.u64();
    const auto count = r.u8(); if (count > 3) return false;
    for (unsigned i = 0; i < count; ++i) {
        LocalBgQueueView v; v.ticket = r.u64(); v.match = r.u64(); v.profile = r.u32(); v.map = r.u32();
        v.remainingMs = r.u32(); v.bracket = r.u8(); v.arenaSize = r.u8(); v.phase = r.u8(); v.team = r.u8(); v.winner = r.u8();
        const auto rated = r.u8(); if (rated > 1) return false; v.rated = rated != 0;
        v.instanceId=r.u32();
        parsed.slots.push_back(v);
    }
    const auto players = r.u8(); if (players > 80) return false;
    for (unsigned i = 0; i < players; ++i) {
        LocalBgParticipant p; p.guid = r.u64(); p.team = r.u8(); const auto flags = r.u8();
        if (flags > 3) return false;
        p.accepted = flags & 1; p.entered = flags & 2; parsed.players.push_back(p);
    }
    if (!r.done() || !validLocalBgOwnerView(parsed)) return false;
    view = std::move(parsed); return true;
}
} // namespace wowee::game
