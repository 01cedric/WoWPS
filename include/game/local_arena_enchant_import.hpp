#pragma once
#include "game/local_arena_enchant_policy.hpp"
#include "game/local_spell_corrections.hpp"
#include "pipeline/dbc_loader.hpp"
#include <algorithm>
#include <set>
#include <string>
#include <vector>

namespace wowee::game {
inline bool importClientArenaAllowedEnchantments(
    const pipeline::DBCFile* spells, const pipeline::DBCFile* enchantments,
    std::vector<uint32_t>& result, std::string& error) {
    if (!spells || !spells->isLoaded() || spells->getFieldCount()!=234 ||
        !enchantments || !enchantments->isLoaded() || !enchantments->getFieldCount()) {
        error="Missing or unsupported Arena enchant source tables"; return false;
    }
    std::set<uint32_t> validEnchantments, spellIds;
    for (uint32_t row=0;row<enchantments->getRecordCount();++row) {
        const auto id=enchantments->getUInt32(row,0);
        if (!id || !validEnchantments.insert(id).second) {
            error="Invalid or duplicate Arena enchantment source ID";return false;
        }
    }
    std::vector<uint32_t> staged;
    for (uint32_t row=0;row<spells->getRecordCount();++row) {
        const auto id=spells->getUInt32(row,0);
        if (!id || !spellIds.insert(id).second) {
            error="Invalid or duplicate Arena spell source ID";return false;
        }
        const auto read=[&](uint32_t column) {
            return localCorrectedSpellColumn(id,column,[&](uint32_t c){return spells->getUInt32(row,c);});
        };
        std::array<uint32_t,3> effects{};std::array<int32_t,3> misc{};
        for (uint32_t effect=0;effect<3;++effect) {
            effects[effect]=read(71+effect);misc[effect]=int32_t(read(110+effect));
        }
        const auto allowed=localArenaAllowedEnchantFromSource(read(6),effects,misc,
            [&](uint32_t enchantment){return validEnchantments.count(enchantment)!=0;});
        if (allowed)staged.push_back(allowed);
    }
    std::sort(staged.begin(),staged.end());
    staged.erase(std::unique(staged.begin(),staged.end()),staged.end());
    result=std::move(staged);error.clear();return true;
}
}
