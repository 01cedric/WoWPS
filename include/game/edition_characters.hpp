#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace wowee::game {

// This is a character creation policy, not a data path, save ID, wire
// protocol or client build. Only the original Era roster is shared.
enum class Roster { Unknown, Era, Outland, Northrend };
constexpr Roster rosterFor(std::string_view edition) {
    if (edition=="vanilla" || edition=="classic") return Roster::Era;
    if (edition=="tbc" || edition=="tbc_anniversary") return Roster::Outland;
    if (edition=="wotlk") return Roster::Northrend;
    return Roster::Unknown;
}

constexpr bool acceptsCharacter(Roster roster, unsigned race, unsigned cls) {
    // Bits are indexed by class ID. These are the WotLK catalog masks.
    constexpr std::array<uint16_t,12> masks{
        0,0x376,0x2da,0x07e,0x87a,0x372,0x8ca,0x352,0x1fa,0,0x37c,0x1ee};
    if (race>=masks.size() || cls>11 || !(masks[race] & (1u<<cls))) return false;
    switch (roster) {
        case Roster::Era: return race<=8 && cls!=6;
        case Roster::Outland: return cls!=6;
        case Roster::Northrend: return true;
        default: return false;
    }
}
} // namespace wowee::game
