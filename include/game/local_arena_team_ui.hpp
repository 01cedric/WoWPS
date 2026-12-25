#pragma once

#include "game/handler_types.hpp"
#include "game/local_arena_teams.hpp"
#include <utility>

namespace wowee::game {

inline std::vector<ArenaTeamStats> localArenaTeamStatsFromView(const LocalArenaTeamView& view) {
    std::vector<ArenaTeamStats> stats;
    if(!validLocalArenaTeamView(view,view.owner))return stats;
    stats.reserve(view.teams.size());
    for(const auto& team:view.teams) {
        ArenaTeamStats row;row.teamId=team.id;row.rating=team.rating;
        row.weekGames=team.weekGames;row.weekWins=team.weekWins;
        row.seasonGames=team.seasonGames;row.seasonWins=team.seasonWins;
        row.teamName=team.name;row.teamType=team.type;
        // This view contains only the caller's teams, not the realm-wide
        // leaderboard, so a rank would be invented here. Zero means unknown.
        stats.push_back(std::move(row));
    }
    return stats;
}

inline bool localArenaTeamCaptain(const LocalArenaTeamView& view,uint64_t owner,uint32_t teamId) {
    if(!teamId||!validLocalArenaTeamView(view,owner))return false;
    for(const auto& team:view.teams)if(team.id==teamId)return team.captain==owner;
    return false;
}

inline ArenaTeamRoster localArenaTeamRosterFromView(const LocalArenaTeamRosterView& view,uint64_t owner) {
    ArenaTeamRoster roster;
    if(!validLocalArenaTeamRosterView(view,owner))return roster;
    roster.teamId=view.teamId;roster.members.reserve(view.members.size());
    for(const auto& member:view.members) {
        ArenaTeamMember row;row.guid=member.guid;row.name=member.name;
        row.online=member.online;row.isCaptain=member.captain;
        row.level=member.level;row.classId=member.classId;
        row.weekGames=member.weekGames;row.weekWins=member.weekWins;
        row.seasonGames=member.seasonGames;row.seasonWins=member.seasonWins;
        row.personalRating=member.personalRating;roster.members.push_back(std::move(row));
    }
    return roster;
}

} // namespace wowee::game
