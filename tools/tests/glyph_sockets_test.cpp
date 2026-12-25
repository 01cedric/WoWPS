// 4.1895 Blizzard_GlyphUI (GlyphFrame) rules over game::GlyphSockets, against AzerothCore
// Player::InitGlyphsForLevel (the PLAYER_GLYPHS_ENABLED mask) and Spell::EffectApplyGlyph
// (socket level and type checks).
#include "game/glyph_sockets.hpp"
#include "synthetic_dbc.hpp"

using testdbc::check;
using wowee::game::GlyphSockets;

int main(int argc, char** argv) {
    check(GlyphSockets::enabledMask(14) == 0 && GlyphSockets::enabledMask(15) == 0x03 &&
          GlyphSockets::enabledMask(30) == 0x0B && GlyphSockets::enabledMask(50) == 0x0F &&
          GlyphSockets::enabledMask(70) == 0x1F && GlyphSockets::enabledMask(80) == 0x3F,
          "InitGlyphsForLevel: 15 opens 1+2, 30 opens 4, 50 opens 3, 70 opens 5, 80 opens 6");
    check(!GlyphSockets::socketEnabled(3, 49) && GlyphSockets::socketEnabled(3, 50) && GlyphSockets::socketEnabled(4, 30),
          "socket 3 at 50, socket 4 at 30");
    bool agrees = true;
    for (int s = 1; s <= 6; ++s)
        for (uint32_t lvl = 1; lvl <= 80; ++lvl)
            agrees &= GlyphSockets::socketEnabled(s, lvl) == (lvl >= GlyphSockets::socketLevel(s));
    check(agrees, "the enabled mask and EffectApplyGlyph's level table agree for every socket and level");

    GlyphSockets g;
    auto slots = testdbc::make(3, {{int64_t(21), int64_t(0), int64_t(1)}, {int64_t(22), int64_t(1), int64_t(2)},
                                   {int64_t(23), int64_t(1), int64_t(3)}, {int64_t(24), int64_t(0), int64_t(4)},
                                   {int64_t(25), int64_t(1), int64_t(5)}, {int64_t(26), int64_t(0), int64_t(6)},
                                   {int64_t(1), int64_t(4), int64_t(0)}});
    auto props = testdbc::make(4, {{int64_t(181), int64_t(54810), int64_t(0), int64_t(1)},
                                   {int64_t(184), int64_t(54813), int64_t(1), int64_t(1)}});
    g.load(slots.get(), props.get());
    check(g.socketType(1) == 0 && g.socketType(2) == 1 && g.socketType(6) == 0, "GlyphSlot Order -> socket type");
    check(g.frameGlyphType(1) == 1 && g.frameGlyphType(2) == 2, "FrameXML glyphType 1 major, 2 minor");
    check(g.spellId(181) == 54810 && g.spellId(999) == 0, "GlyphProperties spell");
    check(g.fits(1, 181, 15) && !g.fits(2, 181, 80), "a major glyph fits a major socket only (SPELL_FAILED_INVALID_GLYPH)");
    check(!g.fits(6, 181, 79) && g.fits(6, 181, 80), "a locked socket refuses (SPELL_FAILED_GLYPH_SOCKET_LOCKED)");
    check(!g.fits(1, 999, 80), "an unknown glyph fits nowhere");
    check(GlyphSockets::link(4, 181, "Glyph of X") == "|cff66bbff|Hglyph:4:181|h[Glyph of X]|h|r", "GetGlyphLink");
    check(GlyphSockets::link(4, 181, "") == "|cff66bbff|Hglyph:4:181|h[Glyph]|h|r", "an unnamed glyph");

    const auto dir = testdbc::clientDir(argc, argv);
    auto realSlots = testdbc::load(dir, "GlyphSlot.dbc");
    auto realProps = testdbc::load(dir, "GlyphProperties.dbc");
    if (!realSlots || !realProps) {
        std::printf("SKIP no client DBCs in %s\n", dir.c_str());
    } else {
        GlyphSockets real;
        real.load(realSlots.get(), realProps.get());
        check(real.frameGlyphType(1) == 1 && real.frameGlyphType(4) == 1 && real.frameGlyphType(6) == 1 &&
              real.frameGlyphType(2) == 2 && real.frameGlyphType(3) == 2 && real.frameGlyphType(5) == 2,
              "client: sockets 1, 4 and 6 are major");
        check(real.glyphCount() >= 300, "client: the glyph properties are read");
    }
    return testdbc::finish();
}
