#pragma once
// the character's spoken error voices (VocalUISounds.dbc).
//
// The 3.3.5a client plays a race- and gender-specific line ("I can't carry any
// more", "Not enough mana") alongside certain red error texts. VocalUISounds.dbc
// rows are (ID, VocalUIEnum, RaceID, NormalSound[male, female],
// PissedSound[male, female]); the enum is the client's own, and its meaning is
// readable from the SoundEntries names the rows point at (HumanMale_InventoryFull
// for 0, ..._CantCastNoMana for 15, ..._NoRage for 63 and so on).
//
// Deviation: the real client keys the voice by the game error code it raised.
// This client receives most errors as their GlobalStrings text, so the voice is
// chosen by that text instead. Only the texts whose voice is unambiguous are
// mapped; anything else stays silent, as an unmapped error does in the client.
#include <cctype>
#include <optional>
#include <string>
#include <string_view>

namespace wowee::audio {

/// Lower-cased, trailing punctuation and spaces trimmed - the GlobalStrings
/// texts carry a full stop on some variants and not on others.
inline std::string normalizeVocalErrorText(std::string_view text) {
    std::string s(text);
    while (!s.empty() && (s.back() == '.' || s.back() == '!' || s.back() == ' ')) s.pop_back();
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// The VocalUIEnum for an error text, or nothing when the client plays no voice.
inline std::optional<int> vocalErrorForText(std::string_view text) {
    const std::string s = normalizeVocalErrorText(text);
    struct Row { const char* text; int vocal; };
    static constexpr Row kExact[] = {
        {"inventory is full", 0},                        // ERR_INV_FULL
        {"ammo needs to be in the paper doll ammo slot before it can be fired", 1}, // ERR_NO_AMMO
        {"item is not ready yet", 5},                    // ERR_ITEM_COOLDOWN
        {"your party is full", 8},                       // ERR_GROUP_FULL
        {"target is too far away", 10},                  // ERR_OUT_OF_RANGE (interaction)
        {"you are too far away", 10},                    // ERR_TOO_FAR_TO_INTERACT
        {"invalid target", 11},                          // SPELL_FAILED_BAD_TARGETS
        {"spell is not ready yet", 12},                  // SPELL_FAILED_NOT_READY / ERR_SPELL_COOLDOWN
        {"that item is locked", 14},                     // ERR_ITEM_LOCKED
        {"item is locked", 14},
        {"not enough mana", 15},                         // ERR_OUT_OF_MANA
        {"that bag is full", 29},                        // ERR_BAG_FULL
        {"you can't carry any more of those items", 30}, // ERR_ITEM_MAX_COUNT
        {"you don't have enough money", 39},             // ERR_NOT_ENOUGH_MONEY
        {"you have no target", 45},                      // ERR_GENERIC_NO_TARGET
        {"out of range", 46},                            // SPELL_FAILED_OUT_OF_RANGE
        {"ability is not ready yet", 50},                // ERR_ABILITY_COOLDOWN
        {"not enough rage", 63},                         // ERR_OUT_OF_RAGE
        {"not enough energy", 64},                       // ERR_OUT_OF_ENERGY
    };
    for (const auto& r : kExact) if (s == r.text) return r.vocal;
    // "%s is already in a group." (ERR_ALREADY_IN_GROUP_S) names the player first.
    static constexpr std::string_view kInGroup = " is already in a group";
    if (s.size() > kInGroup.size() && s.compare(s.size() - kInGroup.size(), kInGroup.size(), kInGroup) == 0)
        return 20;
    return std::nullopt;
}

}  // namespace wowee::audio
