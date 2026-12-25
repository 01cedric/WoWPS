#include "pipeline/wdl_loader.hpp"

#include <cstring>

namespace wowee {
namespace pipeline {

namespace {
constexpr uint32_t kMAOF = 0x4D414F46;  // "MAOF"
constexpr uint32_t kMARE = 0x4D415245;  // "MARE"
uint32_t u32(const std::vector<uint8_t>& d, size_t at) {
    uint32_t v = 0;
    std::memcpy(&v, d.data() + at, 4);
    return v;
}
} // namespace

WDLTerrain WDLLoader::load(const std::vector<uint8_t>& data) {
    WDLTerrain out;
    size_t offset = 0;
    while (offset + 8 <= data.size()) {
        const uint32_t magic = u32(data, offset);
        const uint32_t size = u32(data, offset + 4);
        const size_t body = offset + 8;
        if (body + size > data.size()) break;
        if (magic == kMAOF && size >= 64 * 64 * 4) {
            for (int i = 0; i < 64 * 64; ++i) {
                const uint32_t mare = u32(data, body + static_cast<size_t>(i) * 4);
                // Each offset is absolute in the file and points at an MARE header.
                if (mare == 0 || static_cast<uint64_t>(mare) + 8 + WDLTerrain::kOuter * WDLTerrain::kOuter * 2 > data.size())
                    continue;
                if (u32(data, mare) != kMARE) continue;
                if (u32(data, mare + 4) < WDLTerrain::kOuter * WDLTerrain::kOuter * 2) continue;
                std::array<int16_t, WDLTerrain::kOuter * WDLTerrain::kOuter> h{};
                std::memcpy(h.data(), data.data() + mare + 8, sizeof(h));
                out.tileIndex[static_cast<size_t>(i)] = static_cast<int32_t>(out.heights.size());
                out.heights.push_back(h);
            }
            out.loaded = true;
        }
        offset = body + size;
    }
    return out;
}

} // namespace pipeline
} // namespace wowee
