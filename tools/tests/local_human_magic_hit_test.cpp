#include "game/local_human_magic_hit.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace wowee::game;
int main() {
    LocalRealmPlayer caster,victim;caster.level=victim.level=80;
    caster.x=1;caster.y=0;victim.x=victim.y=0;victim.orientation=0;
    LocalSpellDefinition spell;spell.schoolMask=4;spell.sourceDamageClass=1;
    assert(localHumanMagicHitOutcome(caster,victim,spell,399)==LocalMeleeOutcome::Miss);
    assert(localHumanMagicHitOutcome(caster,victim,spell,400)==LocalMeleeOutcome::Hit);
    caster.level=77;
    assert(localHumanMagicHitOutcome(caster,victim,spell,1299)==LocalMeleeOutcome::Miss);
    assert(localHumanMagicHitOutcome(caster,victim,spell,1300)==LocalMeleeOutcome::Hit);
    caster.level=80;LocalHumanMagicHitModifiers modifiers;modifiers.casterHitPercent=4;
    assert(localHumanMagicHitOutcome(caster,victim,spell,1,modifiers)==LocalMeleeOutcome::Hit);
    modifiers={};modifiers.casterHitPercent=.019f;
    assert(localHumanMagicHitOutcome(caster,victim,spell,398,modifiers)==LocalMeleeOutcome::Miss);
    assert(localHumanMagicHitOutcome(caster,victim,spell,399,modifiers)==LocalMeleeOutcome::Hit);
    modifiers={};modifiers.binaryAverage=.2f;spell.sourceBinary=true;
    assert(localHumanMagicHitOutcome(caster,victim,spell,2399,modifiers)==LocalMeleeOutcome::Resist);
    assert(localHumanMagicHitOutcome(caster,victim,spell,2400,modifiers)==LocalMeleeOutcome::Hit);
    modifiers.deflectPercent=10;
    assert(localHumanMagicHitOutcome(caster,victim,spell,3399,modifiers)==LocalMeleeOutcome::Deflect);
    assert(localHumanMagicHitOutcome(caster,victim,spell,3400,modifiers)==LocalMeleeOutcome::Hit);
    caster.x=-1;assert(localHumanMagicHitOutcome(caster,victim,spell,3399,modifiers)==LocalMeleeOutcome::Hit);
    modifiers.ignoreHitDirection=true;
    assert(localHumanMagicHitOutcome(caster,victim,spell,3399,modifiers)==LocalMeleeOutcome::Deflect);
    modifiers.victimStunned=true;
    assert(localHumanMagicHitOutcome(caster,victim,spell,3399,modifiers)==LocalMeleeOutcome::Hit);
    spell.sourceNoAttackMiss=true;
    assert(localHumanMagicHitOutcome(caster,victim,spell,1,modifiers)==LocalMeleeOutcome::Hit);
    spell.sourceNoAttackMiss=false;spell.sourceAlwaysHit=true;
    assert(localHumanMagicHitOutcome(caster,victim,spell,1,modifiers)==LocalMeleeOutcome::Hit);
    spell.sourceAlwaysHit=false;spell.sourceNoCastLog=true;
    assert(localHumanMagicHitOutcome(caster,victim,spell,401,modifiers)==LocalMeleeOutcome::Hit);
    spell.sourceNoCastLog=false;spell.schoolMask=2;
    assert(localHumanMagicHitOutcome(caster,victim,spell,401,modifiers)==LocalMeleeOutcome::Hit);
    spell.schoolMask=5;
    assert(localHumanMagicHitOutcome(caster,victim,spell,401,modifiers)==LocalMeleeOutcome::Hit);
    spell.schoolMask=6;
    assert(localHumanMagicHitOutcome(caster,victim,spell,401,modifiers)==LocalMeleeOutcome::Hit);
    spell.schoolMask=2;
    modifiers={};modifiers.mechanicResistPercent=2;
    assert(localHumanMagicHitOutcome(caster,victim,spell,599,modifiers)==LocalMeleeOutcome::Resist);
    assert(localHumanMagicHitOutcome(caster,victim,spell,600,modifiers)==LocalMeleeOutcome::Hit);
    modifiers.debuffResistPercent=10;
    assert(localHumanMagicHitOutcome(caster,victim,spell,601,modifiers)==LocalMeleeOutcome::Hit);
    modifiers.harmfulAura=true;
    assert(localHumanMagicHitOutcome(caster,victim,spell,1599,modifiers)==LocalMeleeOutcome::Resist);
    assert(localHumanMagicHitOutcome(caster,victim,spell,1600,modifiers)==LocalMeleeOutcome::Hit);
    modifiers.debuffResistPercent=-10;
    assert(localHumanMagicHitOutcome(caster,victim,spell,401,modifiers)==LocalMeleeOutcome::Hit);
    modifiers={};modifiers.casterHitPercent=std::numeric_limits<float>::quiet_NaN();
    assert(localHumanMagicHitOutcome(caster,victim,spell,1,modifiers)==LocalMeleeOutcome::Immune);
    assert(localHumanMagicHitOutcome(caster,victim,spell,0)==LocalMeleeOutcome::Immune);
    assert(localHumanMagicHitOutcome(caster,victim,spell,10001)==LocalMeleeOutcome::Immune);
    victim.level=81;assert(localHumanMagicHitOutcome(caster,victim,spell,1)==LocalMeleeOutcome::Immune);
    std::cout<<"PASS pure authored human magic hit bands; not real spell target/damage/DR producer acceptance\n";
}
