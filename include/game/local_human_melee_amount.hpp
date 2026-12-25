#pragma once
#include "game/local_human_ratings.hpp"
#include "game/local_melee.hpp"
namespace wowee::game {
struct LocalHumanMeleeAmount {
    uint32_t beforeBlock=0,blocked=0,beforeAbsorb=0,clean=0;
};
// Pinned Unit.cpp CalculateMeleeDamage: victim bonuses/armor first, then the
// roll's critical or block, then successive integer resilience reductions.
// cleanDamage for dodge/parry is the armored amount, not the raw weapon roll.
inline LocalHumanMeleeAmount localHumanMeleeAfterArmor(uint32_t beforeArmor,uint32_t armored,
        LocalMeleeOutcome outcome,uint32_t blockValue,float resilience) {
    LocalHumanMeleeAmount amount;
    if(!std::isfinite(resilience)||resilience<0||beforeArmor>1000000||armored>beforeArmor)return amount;
    if(outcome==LocalMeleeOutcome::Miss||outcome==LocalMeleeOutcome::Immune||outcome==LocalMeleeOutcome::Resist)
        return amount;
    if(outcome==LocalMeleeOutcome::Dodge||outcome==LocalMeleeOutcome::Parry) {
        amount.clean=armored;return amount;
    }
    if(outcome!=LocalMeleeOutcome::Hit&&outcome!=LocalMeleeOutcome::Critical&&outcome!=LocalMeleeOutcome::Block)
        return amount; // Human-vs-human never receives creature glancing/crushing outcomes.
    amount.clean=beforeArmor-armored;
    amount.beforeBlock=outcome==LocalMeleeOutcome::Critical?armored*2:armored;
    amount.blocked=outcome==LocalMeleeOutcome::Block?std::min(amount.beforeBlock,blockValue):0;
    const auto remaining=amount.beforeBlock-amount.blocked;
    amount.beforeAbsorb=localHumanResilienceDamage(remaining,resilience,outcome==LocalMeleeOutcome::Critical);
    amount.clean+=amount.blocked+remaining-amount.beforeAbsorb;
    return amount;
}
} // namespace wowee::game
