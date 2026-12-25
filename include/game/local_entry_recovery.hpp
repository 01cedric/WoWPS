#pragma once
// World entry recovery: a selected character always gets into the world.
//
// Reference: AzerothCore 4e80596.
//   Player::LoadFromDB   Entities/Player/PlayerStorage.cpp - a saved position on a map that cannot be entered, inside an
//       instance that no longer exists or on a transport that is gone is not a refused login: the player is relocated
//       (RelocateToHomebind: m_homebind, which every character has from playercreateinfo; an instanced map goes to its
//       entrance, AreaTriggerTeleport / instance_template.parent; an unknown transport drops the transport and keeps
//       the map position). Player::_LoadInventory / _LoadSpells / _LoadQuestStatus delete rows whose template is gone
//       ("has a broken item", "spell not exist") instead of rejecting the character.
//   Map::GetHeight / DEFAULT_HEIGHT_SEARCH 50   the floor the probe below asks for.
//
// Local deviation: AzerothCore has no "no floor at the saved position" check (its grids and vmaps are complete); the
// standalone realm reads the floor from the client's own ADT / WMO / M2 data (local_map_area.hpp) and treats a
// character under the terrain with nothing to stand on as unsupported - relocated as RelocateToHomebind would, with the
// nearest graveyard (WorldSafeLocs) asked first.

#include "game/local_ground_height.hpp"

#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace wowee::game {

inline constexpr float kLocalMapHalfExtent = 17066.666f;  // 32 ADT tiles * 533.333 yd from the map's centre
inline constexpr float kLocalEntryFloorAbove = 30.0f;      // how far above the feet a sunk character is lifted to

/// A place a relocation may use: (mapId, x, y, z) in server coordinates -> whether the caller can load it.
using LocalEntryPlaceFilter = std::function<bool(uint32_t, float, float, float)>;

/// What the probe found under (or just over) a saved position.
struct LocalEntryFloor {
    enum class Kind : uint8_t {
        Unknown,      // the client's data does not know the spot (no sampler, no tile, a WMO-only map without collision)
        Supported,    // a floor within DEFAULT_HEIGHT_SEARCH below the feet, or open air/water over known terrain
        Lifted,       // the feet are under a floor that lies at most kLocalEntryFloorAbove above them: stand on it
        Unsupported,  // not a position at all (non-finite, off the map, below the world floor) or sunk with nothing near
    };
    Kind kind = Kind::Unknown;
    float z = 0;  // the floor height for Supported / Lifted
};

inline bool localEntryPositionValid(float x, float y, float z) {
    return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::fabs(x) < kLocalMapHalfExtent &&
           std::fabs(y) < kLocalMapHalfExtent && z > -2000.0f; // kLocalWorldFloorZ
}

/// The floor under a saved position, asked from the client's map data the way Map::GetHeight asks the grid and the
/// static tree. Open air or deep water over known terrain is Supported (the character falls or swims there, as on a
/// real server); only "under the terrain with no floor beneath" or an impossible position is Unsupported.
inline LocalEntryFloor localProbeEntryFloor(const LocalGroundSampler& sampler, uint32_t mapId, float x, float y, float z) {
    using Kind = LocalEntryFloor::Kind;
    if (!localEntryPositionValid(x, y, z)) return {Kind::Unsupported, 0};
    if (!sampler) return {};
    constexpr float up = 2.0f;
    const auto below = sampler(mapId, x, y, z + up, up + kLocalDefaultHeightSearch);
    if (!below.grid && !below.vmap) return {};
    if (const float h = localSelectGroundHeight(z + up, below); h > kLocalInvalidHeight && h >= z - kLocalDefaultHeightSearch)
        return {Kind::Supported, h};
    // Nothing under the feet. A floor at most kLocalEntryFloorAbove above them: the character sank through it.
    const auto above = sampler(mapId, x, y, z + kLocalEntryFloorAbove, kLocalEntryFloorAbove + up);
    if (const float h = localSelectGroundHeight(z + kLocalEntryFloorAbove, above); h > kLocalInvalidHeight && h >= z - up)
        return {Kind::Lifted, h};
    // Terrain far below and no model floor: falling or swimming over open ground, not lost.
    if (below.grid && *below.grid < z) return {Kind::Supported, *below.grid};
    return {Kind::Unsupported, 0};
}

/// What LocalGameplay::repairPlayer changed so the character loads (each line is shown in the log).
struct LocalEntryRepair {
    std::vector<std::string> fixes;  // outdated rows dropped or clamped
    std::string relocatedTo;         // "graveyard", "home", "instance entrance", "start"; empty when it stayed
    bool rebuilt = false;            // only the core data could be kept (identity, level, money, position, home)
    bool changed() const { return !fixes.empty() || !relocatedTo.empty() || rebuilt; }
};

/// The status line for a relocation (the UI is English).
inline std::string localEntryRelocationText(const std::string& name, const std::string& to) {
    const char* where = to == "graveyard" ? "the nearest graveyard" : to == "home" ? "the hearthstone location"
        : to == "instance entrance" ? "the instance entrance" : to == "floor" ? "the floor above" : "the starting area";
    return "Position corrected: " + name + " was moved to " + where + ".";
}

} // namespace wowee::game
