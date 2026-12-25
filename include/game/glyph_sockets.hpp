#pragma once

// The glyph panel's rules (Blizzard_GlyphUI: GetNumGlyphSockets / GetGlyphSocketInfo /
// GetGlyphLink / GlyphMatchesSocket), out of the Lua bindings so they can be tested.
//
//   GlyphSlot.dbc        0 ID, 1 Type (0 major, 1 minor), 2 Order (socket 1..6, 0 = unused row)
//   GlyphProperties.dbc  0 ID, 1 SpellID, 2 GlyphSlotFlags (0 major, 1 minor), 3 SpellIconID
//
// AzerothCore: Player::InitGlyphsForLevel opens sockets by level into PLAYER_GLYPHS_ENABLED
// (0x01|0x02 at 15, 0x08 at 30, 0x04 at 50, 0x10 at 70, 0x20 at 80), and Spell::EffectApplyGlyph
// refuses a locked socket (SPELL_FAILED_GLYPH_SOCKET_LOCKED) and a glyph whose GlyphSlotFlags is
// not the socket's GlyphSlot type (SPELL_FAILED_INVALID_GLYPH).

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>

namespace wowee {
namespace pipeline { class DBCFile; }
namespace game {

class GlyphSockets {
public:
    static constexpr int kSockets = 6;

    void load(const pipeline::DBCFile* glyphSlot, const pipeline::DBCFile* glyphProperties);

    /// AzerothCore Player::InitGlyphsForLevel's PLAYER_GLYPHS_ENABLED mask.
    static uint32_t enabledMask(uint32_t level);
    /// GLYPH_ENABLED / GLYPH_DISABLED (1-based socket) for each socket whose PLAYER_GLYPHS_ENABLED bit moved
    /// between two levels. GERATEN: the 3.3.5a client raises them from the PLAYER_GLYPHS_ENABLED field update;
    /// the level mask is the field's only writer in AzerothCore, so the level change stands in for the field.
    template <class Fire>
    static void fireSocketChanges(uint32_t oldLevel, uint32_t newLevel, Fire&& fire) {
        const uint32_t before = enabledMask(oldLevel), after = enabledMask(newLevel);
        for (int i = 0; i < kSockets; ++i) {
            const uint32_t bit = 1u << i;
            if ((before ^ after) & bit) fire((after & bit) ? "GLYPH_ENABLED" : "GLYPH_DISABLED", std::to_string(i + 1));
        }
    }
    /// Whether 1-based socket is open at this level (the mask bit of socket-1).
    static bool socketEnabled(int socket, uint32_t level);
    /// The level a 1-based socket opens at (Spell::EffectApplyGlyph's table).
    static uint32_t socketLevel(int socket);

    /// GlyphSlot type of a 1-based socket (0 major, 1 minor); 0xFF when unknown.
    [[nodiscard]] uint8_t socketType(int socket) const;
    /// FrameXML's glyphType of a socket: 1 major, 2 minor (GLYPHTYPE_MAJOR / GLYPHTYPE_MINOR).
    [[nodiscard]] int frameGlyphType(int socket) const;
    [[nodiscard]] uint32_t spellId(uint32_t glyphPropertiesId) const;
    /// GlyphSlotFlags of a glyph (0 major, 1 minor); 0xFF when unknown.
    [[nodiscard]] uint8_t glyphType(uint32_t glyphPropertiesId) const;
    /// GlyphMatchesSocket: the glyph's type is the socket's and the socket is open.
    [[nodiscard]] bool fits(int socket, uint32_t glyphPropertiesId, uint32_t level) const;

    /// GetGlyphLink: |cff66bbff|Hglyph:<socket>:<glyph>|h[<name>]|h|r
    static std::string link(int socket, uint32_t glyphPropertiesId, const std::string& name);

    [[nodiscard]] size_t glyphCount() const { return spells_.size(); }

private:
    std::array<uint8_t, kSockets> socketTypes_{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    std::unordered_map<uint32_t, uint32_t> spells_;
    std::unordered_map<uint32_t, uint8_t> types_;
};

} // namespace game
} // namespace wowee
