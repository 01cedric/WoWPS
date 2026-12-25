#pragma once

#include <cstdint>
#include <vector>

namespace wowee::rendering {

// Which texture coordinates an M2 batch samples with, from the model's
// tex_unit_lookup_table: the batch's textureCoordIndex picks an entry, -1 is
// sphere environment mapping (reflective armour, crystals, water sheen), 0
// the first UV set, 1 the second. The value is the shaders' texCoordSet push
// constant: 0, 1, or kTexCoordSetSphereMap. An index past the table or an
// unknown entry keeps the first UV set, as before the table was read.
inline constexpr int32_t kTexCoordSetSphereMap = 2;

inline int32_t resolveTexCoordSet(const std::vector<int16_t>& lookup, uint16_t comboIndex) {
    if (comboIndex >= lookup.size()) return 0;
    const int16_t v = lookup[comboIndex];
    if (v == -1) return kTexCoordSetSphereMap;
    return v == 1 ? 1 : 0;
}

} // namespace wowee::rendering
