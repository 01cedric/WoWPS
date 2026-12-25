#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>

namespace wowee::game::detail {

// Keep the first player definition in preference to the first NPC definition.
// Compact in place. An import can contain thousands of large spell records.
template<class Import>
void compactEntrySpells(Import& out) {
    std::unordered_map<uint32_t,size_t> keep;
    keep.reserve(out.spells.size());
    for (size_t i=0;i<out.spells.size();++i) {
        const auto& d=out.spells[i];
        auto [it,first]=keep.emplace(d.id,i);
        if (!first && out.spells[it->second].npcOnly && !d.npcOnly) it->second=i;
    }
    if (keep.size()==out.spells.size()) return;
    size_t write=0;
    for (size_t i=0;i<out.spells.size();++i) {
        auto& d=out.spells[i];
        if (keep.at(d.id)!=i) {
            out.audit.push_back({d.id,d.allowableClasses,false,
                d.npcOnly?"duplicate id: NPC copy dropped":"duplicate id: later player copy dropped"});
            continue;
        }
        if (write!=i) out.spells[write]=std::move(d);
        ++write;
    }
    out.spells.resize(write);
}

// Only display text can fall back. Invalid IDs, masks and broken source flags
// remain errors in LocalGameplay::setStarterSpells. A nonempty reason must
// always remain nonempty, as it blocks casting an unsupported ability.
template<class Spells>
size_t normalizeEntryLabels(Spells& spells) {
    size_t changed=0;
    for (auto& d:spells) {
        if (d.name.size()>96) {
            d.name="Spell #"+std::to_string(d.id);
            ++changed;
        }
        if (d.unsupportedReason.size()>256) {
            d.unsupportedReason="This ability is unavailable in the local realm.";
            ++changed;
        }
    }
    return changed;
}
} // namespace wowee::game::detail
