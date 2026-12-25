#include "game/local_ab_rewards.hpp"
#include "game/local_arathi_basin.hpp"
#include <cassert>
#include <cstdio>
using namespace wowee::game;
int main() {
    static_assert(localAbRewardReputationFaction(0,0)==509);
    static_assert(localAbRewardReputationFaction(1,1)==510);
    static_assert(localAbRewardReputationFaction(1,0)==509);
    static_assert(localAbRewardReputationFaction(0,1)==510);
    static_assert(localAbRewardReputationFaction(2,0)==0);
    static_assert(localAbRewardReputationFaction(0,2)==0);
    LocalAbRewardLedger normal;
    assert(!normal.resourceTick(1,0,10));assert(!normal.finish(1,0));
    assert(!normal.start(0,80));assert(!normal.start(1,0));assert(!normal.start(1,81));
    assert(normal.start(1,19));assert(!normal.start(2,80));
    assert(!normal.resourceTick(2,0,10));assert(!normal.resourceTick(1,2,10));
    assert(!normal.resourceTick(1,0,40));assert(!normal.resourceTick(1,0,1));
    std::array<uint32_t,2> honor{},rep{};
    for(uint32_t score=10;score<=1600;score+=10)for(uint8_t team=0;team<2;++team) {
        const auto event=normal.resourceTick(1,team,score);assert(event);
        assert(event->honorPerAward==30);assert(event->reputationFaction==(team==0?509u:510u));
        assert(event->honorAwards==(score%260==0));assert(event->reputation==(score%160==0?10u:0u));
        honor[team]+=event->honorAwards*event->honorPerAward;rep[team]+=event->reputation;
        const auto duplicate=normal.resourceTick(1,team,score);assert(duplicate);
        assert(!duplicate->honorAwards&&!duplicate->reputation);
        assert(!normal.resourceTick(1,team,score-10));
    }
    assert(honor[0]==180&&honor[1]==180&&rep[0]==100&&rep[1]==100);
    assert(!normal.resourceTick(1,0,1610));assert(!normal.finish(2,0));assert(!normal.finish(1,2));
    const auto end=normal.finish(1,0);assert(end);
    assert((*end)[0].honorAwards==2&&(*end)[1].honorAwards==1);
    // Separate EndBattleground calls award ceil(29.45)*2=60, not ceil(58.9)=59.
    assert((*end)[0].honorPerAward*(*end)[0].honorAwards==60);
    assert(localWsgBonusHonor(19,2)==59);
    assert(!(*end)[0].reputation&&!(*end)[1].reputation);
    assert(!normal.finish(1,0));assert(!normal.finish(1,1));assert(!normal.resourceTick(1,0,1600));
    LocalAbRewardLedger weekend;assert(weekend.start(9,80,true));
    uint32_t honors=0,reputation=0;
    for(uint32_t score=10;score<=1600;score+=10) {
        const auto event=weekend.resourceTick(9,1,score);assert(event);
        honors+=event->honorAwards;reputation+=event->reputation;
    }
    assert(honors==10&&reputation==100);
    const auto hordeEnd=weekend.finish(9,1);assert(hordeEnd);
    assert((*hordeEnd)[0].honorAwards==1&&(*hordeEnd)[1].honorAwards==2);
    // Consume real objective score transitions, including 30-point ticks that
    // cross a threshold without landing on it, and the final capped increment.
    for(bool isWeekend:{false,true})for(uint8_t winningTeam=0;winningTeam<2;++winningTeam) {
        LocalArathiBasin objectives;LocalAbRewardLedger ledger;
        assert(objectives.start(42));assert(ledger.start(42,19,isWeekend));
        const auto faction=static_cast<LocalAbTeam>(winningTeam);
        for(size_t node=0;node<5;++node)assert(objectives.click(node,faction)==LocalAbClick::Claimed);
        assert(objectives.advance(60000));
        uint32_t awardedHonor=0,awardedReputation=0;
        uint32_t lastScore=0;
        for(size_t tick=0;tick<1000&&!objectives.finished();++tick) {
            assert(objectives.advance(250));
            const auto score=objectives.score(faction);
            const auto reward=ledger.resourceTick(42,winningTeam,score);assert(reward);
            assert(score>=lastScore&&score-lastScore<=30);
            awardedHonor+=reward->honorAwards;awardedReputation+=reward->reputation;
            lastScore=score;
        }
        assert(objectives.finished()&&objectives.winner()==faction&&lastScore==1600);
        assert(awardedHonor==(isWeekend?10u:6u)&&awardedReputation==100);
        const auto finalReward=ledger.finish(42,winningTeam);assert(finalReward);
        assert((*finalReward)[winningTeam].honorAwards==2);
        assert((*finalReward)[1-winningTeam].honorAwards==1);
        assert(!ledger.finish(42,winningTeam));
    }
    std::puts("PASS AB normal/weekend resource reward thresholds, isolated teams, per-call rounding, monotonic bounded ticks and exactly-once finish; pure ledger, not runtime reward integration");
}
