#pragma once
#include "game/local_gameplay.hpp"

namespace wowee::game {
// Save56: actual maximum at application, independent of today's talents.
// Zero is an unknown finite legacy maximum, or the indefinite marker's maximum.
inline bool validLocalAuraDuration(const LocalStatAura& a) {
    if(a.remainingMs==kLocalIndefiniteStatAuraMs)return !a.applicationDurationMs;
    // P13 Shirt of Uber Aura 63388's 3 h (SpellDuration 548) is the one stat aura past two hours (localSpellDuration's ceiling).
    return a.applicationDurationMs<=(a.spellId==63388u?10800000u:7200000u)&&
        (!a.applicationDurationMs||a.remainingMs<=a.applicationDurationMs);
}
inline uint32_t localAuraApplicationMaximum(const LocalStatAura& a,uint32_t legacyMaximum) {
    return a.applicationDurationMs?a.applicationDurationMs:legacyMaximum;
}
inline void recordLocalAuraApplicationDuration(LocalStatAura& a) {
    a.applicationDurationMs=a.remainingMs==kLocalIndefiniteStatAuraMs?0:a.remainingMs;
}
}
