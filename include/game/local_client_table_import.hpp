#pragma once

#include "game/local_gameplay.hpp"
#include "pipeline/dbc_loader.hpp"
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <utility>
#include <vector>

namespace wowee::game {

// Do not choose between conflicting records by file order. The authority
// receives only unambiguous IDs, in the same order on every peer.
template<class Row, class Reject>
void localUniqueClientRows(std::vector<Row>& rows, Reject reject, uint32_t Row::* key=&Row::id) {
    std::sort(rows.begin(),rows.end(),[key](const Row& a,const Row& b){return a.*key<b.*key;});
    size_t out=0;
    for(size_t i=0;i<rows.size();) {
        const auto id=rows[i].*key;
        size_t end=i+1;
        while(end<rows.size() && rows[end].*key==id)++end;
        if(!id || end!=i+1) reject(id,!id?"zero ID":"duplicate ID");
        else {
            if(i!=out)rows[out]=std::move(rows[i]);
            ++out;
        }
        i=end;
    }
    rows.resize(out);
}

// Optional spillover data must not override a valid base standing.
template<class Reject>
void localPrepareReputationRows(std::vector<LocalFactionReputationBase>& rows, Reject reject) {
    localUniqueClientRows(rows,reject,&LocalFactionReputationBase::factionId);
    rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const auto& row) {
        for(const auto value:row.base) {
            if(value < -42000 || value > 42999) {
                reject(row.factionId,"invalid base reputation");
                return true;
            }
        }
        return false;
    }),rows.end());
    for(auto& row:rows) {
        if(row.parent==row.factionId || !std::isfinite(row.spilloverRateIn) ||
           !std::isfinite(row.spilloverRateOut) || std::abs(row.spilloverRateIn)>100.f ||
           std::abs(row.spilloverRateOut)>100.f || row.spilloverMaxRankIn>7) {
            reject(row.factionId,"invalid spillover disabled");
            row.parent=0;
            row.spilloverRateIn=row.spilloverRateOut=0;
            row.spilloverMaxRankIn=0;
        }
    }
}

struct LocalVendorCosts {
    std::vector<LocalItemExtendedCost> rows;
    uint32_t ignoredCounts=0;
};

// Build 12340 stores the five item IDs separately from the five quantities.
// Only the item ID activates a slot. Some unused slots still contain a 1.
template<class Reject>
LocalVendorCosts importClientVendorCosts(const pipeline::DBCFile& dbc, Reject reject) {
    LocalVendorCosts result;
    const auto fields=dbc.getFieldCount();
    if(!dbc.isLoaded() || (fields!=15 && fields!=16) || dbc.getRecordSize()!=4*fields) {
        reject(0,"unsupported layout");
        return result;
    }
    if(dbc.getRecordCount()>8192) {
        reject(0,"row limit");
        return result;
    }
    auto& rows=result.rows;
    rows.reserve(dbc.getRecordCount());
    for(uint32_t i=0;i<dbc.getRecordCount();++i) {
        auto& cost=rows.emplace_back();
        cost.id=dbc.getUInt32(i,0);
        cost.honorPoints=dbc.getUInt32(i,1);
        cost.arenaPoints=dbc.getUInt32(i,2);
        cost.arenaSlot=dbc.getUInt32(i,3);
        cost.personalRating=dbc.getUInt32(i,14);
        for(uint32_t k=0;k<cost.items.size();++k) {
            cost.items[k]=dbc.getUInt32(i,4+k);
            const auto count=dbc.getUInt32(i,9+k);
            if(cost.items[k])cost.counts[k]=count;
            else if(count)++result.ignoredCounts;
        }
    }
    localUniqueClientRows(rows,reject);
    // Exclude the whole offer if any active requirement is unusable. Never
    // turn a damaged currency or token requirement into a free purchase.
    const auto problem=[](const LocalItemExtendedCost& cost)->const char* {
        if(cost.honorPoints>75000)return "honor";
        if(cost.arenaPoints>10000)return "arena points";
        if(cost.arenaSlot>3)return "arena slot";
        if(cost.personalRating>5000)return "arena rating";
        bool priced=cost.honorPoints || cost.arenaPoints || cost.personalRating;
        for(size_t k=0;k<cost.items.size();++k) {
            const auto id=cost.items[k];
            if(!id)continue;
            if(!cost.counts[k] || cost.counts[k]>10000)return "token count";
            for(size_t j=0;j<k;++j)if(cost.items[j]==id)return "repeated token";
            priced=true;
        }
        return priced ? nullptr : "no requirements";
    };
    rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const auto& row) {
        if(const char* reason=problem(row)) {reject(row.id,reason);return true;}
        return false;
    }),rows.end());
    return result;
}

} // namespace wowee::game
