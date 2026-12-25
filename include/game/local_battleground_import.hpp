#pragma once
#include "game/local_battleground_catalog.hpp"
#include "game/local_gameplay.hpp"
#include "pipeline/dbc_loader.hpp"

namespace wowee::game {
// Join pinned server profile/start metadata to the client's actual12340 DBC
// rows. No synthetic map, bracket, Safeloc ID or permissive missing-table path.
// Arena pool6 is admitted separately from its concrete original map list.
// Random Battleground 32 is admitted as a battleground pool (BattlegroundMgr::GetRandomBG).
inline bool importLocalBattlegroundContent(const pipeline::DBCFile& types,
    const pipeline::DBCFile& difficulty, const std::vector<LocalMapDefinition>& maps,
    std::vector<LocalBgProfile>& profiles, std::vector<LocalBgBattlemaster>& bindings,
    std::string& error) {
    const auto fail = [&](const char* message) { error = message; return false; };
    if (!types.isLoaded() || !difficulty.isLoaded() || types.getFieldCount() != 32 ||
        difficulty.getFieldCount() != 6 || types.getRecordCount() > 4096 || difficulty.getRecordCount() > 8192)
        return fail("Missing or unsupported12340 BattlemasterList/PvPDifficulty layout");
    std::vector<LocalBgProfile> staged;
    std::vector<uint32_t> seen;
    for (uint32_t row = 0; row < types.getRecordCount(); ++row) {
        const uint32_t id = types.getUInt32(row, 0);
        if (!id || std::find(seen.begin(), seen.end(), id) != seen.end()) return fail("Duplicate battleground DBC ID");
        seen.push_back(id);
        const auto t = std::find_if(kPinnedLocalBgTemplates.begin(), kPinnedLocalBgTemplates.end(), [&](const auto& p) { return p.id == id; });
        if (t == kPinnedLocalBgTemplates.end() || !t->allianceStart) continue;
        const auto a = std::find_if(kPinnedLocalBgStartSites.begin(), kPinnedLocalBgStartSites.end(), [&](const auto& s) { return s.id == t->allianceStart; });
        const auto h = std::find_if(kPinnedLocalBgStartSites.begin(), kPinnedLocalBgStartSites.end(), [&](const auto& s) { return s.id == t->hordeStart; });
        if (a == kPinnedLocalBgStartSites.end() || h == kPinnedLocalBgStartSites.end() || a->map != h->map)
            return fail("Unresolved pinned battleground start sites");
        const uint32_t kind = types.getUInt32(row, 9);
        if (kind != 3 && kind != 4) return fail("Wrong battleground DBC instance type");
        bool mapped = false;
        for (uint32_t field = 1; field <= 8; ++field) if (types.getUInt32(row, field) == a->map) mapped = true;
        const auto map = std::find_if(maps.begin(), maps.end(), [&](const auto& m) { return m.id == a->map; });
        if (!mapped || map == maps.end() || map->instanceType != kind)
            return fail("Battleground start map disagrees with original map/type tables");
        const uint32_t lo = std::max(t->minLevel, types.getUInt32(row, 30));
        const uint32_t hi = std::min(t->maxLevel, types.getUInt32(row, 31));
        if (!lo || lo > hi || hi > 80) return fail("Invalid original battleground level bounds");
        LocalBgProfile p; p.id = id; p.map = a->map; p.arena = kind == 4;
        p.minTeam = uint8_t(t->minTeam); p.maxTeam = uint8_t(t->maxTeam);
        p.preparationMs = p.arena ? 60000 : 120000; // Explicit local configured defaults, not a global retail config claim.
        p.start = {{{a->map, a->x, a->y, a->z, t->allianceO}, {h->map, h->x, h->y, h->z, t->hordeO}}};
        std::vector<uint32_t> bracketIds;
        for (uint32_t r = 0; r < difficulty.getRecordCount(); ++r) if (difficulty.getUInt32(r, 1) == p.map) {
            const uint32_t bracketId = difficulty.getUInt32(r, 2);
            const uint32_t low = difficulty.getUInt32(r, 3), high = difficulty.getUInt32(r, 4);
            if (bracketId >= 16 || !low || low > high || high > 80 ||
                std::find(bracketIds.begin(), bracketIds.end(), bracketId) != bracketIds.end())
                return fail("Invalid or duplicate PvPDifficulty bracket");
            bracketIds.push_back(bracketId);
            if (low <= hi && high >= lo) p.brackets.push_back({uint8_t(std::max(lo, low)), uint8_t(std::min(hi, high))});
        }
        std::sort(p.brackets.begin(), p.brackets.end(), [](const auto& a, const auto& b) { return a.minLevel < b.minLevel; });
        if (p.brackets.empty()) return fail("Battleground has no original difficulty bracket");
        staged.push_back(std::move(p));
    }
    for(uint32_t row=0;row<types.getRecordCount();++row)if(types.getUInt32(row,0)==6) {
        const auto t=std::find_if(kPinnedLocalBgTemplates.begin(),kPinnedLocalBgTemplates.end(),[](const auto& p){return p.id==6;});
        if(t==kPinnedLocalBgTemplates.end() || types.getUInt32(row,9)!=4)return fail("Invalid original All Arenas pool type");
        const auto lo=std::max(t->minLevel,types.getUInt32(row,30)),hi=std::min(t->maxLevel,types.getUInt32(row,31));
        if(!lo || lo>hi || hi>80)return fail("Invalid original Arena pool level bounds");
        LocalBgProfile pool;pool.id=6;pool.arena=true;pool.maxTeam=5;pool.preparationMs=60000;
        pool.brackets={{uint8_t(lo),uint8_t(hi)}};
        std::vector<uint32_t> mapIds;bool ended=false;
        for(uint32_t field=1;field<=8;++field) {
            const auto mapId=types.getUInt32(row,field);
            if(!mapId || mapId==UINT32_MAX){ended=true;continue;}
            if(ended || std::find(mapIds.begin(),mapIds.end(),mapId)!=mapIds.end())return fail("Noncanonical or duplicate Arena pool map list");
            mapIds.push_back(mapId);
            const auto count=std::count_if(staged.begin(),staged.end(),[&](const auto& p){return p.arena && p.map==mapId;});
            const auto venue=std::find_if(staged.begin(),staged.end(),[&](const auto& p){return p.arena && p.map==mapId;});
            if(count!=1 || venue==staged.end())return fail("Arena pool map has no unique admitted concrete venue");
            const auto source=std::find_if(kPinnedLocalBgTemplates.begin(),kPinnedLocalBgTemplates.end(),[&](const auto& p){return p.id==venue->id;});
            if(source==kPinnedLocalBgTemplates.end() || !source->weight)return fail("Arena pool venue lacks pinned weight");
            pool.pool.push_back({venue->id,source->weight});
            std::vector<LocalBgBracket> intersected;
            for(const auto& a:pool.brackets)for(const auto& b:venue->brackets) {
                const auto low=std::max(a.minLevel,b.minLevel),high=std::min(a.maxLevel,b.maxLevel);
                if(low<=high)intersected.push_back({low,high});
            }
            std::sort(intersected.begin(),intersected.end(),[](const auto& a,const auto& b){return a.minLevel<b.minLevel;});
            if(intersected.empty() || intersected.size()>16)return fail("Arena pool has no shared original bracket");
            pool.brackets=std::move(intersected);
        }
        if(pool.pool.empty())return fail("Empty original Arena pool map list");
        staged.push_back(std::move(pool));
    }
    // BattlegroundMgr::CreateNewBattleground(BATTLEGROUND_RB): battleground_template 32 queues 10 against 10
    // at level 80; GetRandomBG draws one of BattlemasterList 32's maps whose template MinLevel is at most the
    // bracket's minimum, by its Weight, and the battleground is IsRandom.
    for(uint32_t row=0;row<types.getRecordCount();++row)if(types.getUInt32(row,0)==kLocalRandomBattlegroundProfile) {
        const auto t=std::find_if(kPinnedLocalBgTemplates.begin(),kPinnedLocalBgTemplates.end(),[](const auto& p){return p.id==kLocalRandomBattlegroundProfile;});
        if(t==kPinnedLocalBgTemplates.end() || types.getUInt32(row,9)!=3)return fail("Invalid original Random Battleground type");
        const auto lo=std::max(t->minLevel,types.getUInt32(row,30)),hi=std::min(t->maxLevel,types.getUInt32(row,31));
        if(!lo || lo>hi || hi>80)return fail("Invalid original Random Battleground level bounds");
        LocalBgProfile pool;pool.id=kLocalRandomBattlegroundProfile;pool.minTeam=uint8_t(t->minTeam);pool.maxTeam=uint8_t(t->maxTeam);
        pool.preparationMs=120000;pool.brackets={{uint8_t(lo),uint8_t(hi)}};
        std::vector<uint32_t> mapIds;
        for(uint32_t field=1;field<=8;++field) {
            const auto mapId=types.getUInt32(row,field);
            if(!mapId || mapId==UINT32_MAX)break;
            if(std::find(mapIds.begin(),mapIds.end(),mapId)!=mapIds.end())return fail("Duplicate Random Battleground map");
            mapIds.push_back(mapId);
            const auto venue=std::find_if(staged.begin(),staged.end(),[&](const auto& p){return !p.arena && p.map==mapId && p.pool.empty();});
            if(venue==staged.end())continue; // a map this realm does not admit is not drawn
            const auto source=std::find_if(kPinnedLocalBgTemplates.begin(),kPinnedLocalBgTemplates.end(),[&](const auto& p){return p.id==venue->id;});
            if(source==kPinnedLocalBgTemplates.end() || !source->weight || source->minLevel>lo)continue; // GetRandomBG: MinLevel <= minLevel
            pool.pool.push_back({venue->id,source->weight});
        }
        if(!pool.pool.empty())staged.push_back(std::move(pool));
    }
    LocalBattlegroundDirector validator;
    if (!validator.install(staged, error)) return false;
    std::vector<LocalBgBattlemaster> stagedBindings;
    for (const auto& b : kPinnedLocalBattlemasters) if (std::any_of(staged.begin(), staged.end(), [&](const auto& p) { return p.id == b.profile; }))
        stagedBindings.push_back(b);
    if (stagedBindings.empty()) return fail("No admitted battlemaster bindings");
    profiles = std::move(staged); bindings = std::move(stagedBindings); error.clear(); return true;
}
} // namespace wowee::game
