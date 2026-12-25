#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <functional>
#include <limits>
#include <random>
#include <string>
#include <vector>

namespace wowee::game {

// Session-only host authority. Transport, teleport, combat and durable rewards
// are separate integrations: advancing this director alone does not play a BG.
enum class LocalBgPhase : uint8_t { Invited = 2, Preparing = 3, Active = 4, Finished = 5 };
struct LocalBgPoint { uint32_t map = 0; float x = 0, y = 0, z = 0, facing = 0; };
struct LocalBgBracket { uint8_t minLevel = 0, maxLevel = 0; };
struct LocalBgBattlemaster { uint32_t entry = 0, profile = 0; };
struct LocalBgPoolVenue { uint32_t profile = 0, weight = 0; };
struct LocalBgArenaAuthority { uint64_t team = 0; uint32_t matchmakingRating = 0; };
/// 4.968 BattlemasterList / battleground_template 32: the Random Battleground queue.
inline constexpr uint32_t kLocalRandomBattlegroundProfile = 32;
struct LocalBgProfile {
    uint32_t id = 0, map = 0;
    bool arena = false;
    uint8_t minTeam = 0, maxTeam = 0;
    uint32_t preparationMs = 0;
    std::array<LocalBgPoint, 2> start{};
    std::vector<LocalBgBracket> brackets;
    std::vector<LocalBgPoolVenue> pool; // No map/start fiction for a pooled queue.
};
struct LocalBgActor {
    uint64_t guid = 0, party = 0, leader = 0, arenaTeam = 0;
    uint32_t matchmakingRating = 0;
    std::array<LocalBgArenaAuthority, 3> arenaAuthority{}; // Indexed by 2v2, 3v3, 5v5.
    uint8_t level = 0, faction = 0;
    bool online = false, human = false, alive = false;
    bool deserter = false, lfg = false, worldEntryBlocked = false;
    bool inCombat = false, frozen = false, controlled = false;
};
inline LocalBgArenaAuthority localBgArenaAuthority(const LocalBgActor& actor, uint8_t size) {
    const size_t index = size == 2 ? 0 : size == 3 ? 1 : size == 5 ? 2 : 3;
    if (index == 3) return {};
    const auto& authority = actor.arenaAuthority[index];
    if (authority.team) return authority;
    // Compatibility for isolated director fixtures. Realm actors exclusively
    // populate the bracket-indexed array from their persisted team store.
    return {actor.arenaTeam, actor.matchmakingRating};
}
struct LocalBgQueueKey {
    uint32_t profile = 0;
    uint8_t bracket = 0, arenaSize = 0;
    bool rated = false;
    bool operator==(const LocalBgQueueKey&) const = default;
};
struct LocalBgQueueGroup {
    uint64_t ticket = 0, leader = 0, party = 0, queuedAt = 0, arenaTeam = 0;
    uint32_t matchmakingRating = 0;
    LocalBgQueueKey key;
    uint8_t faction = 0;
    std::vector<uint64_t> members;
    // Host-only queue-time values aligned with the sorted participant roster.
    std::vector<uint32_t> memberMatchmakingRatings;
};
struct LocalBgParticipant {
    uint64_t guid = 0;
    uint8_t team = 0;
    bool accepted = false;
    bool entered = false;
    bool departed = false; // Host runtime participation; keep historical result roster, not an owner-wire claim.
};
struct LocalBgMatch {
    uint64_t id = 0, inviteUntil = 0, startAt = 0, removeAt = 0, activeAt = 0;
    LocalBgQueueKey key;
    LocalBgPhase phase = LocalBgPhase::Invited;
    uint8_t winner = 2; // 2 = no winner/draw; never supplied by a guest.
    std::vector<LocalBgQueueGroup> groups;
    std::vector<LocalBgParticipant> players;
    uint32_t venueProfile=0; // Host-selected concrete venue, independent of queue identity.
};

class LocalBattlegroundDirector {
public:
    static constexpr size_t MaxActors = 100, MaxGroups = 300, MaxMatches = 50;
    static constexpr uint64_t InviteMs = 60000, RemoveMs = 120000;
    static constexpr uint64_t ArenaActiveMs = 45 * 60 * 1000;
    const std::vector<LocalBgProfile>& profiles() const { return profiles_; }
    const std::vector<LocalBgQueueGroup>& queues() const { return queues_; }
    const std::vector<LocalBgMatch>& matches() const { return matches_; }
    uint64_t revision() const { return revision_; }
    uint64_t nextMatchId() const { return nextMatch_; }
    bool restoreNextMatchId(uint64_t next) {
        if(!next||!queues_.empty()||!matches_.empty())return false;
        nextMatch_=next;return true;
    }
    const LocalBgProfile* venue(const LocalBgMatch& m) const {return definition(m.venueProfile ? m.venueProfile : m.key.profile);}
    const LocalBgProfile* queuedProfile(const LocalBgMatch& m) const {return definition(m.key.profile);} // 4.968
    void seedArenaRandom(uint32_t seed) {arenaRandom_.seed(seed);} // Host-only selection; deterministic fixtures.
    const LocalBgMatch* match(uint64_t guid) const {
        for (const auto& m : matches_) for (const auto& p : m.players) if (p.guid == guid && !p.departed) return &m;
        return nullptr;
    }
    // Installation is transactional and allowed only before the first queue.
    // The caller must resolve actual DBC map/bracket/WorldSafeLocs references;
    // no fallback arena/map/coordinates are fabricated by this component.
    bool install(std::vector<LocalBgProfile> rows, std::string& error) {
        if (revision_ || rows.empty() || rows.size() > 32) return fail(error, "Invalid or live battleground catalog");
        std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
        uint32_t previous = 0;
        for (const auto& r : rows) {
            if (!r.id || r.id == previous || (!r.map && r.pool.empty()) || (r.map && !r.pool.empty()) ||
                (!r.pool.empty() && r.pool.size()>8) || r.minTeam > r.maxTeam ||
                r.maxTeam > 40 || (r.arena ? (r.minTeam != 0 || r.maxTeam != 5) : !r.minTeam) || !r.preparationMs ||
                r.preparationMs > 120000 || r.brackets.empty() || r.brackets.size() > 16)
                return fail(error, "Invalid battleground profile");
            previous = r.id;
            uint8_t end = 0;
            for (const auto& b : r.brackets) {
                if (!b.minLevel || b.minLevel <= end || b.minLevel > b.maxLevel || b.maxLevel > 80)
                    return fail(error, "Invalid battleground brackets");
                end = b.maxLevel;
            }
            for (const auto& s : r.start) if (s.map != r.map || !std::isfinite(s.x) ||
                !std::isfinite(s.y) || !std::isfinite(s.z) || !std::isfinite(s.facing) ||
                (!r.pool.empty() && (s.x || s.y || s.z || s.facing)))
                return fail(error, "Invalid battleground start location");
        }
        for(const auto& r:rows)if(!r.pool.empty()) {
            std::vector<uint32_t> seen;
            for(const auto& choice:r.pool) {
                const auto v=std::find_if(rows.begin(),rows.end(),[&](const auto& p){return p.id==choice.profile;});
                // the Random Battleground pool (32) draws battlegrounds, All Arenas (6) arenas.
                if(!choice.weight || choice.weight>10000 || v==rows.end() || v->arena!=r.arena || !v->pool.empty() ||
                   std::find(seen.begin(),seen.end(),choice.profile)!=seen.end())return fail(error,"Invalid Arena pool venue/weight");
                seen.push_back(choice.profile);
                for(const auto& bracket:r.brackets)
                    if(!std::any_of(v->brackets.begin(),v->brackets.end(),[&](const auto& b){return bracket.minLevel>=b.minLevel && bracket.maxLevel<=b.maxLevel;}))
                        return fail(error,"Arena pool bracket not supported by every venue");
            }
        }
        profiles_ = std::move(rows); error.clear(); return true;
    }
    // roster and party membership MUST originate from the authenticated host,
    // not decoded client claims. For a party the complete current party is
    // required; a leader cannot silently queue only eligible members.
    bool join(uint64_t self, uint32_t type, uint8_t arenaSize, bool rated,
              const std::vector<uint64_t>& members, uint64_t now,
              const std::vector<LocalBgActor>& roster, std::string& error) {
        if (!time(now) || !validRoster(roster)) return fail(error, "Invalid authority context");
        const auto* profile = definition(type);
        const auto* leader = actor(roster, self);
        const auto leaderArena = leader ? localBgArenaAuthority(*leader, arenaSize) : LocalBgArenaAuthority{};
        if (!profile || !leader || !eligible(*leader) || members.empty() || members.size() > profile->maxTeam ||
            std::count(members.begin(), members.end(), self) != 1 ||
            (profile->arena ? (arenaSize != 2 && arenaSize != 3 && arenaSize != 5) : (arenaSize || rated)) ||
            (profile->arena && members.size() > arenaSize) ||
            (rated && (members.size() != arenaSize || !leaderArena.team)))
            return fail(error, "Invalid battleground queue request");
        const uint64_t queueParty = members.size() > 1 ? leader->party : 0;
        if (members.size() > 1 && (!queueParty || leader->leader != self))
            return fail(error, "Only the complete party leader may queue");
        size_t partyMembers = 0;
        for (const auto& a : roster) if (queueParty && a.party == queueParty) ++partyMembers;
        if (queueParty ? partyMembers != members.size() : members.size() != 1)
            return fail(error, "Incomplete party queue");
        const int bracket = bracketFor(*profile, leader->level);
        if (bracket < 0 || reservedGroups() >= MaxGroups || nextTicket_ == std::numeric_limits<uint64_t>::max())
            return fail(error, "Queue unavailable");
        LocalBgQueueKey key{type, uint8_t(bracket), arenaSize, rated};
        std::vector<uint64_t> sorted = members;
        std::sort(sorted.begin(), sorted.end());
        if (std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end()) return fail(error, "Duplicate queue member");
        std::vector<uint32_t> memberRatings;
        uint64_t matchmakingTotal = 0;
        for (uint64_t guid : sorted) {
            const auto* a = actor(roster, guid);
            const auto memberArena = a ? localBgArenaAuthority(*a, arenaSize) : LocalBgArenaAuthority{};
            if (!a || !eligible(*a) || (queueParty && (a->party != queueParty || a->leader != self)) ||
                bracketFor(*profile, a->level) != bracket || match(guid) ||
                (!profile->arena && a->faction != leader->faction) ||
                (rated && (memberArena.team != leaderArena.team ||
                           memberArena.matchmakingRating > 5000)))
                return fail(error, "Ineligible party member");
            if (rated) {
                memberRatings.push_back(memberArena.matchmakingRating);
                matchmakingTotal += memberArena.matchmakingRating;
            }
            size_t slots = 0;
            for (const auto& q : queues_) if (contains(q.members, guid)) {
                ++slots;
                if (q.key.profile == type || q.key.rated || rated ||
                    bool(q.key.arenaSize) != bool(arenaSize)) return fail(error, "Conflicting battleground queue");
            }
            if (slots >= 3) return fail(error, "No free battleground queue slot");
        }
        queues_.push_back({nextTicket_++, self, queueParty, now, leaderArena.team,
                          rated ? uint32_t(matchmakingTotal / sorted.size()) : leaderArena.matchmakingRating,
                          key, leader->faction, std::move(sorted), std::move(memberRatings)});
        ++revision_; error.clear(); return true;
    }
    bool leaveQueue(uint64_t self, uint64_t ticket, std::string& error) {
        const auto i = std::find_if(queues_.begin(), queues_.end(), [&](const auto& q) {
            return q.ticket == ticket && contains(q.members, self);
        });
        if (i == queues_.end()) return fail(error, "Stale or foreign battleground queue");
        // A member's leave cancels the whole queued party, not a partial match.
        queues_.erase(i); ++revision_; error.clear(); return true;
    }
    bool answer(uint64_t self, uint64_t expectedMatch, bool accept, uint64_t now,
                const std::vector<LocalBgActor>& roster, std::string& error) {
        if (!time(now) || !validRoster(roster)) return fail(error, "Invalid authority context");
        auto i = std::find_if(matches_.begin(), matches_.end(), [&](const auto& m) { return m.id == expectedMatch; });
        if (i == matches_.end() || i->phase != LocalBgPhase::Invited || now >= i->inviteUntil)
            return fail(error, "Stale battleground invitation");
        auto p = std::find_if(i->players.begin(), i->players.end(), [&](const auto& p) { return p.guid == self; });
        const auto* a = actor(roster, self);
        if (p == i->players.end() || !a || !eligible(*a)) return fail(error, "Foreign or ineligible invitation");
        // BattleFieldPort rejects combat/charm before branching between
        // accept and decline. This actor projection currently represents
        // vehicle control, not every charm state. Freeze only blocks entry.
        if(a->inCombat||a->controlled)return fail(error,"Cannot answer battleground invite while in combat or vehicle-controlled");
        if (!accept) { cancel(i, self, roster); error.clear(); return true; }
        if (a->frozen) return fail(error, "Cannot enter battleground while frozen");
        for (const auto& q : i->groups) if (!groupReady(q, roster, true))
            return fail(error, "Battleground group changed before acceptance");
        const auto* d = venue(*i);
        if (now > std::numeric_limits<uint64_t>::max() - d->preparationMs)
            return fail(error, "Battleground clock exhausted");
        if (!p->accepted) { p->accepted = true; ++revision_; }
        if (std::all_of(i->players.begin(), i->players.end(), [](const auto& p) { return p.accepted; })) {
            i->phase = LocalBgPhase::Preparing; i->startAt = now + d->preparationMs;
            for (const auto& participant : i->players) {
                queues_.erase(std::remove_if(queues_.begin(), queues_.end(), [&](const auto& q) {
                    return contains(q.members, participant.guid);
                }), queues_.end());
            }
            ++revision_;
        }
        error.clear(); return true;
    }
    bool update(uint64_t now, const std::vector<LocalBgActor>& roster, std::string& error) {
        if (!time(now) || !validRoster(roster)) return fail(error, "Invalid authority context");
        const auto old = queues_.size();
        queues_.erase(std::remove_if(queues_.begin(), queues_.end(), [&](const auto& q) {
            return !groupReady(q, roster, true);
        }), queues_.end());
        if (old != queues_.size()) ++revision_;
        for (auto i = matches_.begin(); i != matches_.end();) {
            if ((i->phase == LocalBgPhase::Invited && now >= i->inviteUntil) ||
                ((i->phase == LocalBgPhase::Invited || i->phase == LocalBgPhase::Preparing) &&
                std::any_of(i->groups.begin(), i->groups.end(), [&](const auto& q) { return !groupReady(q, roster, true); }))) {
                i = cancel(i, 0, roster); continue;
            }
            if (i->phase == LocalBgPhase::Preparing && now >= i->startAt) {
                if (std::all_of(i->players.begin(), i->players.end(), [](const auto& p) { return p.entered; })) {
                    i->phase = LocalBgPhase::Active; i->activeAt = now; ++revision_;
                } else if (now - i->startAt >= InviteMs) {
                    i = cancel(i, 0, roster); continue;
                }
            }
            if (i->phase == LocalBgPhase::Active || i->phase == LocalBgPhase::Finished) {
                for (auto& p : i->players) if (!p.departed) {
                    const auto* a = actor(roster, p.guid);
                    if (!a || !a->online) { p.departed = true; ++revision_; }
                }
                if (std::all_of(i->players.begin(), i->players.end(), [](const auto& p) { return p.departed; })) {
                    i = matches_.erase(i); ++revision_; continue;
                }
                if (i->phase == LocalBgPhase::Active && i->key.arenaSize)
                    evaluateArena(i->id, now, roster);
            }
            if (i->phase == LocalBgPhase::Finished && now >= i->removeAt) {
                i = matches_.erase(i); ++revision_; continue;
            }
            ++i;
        }
        makeMatches(now, roster); error.clear(); return true;
    }
    // The realm calls this only after its host-owned transfer has placed this
    bool cancelMatch(uint64_t expectedMatch,const std::vector<LocalBgActor>& roster) {
        if(!validRoster(roster))return false;
        for(auto it=matches_.begin();it!=matches_.end();++it)if(it->id==expectedMatch &&
            (it->phase==LocalBgPhase::Invited || it->phase==LocalBgPhase::Preparing)) {
            cancel(it,0,roster);return true;
        }
        return false;
    }
    // The realm calls this only after its host-owned transfer has placed this
    // actual player in the reserved match instance. No guest can acknowledge
    // a forged position/instance to make an unentered match become active.
    bool acknowledgeEntry(uint64_t self, uint64_t id) {
        for (auto& m : matches_) if (m.id == id && m.phase == LocalBgPhase::Preparing) {
            for (auto& p : m.players) if (p.guid == self && p.accepted) {
                if (!p.entered) { p.entered = true; ++revision_; }
                return true;
            }
        }
        return false;
    }
    // Host combat/objective evaluation only. Never expose this as a LocalAction
    // accepting a winner from a client. Returns false on duplicate evaluation.
    bool finish(uint64_t id, uint8_t winner, uint64_t now) {
        if (winner > 2 || !time(now) || now > std::numeric_limits<uint64_t>::max() - RemoveMs) return false;
        for (auto& m : matches_) if (m.id == id && m.phase == LocalBgPhase::Active) {
            m.phase = LocalBgPhase::Finished; m.winner = winner; m.removeAt = now + RemoveMs;
            ++revision_; return true;
        }
        return false;
    }
    // Source Arena::CheckWinConditions ordering, supplied only by the actual
    // authenticated host roster. No combat-history replay or guest winner.
    bool evaluateArena(uint64_t id, uint64_t now, const std::vector<LocalBgActor>& roster) {
        if (!time(now) || !validRoster(roster)) return false;
        for (const auto& m : matches_) if (m.id == id && m.key.arenaSize && m.phase == LocalBgPhase::Active) {
            std::array<size_t, 2> total{}, alive{};
            for (const auto& p : m.players) if (!p.departed) {
                const auto* a = actor(roster, p.guid);
                if (a && a->online && a->human) { ++total[p.team]; alive[p.team] += a->alive; }
            }
            if (!alive[0] && total[1]) return finish(id, 1, now);
            if (total[0] && !alive[1]) return finish(id, 0, now);
            if (now - m.activeAt >= ArenaActiveMs) return finish(id, 2, now);
            return false;
        }
        return false;
    }
    bool leaveMatch(uint64_t self, uint64_t id, uint64_t now,
                    const std::vector<LocalBgActor>& roster, std::string& error) {
        if (!time(now) || !validRoster(roster)) return fail(error, "Invalid authority context");
        for (auto it = matches_.begin(); it != matches_.end(); ++it) if (it->id == id) {
            auto p = std::find_if(it->players.begin(), it->players.end(), [&](const auto& p) { return p.guid == self && !p.departed; });
            if (p == it->players.end()) return fail(error, "Foreign or departed battleground member");
            if (it->phase == LocalBgPhase::Invited || it->phase == LocalBgPhase::Preparing) {
                cancel(it, self, roster); error.clear(); return true;
            }
            // BattleGroundHandler refuses a voluntary port-out while the
            // participant is in combat; the completion phase is the explicit
            // exception. Do not turn a missing host actor into permission.
            if(it->phase==LocalBgPhase::Active) {
                const auto* participant=actor(roster,self);
                if(!participant||participant->inCombat)
                    return fail(error,"Cannot leave an active battleground while in combat");
            }
            p->departed = true; ++revision_;
            if (it->phase == LocalBgPhase::Active && it->key.arenaSize) evaluateArena(id, now, roster);
            error.clear(); return true;
        }
        return fail(error, "Stale battleground match");
    }
private:
    std::vector<LocalBgProfile> profiles_;
    std::mt19937 arenaRandom_{uint32_t(std::chrono::steady_clock::now().time_since_epoch().count())};
    std::vector<LocalBgQueueGroup> queues_;
    std::vector<LocalBgMatch> matches_;
    uint64_t nextTicket_ = 1, nextMatch_ = 1, revision_ = 0, now_ = 0;
    static bool fail(std::string& error, const char* message) { error = message; return false; }
    bool time(uint64_t now) { if (now < now_) return false; now_ = now; return true; }
    static bool contains(const std::vector<uint64_t>& values, uint64_t id) {
        return std::find(values.begin(), values.end(), id) != values.end();
    }
    static const LocalBgActor* actor(const std::vector<LocalBgActor>& roster, uint64_t guid) {
        for (const auto& a : roster) if (a.guid == guid) return &a;
        return nullptr;
    }
    static bool eligible(const LocalBgActor& a) {
        return a.guid && a.online && a.human && a.level && a.level <= 80 &&
            a.faction <= 1 && !a.deserter && !a.lfg && !a.worldEntryBlocked;
    }
    static bool validRoster(const std::vector<LocalBgActor>& roster) {
        if (roster.size() > MaxActors) return false;
        for (size_t i = 0; i < roster.size(); ++i) {
            if (!roster[i].guid) return false;
            for (size_t j = 0; j < i; ++j) if (roster[i].guid == roster[j].guid) return false;
        }
        return true;
    }
    const LocalBgProfile* definition(uint32_t id) const {
        for (const auto& p : profiles_) if (p.id == id) return &p;
        return nullptr;
    }
    static int bracketFor(const LocalBgProfile& p, uint8_t level) {
        for (size_t i = 0; i < p.brackets.size(); ++i)
            if (level >= p.brackets[i].minLevel && level <= p.brackets[i].maxLevel) return int(i);
        return -1;
    }
    size_t reservedGroups() const {
        size_t n = queues_.size();
        for (const auto& m : matches_) if (m.phase == LocalBgPhase::Invited || m.phase == LocalBgPhase::Preparing)
            n += m.groups.size();
        return n;
    }
    bool groupReady(const LocalBgQueueGroup& q, const std::vector<LocalBgActor>& roster, bool invited) const {
        const auto* d = definition(q.key.profile);
        size_t partyMembers = 0;
        for (const auto& a : roster) if (q.party && a.party == q.party) ++partyMembers;
        if (!d || (q.party && partyMembers != q.members.size())) return false;
        if (q.key.rated && q.memberMatchmakingRatings.size() != q.members.size()) return false;
        for (size_t index = 0; index < q.members.size(); ++index) {
            const auto guid = q.members[index];
            const auto* a = actor(roster, guid);
            const auto arena = a ? localBgArenaAuthority(*a, q.key.arenaSize) : LocalBgArenaAuthority{};
            if (!a || !eligible(*a) || (!invited && match(guid)) ||
                (q.party && (a->party != q.party || a->leader != q.leader)) || bracketFor(*d, a->level) != q.key.bracket ||
                (!d->arena && a->faction != q.faction) ||
                (q.key.rated && (arena.team != q.arenaTeam ||
                    arena.matchmakingRating != q.memberMatchmakingRatings[index]))) return false;
        }
        return true;
    }
    using MatchIterator = std::vector<LocalBgMatch>::iterator;
    MatchIterator cancel(MatchIterator i, uint64_t declined, const std::vector<LocalBgActor>& roster) {
        // Requeue only complete accepted groups on timeout; retain their wait
        // age. A decline preserves other still-valid groups but not its party.
        for (const auto& q : i->groups) {
            bool accepted = declined != 0;
            if (!declined) accepted = std::all_of(q.members.begin(), q.members.end(), [&](auto id) {
                for (const auto& p : i->players) if (p.guid == id) return p.accepted;
                return false;
            });
            if (accepted && !contains(q.members, declined) && groupReady(q, roster, true)) queues_.push_back(q);
        }
        auto next = matches_.erase(i);
        std::stable_sort(queues_.begin(), queues_.end(), [](const auto& a, const auto& b) { return a.ticket < b.ticket; });
        ++revision_; return next;
    }
    // Subset DP preserves whole parties and finds an exact team size instead
    // of a greedy first group preventing an otherwise feasible match.
    std::vector<size_t> select(const std::vector<size_t>& candidates, size_t count) const {
        std::array<std::vector<size_t>, 41> paths;
        std::array<bool, 41> reachable{}; reachable[0] = true;
        for (auto index : candidates) {
            const size_t n = queues_[index].members.size();
            if (n > count) continue;
            for (size_t target = count; target >= n; --target) if (!reachable[target] && reachable[target - n]) {
                paths[target] = paths[target - n]; paths[target].push_back(index); reachable[target] = true;
            }
        }
        return reachable[count] ? paths[count] : std::vector<size_t>{};
    }
    std::array<std::vector<size_t>, 2> selectArena(const std::vector<size_t>& candidates, size_t count) const {
        // Two-dimensional subset DP, not sequential greedy subsets: the first
        // feasible team alone might leave an impossible second partition.
        struct Path { bool reached = false; std::array<std::vector<size_t>, 2> sides; };
        std::array<std::array<Path, 6>, 6> states{};
        states[0][0].reached = true;
        for (auto j : candidates) {
            auto next = states;
            const size_t n = queues_[j].members.size();
            for (size_t a = 0; a <= count; ++a) for (size_t b = 0; b <= count; ++b) {
                if (!states[a][b].reached) continue;
                if (a + n <= count && !next[a + n][b].reached) {
                    next[a + n][b] = states[a][b]; next[a + n][b].sides[0].push_back(j);
                }
                if (b + n <= count && !next[a][b + n].reached) {
                    next[a][b + n] = states[a][b]; next[a][b + n].sides[1].push_back(j);
                }
            }
            states = std::move(next);
        }
        return states[count][count].sides;
    }
    void makeMatches(uint64_t now, const std::vector<LocalBgActor>& roster) {
        if (now > std::numeric_limits<uint64_t>::max() - InviteMs) return;
        for (size_t seed = 0; seed < queues_.size() && matches_.size() < MaxMatches;) {
            if (nextMatch_ == std::numeric_limits<uint64_t>::max()) return;
            const auto key = queues_[seed].key;
            const auto* d = definition(key.profile);
            std::array<std::vector<size_t>, 2> candidates;
            for (size_t j = seed; j < queues_.size(); ++j) if (queues_[j].key == key && groupReady(queues_[j], roster, false))
                candidates[d->arena ? 0 : queues_[j].faction].push_back(j);
            std::array<std::vector<size_t>, 2> picked;
            if (key.rated) {
                for (auto a : candidates[0]) {
                    for (auto b : candidates[0]) if (b > a && queues_[a].arenaTeam != queues_[b].arenaTeam) {
                        const uint64_t diff = queues_[a].matchmakingRating > queues_[b].matchmakingRating ?
                            uint64_t(queues_[a].matchmakingRating) - queues_[b].matchmakingRating :
                            uint64_t(queues_[b].matchmakingRating) - queues_[a].matchmakingRating;
                        const uint64_t wait = now - std::min(queues_[a].queuedAt, queues_[b].queuedAt);
                        const uint64_t window = 150 + std::min<uint64_t>(4850, wait / 60000 * 100);
                        // This bounded matching policy is not a retail MMR
                        // accuracy claim; rating/rewards remain separate.
                        if (diff <= window) { picked[0] = {a}; picked[1] = {b}; break; }
                    }
                    if (!picked[0].empty()) break;
                }
            } else if (d->arena) {
                // Same-faction arenas are legal; whole parties remain together.
                picked = selectArena(candidates[0], key.arenaSize);
            } else {
                for (size_t n = d->maxTeam; n >= d->minTeam; --n) {
                    picked = {select(candidates[0], n), select(candidates[1], n)};
                    if (!picked[0].empty() && !picked[1].empty()) break;
                }
            }
            if (picked[0].empty() || picked[1].empty()) { ++seed; continue; }
            LocalBgMatch m; m.id = nextMatch_++; m.key = key; m.inviteUntil = now + InviteMs;
            if(!d->pool.empty()) {
                uint32_t total=0;for(const auto& choice:d->pool)total+=choice.weight;
                auto draw=std::uniform_int_distribution<uint32_t>(1,total)(arenaRandom_);
                for(const auto& choice:d->pool)if(draw<=choice.weight){m.venueProfile=choice.profile;break;}else draw-=choice.weight;
            } else m.venueProfile=d->id;
            std::vector<size_t> removed;
            for (uint8_t team = 0; team < 2; ++team) for (auto j : picked[team]) {
                m.groups.push_back(queues_[j]); removed.push_back(j);
                for (auto guid : queues_[j].members) m.players.push_back({guid, team, false});
            }
            std::sort(removed.begin(), removed.end(), std::greater<size_t>());
            for (auto j : removed) queues_.erase(queues_.begin() + j);
            matches_.push_back(std::move(m)); ++revision_; seed = 0;
        }
    }
};
} // namespace wowee::game
