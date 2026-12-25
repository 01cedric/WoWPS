#pragma once
#include "game/local_battleground_snapshot.hpp"
namespace wowee::game {
// Small, separate live RAM projection. No ownerProgress/Save56 layout change.
struct LocalBgSpiritView {
    uint64_t owner=0,match=0,guide=0,directorRevision=0;
    uint32_t map=0,instance=0,positionRevision=0,remainingMs=0;
    bool queued=false;
    uint32_t requestId=0;
    bool operator==(const LocalBgSpiritView&) const=default;
};
struct LocalBgSpiritRequest {
    uint64_t match=0,guide=0,directorRevision=0;
    uint32_t map=0,instance=0,positionRevision=0;
    bool queue=false;
    uint32_t requestId=0;
    bool operator==(const LocalBgSpiritRequest&) const=default;
};
inline constexpr size_t kLocalBgSpiritRequestBytes=41,kLocalBgSpiritViewBytes=53;
inline bool validLocalBgSpiritRequest(const LocalBgSpiritRequest& r) {
    return r.requestId&&r.match&&r.directorRevision&&(r.map==489||r.map==529||r.map==566||r.map==30||r.map==607||r.map==628)&&r.instance&&r.instance<=65535&&r.positionRevision&&
        (r.guide>>48)==0xf130&&((r.guide>>32)&0xffff)==r.instance&&(r.guide&0xffffffffu);
}
inline bool validLocalBgSpiritView(const LocalBgSpiritView& v) {
    if(!v.owner||!v.directorRevision||!v.requestId)return false;
    if(!v.match)return !v.guide&&!v.map&&!v.instance&&!v.positionRevision&&!v.remainingMs&&!v.queued;
    return validLocalBgSpiritRequest({v.match,v.guide,v.directorRevision,v.map,v.instance,v.positionRevision,false,v.requestId})&&
        v.remainingMs<=3600000;
}
inline bool localBgSpiritCurrent(const LocalBgSpiritView& v,const LocalBgOwnerView& bg,
        uint64_t owner,uint32_t map,uint32_t instance,uint32_t revision,bool loading,bool dead,bool ghost) {
    if(loading||!dead||!ghost||!v.match||!validLocalBgSpiritView(v)||!validLocalBgOwnerView(bg)||
       bg.owner!=owner||v.owner!=owner||v.directorRevision!=bg.revision||
       v.map!=map||v.instance!=instance||v.positionRevision!=revision)return false;
    const auto slot=std::find_if(bg.slots.begin(),bg.slots.end(),[&](const auto& s){return s.match==v.match;});
    return slot!=bg.slots.end()&&slot->phase==4&&!slot->arenaSize&&!slot->rated&&slot->map==v.map&&slot->instanceId==v.instance&&
        std::any_of(bg.players.begin(),bg.players.end(),[&](const auto& p){return p.guid==owner&&p.accepted&&p.entered;});
}
template<class Writer> bool writeLocalBgSpiritRequest(Writer& w,const LocalBgSpiritRequest& r) {
    if(!validLocalBgSpiritRequest(r))return false;
    w.u64(r.match);w.u64(r.guide);w.u64(r.directorRevision);
    w.u32(r.map);w.u32(r.instance);w.u32(r.positionRevision);w.u8(r.queue?1:0);w.u32(r.requestId);return true;
}
template<class Reader> bool readLocalBgSpiritRequest(Reader& r,LocalBgSpiritRequest& out) {
    LocalBgSpiritRequest v;v.match=r.u64();v.guide=r.u64();v.directorRevision=r.u64();
    v.map=r.u32();v.instance=r.u32();v.positionRevision=r.u32();const auto op=r.u8();v.queue=op==1;
    v.requestId=r.u32();
    if(op>1||!r.done()||!validLocalBgSpiritRequest(v))return false;
    out=v;return true;
}
template<class Writer> bool writeLocalBgSpiritView(Writer& w,const LocalBgSpiritView& v) {
    if(!validLocalBgSpiritView(v))return false;
    w.u64(v.owner);w.u64(v.match);w.u64(v.guide);w.u64(v.directorRevision);
    w.u32(v.map);w.u32(v.instance);w.u32(v.positionRevision);w.u32(v.remainingMs);w.u8(v.queued?1:0);w.u32(v.requestId);return true;
}
template<class Reader> bool readLocalBgSpiritView(Reader& r,LocalBgSpiritView& out) {
    LocalBgSpiritView v;v.owner=r.u64();v.match=r.u64();v.guide=r.u64();v.directorRevision=r.u64();
    v.map=r.u32();v.instance=r.u32();v.positionRevision=r.u32();v.remainingMs=r.u32();const auto queued=r.u8();v.queued=queued==1;
    v.requestId=r.u32();
    if(queued>1||!r.done()||!validLocalBgSpiritView(v))return false;
    out=v;return true;
}
} // namespace wowee::game
