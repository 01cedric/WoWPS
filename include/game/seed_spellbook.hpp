#pragma once
#include "game/local_test_characters.hpp"
#include <algorithm>
#include <vector>

namespace wowee::game {
inline bool isLevelCapPreset(unsigned slot, unsigned race, unsigned cls, unsigned level,
                             const std::string& name) {
    static constexpr const char* exported[] = {
        "AldricWar80","BrunnaPal80","SelaraHun80","TinkRog80","ZulianPri80",
        "LyrisDk80","NeravaSha80","MortisMag80","GorvakLoc80","MulaDru80"
    };
    static_assert(sizeof(exported)/sizeof(*exported)==kLocalTestCharacterCount);
    if (level!=kLocalTestCharacterLevel || slot>=kLocalTestCharacterCount) return false;
    const auto& row=kLocalTestCharacters[slot];
    return race==row.race && cls==row.classId && (name==row.name || name==exported[slot]);
}

// Merge only absent chains. Never remove a learned rank, talent or action reference.
template<class Chain, class Allowed>
inline void restorePresetBook(std::vector<uint32_t>& known, const std::vector<uint32_t>& fresh,
                              size_t limit, Chain chain, Allowed allowed) {
    for (auto id : fresh) {
        if (known.size()>=limit) break;
        if (!allowed(id)) continue;
        const auto family=chain(id);
        if (std::none_of(known.begin(),known.end(),[&](auto other){return other==id || chain(other)==family;}))
            known.push_back(id);
    }
}
}
