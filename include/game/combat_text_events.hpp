#pragma once
// P19 COMBAT_TEXT_UPDATE, the scrolling self combat text of Blizzard_CombatText (Blizzard_CombatText.lua:177-330):
// (messageType, data, arg3, arg4) for what happens to the player - the hits, misses and heals it takes, the power it
// gains and the honor it earns. The world-space numbers stay this client's own (the stock client draws those natively
// too); this is the addon's separate column beside the character.
//   DAMAGE / DAMAGE_CRIT / SPELL_DAMAGE / SPELL_DAMAGE_CRIT   data = amount
//   HEAL / HEAL_CRIT / PERIODIC_HEAL                            data = healer's name, arg3 = amount
//   MISS DODGE PARRY BLOCK EVADE IMMUNE DEFLECT REFLECT RESIST ABSORB, SPELL_ + the same for a spell
//   ENERGIZE                                                    data = amount, arg3 = MANA / RAGE / FOCUS / ENERGY / RUNIC_POWER
//   HONOR_GAINED                                                data = amount
#include "game/spell_defines.hpp"
#include "game/framexml_notice_events.hpp"
#include <optional>
#include <string>

namespace wowee::game {

inline const char* combatTextPowerToken(uint8_t power) {
    switch (power) {
        case 0: return "MANA"; case 1: return "RAGE"; case 2: return "FOCUS"; case 3: return "ENERGY"; case 6: return "RUNIC_POWER";
        default: return "";
    }
}

/// The COMBAT_TEXT_UPDATE for an entry whose target is the player (HONOR_GAINED: the player's own gain).
inline std::optional<FrameXmlEvent> combatTextUpdateFor(CombatTextEntry::Type type, int32_t amount, uint32_t spellId,
                                                        const std::string& sourceName, uint8_t powerType) {
    using T = CombatTextEntry;
    const std::string n = std::to_string(amount);
    const auto avoid = [&](const char* what) -> std::optional<FrameXmlEvent> {
        return FrameXmlEvent{"COMBAT_TEXT_UPDATE", {(spellId ? std::string("SPELL_") : std::string()) + what}};
    };
    switch (type) {
        case T::MELEE_DAMAGE: case T::GLANCING: case T::CRUSHING: return FrameXmlEvent{"COMBAT_TEXT_UPDATE", {"DAMAGE", n}};
        case T::SPELL_DAMAGE: case T::PERIODIC_DAMAGE: return FrameXmlEvent{"COMBAT_TEXT_UPDATE", {"SPELL_DAMAGE", n}};
        case T::CRIT_DAMAGE: return FrameXmlEvent{"COMBAT_TEXT_UPDATE", {spellId ? "SPELL_DAMAGE_CRIT" : "DAMAGE_CRIT", n}};
        case T::HEAL: return FrameXmlEvent{"COMBAT_TEXT_UPDATE", {"HEAL", sourceName, n}};
        case T::CRIT_HEAL: return FrameXmlEvent{"COMBAT_TEXT_UPDATE", {"HEAL_CRIT", sourceName, n}};
        case T::PERIODIC_HEAL: return FrameXmlEvent{"COMBAT_TEXT_UPDATE", {"PERIODIC_HEAL", sourceName, n}};
        case T::MISS: return avoid("MISS");
        case T::DODGE: return avoid("DODGE");
        case T::PARRY: return avoid("PARRY");
        case T::BLOCK: return avoid("BLOCK");
        case T::EVADE: return avoid("EVADE");
        case T::IMMUNE: return avoid("IMMUNE");
        case T::DEFLECT: return avoid("DEFLECT");
        case T::REFLECT: return avoid("REFLECT");
        case T::RESIST: return avoid("RESIST");
        case T::ABSORB: return avoid("ABSORB");
        case T::ENERGIZE: {
            const char* token = combatTextPowerToken(powerType);
            if (!*token || amount <= 0) return std::nullopt;
            return FrameXmlEvent{"COMBAT_TEXT_UPDATE", {"ENERGIZE", n, token}};
        }
        case T::HONOR_GAIN: return FrameXmlEvent{"COMBAT_TEXT_UPDATE", {"HONOR_GAINED", n}};
        default: return std::nullopt;
    }
}

} // namespace wowee::game
