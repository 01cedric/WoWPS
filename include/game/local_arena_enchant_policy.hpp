#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace wowee::game {
// SpellMgr::LoadEnchantCustomAttr at AC 4e80596cdaa21fa31830522f6f2d7ed8750bfffd.
// Scan every SpellInfo, including unadmitted class/item spells. Missing first
// enchantment rows do not suppress a later valid temporary-enchant effect.
template<class Exists>
inline uint32_t localArenaAllowedEnchantFromSource(
    uint32_t attributesEx2, const std::array<uint32_t,3>& effects,
    const std::array<int32_t,3>& miscValues, Exists exists) {
    if (!(attributesEx2 & 0x00002000U)) return 0;
    for (std::size_t effect = 0; effect < effects.size(); ++effect) {
        if (effects[effect] != 54 || miscValues[effect] <= 0) continue;
        const auto enchantment = uint32_t(miscValues[effect]);
        if (exists(enchantment)) return enchantment;
    }
    return 0;
}
}
