#pragma once
#include "game/local_forms.hpp"
#include "game/local_regeneration_rates.hpp"
#include "game/local_stand_state.hpp"
#include "game/local_runic_power.hpp"
#include <algorithm>
#include <cmath>
namespace wowee::game {
inline void addLocalResourceCredit(uint32_t& amount,uint32_t capacity,uint32_t& remainder,uint64_t milliCredit){
    if(amount>=capacity){amount=capacity;remainder=0;return;}
    milliCredit+=remainder;
    amount=uint32_t(std::min(uint64_t(capacity),uint64_t(amount)+milliCredit/1000));
    remainder=amount==capacity?0:uint32_t(milliCredit%1000);
}
inline uint64_t localRegenMilliRate(double rate){
    return std::isfinite(rate)&&rate>0?uint64_t(std::llround(std::min(rate,1000000.0)*1000)):0;
}
inline void discardLocalFullRegenerationCredit(LocalRealmPlayer& p){
    if(p.resourceType!=LocalResourceType::RunicPower||p.mana>=p.maxMana)p.runicPowerTenths=0;
    if(p.mana>=p.maxMana)p.resourceRegenRemainder=0;
    const bool hiddenMana=p.classId==11&&p.formSpellId&&p.resourceType!=LocalResourceType::Mana;
    if(hiddenMana&&p.druidMana>=p.druidManaCapacity)p.druidManaRemainder=0;
    // The fine carry belongs to caster mana even while energy/rage is shown.
    // Item use, healing and pool recalculation can fill it between regen calls.
    const bool fullMana=hiddenMana?p.druidMana>=p.druidManaCapacity:
        p.resourceType==LocalResourceType::Mana&&p.mana>=p.maxMana;
    if(fullMana){
        p.manaRegenSubMilli=0;
        for(auto& aura:p.statAuras)aura.manaRegenRemainder=0;
    }
}
inline bool advanceLocalRegeneration(LocalRealmPlayer& p,uint32_t elapsedMs,bool combat,const LocalRegenerationRates& rates){
    const auto oldMana=p.mana,oldHealth=p.health,oldDelay=p.manaRegenDelayMs,oldRemainder=p.resourceRegenRemainder;
    const auto oldHidden=p.druidMana,oldHiddenRemainder=p.druidManaRemainder;
    const auto oldRunicTenths=p.runicPowerTenths;
    if(p.dead||!p.health){
        p.manaRegenDelayMs=p.resourceRegenRemainder=p.druidManaRemainder=0;
        p.regenerationTickMs=p.manaRegenSubMilli=0;
        p.runicPowerTenths=0;
        for(auto& aura:p.statAuras)aura.manaRegenRemainder=0;
        return oldDelay||oldRemainder||oldHiddenRemainder||oldRunicTenths;
    }
    const bool hiddenMana=p.classId==11&&p.formSpellId&&p.resourceType!=LocalResourceType::Mana;
    const auto delayed=std::min(elapsedMs,p.manaRegenDelayMs);p.manaRegenDelayMs-=delayed;
    if(p.resourceType==LocalResourceType::Mana||hiddenMana){
        auto& amount=hiddenMana?p.druidMana:p.mana;
        auto& remainder=hiddenMana?p.druidManaRemainder:p.resourceRegenRemainder;
        // Rates have millipoint/second precision; retain sub-millipoints across
        // frames and form switches. Save24/25 thousandths keep their old units.
        const uint64_t microCredit=uint64_t(delayed)*localRegenMilliRate(rates.manaInterruptedPerSecond)+
            uint64_t(elapsedMs-delayed)*localRegenMilliRate(rates.manaPerSecond)+p.manaRegenSubMilli;
        p.manaRegenSubMilli=uint32_t(microCredit%1000);
        addLocalResourceCredit(amount,localManaCapacity(p),remainder,microCredit/1000);
        if(amount==localManaCapacity(p))p.manaRegenSubMilli=0;
    }else{p.manaRegenDelayMs=0;p.manaRegenSubMilli=0;}
    if(p.resourceType==LocalResourceType::Energy)
        addLocalResourceCredit(p.mana,p.maxMana,p.resourceRegenRemainder,uint64_t(elapsedMs)*10*uint64_t(std::max(0,100+rates.energyRegenPct))/100); // 4.292 Adrenaline Rush
    else if(p.resourceType!=LocalResourceType::Mana&&!(p.resourceType==LocalResourceType::Rage&&rates.rageTenthsPer5>0))p.resourceRegenRemainder=0;
    const uint64_t tickMs=uint64_t(p.regenerationTickMs%2000)+elapsedMs;
    const auto ticks=tickMs/2000;p.regenerationTickMs=uint32_t(tickMs%2000);
    if(ticks){
        // Player::RegenerateHealth out of combat: the spirit part x 1.33 for a
        // character not standing (sitting, sleeping, kneeling), then the
        // MOD_REGEN auras' int32 amount * 2000 / 5000 (3.72).
        const double spiritTick=rates.healthSpiritPerSecond*2*(localStandingState(p.standState)?1.0:1.33);
        const double foodTick=double(int64_t(rates.healthAuraPer5*2*1000/(5*1000)));
        const double healthTickValue=rates.healthItemPerSecond*2+(combat?0:spiritTick+foodTick)+double(rates.healthAlwaysPerTick);
        const uint64_t healthTick=std::isfinite(healthTickValue)?uint64_t(std::clamp(healthTickValue,0.0,1000000.0)):0;
        p.health=uint32_t(std::min(uint64_t(p.maxHealth),uint64_t(p.health)+ticks*healthTick));
        // Player::Regenerate(POWER_RAGE): MOD_POWER_REGEN x m_regenTimerCount (2000 ms) / 5000 tenths each
        // tick, its fraction carried (m_powerFraction) - here in thousandths of a point.
        // AC sums the out-of-combat decay (-20 tenths, scaled by MOD_POWER_REGEN_PERCENT - no rage aura of that
        // kind is admitted, so x1) and the MOD_POWER_REGEN part first, then applies the net once per tick: a net loss
        // does nothing at 0 rage, a net gain nothing at full rage (before: the gain was capped at full, then the decay
        // taken off, so a full warrior with Anger Management lost rage out of combat). Deviation: the flat part's
        // fraction is carried as a non-negative remainder (the save keeps 0..999), where AC carries a signed fraction
        // of the net; the long-run rate is the same.
        if(p.resourceType==LocalResourceType::Rage&&p.maxMana) {
            const bool decay=!combat&&!rates.interruptRegen;
            const uint64_t flatMilli=rates.rageTenthsPer5>0?uint64_t(rates.rageTenthsPer5)*2000/5000*100:0;
            for(uint64_t t=0;t<ticks;++t) {
                const int64_t net=int64_t(flatMilli)-(decay?2000:0);
                if(net==0||(net<0&&p.mana==0)||(net>0&&p.mana>=p.maxMana))continue;
                const uint64_t credit=flatMilli+p.resourceRegenRemainder;
                const int64_t points=int64_t(credit/1000)-(decay?2:0);
                p.resourceRegenRemainder=uint32_t(credit%1000);
                if(points<0)p.mana-=uint32_t(std::min<int64_t>(p.mana,-points));
                else p.mana=uint32_t(std::min<uint64_t>(p.maxMana,uint64_t(p.mana)+uint64_t(points)));
                if(p.mana==0||p.mana>=p.maxMana)p.resourceRegenRemainder=0;
            }
        }
        // Player::Regenerate(POWER_RUNIC_POWER): MOD_POWER_REGEN x 2000 / 5000 units each tick, in combat only.
        if(combat&&p.resourceType==LocalResourceType::RunicPower&&rates.runicTenthsPer5>0)
            localAddRunicPower(p,ticks*uint64_t(rates.runicTenthsPer5)*2000/5000);
        if(!combat&&!rates.interruptRegen&&p.resourceType==LocalResourceType::RunicPower)localDecayRunicPower(p,ticks);
    }
    discardLocalFullRegenerationCredit(p);
    return oldRunicTenths!=p.runicPowerTenths||oldHidden!=p.druidMana||oldHiddenRemainder!=p.druidManaRemainder||p.mana!=oldMana||p.health!=oldHealth||p.manaRegenDelayMs!=oldDelay||p.resourceRegenRemainder!=oldRemainder;
}
}
