#pragma once
#include "game/bg_score_defs.hpp"
#include "game/local_arena_score_snapshot.hpp"
#include "game/handler_types.hpp"
namespace wowee::game {
inline BgScoreboardData localArenaScoreboard(const LocalArenaScoreView& view) {
    BgScoreboardData out;if(!validLocalArenaScoreView(view))return out;
    out.isArena=view.arenaSize!=0;out.hasWinner=view.phase==5;
    // Native start[0] is Alliance/Gold; Lua score/winner 0 is Horde/Green.
    out.winner=view.winner<2?uint8_t(1-view.winner):2;
    for(auto& team:out.arenaTeams)team.hasRatingData=false;
    if(view.rated)for(size_t side=0;side<2;++side) {
        auto& team=out.arenaTeams[1-side];team.teamName=view.teamNames[side];
        team.ratingBefore=view.teamRatingBefore[side];team.newRating=view.teamRatingAfter[side];
        team.hasRatingBefore=true;team.hasRatingData=true;
    }
    for(const auto& row:view.rows) {
        const auto& i=row.identity;const auto& s=row.score;BgPlayerScore p;
        p.guid=i.guid;p.name=i.name;p.team=uint8_t(1-i.team);p.hasTeam=true;
        p.classId=i.classId;p.raceId=i.race;p.killingBlows=s.killingBlows;p.deaths=s.deaths;
        p.bonusHonor=s.bonusHonor;p.honorableKills=s.honorableKills; // 4.890
        p.damageDone=uint32_t(std::min<uint64_t>(UINT32_MAX,s.damageDone));
        p.healingDone=uint32_t(std::min<uint64_t>(UINT32_MAX,s.healingDone));
        // Alterac Valley's five columns: graveyards assaulted/defended, towers assaulted/defended, mines.
        const std::array<uint32_t,5> stats={s.flagCaptures,s.flagReturns,s.towersAssaulted,s.towersDefended,s.minesCaptured};
        if(!out.isArena)for(size_t stat=0;stat<stats.size();++stat) {
            const auto* label=bgObjectiveLabel(view.map,stat);
            if(label)p.bgStats.emplace_back(label,stats[stat]);
        }
        out.players.push_back(std::move(p));
    }
    return out;
}
} // namespace wowee::game
