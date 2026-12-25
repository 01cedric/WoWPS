#pragma once
#include "pipeline/dbc_loader.hpp"
#include <array>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>

namespace wowee::game {
// AC4e80596 DBCStructure/DBCfmt and NPCHandler::HandleBuyStableSlot.
// Prices are supplied client data, never WSTC presets or inferred level gates.
// Missing data must disable purchasing, not silently grant free slots.
struct LocalStableSlotPrices {
    std::array<std::optional<uint32_t>,4> prices{};
    bool complete() const {
        for(const auto& price:prices)if(!price)return false;
        return true;
    }
    std::optional<uint32_t> nextPrice(uint32_t purchasedSlots) const {
        if(!complete()||purchasedSlots>=prices.size())return std::nullopt;
        return prices[purchasedSlots];
    }
    bool operator==(const LocalStableSlotPrices&) const = default;
};
inline bool importClientStableSlotPrices(const pipeline::DBCFile* source,
    LocalStableSlotPrices& result,std::string& error) {
    if(!source||!source->isLoaded()||source->getFieldCount()!=2||source->getRecordSize()!=8) {
        error="Missing or unsupported StableSlotPrices.dbc Slot/Price layout";return false;
    }
    LocalStableSlotPrices staged;
    std::unordered_set<uint32_t> ids;
    for(uint32_t row=0;row<source->getRecordCount();++row) {
        const auto slot=source->getUInt32(row,0);
        if(!ids.insert(slot).second) {
            error="Duplicate StableSlotPrices.dbc slot ID";return false;
        }
        if(slot>=1&&slot<=4)staged.prices[slot-1]=source->getUInt32(row,1);
    }
    if(!staged.complete()) {
        error="Missing StableSlotPrices.dbc purchasable slot ID 1..4";return false;
    }
    result=std::move(staged);error.clear();return true;
}
}
