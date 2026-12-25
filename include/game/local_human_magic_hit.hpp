#pragma once
#include "game/local_resistance.hpp"
#include "game/local_combat_reach.hpp"
#include <cmath>
namespace wowee::game {
// Authority-derived inputs only. This helper is not a target admission gate,
// spell immunity check or complete producer: those precede MagicSpellHitResult.
// Pinned Unit.cpp:3194-3312, player victim's default level multiplier is seven.
struct LocalHumanMagicHitModifiers {
    int32_t castHitPercent=0,victimHitPercent=0,areaAvoidancePercent=0,hitTakenPercent=0;
    float casterHitPercent=0,mechanicResistPercent=0,debuffResistPercent=0;
    float binaryAverage=0,deflectPercent=0;
    bool victimStunned=false,ignoreHitDirection=false,harmfulAura=false;
};
inline LocalMeleeOutcome localHumanMagicHitOutcome(const LocalRealmPlayer& caster,
        const LocalRealmPlayer& victim,const LocalSpellDefinition& spell,uint32_t rollOneTo10000,
        const LocalHumanMagicHitModifiers& m={}) {
    if(!caster.level||caster.level>80||!victim.level||victim.level>80||
       !spell.schoolMask||(spell.schoolMask&~127u)||spell.sourceDamageClass!=1||
       !rollOneTo10000||rollOneTo10000>10000||
       !std::isfinite(m.casterHitPercent)||!std::isfinite(m.mechanicResistPercent)||
       !std::isfinite(m.debuffResistPercent)||!std::isfinite(m.binaryAverage)||!std::isfinite(m.deflectPercent)||
       std::fabs(m.casterHitPercent)>10000||std::fabs(m.debuffResistPercent)>10000||
       m.mechanicResistPercent<0||m.mechanicResistPercent>10000||m.binaryAverage<0||m.binaryAverage>.75f||
       m.deflectPercent<0||m.deflectPercent>10000)return LocalMeleeOutcome::Immune;
    if(spell.sourceAlwaysHit||spell.sourceNoAttackMiss)return LocalMeleeOutcome::Hit;
    const int32_t difference=int32_t(victim.level)-int32_t(caster.level);
    const int64_t base=difference<3?96-difference:94-(difference-2)*7;
    const int64_t percent=base+int64_t(m.castHitPercent)+m.victimHitPercent-
        m.areaAvoidancePercent-m.hitTakenPercent;
    const auto chance=std::clamp<int64_t>(percent*100+int64_t(m.casterHitPercent*100.f),100,10000);
    const auto miss=uint32_t(10000-chance);
    if(rollOneTo10000<miss)return LocalMeleeOutcome::Miss;
    // The very same roll is compared to the successive resistance/deflect
    // thresholds; never introduce an independent second roll for these bands.
    int64_t threshold=int64_t(miss)+int64_t(m.mechanicResistPercent*100.f);
    if(!spell.sourceNoCastLog) {
        if(m.harmfulAura)threshold+=int64_t(m.debuffResistPercent*100.f);
        if(!(spell.schoolMask&3u)&&localBinaryResistApplies(spell.schoolMask,true,false,spell.sourceBinary))
            threshold+=uint32_t(m.binaryAverage*10000.f);
    }
    if(int64_t(rollOneTo10000)<threshold)return LocalMeleeOutcome::Resist;
    if(!m.victimStunned&&(m.ignoreHitDirection||localHasInArcPi(victim.x,victim.y,victim.orientation,caster.x,caster.y))) {
        threshold+=uint32_t(m.deflectPercent*100.f);
        if(int64_t(rollOneTo10000)<threshold)return LocalMeleeOutcome::Deflect;
    }
    return LocalMeleeOutcome::Hit;
}
} // namespace wowee::game
