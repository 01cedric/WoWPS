#pragma once
#include "game/local_battleground_snapshot.hpp"
#include <array>
#include <unordered_map>
namespace wowee::game {
// Dedicated live WSG projection; no Save56/Progress fields.
struct LocalWsgView {
    uint64_t owner=0,match=0,directorRevision=0;
    uint32_t profile=0,map=0,instance=0,positionRevision=0,remainingMs=0;
    uint8_t bracket=0,phase=0,winner=2;
    std::array<uint8_t,2> captures{},flags{};
    std::array<uint64_t,2> carriers{};
    uint32_t ownerPhaseMask=0,recentRemainingMs=0,recentDurationMs=0,assaultSpell=0;
    uint64_t ownerAuraApplication=0;
    bool operator==(const LocalWsgView&)const=default;
};
inline constexpr size_t kLocalWsgViewBytes=24+20+3+4+16+24;
static_assert(20+4+kLocalWsgViewBytes<=1400);
inline bool validLocalWsgView(const LocalWsgView& v) {
    if(!v.owner||v.owner>0x0000ffffffffffffULL||!v.directorRevision)return false;
    if(!v.match)return !v.profile&&!v.map&&!v.instance&&!v.positionRevision&&!v.remainingMs&&
        !v.bracket&&!v.phase&&v.winner==2&&v.captures==std::array<uint8_t,2>{}&&
        v.flags==std::array<uint8_t,2>{}&&v.carriers==std::array<uint64_t,2>{}&&
        !v.ownerPhaseMask&&!v.recentRemainingMs&&!v.recentDurationMs&&!v.assaultSpell&&!v.ownerAuraApplication;
    if(!v.profile||v.map!=489||!v.instance||v.instance>65535||!v.positionRevision||
       !v.ownerPhaseMask||v.bracket>=16||v.phase<3||v.phase>5||v.winner>2||(v.phase!=5&&v.winner!=2)||
       v.remainingMs>1500000||v.captures[0]>3||v.captures[1]>3||
       (v.captures[0]==3&&v.captures[1]==3)||
       (v.phase!=5&&(v.captures[0]==3||v.captures[1]==3)))return false;
    if(v.phase==3&&(v.captures[0]||v.captures[1]||v.remainingMs!=1500000))return false;
    if(v.phase==4&&!v.remainingMs)return false;
    if(v.phase==5&&v.winner<2&&v.captures[1-v.winner]>v.captures[v.winner])return false;
    if(v.phase==5&&((v.captures[0]==3&&v.winner!=0)||
                   (v.captures[1]==3&&v.winner!=1)))return false;
    for(size_t side=0;side<2;++side) {
        if(v.flags[side]<1||v.flags[side]>4||(v.flags[side]==2)!=bool(v.carriers[side])||
           v.carriers[side]>0x0000ffffffffffffULL||
           (v.phase==5&&(v.flags[side]!=4||v.carriers[side]))||
           (v.phase==3&&(v.flags[side]!=1||v.carriers[side])))return false;
    }
    const bool carrying=v.carriers[0]==v.owner||v.carriers[1]==v.owner;
    if(v.recentRemainingMs>v.recentDurationMs||v.recentDurationMs>60000||
       bool(v.recentRemainingMs)!=bool(v.recentDurationMs)||
       (carrying&&v.recentRemainingMs)||
       bool(v.ownerAuraApplication)!=bool(carrying||v.recentRemainingMs)||
       (v.phase!=4&&(v.recentRemainingMs||v.assaultSpell||v.ownerAuraApplication))||
       (v.assaultSpell&&v.assaultSpell!=46392&&v.assaultSpell!=46393))return false;
    if(v.assaultSpell&&(!carrying||
       (v.flags[0]!=2&&v.flags[0]!=3)||(v.flags[1]!=2&&v.flags[1]!=3)))return false;
    return !v.carriers[0]||v.carriers[0]!=v.carriers[1];
}
inline bool localWsgCurrent(const LocalWsgView& v,const LocalBgOwnerView& bg,
    uint64_t owner,uint32_t map,uint32_t world,uint32_t revision,bool loading,uint32_t phaseMask=0) {
    if(loading||!v.match||!validLocalWsgView(v)||!validLocalBgOwnerView(bg)||
       v.owner!=owner||bg.owner!=owner||v.directorRevision!=bg.revision||
       v.map!=map||v.instance!=world||v.positionRevision!=revision||
       (phaseMask&&v.ownerPhaseMask!=phaseMask))return false;
    const auto slot=std::find_if(bg.slots.begin(),bg.slots.end(),[&](const auto& s){return s.match==v.match;});
    if(slot==bg.slots.end()||slot->rated||slot->arenaSize||slot->profile!=v.profile||
       slot->map!=v.map||slot->instanceId!=v.instance||slot->bracket!=v.bracket||
       slot->phase!=v.phase||slot->winner!=v.winner)return false;
    if(std::none_of(bg.players.begin(),bg.players.end(),[&](const auto& p){return p.guid==owner&&p.accepted&&p.entered;}))return false;
    for(size_t side=0;side<2;++side)if(v.carriers[side]&&
       std::none_of(bg.players.begin(),bg.players.end(),[&](const auto& p){
           return p.guid==v.carriers[side]&&p.team==1-side&&p.accepted&&p.entered;
       }))return false;
    return true;
}
template<class Writer> bool writeLocalWsgView(Writer& w,const LocalWsgView& v) {
    if(!validLocalWsgView(v))return false;
    w.u64(v.owner);w.u64(v.match);w.u64(v.directorRevision);
    w.u32(v.profile);w.u32(v.map);w.u32(v.instance);w.u32(v.positionRevision);w.u32(v.remainingMs);
    w.u8(v.bracket);w.u8(v.phase);w.u8(v.winner);
    for(auto n:v.captures)w.u8(n);for(auto n:v.flags)w.u8(n);for(auto guid:v.carriers)w.u64(guid);
    w.u32(v.ownerPhaseMask);w.u32(v.recentRemainingMs);w.u32(v.recentDurationMs);w.u32(v.assaultSpell);
    w.u64(v.ownerAuraApplication);
    return true;
}
template<class Reader> bool readLocalWsgView(Reader& r,LocalWsgView& out) {
    LocalWsgView v;v.owner=r.u64();v.match=r.u64();v.directorRevision=r.u64();
    v.profile=r.u32();v.map=r.u32();v.instance=r.u32();v.positionRevision=r.u32();v.remainingMs=r.u32();
    v.bracket=r.u8();v.phase=r.u8();v.winner=r.u8();
    for(auto& n:v.captures)n=r.u8();for(auto& n:v.flags)n=r.u8();for(auto& guid:v.carriers)guid=r.u64();
    v.ownerPhaseMask=r.u32();v.recentRemainingMs=r.u32();v.recentDurationMs=r.u32();v.assaultSpell=r.u32();
    v.ownerAuraApplication=r.u64();
    if(!r.done()||!validLocalWsgView(v))return false;
    out=v;return true;
}
inline std::unordered_map<uint32_t,uint32_t> localWsgWorldStates(const LocalWsgView& v) {
    if(!v.match||!validLocalWsgView(v))return {};
    // Named ownership follows FillInitialWorldStates consistently. Internal
    // Waiting has source-visible base1, although flag objects remain hidden.
    const auto state=[&](size_t side){return uint32_t(v.flags[side]==4?1:v.flags[side]);};
    return {{1581,v.captures[0]},{1582,v.captures[1]},{1601,3},
            {2339,state(0)},{2338,state(1)},
            {4247,v.phase==4?1u:0u},{4248,1+v.remainingMs/60000}};
}
} // namespace wowee::game
