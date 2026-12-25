#pragma once
#include "game/local_gameplay.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace wowee::game {
// Presentation events are not persistent object state. They are session-local,
// ordered, retransmitted until ACK, and bounded in both memory and age.
struct LocalGoAnimationContext {
    uint32_t map=0,instance=0,revision=0,phase=0;
    bool operator==(const LocalGoAnimationContext&) const = default;
};
inline LocalGoAnimationContext localGoAnimationContext(const LocalRealmPlayer& p) {
    return {p.mapId,p.instanceId,p.positionRevision,p.phaseMask};
}
struct LocalGoAnimationDelivery {
    uint32_t sequence=0;
    LocalGoAnimationContext context;
    LocalGameObjectAnimation cue;
    double expires=0,lastSent=-1;
};
inline constexpr size_t kLocalGoAnimationQueueLimit=256;
inline constexpr double kLocalGoAnimationLifetime=5, kLocalGoAnimationRetry=.2;
inline bool localGoAnimationSequenceNewer(uint32_t a,uint32_t b) {
    return a&&(!b||int32_t(a-b)>0);
}
class LocalGoAnimationOutbox {
    uint32_t serial_=0;
    std::vector<LocalGoAnimationDelivery> rows_;
public:
    size_t size() const {return rows_.size();}
    void clear(){rows_.clear();}
    void discardFront(){if(!rows_.empty())rows_.erase(rows_.begin());}
    void prune(const LocalGoAnimationContext& context,double now) {
        std::erase_if(rows_,[&](const auto& row){return row.context!=context||row.expires<=now;});
    }
    bool enqueue(const LocalGoAnimationContext& context,const LocalGameObjectAnimation& cue,double now) {
        prune(context,now);
        if(!std::isfinite(now)||!cue.objectId||!cue.remainingMs||cue.remainingMs>5000||cue.mapId!=context.map||cue.instanceId!=context.instance||
           rows_.size()>=kLocalGoAnimationQueueLimit)return false;
        if(!++serial_)++serial_;
        rows_.push_back({serial_,context,cue,now+double(cue.remainingMs)/1000,-1});return true;
    }
    LocalGoAnimationDelivery* front(const LocalGoAnimationContext& context,double now) {
        prune(context,now);return rows_.empty()?nullptr:&rows_.front();
    }
    bool acknowledge(uint32_t sequence,const LocalGoAnimationContext& context) {
        if(rows_.empty()||rows_.front().sequence!=sequence||rows_.front().context!=context||rows_.front().lastSent<0)return false;
        rows_.erase(rows_.begin());return true;
    }
};
// Receiver IDs survive travel/phase clears, but not replacement of Impl on a
// new session. Otherwise an ACK-lost packet could replay after travelling back.
class LocalGoAnimationInbox {
    uint32_t received_=0;
    std::vector<LocalGoAnimationDelivery> rows_;
public:
    uint32_t received() const {return received_;}
    size_t size() const {return rows_.size();}
    void clear(){rows_.clear();} // keep the same session's replay floor
    void prune(const LocalGoAnimationContext& context,double now) {
        std::erase_if(rows_,[&](const auto& row){return row.context!=context||row.expires<=now;});
    }
    // Validate packet, session, context and object metadata before calling.
    // Repeated IDs are acknowledged without producing a second presentation.
    bool receive(LocalGoAnimationDelivery row,const LocalGoAnimationContext& context,double now) {
        prune(context,now);
        if(!row.sequence||row.context!=context||row.cue.mapId!=context.map||row.cue.instanceId!=context.instance||
           !row.cue.objectId||!row.cue.remainingMs||row.cue.remainingMs>5000||!std::isfinite(now))return false;
        if(!localGoAnimationSequenceNewer(row.sequence,received_))return true;
        if(rows_.size()>=kLocalGoAnimationQueueLimit)return false;
        row.expires=now+double(row.cue.remainingMs)/1000;row.lastSent=-1;
        rows_.push_back(row);received_=row.sequence;return true;
    }
    // Readiness may depend on an atomically assembled object deck or renderer.
    template<class Ready>
    std::vector<LocalGameObjectAnimation> take(const LocalGoAnimationContext& context,double now,Ready ready) {
        prune(context,now);std::vector<LocalGameObjectAnimation> out;
        for(auto it=rows_.begin();it!=rows_.end();) {
            if(!ready(it->cue)){++it;continue;}
            auto cue=it->cue;cue.remainingMs=uint32_t(std::min(5000.0,std::ceil((it->expires-now)*1000)));
            out.push_back(cue);it=rows_.erase(it);
        }
        return out;
    }
};
enum class LocalGoAnimationPresentation {Discard,Wait,Play};
inline LocalGoAnimationPresentation localGoAnimationPresentation(
    const LocalGoAnimationContext& cue,const LocalGoAnimationContext& current,
    double deadline,double now,bool present,bool spawned,bool callbackReady) {
    if(cue!=current||!std::isfinite(deadline)||!std::isfinite(now)||deadline<=now)
        return LocalGoAnimationPresentation::Discard;
    return present&&spawned&&callbackReady?LocalGoAnimationPresentation::Play:LocalGoAnimationPresentation::Wait;
}
}
