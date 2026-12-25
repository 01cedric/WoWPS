#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace wowee::game {
// WotLK base armor curve, without penetration or spell-specific scripted overrides.
// Unit::CalcArmorReducedDamage (AzerothCore 4e80596 Unit.cpp:2275-2287) in its own float arithmetic: the level
// modifier L + 4.5 (L - 59) above 59, 0.1 armor / (8.5 L' + 40) over one plus itself, clamped to 0..0.75, and the ceil of
// damage x (1 - that). The earlier exact rational form (armor / (armor + 400 + 85 L')) is the same curve, but where the
// reduced damage is a whole number the reference's float lands a hair above it and its ceil adds one; the combat
// formula suite (tools/tests/local_combat_formula_verification_test.cpp) found 72 such grid points.
inline uint32_t localArmorReducedDamage(uint32_t damage,uint32_t armor,uint8_t attackerLevel) {
    if(!damage||!armor)return damage;
    float levelModifier=float(std::max<uint32_t>(attackerLevel,1u));
    if(levelModifier>59)levelModifier=levelModifier+(4.5f*(levelModifier-59));
    float tmpvalue=0.1f*float(armor)/(8.5f*levelModifier+40);
    tmpvalue=tmpvalue/(1.0f+tmpvalue);
    if(tmpvalue<0.0f)tmpvalue=0.0f;
    if(tmpvalue>0.75f)tmpvalue=0.75f;
    return uint32_t(std::ceil(std::max(float(damage)*(1.0f-tmpvalue),0.0f)));
}
}
