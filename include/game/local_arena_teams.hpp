#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace wowee::game {

inline constexpr size_t kLocalArenaTeamMaxMembers = 10;
inline constexpr size_t kLocalArenaTeamMaxTeams = 300;

struct LocalArenaTeamMemberState {
    uint64_t guid = 0;
    uint32_t personalRating = 0, matchmakerRating = 1500, maxMatchmakerRating = 1500;
    uint32_t weekGames = 0, weekWins = 0, seasonGames = 0, seasonWins = 0;
    bool operator==(const LocalArenaTeamMemberState&) const = default;
};

struct LocalArenaTeamState {
    uint32_t id = 0;
    uint8_t type = 0; // 2, 3, or 5; also the rated match size.
    std::string name;
    uint64_t captain = 0;
    uint32_t rating = 0, weekGames = 0, weekWins = 0, seasonGames = 0, seasonWins = 0;
    std::vector<LocalArenaTeamMemberState> members;
    bool operator==(const LocalArenaTeamState&) const = default;
};

inline bool localArenaTeamNameValid(const std::string& name) {
    if (name.size() < 2 || name.size() > 24) return false;
    bool previousSpace = false;
    for (size_t i = 0; i < name.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        const bool alnum = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        const bool separator = c == ' ' || c == '-' || c == '\'';
        if (!alnum && !separator) return false;
        if (c == ' ' && (i == 0 || i + 1 == name.size() || previousSpace)) return false;
        previousSpace = c == ' ';
    }
    return true;
}

inline bool localArenaTeamNameEqual(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    const auto fold = [](unsigned char c) { return c >= 'A' && c <= 'Z' ? uint8_t(c + ('a' - 'A')) : c; };
    for (size_t i = 0; i < a.size(); ++i)
        if (fold(static_cast<unsigned char>(a[i])) != fold(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

inline bool validLocalArenaTeamMember(const LocalArenaTeamMemberState& m) {
    return m.guid && m.guid <= 0x0000ffffffffffffULL && m.personalRating <= 5000 &&
        m.matchmakerRating <= 5000 && m.maxMatchmakerRating <= 5000 &&
        m.matchmakerRating <= m.maxMatchmakerRating && m.weekWins <= m.weekGames && m.seasonWins <= m.seasonGames;
}

inline bool validLocalArenaTeam(const LocalArenaTeamState& t) {
    if (!t.id || (t.type != 2 && t.type != 3 && t.type != 5) || !localArenaTeamNameValid(t.name) ||
        !t.captain || t.rating > 5000 || t.weekWins > t.weekGames || t.seasonWins > t.seasonGames ||
        t.members.empty() || t.members.size() > kLocalArenaTeamMaxMembers) return false;
    bool captain = false;
    for (size_t i = 0; i < t.members.size(); ++i) {
        if (!validLocalArenaTeamMember(t.members[i])) return false;
        captain |= t.members[i].guid == t.captain;
        for (size_t j = 0; j < i; ++j) if (t.members[i].guid == t.members[j].guid) return false;
    }
    return captain;
}

inline constexpr size_t kLocalArenaTeamMemberWireBytes = 8 + 7 * 4;
inline constexpr size_t kLocalArenaTeamRecordMaxBytes = 4 + 1 + 1 + 24 + 8 + 5 * 4 + 1 +
    kLocalArenaTeamMaxMembers * kLocalArenaTeamMemberWireBytes;
inline constexpr size_t kLocalArenaTeamStoreMaxBytes = 4 + 2 +
    kLocalArenaTeamMaxTeams * kLocalArenaTeamRecordMaxBytes;

class LocalArenaTeamStore {
public:
    uint32_t nextId() const { return nextId_; }
    const std::vector<LocalArenaTeamState>& teams() const { return teams_; }
    const LocalArenaTeamState* team(uint32_t id) const {
        const auto it = std::lower_bound(teams_.begin(), teams_.end(), id,
            [](const auto& row, uint32_t value) { return row.id < value; });
        return it != teams_.end() && it->id == id ? &*it : nullptr;
    }
    const LocalArenaTeamState* teamFor(uint64_t guid, uint8_t type) const {
        for (const auto& row : teams_) if (row.type == type && member(row, guid)) return &row;
        return nullptr;
    }
    static const LocalArenaTeamMemberState* member(const LocalArenaTeamState& row, uint64_t guid) {
        const auto it = std::find_if(row.members.begin(), row.members.end(),
            [&](const auto& entry) { return entry.guid == guid; });
        return it == row.members.end() ? nullptr : &*it;
    }
    bool restore(uint32_t next, std::vector<LocalArenaTeamState> rows) {
        if (!next || rows.size() > kLocalArenaTeamMaxTeams) return false;
        std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
        uint32_t previous = 0;
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto& row = rows[i];
            if (row.id <= previous || row.id >= next || !validLocalArenaTeam(row)) return false;
            previous = row.id;
            for (size_t j = 0; j < i; ++j) {
                if (localArenaTeamNameEqual(row.name, rows[j].name)) return false;
                if (row.type == rows[j].type)
                    for (const auto& m : row.members) if (member(rows[j], m.guid)) return false;
            }
        }
        teams_ = std::move(rows); nextId_ = next; return true;
    }
    bool create(uint64_t captain, uint8_t type, const std::string& name,
                uint32_t startingRating, uint32_t startingMmr, uint32_t& created) {
        if (!captain || captain > 0x0000ffffffffffffULL || (type != 2 && type != 3 && type != 5) ||
            !localArenaTeamNameValid(name) || startingRating > 5000 || startingMmr > 5000 ||
            teams_.size() >= kLocalArenaTeamMaxTeams || nextId_ == UINT32_MAX || teamFor(captain, type) ||
            std::any_of(teams_.begin(), teams_.end(), [&](const auto& row) { return localArenaTeamNameEqual(name, row.name); })) return false;
        LocalArenaTeamState row; row.id = nextId_; row.type = type; row.name = name; row.captain = captain;
        row.rating = startingRating; row.members.push_back({captain, 0, startingMmr, startingMmr, 0, 0, 0, 0});
        if (!validLocalArenaTeam(row)) return false;
        teams_.push_back(std::move(row)); ++nextId_; created = teams_.back().id; return true;
    }
    bool add(uint64_t actor, uint32_t teamId, uint64_t target, uint32_t startingPersonalRating,
             uint32_t startingMmr) {
        auto* row = mutableTeam(teamId);
        if (!row || row->captain != actor || !target || target > 0x0000ffffffffffffULL ||
            startingPersonalRating > 5000 || startingMmr > 5000 || row->members.size() >= kLocalArenaTeamMaxMembers ||
            teamFor(target, row->type)) return false;
        row->members.push_back({target, startingPersonalRating, startingMmr, startingMmr, 0, 0, 0, 0});
        return true;
    }
    bool remove(uint64_t actor, uint32_t teamId, uint64_t target) {
        auto* row = mutableTeam(teamId);
        if (!row || !target || (actor != row->captain && actor != target) || row->captain == target) return false;
        const auto it = std::find_if(row->members.begin(), row->members.end(),
            [&](const auto& entry) { return entry.guid == target; });
        if (it == row->members.end()) return false;
        row->members.erase(it); return true;
    }
    bool setCaptain(uint64_t actor, uint32_t teamId, uint64_t target) {
        auto* row = mutableTeam(teamId);
        if (!row || row->captain != actor || !member(*row, target)) return false;
        row->captain = target; return true;
    }
    bool disband(uint64_t actor, uint32_t teamId) {
        auto* row = mutableTeam(teamId);
        if (!row || row->captain != actor) return false;
        teams_.erase(std::lower_bound(teams_.begin(), teams_.end(), teamId,
            [](const auto& entry, uint32_t value) { return entry.id < value; }));
        return true;
    }
    bool valid() const {
        LocalArenaTeamStore copy;
        return copy.restore(nextId_, teams_);
    }
private:
    LocalArenaTeamState* mutableTeam(uint32_t id) {
        const auto it = std::lower_bound(teams_.begin(), teams_.end(), id,
            [](const auto& row, uint32_t value) { return row.id < value; });
        return it != teams_.end() && it->id == id ? &*it : nullptr;
    }
    std::vector<LocalArenaTeamState> teams_;
    uint32_t nextId_ = 1;
};

// Invitations are session-authoritative, while accepted membership lives in
// LocalArenaTeamStore. Only connected actors are supplied by the realm; a
// guessed character GUID cannot be silently added to a rated roster.
struct LocalArenaTeamActor { uint64_t guid = 0; };
struct LocalArenaTeamInvite {
    uint32_t id = 0, teamId = 0;
    uint64_t from = 0, to = 0;
    uint8_t type = 0;
    double expires = 0;
    bool operator==(const LocalArenaTeamInvite&) const = default;
};
struct LocalArenaTeamInviteView {
    uint32_t id = 0, teamId = 0;
    uint64_t from = 0;
    uint8_t type = 0;
    std::string fromName;
    bool operator==(const LocalArenaTeamInviteView&) const = default;
};
struct LocalArenaTeamView {
    uint64_t owner = 0;
    std::vector<LocalArenaTeamState> teams;
    std::vector<LocalArenaTeamInviteView> invitations;
    bool operator==(const LocalArenaTeamView&) const = default;
};
inline constexpr size_t kLocalArenaTeamViewMaxBytes = 4 + 8 + 1 + 3 * (2 + kLocalArenaTeamRecordMaxBytes);
static_assert(kLocalArenaTeamViewMaxBytes + 20 <= 1400,
              "A complete owner Arena team deck must fit one datagram");
inline bool validLocalArenaTeamView(const LocalArenaTeamView& view, uint64_t owner) {
    if (!owner || owner > 0x0000ffffffffffffULL || view.owner != owner || view.teams.size() > 3 || view.invitations.size() > 3 ||
        view.teams.size() + view.invitations.size() > 3) return false;
    std::array<bool, 6> brackets{};
    for (const auto& team : view.teams) {
        if (!validLocalArenaTeam(team) || !LocalArenaTeamStore::member(team, owner) ||
            team.type >= brackets.size() || brackets[team.type]) return false;
        brackets[team.type] = true;
    }
    for (const auto& invite : view.invitations) {
        if (!invite.id || !invite.teamId || !invite.from || invite.from > 0x0000ffffffffffffULL ||
            (invite.type != 2 && invite.type != 3 && invite.type != 5) || !localArenaTeamNameValid(invite.fromName) ||
            brackets[invite.type]) return false;
        brackets[invite.type] = true;
    }
    return true;
}
enum class LocalArenaTeamAction : uint8_t { Create, Invite, Accept, Decline, Leave, Remove, Promote, Disband };
struct LocalArenaTeamRequest {
    LocalArenaTeamAction action = LocalArenaTeamAction::Create;
    uint32_t teamId = 0, inviteId = 0;
    uint64_t target = 0;
    uint8_t type = 0;
    std::string name;
};

class LocalArenaTeamDirector {
public:
    static constexpr size_t MaxInvites = 100;
    static constexpr double InviteSeconds = 30.0;
    const std::vector<LocalArenaTeamInvite>& invitations() const { return invites_; }
    const LocalArenaTeamInvite* invitation(uint64_t guid, uint8_t type) const {
        const auto it = std::find_if(invites_.begin(), invites_.end(), [&](const auto& row) {
            return row.to == guid && row.type == type;
        });
        return it == invites_.end() ? nullptr : &*it;
    }
    void prune(const LocalArenaTeamStore& teams, double now, const std::vector<LocalArenaTeamActor>& online) {
        std::erase_if(invites_, [&](const auto& invite) {
            const auto* team = teams.team(invite.teamId);
            return !std::isfinite(invite.expires) || now >= invite.expires ||
                !isOnline(online, invite.from) || !isOnline(online, invite.to) || !team ||
                team->type != invite.type || team->captain != invite.from || teams.teamFor(invite.to, invite.type) ||
                team->members.size() >= kLocalArenaTeamMaxMembers;
        });
    }
    bool execute(LocalArenaTeamStore& teams, const LocalArenaTeamRequest& request, uint64_t actor,
                 double now, const std::vector<LocalArenaTeamActor>& online, std::string& result) {
        if (!actor || actor > 0x0000ffffffffffffULL || !std::isfinite(now) ||
            uint8_t(request.action) > uint8_t(LocalArenaTeamAction::Disband) || !isOnline(online, actor)) {
            result = "Invalid Arena team request or disconnected player"; return false;
        }
        if (request.action != LocalArenaTeamAction::Create && (request.type || !request.name.empty()))
            return rejectResult(result, "Unexpected Arena team request fields");
        // All membership edits stage both structures so rejected requests or
        // allocation/validation failure cannot consume an invite or half-edit a team.
        auto stagedTeams = teams;
        auto stagedInvites = invites_;
        std::erase_if(stagedInvites, [&](const auto& invite) {
            const auto* team = stagedTeams.team(invite.teamId);
            return !std::isfinite(invite.expires) || now >= invite.expires ||
                !isOnline(online, invite.from) || !isOnline(online, invite.to) || !team ||
                team->type != invite.type || team->captain != invite.from || stagedTeams.teamFor(invite.to, invite.type) ||
                team->members.size() >= kLocalArenaTeamMaxMembers;
        });
        const auto reject = [&](const char* why) { result = why; return false; };
        bool membershipChanged = false;
        switch (request.action) {
        case LocalArenaTeamAction::Create: {
            if (request.teamId || request.inviteId || request.target) return reject("Invalid team creation fields");
            uint32_t created = 0;
            if (!stagedTeams.create(actor, request.type, request.name, 0, 1500, created))
                return reject("Team name, bracket, membership or realm limit is invalid");
            membershipChanged = true; result = "Arena team created"; break;
        }
        case LocalArenaTeamAction::Invite: {
            const auto* team = stagedTeams.team(request.teamId);
            if (request.inviteId || !team || team->captain != actor || team->members.size() >= kLocalArenaTeamMaxMembers ||
                !request.target || request.target == actor ||
                !isOnline(online, request.target)) return reject("Only the captain can invite a connected player");
            if (stagedTeams.teamFor(request.target, team->type) || invitationIn(stagedInvites, request.target, team->type))
                return reject("That player already has a team or invitation in this bracket");
            if (stagedInvites.size() >= MaxInvites || nextInvite_ == UINT32_MAX ||
                now > std::numeric_limits<double>::max() - InviteSeconds)
                return reject("Arena team invitation limit reached");
            stagedInvites.push_back({nextInvite_ + 1, team->id, actor, request.target, team->type, now + InviteSeconds});
            ++nextInvite_; result = "Arena team invitation sent"; break;
        }
        case LocalArenaTeamAction::Accept:
        case LocalArenaTeamAction::Decline: {
            if (request.teamId || request.target || !request.inviteId) return reject("Invalid invitation response");
            const auto it = std::find_if(stagedInvites.begin(), stagedInvites.end(), [&](const auto& row) {
                return row.id == request.inviteId && row.to == actor;
            });
            if (it == stagedInvites.end()) return reject("Arena team invitation expired or changed");
            const auto invite = *it;
            if (request.action == LocalArenaTeamAction::Accept) {
                const auto* team = stagedTeams.team(invite.teamId);
                if (!team || team->captain != invite.from || !isOnline(online, invite.from) ||
                    stagedTeams.teamFor(actor, invite.type) ||
                    !stagedTeams.add(invite.from, invite.teamId, actor, 0, 1500))
                    return reject("Arena team is no longer accepting this invitation");
                membershipChanged = true; result = "Joined the Arena team";
            } else result = "Arena team invitation declined";
            std::erase_if(stagedInvites, [&](const auto& row) { return row.id == invite.id; });
            break;
        }
        case LocalArenaTeamAction::Leave: {
            if (request.inviteId || request.target) return reject("Invalid team leave fields");
            const auto* team = stagedTeams.team(request.teamId);
            if (!team || team->captain == actor || !stagedTeams.remove(actor, request.teamId, actor))
                return reject("Captains must transfer leadership or disband before leaving");
            membershipChanged = true; result = "Left the Arena team"; break;
        }
        case LocalArenaTeamAction::Remove: {
            if (request.inviteId || !request.target || request.target == actor) return reject("Invalid roster removal fields");
            if (!stagedTeams.remove(actor, request.teamId, request.target)) return reject("Only the captain can remove another roster member");
            membershipChanged = true; result = "Arena team member removed"; break;
        }
        case LocalArenaTeamAction::Promote: {
            if (request.inviteId || !request.target || !stagedTeams.setCaptain(actor, request.teamId, request.target))
                return reject("Only the captain can transfer leadership to a roster member");
            membershipChanged = true; result = "Arena team captain changed"; break;
        }
        case LocalArenaTeamAction::Disband: {
            if (request.inviteId || request.target || !stagedTeams.disband(actor, request.teamId))
                return reject("Only the captain can disband this Arena team");
            std::erase_if(stagedInvites, [&](const auto& row) { return row.teamId == request.teamId; });
            membershipChanged = true; result = "Arena team disbanded"; break;
        }
        }
        if (!stagedTeams.valid()) return reject("Arena team state validation failed");
        if (membershipChanged) teams = std::move(stagedTeams);
        invites_ = std::move(stagedInvites);
        return true;
    }
private:
    static bool rejectResult(std::string& result, const char* text) { result = text; return false; }
    static bool isOnline(const std::vector<LocalArenaTeamActor>& online, uint64_t guid) {
        return guid && std::any_of(online.begin(), online.end(), [&](const auto& actor) { return actor.guid == guid; });
    }
    static bool invitationIn(const std::vector<LocalArenaTeamInvite>& invites, uint64_t guid, uint8_t type) {
        return std::any_of(invites.begin(), invites.end(), [&](const auto& row) { return row.to == guid && row.type == type; });
    }
    uint32_t nextInvite_ = 0;
    std::vector<LocalArenaTeamInvite> invites_;
};

template<class Writer> bool writeLocalArenaTeamStore(Writer& w, const LocalArenaTeamStore& store) {
    if (!store.valid() || store.teams().size() > kLocalArenaTeamMaxTeams) return false;
    w.u32(store.nextId()); w.u16(uint16_t(store.teams().size()));
    for (const auto& team : store.teams()) {
        if (!validLocalArenaTeam(team)) return false;
        w.u32(team.id); w.u8(team.type); w.text(team.name); w.u64(team.captain); w.u32(team.rating);
        w.u32(team.weekGames); w.u32(team.weekWins); w.u32(team.seasonGames); w.u32(team.seasonWins);
        w.u8(uint8_t(team.members.size()));
        for (const auto& member : team.members) {
            w.u64(member.guid); w.u32(member.personalRating); w.u32(member.matchmakerRating);
            w.u32(member.maxMatchmakerRating); w.u32(member.weekGames); w.u32(member.weekWins);
            w.u32(member.seasonGames); w.u32(member.seasonWins);
        }
    }
    return true;
}

template<class Reader> bool readLocalArenaTeamStore(Reader& r, LocalArenaTeamStore& out) {
    const uint32_t next = r.u32(); const auto count = r.u16();
    if (!r.valid || !next || count > kLocalArenaTeamMaxTeams) return false;
    std::vector<LocalArenaTeamState> rows; rows.reserve(count);
    for (unsigned i = 0; i < count; ++i) {
        LocalArenaTeamState team; team.id = r.u32(); team.type = r.u8(); team.name = r.text();
        team.captain = r.u64(); team.rating = r.u32(); team.weekGames = r.u32(); team.weekWins = r.u32();
        team.seasonGames = r.u32(); team.seasonWins = r.u32(); const auto members = r.u8();
        if (!r.valid || members > kLocalArenaTeamMaxMembers) return false;
        team.members.reserve(members);
        for (unsigned m = 0; m < members; ++m) {
            LocalArenaTeamMemberState member; member.guid = r.u64(); member.personalRating = r.u32();
            member.matchmakerRating = r.u32(); member.maxMatchmakerRating = r.u32();
            member.weekGames = r.u32(); member.weekWins = r.u32(); member.seasonGames = r.u32();
            member.seasonWins = r.u32(); team.members.push_back(member);
        }
        if (!r.valid || !validLocalArenaTeam(team)) return false;
        rows.push_back(std::move(team));
    }
    if (!r.valid) return false;
    LocalArenaTeamStore parsed;
    if (!parsed.restore(next, std::move(rows))) return false;
    out = std::move(parsed); return true;
}

template<class Writer> bool writeLocalArenaTeamRecord(Writer& w, const LocalArenaTeamState& team) {
    if (!validLocalArenaTeam(team)) return false;
    w.u32(team.id); w.u8(team.type); w.text(team.name); w.u64(team.captain); w.u32(team.rating);
    w.u32(team.weekGames); w.u32(team.weekWins); w.u32(team.seasonGames); w.u32(team.seasonWins);
    w.u8(uint8_t(team.members.size()));
    for (const auto& member : team.members) {
        w.u64(member.guid); w.u32(member.personalRating); w.u32(member.matchmakerRating);
        w.u32(member.maxMatchmakerRating); w.u32(member.weekGames); w.u32(member.weekWins);
        w.u32(member.seasonGames); w.u32(member.seasonWins);
    }
    return true;
}
template<class Reader> bool readLocalArenaTeamRecord(Reader& r, LocalArenaTeamState& out) {
    LocalArenaTeamState team; team.id=r.u32();team.type=r.u8();team.name=r.text();team.captain=r.u64();team.rating=r.u32();
    team.weekGames=r.u32();team.weekWins=r.u32();team.seasonGames=r.u32();team.seasonWins=r.u32();
    const auto members=r.u8();if(!r.valid||members>kLocalArenaTeamMaxMembers)return false;
    team.members.reserve(members);
    for(unsigned i=0;i<members;++i){
        LocalArenaTeamMemberState member;member.guid=r.u64();member.personalRating=r.u32();member.matchmakerRating=r.u32();
        member.maxMatchmakerRating=r.u32();member.weekGames=r.u32();member.weekWins=r.u32();
        member.seasonGames=r.u32();member.seasonWins=r.u32();team.members.push_back(member);
    }
    if(!r.valid||!validLocalArenaTeam(team))return false;
    out=std::move(team);return true;
}
template<class Writer> bool writeLocalArenaTeamView(Writer& w,const LocalArenaTeamView& view,uint64_t owner) {
    if(!validLocalArenaTeamView(view,owner))return false;
    w.u64(owner);
    w.u8(uint8_t(view.teams.size()+view.invitations.size()));
    for(const uint8_t type:{uint8_t(2),uint8_t(3),uint8_t(5)}) {
        const auto team=std::find_if(view.teams.begin(),view.teams.end(),[&](const auto& row){return row.type==type;});
        if(team!=view.teams.end()){w.u8(type);w.u8(1);if(!writeLocalArenaTeamRecord(w,*team))return false;continue;}
        const auto invite=std::find_if(view.invitations.begin(),view.invitations.end(),[&](const auto& row){return row.type==type;});
        if(invite!=view.invitations.end()){
            w.u8(type);w.u8(2);w.u32(invite->id);w.u32(invite->teamId);w.u64(invite->from);w.text(invite->fromName);
        }
    }
    return true;
}
template<class Reader> bool readLocalArenaTeamView(Reader& r,LocalArenaTeamView& out,uint64_t owner) {
    const auto encodedOwner=r.u64();const auto count=r.u8();if(!r.valid||encodedOwner!=owner||count>3)return false;
    LocalArenaTeamView view;view.owner=encodedOwner;view.teams.reserve(count);view.invitations.reserve(count);
    uint8_t previous=0;
    for(unsigned i=0;i<count;++i){
        const auto type=r.u8(),kind=r.u8();if(!r.valid||(type!=2&&type!=3&&type!=5)||type<=previous)return false;previous=type;
        if(kind==1){LocalArenaTeamState team;if(!readLocalArenaTeamRecord(r,team)||team.type!=type)return false;view.teams.push_back(std::move(team));}
        else if(kind==2){LocalArenaTeamInviteView invite;invite.type=type;invite.id=r.u32();invite.teamId=r.u32();invite.from=r.u64();invite.fromName=r.text();
            if(!r.valid||!invite.id||!invite.teamId||!invite.from||invite.from>0x0000ffffffffffffULL||!localArenaTeamNameValid(invite.fromName))return false;
            view.invitations.push_back(std::move(invite));}
        else return false;
    }
    if(!r.valid||!validLocalArenaTeamView(view,owner))return false;
    out=std::move(view);return true;
}

struct LocalArenaTeamRosterMemberView {
    uint64_t guid=0;
    std::string name;
    bool online=false,captain=false;
    uint8_t level=0,classId=0;
    uint32_t weekGames=0,weekWins=0,seasonGames=0,seasonWins=0,personalRating=0;
    bool operator==(const LocalArenaTeamRosterMemberView&) const = default;
};
struct LocalArenaTeamRosterView {
    uint64_t owner=0;
    uint32_t teamId=0;
    std::vector<LocalArenaTeamRosterMemberView> members;
    bool operator==(const LocalArenaTeamRosterView&) const = default;
};
inline bool localArenaTeamRosterNameValid(const std::string& name) {
    if(name.empty()||name.size()>16)return false;
    for(unsigned char c:name)if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||
        (c>='0'&&c<='9')||c=='_'||c=='-'))return false;
    return true;
}
inline bool validLocalArenaTeamRosterView(const LocalArenaTeamRosterView& view,uint64_t owner) {
    if(!owner||owner>0x0000ffffffffffffULL||view.owner!=owner||view.members.size()>kLocalArenaTeamMaxMembers)return false;
    // A teamId of zero is a host-authenticated invalidation after leave,
    // removal or disband; it cannot carry member rows.
    if(!view.teamId)return view.members.empty();
    if(view.members.empty())return false;
    bool owns=false,captain=false;
    for(size_t i=0;i<view.members.size();++i) {
        const auto& member=view.members[i];
        if(!member.guid||member.guid>0x0000ffffffffffffULL||!localArenaTeamRosterNameValid(member.name)||
            member.level<1||member.level>80||member.classId<1||member.classId>11||member.classId==10||
            member.weekWins>member.weekGames||member.seasonWins>member.seasonGames||member.personalRating>5000)return false;
        owns|=member.guid==owner;captain|=member.captain;
        for(size_t j=0;j<i;++j)if(member.guid==view.members[j].guid)return false;
    }
    if(!owns||!captain)return false;
    unsigned captains=0;for(const auto& member:view.members)captains+=member.captain?1u:0u;
    return captains==1;
}
inline constexpr size_t kLocalArenaTeamRosterMemberMaxBytes=8+1+16+1+1+1+1+5*4;
inline constexpr size_t kLocalArenaTeamRosterViewMaxBytes=8+4+1+
    kLocalArenaTeamMaxMembers*kLocalArenaTeamRosterMemberMaxBytes;
static_assert(kLocalArenaTeamRosterViewMaxBytes+20+4<=1400,
    "One complete Arena roster response must fit a single UDP datagram");
template<class Writer> bool writeLocalArenaTeamRosterView(Writer& w,const LocalArenaTeamRosterView& view,uint64_t owner) {
    if(!validLocalArenaTeamRosterView(view,owner))return false;
    w.u64(view.owner);w.u32(view.teamId);w.u8(uint8_t(view.members.size()));
    for(const auto& member:view.members) {
        w.u64(member.guid);w.text(member.name);w.u8(member.online?1:0);w.u8(member.captain?1:0);
        w.u8(member.level);w.u8(member.classId);w.u32(member.weekGames);w.u32(member.weekWins);
        w.u32(member.seasonGames);w.u32(member.seasonWins);w.u32(member.personalRating);
    }
    return true;
}
template<class Reader> bool readLocalArenaTeamRosterView(Reader& r,LocalArenaTeamRosterView& out,uint64_t owner) {
    LocalArenaTeamRosterView view;view.owner=r.u64();view.teamId=r.u32();const auto count=r.u8();
    if(!r.valid||view.owner!=owner||count>kLocalArenaTeamMaxMembers)return false;
    view.members.reserve(count);
    for(unsigned i=0;i<count;++i) {
        LocalArenaTeamRosterMemberView member;member.guid=r.u64();member.name=r.text();
        const auto online=r.u8(),captain=r.u8();member.level=r.u8();member.classId=r.u8();
        member.weekGames=r.u32();member.weekWins=r.u32();member.seasonGames=r.u32();
        member.seasonWins=r.u32();member.personalRating=r.u32();
        if(!r.valid||online>1||captain>1)return false;
        member.online=online!=0;member.captain=captain!=0;view.members.push_back(std::move(member));
    }
    if(!r.valid||!validLocalArenaTeamRosterView(view,owner))return false;
    out=std::move(view);return true;
}

} // namespace wowee::game
