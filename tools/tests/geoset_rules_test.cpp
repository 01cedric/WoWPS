// Character geoset selection (include/core/geoset_rules.hpp): the bare set, hair
// and facial geosets, equipment variants and the fallback when a model lacks one.
#include <cassert>
#include <cstdio>
#include "core/geoset_rules.hpp"
using namespace wowee::core;
using namespace wowee::core::equipment;

int main() {
    assert(geosetGroup(1502) == 15 && geosetVariant(1502) == 2);
    assert(geosetMeansNone(501) && geosetMeansNone(1500) && !geosetMeansNone(502));

    // The bare set: body, scalp, facial features, every bare equipment variant, both feet spellings, no cloak.
    auto bare = bareCharacterGeosets(5, 3, 0, 2, 1);
    for (uint16_t id : {0, 5, 103, 302, 401, 501, 702, 801, 902, 1301, 2001, 2002}) assert(bare.count(id));
    assert(!bare.count(200) && !bare.count(kGeosetNoCape) && !bare.count(kGeosetWithCape) && !bare.count(kGeosetEyeGlow));
    // Night elves' eyes glow; nobody else's does.
    assert(bareCharacterGeosets(5, 0, 0, 0, 4).count(kGeosetEyeGlow) && !bareCharacterGeosets(5, 0, 0, 0, 2).count(kGeosetEyeGlow));
    // No scalp means none rather than id 0 twice.
    assert(bareCharacterGeosets(0, 0, 0, 0).size() == 9);

    // Equipment: GeosetGroup G selects the Gth variant after the bare one.
    assert(equippedGeoset(kChestBare, 2) == 803 && equippedGeoset(kBootsBare, 0) == 501 && equippedGeoset(kGlovesBare, 3) == 404);

    // A model lacking the preferred id: the group's lowest member, or nothing when 'none' was asked.
    const std::unordered_set<uint16_t> model{0, 401, 403, 501, 502, 1301};
    assert(resolveGeoset(403, model) == 403);
    assert(resolveGeoset(404, model) == 401);
    assert(resolveGeoset(1501, model) == 0);
    assert(resolveGeoset(1502, model) == 0);
    assert(resolveGeoset(1502, {}) == 1502);

    // Appearance keys are distinct per race, sex and variation.
    assert(appearanceKey(1, 0, 3) != appearanceKey(1, 1, 3) && appearanceKey(1, 0, 3) != appearanceKey(2, 0, 3) &&
           appearanceKey(1, 0, 3) != appearanceKey(1, 0, 4));
    std::printf("PASS geoset rules: bare set with both feet and no cloak, night-elf eye glow only, facial 0 adds nothing, equipped variant arithmetic, lowest-in-group fallback, none stays none\n");
    return 0;
}
