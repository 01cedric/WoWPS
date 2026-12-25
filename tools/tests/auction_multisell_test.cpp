// 4.1930 the auction multisell's steps (auction_multisell.hpp), as Blizzard_AuctionUI's progress bar reads them.
#include "game/auction_multisell.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
using S = AuctionMultisell::Step;
int main() {
    AuctionMultisell m;
    m.start(2589, 20, 1, 100, 200, 720);
    assert(!m.active && m.onResult(0, 0) == S::Ignore);                      // one stack is a plain post
    m.start(2589, 20, 3, 100, 200, 720);
    assert(m.active && m.total == 3);
    assert(m.onResult(2, 0) == S::Ignore);                                   // a bid's answer is not a post's
    assert(m.onResult(0, 0) == S::PostNext && m.created == 1);
    assert(m.onResult(0, 0) == S::PostNext && m.created == 2);
    assert(m.onResult(0, 0) == S::Done && m.created == 3 && !m.active);      // UPDATE(3, 3) hides the block
    m.start(2589, 20, 3, 100, 200, 720);
    assert(m.onResult(0, 0) == S::PostNext && m.onResult(0, 8) == S::Failed && !m.active);   // a refused post
    m.start(2589, 20, 4, 100, 200, 720);
    assert(m.abort() && !m.abort() && m.onResult(0, 0) == S::Ignore);        // CancelSell / the window closing
    std::cout << "PASS auction multisell: start, one post per answer, done at the total, failure and abort" << std::endl;
}
