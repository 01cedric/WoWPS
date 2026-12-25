#pragma once
#include "game/local_spell_amount.hpp"
#include <map>
#include <tuple>
namespace wowee::game {
// P20 LAN268 Player::AddSpellMod's SMSG_SET_FLAT_SPELL_MODIFIER / SMSG_SET_PCT_SPELL_MODIFIER state: for every SpellModType
// (flat: aura 107, pct: aura 108), SpellModOp and bit of the 96-bit family mask, the sum of the amounts of the character's
// modifiers of that type and op that cover the bit (the value AddSpellMod writes for each bit of a changed modifier).
// The modifiers are the ones the realm applies (localSpellAmountModifier, localSpellCastTime, ...): the passive talents'
// and the active group's glyph auras' passiveCastModifiers, a worn enchantment's or set bonus's equip modifiers and a timed
// aura's while held. The packet carries no spell family, so neither does the table. Key: (pct, op, bit).
using LocalSpellModTable = std::map<std::tuple<bool, uint8_t, uint8_t>, int32_t>;
inline LocalSpellModTable localSpellModTable(const LocalRealmPlayer& p, const LocalWorldContent& c) {
    LocalSpellModTable table;
    if (p.dead || p.classId < 1 || p.classId > 11 || !validLocalTalents(p)) return table;
    const auto add = [&](const LocalPassiveCastModifier& mod) {
        if (!mod.active || !mod.amount || mod.operation > 28) return;
        for (uint8_t bit = 0; bit < 96; ++bit)
            if (mod.mask[bit / 32] & (1u << (bit % 32))) {
                auto& v = table[{mod.percentage, mod.operation, bit}];
                v = int32_t(std::clamp<int64_t>(int64_t(v) + mod.amount, INT32_MIN, INT32_MAX));
            }
    };
    const auto apply = [&](const LocalSpellDefinition& source) { for (const auto& mod : source.passiveCastModifiers) add(mod); };
    for (uint32_t family = 1; family <= 17; ++family) forEachLocalItemEnchantSpellMod(p, family, add); // SPELLFAMILY_MAGE .. PET
    for (auto [id, rank] : p.talents) {
        const auto* talent = localTalentSpell(c, id, rank);
        if (!talent || !talent->passive || !talent->unsupportedReason.empty() ||
            !(talent->allowableClasses & (1u << (p.classId - 1))) || !localTalentPrerequisitesReady(p, c, *talent)) continue;
        apply(*talent);
    }
    forEachLocalGlyphPassive(p, c, apply);
    for (const auto& a : p.statAuras) if (a.remainingMs && a.mapId == p.mapId && a.instanceId == p.instanceId)
        if (const auto* buff = c.spell(a.spellId); buff && buff->buffTimedSpellMods && buff->unsupportedReason.empty()) apply(*buff);
    for (auto it = table.begin(); it != table.end();) it = it->second ? std::next(it) : table.erase(it);
    return table;
}
}
