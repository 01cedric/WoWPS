#include "game/local_human_melee_amount.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace wowee::game;
int main() {
    auto hit=localHumanMeleeAfterArmor(101,80,LocalMeleeOutcome::Hit,0,0);
    assert(hit.beforeBlock==80&&hit.beforeAbsorb==80&&hit.clean==21&&!hit.blocked);
    auto critical=localHumanMeleeAfterArmor(101,80,LocalMeleeOutcome::Critical,0,0);
    assert(critical.beforeBlock==160&&critical.beforeAbsorb==160&&critical.clean==21);
    critical=localHumanMeleeAfterArmor(101,80,LocalMeleeOutcome::Critical,0,5);
    assert(critical.beforeAbsorb==129&&critical.clean==52);
    auto block=localHumanMeleeAfterArmor(100,40,LocalMeleeOutcome::Block,20,5);
    assert(block.beforeBlock==40&&block.blocked==20&&block.beforeAbsorb==18&&block.clean==82);
    block=localHumanMeleeAfterArmor(100,40,LocalMeleeOutcome::Block,100,5);
    assert(block.blocked==40&&!block.beforeAbsorb&&block.clean==100);
    for(auto outcome:{LocalMeleeOutcome::Dodge,LocalMeleeOutcome::Parry}) {
        auto avoided=localHumanMeleeAfterArmor(100,40,outcome,0,5);
        assert(!avoided.beforeBlock&&!avoided.beforeAbsorb&&avoided.clean==40);
    }
    for(auto outcome:{LocalMeleeOutcome::Miss,LocalMeleeOutcome::Immune,LocalMeleeOutcome::Resist,
                     LocalMeleeOutcome::Glancing,LocalMeleeOutcome::Crushing}) {
        const auto denied=localHumanMeleeAfterArmor(100,40,outcome,0,5);
        assert(!denied.beforeBlock&&!denied.beforeAbsorb&&!denied.clean);
    }
    assert(!localHumanMeleeAfterArmor(100,101,LocalMeleeOutcome::Hit,0,0).beforeAbsorb);
    assert(!localHumanMeleeAfterArmor(100,80,LocalMeleeOutcome::Hit,0,-1).beforeAbsorb);
    assert(!localHumanMeleeAfterArmor(100,80,LocalMeleeOutcome::Hit,0,std::numeric_limits<float>::quiet_NaN()).beforeAbsorb);
    std::cout<<"PASS human armor-before-critical, block-before-resilience, integer caps and avoided clean damage; not actual victim producer/hardware acceptance\n";
}
