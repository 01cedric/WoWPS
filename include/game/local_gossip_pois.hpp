#pragma once
// the gossip options' points_of_interest (PlayerMenu::SendPointOfInterest), from generate_gossip_pois.py.
#include <cstdint>
namespace wowee::game {
struct LocalGossipPoi { uint32_t menu, option; float x, y; uint32_t icon, flags, importance; const char* name; };
inline constexpr LocalGossipPoi kLocalGossipPois[] = {
#include "game/local_gossip_pois_generated.inc"
};
inline const LocalGossipPoi* localGossipPoi(uint32_t menu, uint32_t option) {
    for (const auto& r : kLocalGossipPois) if (r.menu == menu && r.option == option) return &r;
    return nullptr;
}
}
