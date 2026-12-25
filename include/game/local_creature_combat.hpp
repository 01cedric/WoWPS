#pragma once
// a creature's combat data beside its catalog damage
// (tools/local_realm/patch_creature_combat_catalog.py): the base attack power
// and DamageModifier an attack power change goes through, and the Effects,
// Auras and ImmuneAoE of its creature_immunities set. Both readers of a
// creature definition (the world catalog and the content JSON) take the same
// optional fields; a definition without them has no base attack power, a
// modifier of 1 and none of the three immunities.
#include "game/local_gameplay.hpp"
#include <cmath>
#include <stdexcept>
#include <string>

namespace wowee::game {
template<class Json> void localReadCreatureCombat(const Json& j,LocalNpcDefinition& n) {
    const auto fail=[](const char* what){throw std::runtime_error(std::string("Creature combat field: ")+what);};
    n.attackPower=0;n.damageModifier=1.f;n.immuneEffects.reset();n.immuneAuras.reset();n.immuneAoE=false;
    if(j.contains("attackPower")) {
        const auto& v=j.at("attackPower");
        if(!v.is_number_integer()||v.template get<int64_t>()<0||v.template get<int64_t>()>1000000)fail("attackPower");
        n.attackPower=v.template get<uint32_t>();
    }
    if(j.contains("damageModifier")) {
        const auto& v=j.at("damageModifier");
        if(!v.is_number())fail("damageModifier");
        const auto m=v.template get<double>();
        if(!std::isfinite(m)||m<0||m>100000)fail("damageModifier");
        n.damageModifier=float(m);
    }
    const auto list=[&](const char* key,auto& bits) {
        if(!j.contains(key))return;
        const auto& a=j.at(key);
        if(!a.is_array()||a.empty()||a.size()>bits.size())fail(key);
        for(const auto& v:a) {
            if(!v.is_number_integer()||v.template get<int64_t>()<=0||v.template get<int64_t>()>=int64_t(bits.size()))fail(key);
            bits.set(v.template get<size_t>());
        }
    };
    list("immuneEffects",n.immuneEffects);
    list("immuneAuras",n.immuneAuras);
    if(j.contains("immuneAoE")) {
        if(!j.at("immuneAoE").is_boolean())fail("immuneAoE");
        n.immuneAoE=j.at("immuneAoE").template get<bool>();
    }
}
}
