#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace wowee {
namespace pipeline {

/**
 * WDL - a map's low-detail height field (wowdev WDL/v18).
 *
 * MAOF holds 64x64 offsets, indexed [y * 64 + x] with x and y as in the ADT
 * file names (Map_x_y.adt), each pointing at an MARE chunk: 17x17 outer then
 * 16x16 inner heights as int16, one tile's terrain at 1/8 of the ADT grid.
 * The client draws it beyond the loaded ADTs so mountains on the horizon do
 * not end at the streaming ring. Only the outer grid is kept: it carries the
 * tile's corners and edges, so neighbouring tiles meet exactly.
 */
struct WDLTerrain {
    static constexpr int kOuter = 17;
    bool loaded = false;
    std::array<int32_t, 64 * 64> tileIndex{};   // -1 = no data for that tile
    std::vector<std::array<int16_t, kOuter * kOuter>> heights;

    WDLTerrain() { tileIndex.fill(-1); }
    [[nodiscard]] bool hasTile(int x, int y) const {
        return x >= 0 && x < 64 && y >= 0 && y < 64 && tileIndex[y * 64 + x] >= 0;
    }
    [[nodiscard]] const std::array<int16_t, kOuter * kOuter>* tile(int x, int y) const {
        return hasTile(x, y) ? &heights[static_cast<size_t>(tileIndex[y * 64 + x])] : nullptr;
    }
    [[nodiscard]] size_t tileCount() const { return heights.size(); }
};

class WDLLoader {
public:
    static WDLTerrain load(const std::vector<uint8_t>& data);
};

} // namespace pipeline
} // namespace wowee
