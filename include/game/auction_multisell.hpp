#pragma once
// P19 auction multisell: StartAuction(minBid, buyout, runTime, stackSize, numStacks) with numStacks > 1 posts
// numStacks auctions of stackSize each, one CMSG_AUCTION_SELL_ITEM at a time, the next after the server's
// SMSG_AUCTION_COMMAND_RESULT for the previous (AC HandleAuctionSellItem answers each with AUCTION_SELL_ITEM, error 0
// on success). Blizzard_AuctionUI.lua:1138-1161 follows it: AUCTION_MULTISELL_START (numStacks) shows the progress
// bar, AUCTION_MULTISELL_UPDATE (created, total) moves it and hides the block when created == total,
// AUCTION_MULTISELL_FAILURE takes it down. A refused post, or no further stack of the item to post, fails the rest.
#include <cstdint>

namespace wowee::game {

struct AuctionMultisell {
    enum class Step : uint8_t { Ignore, PostNext, Done, Failed };
    bool active = false;
    uint32_t itemId = 0, stackSize = 0, total = 0, created = 0, bid = 0, buyout = 0, duration = 0;

    void start(uint32_t item, uint32_t stack, uint32_t count, uint32_t minBid, uint32_t buy, uint32_t minutes) {
        active = count > 1; itemId = item; stackSize = stack; total = count; created = 0;
        bid = minBid; buyout = buy; duration = minutes;
    }
    /// The server's answer to one post (action 0 is AUCTION_SELL_ITEM); what to do next.
    Step onResult(uint32_t action, uint32_t error) {
        if (!active || action != 0) return Step::Ignore;
        if (error != 0) { active = false; return Step::Failed; }
        ++created;
        if (created >= total) { active = false; return Step::Done; }
        return Step::PostNext;
    }
    /// Abandon the rest (CancelSell, the auction house closing, no stack left to post).
    bool abort() { const bool was = active; active = false; return was; }
};

} // namespace wowee::game
