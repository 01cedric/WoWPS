#include "game/local_arena_rating.hpp"
#include "game/local_arena_settlement.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <tuple>

using namespace wowee::game;

int main() {
    const LocalArenaRatingPolicy policy;
    assert(validLocalArenaRatingPolicy(policy));
    assert(std::abs(localArenaChanceAgainst(1500, 1500) - .5f) < .00001f);
    assert(localArenaChanceAgainst(1800, 1500) > .5f);
    assert(localArenaChanceAgainst(1200, 1500) < .5f);

    LocalArenaRatingChange change{777, 888};
    assert(localArenaRatingChange(1500, 1500, 1500, true, policy, change));
    assert(change.team == 12 && change.matchmaker == 12);
    assert(localArenaRatingChange(1500, 1500, 1500, false, policy, change));
    assert(change.team == -12 && change.matchmaker == -12);

    // The source policy gives low-rated winners the larger modifier, linearly
    // reducing it from 1000 to 1300; at/above 1300 it uses modifier 2.
    LocalArenaRatingChange low, at1000, at1300, high;
    assert(localArenaRatingChange(999, 1500, 1500, true, policy, low));
    assert(localArenaRatingChange(1000, 1500, 1500, true, policy, at1000));
    assert(localArenaRatingChange(1300, 1500, 1500, true, policy, at1300));
    assert(localArenaRatingChange(1800, 1500, 1200, true, policy, high));
    assert(low.team == 42 && at1000.team == 42);
    assert(at1300.team == 17 && high.team == 3);

    assert(localArenaRatingChange(1000, 1000, 3000, false, policy, change));
    assert(change.team <= 0 && change.matchmaker <= 0);
    assert(localApplyArenaRatingDelta(5, -100) == 0);
    assert(localApplyArenaRatingDelta(UINT32_MAX - 2, 12) == UINT32_MAX);
    assert(localApplyArenaRatingDelta(1500, -12) == 1488);

    const auto unchanged = change;
    auto invalid = policy;
    invalid.loss = std::numeric_limits<float>::quiet_NaN();
    assert(!localArenaRatingChange(1500, 1500, 1500, true, invalid, change));
    assert(change.team == unchanged.team && change.matchmaker == unchanged.matchmaker);
    invalid = policy;
    invalid.matchmaker = 1001.f;
    assert(!validLocalArenaRatingPolicy(invalid));
    assert(!localArenaRatingChange(UINT32_MAX, UINT32_MAX, 0, true, invalid, change));

    // Weekly Arena Points are awarded only after the team's minimum games and
    // at least ceil(30% of team games) played by this member.
    const LocalArenaPointsPolicy pointsPolicy;
    assert(validLocalArenaPointsPolicy(pointsPolicy));
    assert(!localArenaPointsEligible(9, 9, pointsPolicy));
    assert(!localArenaPointsEligible(10, 2, pointsPolicy));
    assert(localArenaPointsEligible(10, 3, pointsPolicy));
    assert(!localArenaPointsEligible(10, 11, pointsPolicy));
    assert(!localArenaPointsEligible(11, 3, pointsPolicy));
    assert(localArenaPointsEligible(11, 4, pointsPolicy));

    uint32_t points = 999;
    assert(localArenaPointsForRating(5, 1500, 1500, pointsPolicy, points) && points == 344);
    assert(localArenaPointsForRating(3, 1500, 1500, pointsPolicy, points) && points == 302);
    assert(localArenaPointsForRating(2, 1500, 1500, pointsPolicy, points) && points == 261);
    // Personal rating more than 150 below team rating uses the member rating.
    assert(localArenaPointsForRating(5, 2000, 1500, pointsPolicy, points) && points == 344);
    LocalArenaPointsPolicy legacyPoints;legacyPoints.season=5;legacyPoints.legacyCalculation=true;
    assert(localArenaPointsForRating(5, 1000, 1000, legacyPoints, points) && points == 344);
    legacyPoints.legacyCalculation=false;
    assert(localArenaPointsForRating(5, 1000, 1000, legacyPoints, points) && points == 234);
    assert(localAddArenaPoints(9990, 100, 10000) == 10000);
    assert(localAddArenaPoints(20, 0, 10000) == 20);
    auto invalidPoints=pointsPolicy;invalidPoints.threeVThreeRate=std::numeric_limits<float>::infinity();
    assert(!validLocalArenaPointsPolicy(invalidPoints));
    assert(!localArenaPointsForRating(4, 1500, 1500, pointsPolicy, points));

    LocalArenaTeamStore weeklyTeams;uint32_t weeklyTwo=0,weeklyOther=0,weeklyThree=0;
    assert(weeklyTeams.create(1,2,"Weekly Two",1500,1500,weeklyTwo));
    assert(weeklyTeams.add(1,weeklyTwo,2,1500,1500));
    assert(weeklyTeams.create(3,2,"Weekly Other",1500,1500,weeklyOther));
    assert(weeklyTeams.add(3,weeklyOther,4,1500,1500));
    assert(weeklyTeams.create(1,3,"Weekly Three",1500,1500,weeklyThree));
    assert(weeklyTeams.add(1,weeklyThree,5,1500,1500)&&weeklyTeams.add(1,weeklyThree,6,1500,1500));
    auto weeklyRows=weeklyTeams.teams();
    for(auto& team:weeklyRows) {
        team.weekGames=10;team.weekWins=6;
        for(auto& member:team.members)member.weekGames=10,member.weekWins=6;
    }
    auto weeklyRed=std::find_if(weeklyRows.begin(),weeklyRows.end(),[&](const auto& row){return row.id==weeklyOther;});
    assert(weeklyRed!=weeklyRows.end());
    weeklyRed->weekGames=9;for(auto& member:weeklyRed->members)member.weekGames=9;
    LocalArenaTeamStore resetTeams;assert(resetTeams.restore(weeklyTeams.nextId(),weeklyRows));
    std::vector<LocalArenaWeeklyAward> weeklyAwards;
    assert(settleLocalArenaWeek(resetTeams,weeklyAwards,pointsPolicy));
    const auto weeklyAward=[&](uint64_t guid){
        const auto it=std::find_if(weeklyAwards.begin(),weeklyAwards.end(),[&](const auto& row){return row.guid==guid;});
        return it==weeklyAwards.end()?uint64_t(0):it->points;
    };
    assert(weeklyAward(1)==302&&weeklyAward(2)==261&&weeklyAward(3)==0&&
           weeklyAward(4)==0&&weeklyAward(5)==302&&weeklyAward(6)==302);
    for(const auto& team:resetTeams.teams()) {
        assert(!team.weekGames&&!team.weekWins);
        for(const auto& member:team.members)assert(!member.weekGames&&!member.weekWins);
    }
    const auto alreadyReset=resetTeams.teams();std::vector<LocalArenaWeeklyAward> duplicateAwards;
    assert(settleLocalArenaWeek(resetTeams,duplicateAwards,pointsPolicy)&&duplicateAwards.empty()&&
           resetTeams.teams()==alreadyReset);

    // The largest bracket may be encountered first, not last. Later lower
    // awards must neither overwrite it nor be added to it.
    auto firstHighestRows=weeklyRows;
    for(auto& team:firstHighestRows)if(team.id==weeklyTwo) {
        team.rating=2500;for(auto& member:team.members)member.personalRating=2500;
    }
    uint32_t highestTwoPoints=0;
    assert(localArenaPointsForRating(2,2500,2500,pointsPolicy,highestTwoPoints)&&highestTwoPoints>302);
    assert(resetTeams.restore(weeklyTeams.nextId(),std::move(firstHighestRows)));
    assert(settleLocalArenaWeek(resetTeams,weeklyAwards,pointsPolicy));
    assert(weeklyAward(1)==highestTwoPoints&&weeklyAward(2)==highestTwoPoints&&weeklyAward(5)==302);

    LocalArenaTeamStore teams;uint32_t blue=0,red=0;
    assert(teams.create(1,2,"Blue",1500,1500,blue)&&teams.add(1,blue,2,0,1500));
    assert(teams.create(3,2,"Red",1500,1500,red)&&teams.add(3,red,4,0,1500));
    LocalArenaMatchResult result;result.match=1;result.profile=4;result.map=559;
    result.arenaSize=2;result.winner=0;result.rated=true;result.teamIds={blue,red};
    for(const auto [guid,side,name]:std::array<std::tuple<uint64_t,uint8_t,const char*>,4>{{
            {1,0,"BlueA"},{2,0,"BlueB"},{3,1,"RedA"},{4,1,"RedB"}}}) {
        LocalArenaScoreIdentity identity;identity.guid=guid;identity.name=name;identity.team=side;
        identity.classId=1;identity.race=1;LocalPvpScoreRow score;score.guid=guid;
        result.rows.push_back({identity,score});
    }
    assert(settleLocalArenaResult(teams,result,policy)&&result.settled);
    const auto* blueAfter=teams.team(blue);const auto* redAfter=teams.team(red);
    assert(blueAfter&&redAfter&&blueAfter->rating==1512&&redAfter->rating==1488);
    assert(blueAfter->weekGames==1&&blueAfter->weekWins==1&&blueAfter->seasonGames==1&&blueAfter->seasonWins==1);
    assert(redAfter->weekGames==1&&!redAfter->weekWins&&redAfter->seasonGames==1&&!redAfter->seasonWins);
    assert(LocalArenaTeamStore::member(*blueAfter,1)->personalRating==48&&
           LocalArenaTeamStore::member(*blueAfter,1)->matchmakerRating==1512&&
           LocalArenaTeamStore::member(*blueAfter,1)->maxMatchmakerRating==1512);
    assert(LocalArenaTeamStore::member(*redAfter,3)->personalRating==0&&
           LocalArenaTeamStore::member(*redAfter,3)->matchmakerRating==1488);
    const auto settledTeams=teams.teams();assert(!settleLocalArenaResult(teams,result,policy));
    assert(result.settled&&teams.teams()==settledTeams); // Duplicate replay is a strict no-op.

    auto invalidResult=result;invalidResult.settled=false;invalidResult.teamIds[0]=999;
    auto untouched=teams;assert(!settleLocalArenaResult(untouched,invalidResult,policy));
    assert(!invalidResult.settled&&untouched.teams()==teams.teams());
    auto overflowTeams=teams;auto overflowRows=overflowTeams.teams();overflowRows[0].weekGames=UINT32_MAX;
    assert(overflowTeams.restore(overflowTeams.nextId(),overflowRows));
    auto overflowResult=invalidResult;overflowResult.teamIds={blue,red};
    assert(!settleLocalArenaResult(overflowTeams,overflowResult,policy)&&!overflowResult.settled);

    LocalArenaTeamStore capTeams;uint32_t capBlue=0,capRed=0;
    assert(capTeams.create(11,2,"Cap Blue",4995,1500,capBlue)&&capTeams.add(11,capBlue,12,0,1500));
    assert(capTeams.create(13,2,"Cap Red",1500,5000,capRed)&&capTeams.add(13,capRed,14,0,5000));
    auto capResult=result;capResult.match=2;capResult.teamIds={capBlue,capRed};capResult.settled=false;
    for(size_t i=0;i<capResult.rows.size();++i)capResult.rows[i].identity.guid=11+i,capResult.rows[i].score.guid=11+i;
    assert(settleLocalArenaResult(capTeams,capResult,policy)&&capTeams.team(capBlue)->rating==5000);

    LocalArenaTeamStore mixed;uint32_t mixedBlue=0,mixedRed=0;
    assert(mixed.create(1,2,"Mixed Blue",1500,1000,mixedBlue)&&mixed.add(1,mixedBlue,2,0,2000));
    assert(mixed.create(3,2,"Mixed Red",1500,1200,mixedRed)&&mixed.add(3,mixedRed,4,0,1800));
    auto historical=result;historical.settled=false;historical.match=3;
    historical.teamIds={mixedBlue,mixedRed};historical.matchmakingCaptured=true;
    historical.matchmakingRatings={1700,1900}; // Not recomputed from current 1500 means.
    LocalArenaRatingChange blueDelta,redDelta;
    assert(localArenaRatingChange(1500,1700,1900,true,policy,blueDelta));
    assert(localArenaRatingChange(1500,1900,1700,false,policy,redDelta));
    auto legacyMixed=historical;legacyMixed.matchmakingCaptured=false;legacyMixed.matchmakingRatings={};
    const auto beforeMixed=mixed.teams();
    assert(!settleLocalArenaResult(mixed,legacyMixed,policy)&&mixed.teams()==beforeMixed);
    std::array<int32_t,2> retainedChanges{777,888};
    const auto beforeHistorical=historical;
    assert(!settleLocalArenaResult(mixed,historical,policy,&retainedChanges,{5001}));
    assert(mixed.teams()==beforeMixed&&historical==beforeHistorical&&
           (retainedChanges==std::array<int32_t,2>{777,888}));
    assert(settleLocalArenaResult(mixed,historical,policy)&&historical.settled);
    assert(LocalArenaTeamStore::member(*mixed.team(mixedBlue),1)->matchmakerRating==localApplyArenaRatingDelta(1000,blueDelta.matchmaker));
    assert(LocalArenaTeamStore::member(*mixed.team(mixedBlue),2)->matchmakerRating==2000); // Above winning team's rating: no MMR increase.
    assert(LocalArenaTeamStore::member(*mixed.team(mixedRed),3)->matchmakerRating==localApplyArenaRatingDelta(1200,redDelta.matchmaker));
    assert(LocalArenaTeamStore::member(*mixed.team(mixedRed),4)->matchmakerRating==localApplyArenaRatingDelta(1800,redDelta.matchmaker));
    const auto afterMixed=mixed.teams();assert(!settleLocalArenaResult(mixed,historical,policy)&&mixed.teams()==afterMixed);

    auto floorRows=mixed.teams();
    for(auto& team:floorRows)if(team.id==mixedRed)for(auto& member:team.members) {
        member.matchmakerRating=1910;member.maxMatchmakerRating=2400;
    }
    assert(mixed.restore(mixed.nextId(),std::move(floorRows)));
    auto floorResult=historical;floorResult.match=4;floorResult.settled=false;
    assert(settleLocalArenaResult(mixed,floorResult,policy));
    for(const auto& member:mixed.team(mixedRed)->members)assert(member.matchmakerRating==1900&&member.maxMatchmakerRating==2400);

    std::cout << "PASS local Arena rating/MMR and weekly-points policies plus atomic exactly-once result settlement: roster/MRR validation, counters, cap and duplicate no-op\n";
}
