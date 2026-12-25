#include "game/glyph_sockets.hpp"
#include "pipeline/dbc_loader.hpp"

namespace wowee {
namespace game {

void GlyphSockets::load(const pipeline::DBCFile* slots, const pipeline::DBCFile* props) {
    if (slots && slots->isLoaded() && slots->getFieldCount() >= 3) {
        for (uint32_t r = 0; r < slots->getRecordCount(); ++r) {
            const uint32_t order = slots->getUInt32(r, 2);
            if (order >= 1 && order <= kSockets) socketTypes_[order - 1] = static_cast<uint8_t>(slots->getUInt32(r, 1));
        }
    }
    if (props && props->isLoaded() && props->getFieldCount() >= 3) {
        for (uint32_t r = 0; r < props->getRecordCount(); ++r) {
            const uint32_t id = props->getUInt32(r, 0);
            if (!id) continue;
            if (const uint32_t spell = props->getUInt32(r, 1)) spells_[id] = spell;
            types_[id] = static_cast<uint8_t>(props->getUInt32(r, 2));
        }
    }
}

uint32_t GlyphSockets::enabledMask(uint32_t level) {
    uint32_t value = 0;
    if (level >= 15) value |= 0x01 | 0x02;
    if (level >= 30) value |= 0x08;
    if (level >= 50) value |= 0x04;
    if (level >= 70) value |= 0x10;
    if (level >= 80) value |= 0x20;
    return value;
}

bool GlyphSockets::socketEnabled(int socket, uint32_t level) {
    return socket >= 1 && socket <= kSockets && (enabledMask(level) & (1u << (socket - 1))) != 0;
}

uint32_t GlyphSockets::socketLevel(int socket) {
    static constexpr uint32_t kLevels[kSockets] = {15, 15, 50, 30, 70, 80};
    return socket >= 1 && socket <= kSockets ? kLevels[socket - 1] : 0;
}

uint8_t GlyphSockets::socketType(int socket) const {
    return socket >= 1 && socket <= kSockets ? socketTypes_[socket - 1] : 0xFF;
}

int GlyphSockets::frameGlyphType(int socket) const {
    const uint8_t t = socketType(socket);
    if (t <= 1) return t + 1;
    // Without GlyphSlot.dbc: the 3.3.5a order (sockets 1, 4 and 6 major).
    return (socket == 1 || socket == 4 || socket == 6) ? 1 : 2;
}

uint32_t GlyphSockets::spellId(uint32_t id) const {
    auto it = spells_.find(id);
    return it == spells_.end() ? 0 : it->second;
}

uint8_t GlyphSockets::glyphType(uint32_t id) const {
    auto it = types_.find(id);
    return it == types_.end() ? 0xFF : it->second;
}

bool GlyphSockets::fits(int socket, uint32_t glyph, uint32_t level) const {
    const uint8_t t = glyphType(glyph);
    return t != 0xFF && t == socketType(socket) && socketEnabled(socket, level);
}

std::string GlyphSockets::link(int socket, uint32_t glyph, const std::string& name) {
    return "|cff66bbff|Hglyph:" + std::to_string(socket) + ":" + std::to_string(glyph) + "|h[" +
           (name.empty() ? std::string("Glyph") : name) + "]|h|r";
}

} // namespace game
} // namespace wowee
