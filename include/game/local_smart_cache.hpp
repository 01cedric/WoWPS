#pragma once
#include <array>
#include <cstdint>

namespace wowee::game {
// Script ranges are immutable. Spell admission depends on the active realm
// and is reused only inside one simulation step. Neither targets, phases nor
// timers are shared between creatures. Negative GUID owners stay distinct.
template<class Range>
class LocalSmartCache {
    struct Entry {
        int64_t owner=0;
        Range rows{};
        uint32_t epoch=0;
        bool initialized=false;
        bool admitted=false;
    };
    std::array<Entry,512> entries_{};
    uint32_t epoch_=0;
    bool active_=false;

    template<class Lookup>
    Entry& find(int64_t owner,Lookup lookup) {
        auto& e=entries_[static_cast<uint64_t>(owner)%entries_.size()];
        if(!e.initialized || e.owner!=owner) e={owner,lookup(owner),0,true,false};
        return e;
    }
public:
    struct Step {
        LocalSmartCache& cache;
        bool previous;
        explicit Step(LocalSmartCache& c):cache(c),previous(c.active_) {
            if(!++cache.epoch_) {
                for(auto& e:cache.entries_)e.epoch=0;
                ++cache.epoch_;
            }
            cache.active_=true;
        }
        ~Step(){cache.active_=previous;}
        Step(const Step&)=delete;
        Step& operator=(const Step&)=delete;
    };
    template<class Lookup>
    Range rows(int64_t owner,Lookup lookup) {
        return find(owner,lookup).rows;
    }
    template<class Lookup,class Validate>
    bool usable(int64_t owner,Lookup lookup,Validate validate) {
        auto& entry=find(owner,lookup);
        if(!active_)return validate(entry.rows);
        if(entry.epoch!=epoch_) {
            const auto range=entry.rows;
            const bool result=validate(range);
            // Nested lookups may replace the slot.
            if(entry.owner==owner){entry.admitted=result;entry.epoch=epoch_;}
            return result;
        }
        return entry.admitted;
    }
};
}
