#pragma once
#include "game/local_wsg_rewards.hpp"
#include <array>
#include <cstdint>
#include <optional>

namespace wowee::game {
// Battleground::GetRealRepFactionForPlayer reverses AB faction 509/510 when
// the assigned BG team differs from the player's original racial team.
inline constexpr uint32_t localAbRewardReputationFaction(uint8_t assignedTeam,uint8_t originalTeam) {
    if(assignedTeam>1||originalTeam>1)return 0;
    return originalTeam==0?509u:510u;
}
// AC4e80596 BattlegroundAB.cpp/.h, stock rates. Runtime must consume each
// event immediately against authoritative current members, not replay events
// for late joiners.
struct LocalAbRewardEvent {
    uint8_t team=0;
    uint8_t honorAwards=0; // Separate one-kill awards: round honor AND XP per call.
    uint32_t honorPerAward=0;
    uint32_t reputationFaction=0;
    uint32_t reputation=0;
    uint32_t map=529; // 4.908 the battleground whose members receive it (Arathi Basin, Eye of the Storm, Alterac Valley)
};
class LocalAbRewardLedger {
public:
    uint8_t bracketMaxLevel() const {return maxLevel_;}
    bool start(uint64_t match,uint8_t bracketMaxLevel,bool weekend=false) {
        if(match_||!match||!bracketMaxLevel||bracketMaxLevel>80)return false;
        match_=match;maxLevel_=bracketMaxLevel;weekend_=weekend;return true;
    }
    std::optional<LocalAbRewardEvent> resourceTick(uint64_t match,uint8_t team,uint32_t nextScore) {
        if(!match_||match!=match_||finished_||team>1||nextScore>1600||
           nextScore<score_[team]||nextScore-score_[team]>30||nextScore%10)return std::nullopt;
        const auto previous=score_[team];
        const uint32_t honorTick=weekend_?160:260,reputationTick=weekend_?150:160;
        LocalAbRewardEvent event;event.team=team;
        event.honorAwards=uint8_t(nextScore/honorTick-previous/honorTick);
        event.honorPerAward=localWsgBonusHonor(maxLevel_,1);
        event.reputationFaction=team==0?509:510;
        event.reputation=10*(nextScore/reputationTick-previous/reputationTick);
        score_[team]=nextScore;return event;
    }
    std::optional<std::array<LocalAbRewardEvent,2>> finish(uint64_t match,uint8_t winner) {
        if(!match_||match!=match_||finished_||winner>1)return std::nullopt;
        std::array<LocalAbRewardEvent,2> events{};
        for(uint8_t team=0;team<2;++team) {
            events[team].team=team;events[team].honorAwards=uint8_t(1+(winner==team));
            events[team].honorPerAward=localWsgBonusHonor(maxLevel_,1);
        }
        finished_=true;return events;
    }
private:
    uint64_t match_=0;
    uint8_t maxLevel_=0;
    bool weekend_=false,finished_=false;
    std::array<uint32_t,2> score_{};
};
} // namespace wowee::game
