#pragma once
#include "game/local_battleground_snapshot.hpp"
#include "game/local_arathi_basin.hpp"
#include "game/local_arena_teams.hpp"
#include "game/local_pvp_score.hpp"
#include <array>
#include <string>
namespace wowee::game {
// Native Arena, WSG and AB. Immutable identity is captured before transfer;
// live counters are host RAM and finished Arena facts are archived in Save58+.
// BonusHonor is WSG objective honor only; no arena rewards, ratings or MMR.
struct LocalArenaScoreIdentity {
    uint64_t guid=0;std::string name;uint8_t team=0,classId=0,race=0;
    bool operator==(const LocalArenaScoreIdentity&)const=default;
};
struct LocalArenaScoreRow {
    LocalArenaScoreIdentity identity;LocalPvpScoreRow score;
    bool operator==(const LocalArenaScoreRow&)const=default;
};
struct LocalArenaScoreView {
    uint64_t owner=0,match=0,directorRevision=0;
    uint32_t profile=0,map=0,instance=0,positionRevision=0;
    uint8_t bracket=0,arenaSize=0,phase=0,winner=2;
    bool rated=false;
    std::array<std::string,2> teamNames{};
    std::array<uint32_t,2> teamRatingBefore{},teamRatingAfter{};
    std::vector<LocalArenaScoreRow> rows;
    bool operator==(const LocalArenaScoreView&)const=default;
};
inline constexpr size_t kLocalArenaScoreIdentityBytes=8+17+3;
inline constexpr size_t kLocalArenaScoreRowBytes=kLocalArenaScoreIdentityBytes+16+8+8+4;
inline constexpr size_t kLocalArenaScoreViewBytes=24+16+4+1;
inline constexpr size_t kLocalArenaScoreRatedTeamBytes=2*(1+24+4+4);
inline constexpr size_t kLocalArenaScoreMaxRows=80;
// Legacy single-datagram bounds; AB's larger board uses local_arena_score_pages.hpp.
inline constexpr size_t kLocalArenaScoreMaxBytes=kLocalArenaScoreViewBytes+20*kLocalArenaScoreRowBytes+1;
inline constexpr size_t kLocalArenaScoreRatedMaxBytes=kLocalArenaScoreViewBytes+10*kLocalArenaScoreRowBytes+1+
    kLocalArenaScoreRatedTeamBytes;
static_assert(20+4+kLocalArenaScoreMaxBytes<=1400);
static_assert(20+4+kLocalArenaScoreRatedMaxBytes<=1400);
inline bool validLocalArenaScoreIdentity(const LocalArenaScoreIdentity& i);
// Durable host result facts. Unlike the live owner view, this has no position,
// owner or director revision: the historical roster and counters survive the
// 120-second presentation lease and realm restart.
struct LocalArenaMatchResult {
    uint64_t match=0;
    uint32_t profile=0,map=0;
    uint8_t bracket=0,arenaSize=0,winner=2;
    bool rated=false;
    std::array<uint32_t,2> teamIds{}; // Host-captured team IDs indexed by result side.
    bool settled=false; // Save62: team/member rating deltas and counters committed with this receipt.
    bool matchmakingCaptured=false; // Save64: authoritative queue-time match values.
    std::array<uint32_t,2> matchmakingRatings{};
    std::vector<LocalArenaScoreRow> rows;
    bool operator==(const LocalArenaMatchResult&)const=default;
};
inline constexpr uint8_t kLocalArenaResultTeamIdsVersion=60;
inline constexpr uint8_t kLocalArenaResultSettlementVersion=62;
inline constexpr uint8_t kLocalArenaResultMatchmakingVersion=64;
inline constexpr size_t kLocalArenaResultTeamIdentityBytes=1+2*4;
inline constexpr size_t kLocalArenaResultSettlementBytes=1;
inline constexpr size_t kLocalArenaResultJournalMax=1024;
inline constexpr size_t kLocalArenaResultRowBytes=kLocalArenaScoreIdentityBytes+24;
inline bool validLocalArenaMatchResult(const LocalArenaMatchResult& r) {
    if(!r.match||!r.profile||!r.map||r.map>10000||r.bracket>=16||
       (r.arenaSize!=2&&r.arenaSize!=3&&r.arenaSize!=5)||r.winner>2||
       r.rows.size()!=2u*r.arenaSize)return false;
    if(r.rated ? (!r.teamIds[0]||!r.teamIds[1]||r.teamIds[0]==r.teamIds[1]) :
                 (r.teamIds[0]||r.teamIds[1]))return false;
    if(!r.rated&&r.settled)return false;
    if(r.matchmakingCaptured ? (!r.rated||r.matchmakingRatings[0]>5000||r.matchmakingRatings[1]>5000) :
                             (r.matchmakingRatings[0]||r.matchmakingRatings[1]))return false;
    uint64_t previous=0;std::array<size_t,2> sides{};
    for(const auto& row:r.rows) {
        if(!validLocalArenaScoreIdentity(row.identity)||row.identity.guid<=previous||
           row.score.guid!=row.identity.guid||row.score.flagCaptures||row.score.flagReturns||row.score.bonusHonor||
           row.score.towersAssaulted||row.score.towersDefended||row.score.minesCaptured)return false;
        previous=row.identity.guid;++sides[row.identity.team];
    }
    return sides[0]==r.arenaSize&&sides[1]==r.arenaSize;
}
template<class Writer> bool writeLocalArenaMatchResult(Writer& w,const LocalArenaMatchResult& r,
                                                       uint8_t version=kLocalArenaResultTeamIdsVersion) {
    if(!validLocalArenaMatchResult(r)||
       (version<kLocalArenaResultMatchmakingVersion&&r.matchmakingCaptured))return false;
    w.u64(r.match);w.u32(r.profile);w.u32(r.map);w.u8(r.bracket);w.u8(r.arenaSize);w.u8(r.winner);w.u8(uint8_t(r.rows.size()));
    for(const auto& row:r.rows) {
        const auto& i=row.identity;const auto& s=row.score;
        w.u64(i.guid);w.name(i.name);w.u8(i.team);w.u8(i.classId);w.u8(i.race);
        w.u64(s.damageDone);w.u64(s.healingDone);w.u32(s.killingBlows);w.u32(s.deaths);
    }
    if(version>=kLocalArenaResultTeamIdsVersion) {
        w.u8(r.rated?1:0);w.u32(r.teamIds[0]);w.u32(r.teamIds[1]);
    }
    if(version>=kLocalArenaResultSettlementVersion)w.u8(r.settled?1:0);
    if(version>=kLocalArenaResultMatchmakingVersion) {
        w.u8(r.matchmakingCaptured?1:0);
        w.u32(r.matchmakingRatings[0]);w.u32(r.matchmakingRatings[1]);
    }
    return true;
}
template<class Reader> bool readLocalArenaMatchResult(Reader& r,LocalArenaMatchResult& out,
                                                      uint8_t version=kLocalArenaResultTeamIdsVersion) {
    LocalArenaMatchResult result;result.match=r.u64();result.profile=r.u32();result.map=r.u32();
    result.bracket=r.u8();result.arenaSize=r.u8();result.winner=r.u8();const auto count=r.u8();
    if(count>10)return false;
    result.rows.reserve(count);
    for(unsigned n=0;n<count;++n) {
        LocalArenaScoreRow row;auto& i=row.identity;auto& s=row.score;
        i.guid=r.u64();i.name=r.name();i.team=r.u8();i.classId=r.u8();i.race=r.u8();
        s.guid=i.guid;s.damageDone=r.u64();s.healingDone=r.u64();s.killingBlows=r.u32();s.deaths=r.u32();
        result.rows.push_back(std::move(row));
    }
    if(version>=kLocalArenaResultTeamIdsVersion) {
        const auto rated=r.u8();if(rated>1)return false;result.rated=rated!=0;
        result.teamIds={r.u32(),r.u32()};
    }
    if(version>=kLocalArenaResultSettlementVersion) {
        const auto settled=r.u8();if(settled>1)return false;result.settled=settled!=0;
    }
    if(version>=kLocalArenaResultMatchmakingVersion) {
        const auto captured=r.u8();if(captured>1)return false;
        result.matchmakingCaptured=captured!=0;
        result.matchmakingRatings={r.u32(),r.u32()};
    }
    if(!r.valid||!validLocalArenaMatchResult(result))return false;
    out=std::move(result);return true;
}
inline bool validLocalArenaResultJournal(const std::vector<LocalArenaMatchResult>& rows) {
    if(rows.size()>kLocalArenaResultJournalMax)return false;
    uint64_t previous=0;for(const auto& row:rows)if(row.match<=previous||!validLocalArenaMatchResult(row))return false;else previous=row.match;
    return true;
}
inline bool validLocalArenaScoreIdentity(const LocalArenaScoreIdentity& i) {
    if(!i.guid||i.guid>0x0000ffffffffffffULL||i.name.empty()||i.name.size()>16||i.team>1||
       !i.classId||i.classId>11||i.classId==10||!i.race||i.race>11||i.race==9)return false;
    for(unsigned char c:i.name)if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return false;
    return true;
}
inline bool validLocalArenaScoreViewHeader(const LocalArenaScoreView& v,size_t rows) {
    const bool wsg=v.arenaSize==0&&v.map==489;
    const bool arathi=v.arenaSize==0&&(v.map==kLocalArathiBasinMap||v.map==566||v.map==30||v.map==607||v.map==628); // 4.904 EY, 4.910 AV, 4.944 SA, 4.950 IC score like Arathi Basin
    if(!v.owner||!v.match||!v.directorRevision||!v.profile||!v.map||v.map>10000||!v.instance||v.instance>65535||
       !v.positionRevision||v.bracket>=16||(!wsg&&!arathi&&v.arenaSize!=2&&v.arenaSize!=3&&v.arenaSize!=5)||
       (v.phase!=4&&v.phase!=5)||v.winner>2||(v.phase!=5&&v.winner!=2)||
       (wsg?(rows<10||rows>20):arathi?(rows<2||rows>kLocalArenaScoreMaxRows):
        (rows!=2u*v.arenaSize)))return false;
    if(v.rated&&(wsg||arathi||!v.arenaSize))return false;
    if(!v.rated)return std::all_of(v.teamNames.begin(),v.teamNames.end(),[](const auto& name){return name.empty();})&&
        v.teamRatingBefore==std::array<uint32_t,2>{}&&v.teamRatingAfter==std::array<uint32_t,2>{};
    for(size_t side=0;side<2;++side)
        if(!localArenaTeamNameValid(v.teamNames[side])||v.teamRatingBefore[side]>5000||v.teamRatingAfter[side]>5000)return false;
    return true;
}
inline bool validLocalArenaScoreView(const LocalArenaScoreView& v) {
    const bool wsg=v.arenaSize==0&&v.map==489;
    const bool arathi=v.arenaSize==0&&(v.map==kLocalArathiBasinMap||v.map==566||v.map==30||v.map==607||v.map==628); // 4.904 EY, 4.910 AV, 4.944 SA, 4.950 IC score like Arathi Basin
    if(!validLocalArenaScoreViewHeader(v,v.rows.size()))return false;
    uint64_t previous=0;bool owner=false;std::array<size_t,2> sides{};
    for(const auto& row:v.rows) {
        const auto& i=row.identity;
        if(!validLocalArenaScoreIdentity(i)||i.guid<=previous||row.score.guid!=i.guid||
           (!wsg&&!arathi&&(row.score.flagCaptures||row.score.flagReturns||row.score.bonusHonor))||
           (v.map!=30&&(row.score.towersAssaulted||row.score.towersDefended||row.score.minesCaptured)))return false; // 4.910
        previous=i.guid;owner|=i.guid==v.owner;++sides[i.team];
    }
    const bool topology=owner&&(wsg?(sides[0]>=5&&sides[0]<=10&&sides[1]>=5&&sides[1]<=10):
        arathi?(sides[0]>=1&&sides[0]<=40&&sides[1]>=1&&sides[1]<=40&&sides[0]==sides[1]):
        (sides[0]==v.arenaSize&&sides[1]==v.arenaSize));
    return topology;
}
inline bool localArenaScoreCurrent(const LocalArenaScoreView& score,const LocalBgOwnerView& bg,
                                   uint64_t owner,uint32_t map,uint32_t instance,uint32_t revision,bool loading) {
    if(loading||!validLocalArenaScoreView(score)||bg.owner!=owner||score.owner!=owner||
       score.map!=map||score.instance!=instance||score.positionRevision!=revision||score.directorRevision!=bg.revision||
       !validLocalBgOwnerView(bg)||bg.players.size()!=score.rows.size())return false;
    const auto slot=std::find_if(bg.slots.begin(),bg.slots.end(),[&](const auto& s){return s.match==score.match;});
    if(slot==bg.slots.end()||slot->profile!=score.profile||slot->map!=score.map||slot->instanceId!=score.instance||
       slot->bracket!=score.bracket||slot->arenaSize!=score.arenaSize||slot->phase!=score.phase||slot->winner!=score.winner||
       slot->rated!=score.rated)return false;
    for(const auto& row:score.rows)if(std::none_of(bg.players.begin(),bg.players.end(),[&](const auto& p){
        return p.guid==row.identity.guid&&p.team==row.identity.team&&p.accepted&&p.entered;
    }))return false;
    return true;
}
template<class Writer> bool writeLocalArenaScoreView(Writer& w,const LocalArenaScoreView& v) {
    if(!validLocalArenaScoreView(v)||v.rows.size()>20)return false; // Larger AB/AV boards use bounded pages.
    w.u64(v.owner);w.u64(v.match);w.u64(v.directorRevision);
    w.u32(v.profile);w.u32(v.map);w.u32(v.instance);w.u32(v.positionRevision);
    w.u8(v.bracket);w.u8(v.arenaSize);w.u8(v.phase);w.u8(v.winner);w.u8(uint8_t(v.rows.size()));
    for(const auto& row:v.rows) {
        const auto& i=row.identity;const auto& s=row.score;
        w.u64(i.guid);w.name(i.name);w.u8(i.team);w.u8(i.classId);w.u8(i.race);
        w.u64(s.damageDone);w.u64(s.healingDone);w.u32(s.killingBlows);w.u32(s.deaths);
        w.u32(s.flagCaptures);w.u32(s.flagReturns);
        w.u32(s.bonusHonor);
    }
    w.u8(v.rated?1:0);
    if(v.rated)for(size_t side=0;side<2;++side) {
        w.name(v.teamNames[side]);w.u32(v.teamRatingBefore[side]);w.u32(v.teamRatingAfter[side]);
    }
    return true;
}
template<class Reader> bool readLocalArenaScoreView(Reader& r,LocalArenaScoreView& out) {
    LocalArenaScoreView v;v.owner=r.u64();v.match=r.u64();v.directorRevision=r.u64();
    v.profile=r.u32();v.map=r.u32();v.instance=r.u32();v.positionRevision=r.u32();
    v.bracket=r.u8();v.arenaSize=r.u8();v.phase=r.u8();v.winner=r.u8();
    const auto count=r.u8();if(count>20)return false;
    for(unsigned n=0;n<count;++n) {
        LocalArenaScoreRow row;auto& i=row.identity;auto& s=row.score;
        i.guid=r.u64();i.name=r.name();i.team=r.u8();i.classId=r.u8();i.race=r.u8();
        s.guid=i.guid;s.damageDone=r.u64();s.healingDone=r.u64();s.killingBlows=r.u32();s.deaths=r.u32();
        s.flagCaptures=r.u32();s.flagReturns=r.u32();s.bonusHonor=r.u32();v.rows.push_back(std::move(row));
    }
    const auto rated=r.u8();if(rated>1)return false;v.rated=rated!=0;
    if(v.rated)for(size_t side=0;side<2;++side) {
        v.teamNames[side]=r.name();v.teamRatingBefore[side]=r.u32();v.teamRatingAfter[side]=r.u32();
    }
    if(!r.done()||!validLocalArenaScoreView(v))return false;
    out=std::move(v);return true;
}
} // namespace wowee::game
