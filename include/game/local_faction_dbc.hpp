#pragma once
// The client's Faction.dbc as the local realm's reputation rows: the
// factions with a reputation list entry (ReputationMgr::Initialize) and, 3.35,
// their spillover columns and whether a row names them as its team
// (GetFactionTeamList).

#include "game/local_gameplay.hpp"
#include "pipeline/dbc_loader.hpp"

#include <algorithm>
#include <set>
#include <vector>

namespace wowee::game {

inline std::vector<LocalFactionReputationBase> localFactionReputationBasesFromDbc(const pipeline::DBCFile& dbc) {
    std::vector<LocalFactionReputationBase> out;
    if (!dbc.isLoaded() || dbc.getFieldCount() < 22) return out;
    out.reserve(std::min<uint32_t>(dbc.getRecordCount(), kLocalMaxReputations));
    std::set<uint32_t> teams;
    for (uint32_t row = 0; row < dbc.getRecordCount(); ++row) if (const uint32_t team = dbc.getUInt32(row, 18)) teams.insert(team);
    for (uint32_t row = 0; row < dbc.getRecordCount(); ++row) {
        const uint32_t factionId = dbc.getUInt32(row, 0);
        const uint32_t reputationListId = dbc.getUInt32(row, 1);
        if (!factionId || reputationListId == 0xffffffffu || reputationListId >= kLocalMaxReputations) continue;
        LocalFactionReputationBase value; value.factionId = factionId;
        for (uint32_t i = 0; i < 4; ++i) {
            value.raceMasks[i] = dbc.getUInt32(row, 2 + i);
            value.classMasks[i] = dbc.getUInt32(row, 6 + i);
            value.base[i] = static_cast<int32_t>(dbc.getUInt32(row, 10 + i));
            value.flags[i] = dbc.getUInt32(row, 14 + i);
        }
        value.parent = dbc.getUInt32(row, 18);
        value.spilloverRateIn = dbc.getFloat(row, 19);
        value.spilloverRateOut = dbc.getFloat(row, 20);
        value.spilloverMaxRankIn = static_cast<uint8_t>(std::min<uint32_t>(dbc.getUInt32(row, 21), 7));
        value.hasSubFactions = teams.count(factionId) != 0;
        out.push_back(value);
    }
    return out;
}

} // namespace wowee::game
