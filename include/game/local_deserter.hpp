#pragma once
// Deserter (26013): Player::LeaveBattleground casts it on a character who leaves a battleground in
// progress or waiting to start (CONFIG_BATTLEGROUND_CAST_DESERTER); BattlegroundMgr refuses a queue while it lasts.
// One self SPELL_AURA_DUMMY whose duration and DEATH_PERSISTENT attribute come from the client tables.
#include "game/local_gameplay.hpp"
#include "pipeline/dbc_loader.hpp"
#include <optional>

namespace wowee::game {
inline constexpr uint32_t kLocalDeserterSpell = 26013;
inline std::optional<LocalSpellDefinition> importClientDeserterSpell(const pipeline::DBCFile* spells, const pipeline::DBCFile* durations,
                                                                    const pipeline::DBCFile* icons) {
    if (!spells || !spells->isLoaded() || spells->getFieldCount() != 234 || !durations || !durations->isLoaded()) return std::nullopt;
    for (uint32_t row = 0; row < spells->getRecordCount(); ++row) {
        if (spells->getUInt32(row, 0) != kLocalDeserterSpell) continue;
        const auto u = [&](uint32_t col) { return spells->getUInt32(row, col); };
        if (u(71) != 6 || u(95) != 4 || u(72) || u(73)) return std::nullopt;
        int32_t ms = 0;
        for (uint32_t d = 0; d < durations->getRecordCount(); ++d)
            if (durations->getUInt32(d, 0) == u(40)) ms = durations->getInt32(d, 1);
        if (ms <= 0 || ms > 86400000) return std::nullopt;
        LocalSpellDefinition def;
        def.id = kLocalDeserterSpell; def.clientSpell = true; def.triggeredOnly = true;
        def.name = spells->getString(row, 136); def.iconId = u(133);
        if (icons && icons->isLoaded())
            for (uint32_t i = 0; i < icons->getRecordCount(); ++i) if (icons->getUInt32(i, 0) == def.iconId) def.iconPath = icons->getString(i, 1);
        def.durationMs = uint32_t(ms);
        def.deathPersistent = (u(7) & 0x00100000u) != 0; // SPELL_ATTR3_DEATH_PERSISTENT
        return def;
    }
    return std::nullopt;
}
}
