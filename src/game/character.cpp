#include "game/edition_characters.hpp"
#include "core/game_versions.hpp"
#include "game/character.hpp"

namespace wowee {
namespace game {

bool isValidRaceClassCombo(Race race, Class cls) {
    return acceptsCharacter(rosterFor(core::chosenGameVersion()),
                            static_cast<unsigned>(race),static_cast<unsigned>(cls));
}

uint8_t getMaxSkin(Race /*race*/, Gender /*gender*/) { return 9; }
uint8_t getMaxFace(Race /*race*/, Gender /*gender*/) { return 9; }
uint8_t getMaxHairStyle(Race /*race*/, Gender /*gender*/) { return 11; }
uint8_t getMaxHairColor(Race /*race*/, Gender /*gender*/) { return 9; }
uint8_t getMaxFacialFeature(Race /*race*/, Gender /*gender*/) { return 8; }

const char* getRaceName(Race race) {
    switch (race) {
        case Race::HUMAN:       return "Human";
        case Race::ORC:         return "Orc";
        case Race::DWARF:       return "Dwarf";
        case Race::NIGHT_ELF:   return "Night Elf";
        case Race::UNDEAD:      return "Undead";
        case Race::TAUREN:      return "Tauren";
        case Race::GNOME:       return "Gnome";
        case Race::TROLL:       return "Troll";
        case Race::GOBLIN:      return "Goblin";
        case Race::BLOOD_ELF:   return "Blood Elf";
        case Race::DRAENEI:     return "Draenei";
        default:                return "Unknown";
    }
}

const char* getClassName(Class characterClass) {
    switch (characterClass) {
        case Class::WARRIOR:        return "Warrior";
        case Class::PALADIN:        return "Paladin";
        case Class::HUNTER:         return "Hunter";
        case Class::ROGUE:          return "Rogue";
        case Class::PRIEST:         return "Priest";
        case Class::DEATH_KNIGHT:   return "Death Knight";
        case Class::SHAMAN:         return "Shaman";
        case Class::MAGE:           return "Mage";
        case Class::WARLOCK:        return "Warlock";
        case Class::DRUID:          return "Druid";
        default:                    return "Unknown";
    }
}

const char* getGenderName(Gender gender) {
    switch (gender) {
        case Gender::MALE:      return "Male";
        case Gender::FEMALE:    return "Female";
        case Gender::NONBINARY: return "Nonbinary";
        default:                return "Unknown";
    }
}

std::string getPlayerModelPath(Race race, Gender gender, bool useFemaleModel) {
    // Female always uses female model
    // Nonbinary uses chosen model (useFemaleModel parameter)
    // Male always uses male model
    bool useFemale = (gender == Gender::FEMALE) ||
                     (gender == Gender::NONBINARY && useFemaleModel);

    switch (race) {
        case Race::HUMAN:
            return useFemale
                ? "Character\\Human\\Female\\HumanFemale.m2"
                : "Character\\Human\\Male\\HumanMale.m2";
        case Race::ORC:
            return useFemale
                ? "Character\\Orc\\Female\\OrcFemale.m2"
                : "Character\\Orc\\Male\\OrcMale.m2";
        case Race::DWARF:
            return useFemale
                ? "Character\\Dwarf\\Female\\DwarfFemale.m2"
                : "Character\\Dwarf\\Male\\DwarfMale.m2";
        case Race::NIGHT_ELF:
            return useFemale
                ? "Character\\NightElf\\Female\\NightElfFemale.m2"
                : "Character\\NightElf\\Male\\NightElfMale.m2";
        case Race::UNDEAD:
            return useFemale
                ? "Character\\Scourge\\Female\\ScourgeFemale.m2"
                : "Character\\Scourge\\Male\\ScourgeMale.m2";
        case Race::TAUREN:
            return useFemale
                ? "Character\\Tauren\\Female\\TaurenFemale.m2"
                : "Character\\Tauren\\Male\\TaurenMale.m2";
        case Race::GNOME:
            return useFemale
                ? "Character\\Gnome\\Female\\GnomeFemale.m2"
                : "Character\\Gnome\\Male\\GnomeMale.m2";
        case Race::TROLL:
            return useFemale
                ? "Character\\Troll\\Female\\TrollFemale.m2"
                : "Character\\Troll\\Male\\TrollMale.m2";
        case Race::BLOOD_ELF:
            return useFemale
                ? "Character\\BloodElf\\Female\\BloodElfFemale.m2"
                : "Character\\BloodElf\\Male\\BloodElfMale.m2";
        case Race::DRAENEI:
            return useFemale
                ? "Character\\Draenei\\Female\\DraeneiFemale.m2"
                : "Character\\Draenei\\Male\\DraeneiMale.m2";
        default:
            return "Character\\Human\\Male\\HumanMale.m2";
    }
}

bool hasPlayerModel(Race race) {
    switch (race) {
        case Race::HUMAN: case Race::ORC: case Race::DWARF:
        case Race::NIGHT_ELF: case Race::UNDEAD: case Race::TAUREN:
        case Race::GNOME: case Race::TROLL:
        case Race::BLOOD_ELF: case Race::DRAENEI:
            return true;
        // Goblin is playable in a later expansion than any this client speaks,
        // and the switch above has no case for it either.
        default:
            return false;
    }
}

std::string getPlayerModelPath(const Character& character) {
    return getPlayerModelPath(character.race, character.gender, character.useFemaleModel);
}

} // namespace game
} // namespace wowee
