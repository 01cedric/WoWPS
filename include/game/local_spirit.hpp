#pragma once
#include "game/local_gameplay.hpp"
#include <algorithm>

namespace wowee::game {
inline bool localBodyBelowWorld(const LocalRealmPlayer& p) {
    return p.dead && ((p.corpseValid && p.corpseZ < kLocalVoidMinHeight) ||
           (!p.ghost && (p.outOfBounds || p.z < kLocalVoidMinHeight)));
}

// A manual release can arrive before the automatic death timer has advanced.
// The authority still checks every arena, battleground and graveyard rule.
template<class Release>
bool localReleaseSpirit(LocalRealmPlayer& p, Release release) {
    if (!p.dead || p.ghost) return release();
    const float elapsed = p.deadTimer;
    p.deadTimer = std::max(elapsed, 3.f);
    const bool ok = release();
    if (!ok || p.ghost) p.deadTimer = elapsed;
    return ok;
}

// A corpse beyond the map boundary can never be reached. Use the same
// graveyard resolver as ordinary release and never move a reachable body.
template<class Release>
bool localRecoverVoidBody(LocalRealmPlayer& p, Release release) {
    if (!localBodyBelowWorld(p)) return false;
    const bool ghost = p.ghost;
    const auto expiry = p.deathExpireTime;
    const auto since = p.ghostTime;
    p.ghost = false;
    if (!localReleaseSpirit(p, release)) { p.ghost = ghost; return false; }
    if (p.z < kLocalVoidMinHeight) return false;
    p.dead = p.ghost = p.corpseValid = p.outOfBounds = false;
    p.deadTimer = 0;
    p.deathExpireTime = expiry;
    p.ghostTime = ghost ? 0 : since;
    localClearResurrectOffer(p);
    p.health = std::max(1u, p.maxHealth / 2);
    p.mana = (p.resourceType == LocalResourceType::Mana || p.resourceType == LocalResourceType::Energy)
        ? p.maxMana / 2 : 0;
    p.rageTenths = p.runicPowerTenths = 0;
    return true;
}
}
