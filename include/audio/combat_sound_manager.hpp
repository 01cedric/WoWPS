#pragma once

#include <vector>
#include <memory>
#include <string>
#include <cstdint>
#include <unordered_map>

namespace wowee {
namespace pipeline {
class AssetManager;
}

namespace audio {

class CombatSoundManager {
public:
    CombatSoundManager() = default;
    ~CombatSoundManager() = default;

    // Initialization
    bool initialize(pipeline::AssetManager* assets);
    void shutdown();

    // Volume control
    void setVolumeScale(float scale);
    [[nodiscard]] float getVolumeScale() const { return volumeScale_; }

    // Weapon swing sounds (whoosh sounds before impact)
    enum class WeaponSize {
        SMALL,   // 1H weapons (daggers, swords, maces)
        MEDIUM,  // 2H weapons (2H swords, axes)
        LARGE    // 2H heavy weapons (polearms, staves)
    };

    void playWeaponSwing(WeaponSize size, bool isCrit = false);
    void playWeaponMiss(bool twoHanded = false);

    // Impact sounds (when weapon hits target)
    enum class ImpactType {
        FLESH,        // Hit unarmored/cloth
        CHAIN,        // Hit chain armor
        PLATE,        // Hit plate armor
        SHIELD,       // Hit shield
        METAL_WEAPON, // Parry/weapon clash
        WOOD,         // Hit wooden objects
        STONE         // Hit stone/rock
    };

    void playImpact(WeaponSize weaponSize, ImpactType impactType, bool isCrit = false);


    // the original's melee sounds: WeaponImpactSounds.dbc by the
    // weapon's sound subclass and what it struck, WeaponSwingSounds2.dbc for
    // the swing. Item entries are Item.dbc ids (0 = none). Returns false when
    // the tables are unavailable, and the caller keeps the fixed bank above.
    struct MeleeSoundItems {
        uint32_t weapon = 0;        // attacker's main hand
        uint32_t victimChest = 0;   // struck body's chest piece
        uint32_t victimOffhand = 0; // the blocking shield
        uint32_t victimWeapon = 0;  // the parrying weapon
    };
    enum class MeleeOutcome { HIT, CRIT, MISS, DODGE, PARRY, BLOCK };
    bool playMeleeFromTables(const MeleeSoundItems& items, MeleeOutcome outcome);

    // the original's sheathe and draw sounds: SheatheSoundLookups.dbc
    // (ItemClass, ItemSubclass, Material, CheckMaterial, SheatheSound,
    // UnsheatheSound) by the drawn item's Item.dbc class, subclass and
    // material. itemEntry is an Item.dbc id. Returns false when no row matches.
    bool playSheathe(uint32_t itemEntry, bool sheathing);

    // Player character vocals
    enum class PlayerRace {
        BLOOD_ELF_MALE,
        BLOOD_ELF_FEMALE,
        DRAENEI_MALE,
        DRAENEI_FEMALE
    };


private:
    struct CombatSample {
        std::string path;
        std::vector<uint8_t> data;
        bool loaded;
    };

    // Weapon swing sound libraries
    std::vector<CombatSample> swingSmallSounds_;
    std::vector<CombatSample> swingMediumSounds_;
    std::vector<CombatSample> swingLargeSounds_;
    std::vector<CombatSample> swingSmallCritSounds_;
    std::vector<CombatSample> swingMediumCritSounds_;
    std::vector<CombatSample> swingLargeCritSounds_;
    std::vector<CombatSample> missWhoosh1HSounds_;
    std::vector<CombatSample> missWhoosh2HSounds_;

    // Impact sound libraries (using 1H axe as base - similar across weapon types)
    std::vector<CombatSample> hitFleshSounds_;
    std::vector<CombatSample> hitChainSounds_;
    std::vector<CombatSample> hitPlateSounds_;
    std::vector<CombatSample> hitShieldSounds_;
    std::vector<CombatSample> hitMetalWeaponSounds_;
    std::vector<CombatSample> hitWoodSounds_;
    std::vector<CombatSample> hitStoneSounds_;
    std::vector<CombatSample> hitFleshCritSounds_;
    std::vector<CombatSample> hitChainCritSounds_;
    std::vector<CombatSample> hitPlateCritSounds_;
    std::vector<CombatSample> hitShieldCritSounds_;

    // Emote sounds

    // Player character vocal libraries




    // State tracking
    float volumeScale_ = 1.0f;
    bool initialized_ = false;

    // melee sound tables (built on first use)
    struct ItemSoundInfo { uint32_t itemClass = 0, subclass = 0; int32_t soundOverride = -1, material = -1; };
    struct ImpactRow { uint32_t normal[10] = {}; uint32_t crit[10] = {}; };
    pipeline::AssetManager* assets_ = nullptr;
    bool meleeTablesBuilt_ = false;
    std::unordered_map<uint32_t, ItemSoundInfo> itemSounds_;
    std::unordered_map<uint32_t, ImpactRow> impactRows_;
    uint32_t swingSoundIds_[6] = {};
    struct SheatheRow { uint32_t itemClass = 0, subclass = 0; int32_t material = 0; bool checkMaterial = false; uint32_t sheathe = 0, unsheathe = 0; };
    std::vector<SheatheRow> sheatheRows_;
    void buildMeleeTables();
    [[nodiscard]] const ItemSoundInfo* itemSoundInfo(uint32_t entry) const;
    bool playSoundEntryId(uint32_t soundId, float volumeMultiplier);

    // Helper methods
    bool loadSound(const std::string& path, CombatSample& sample, pipeline::AssetManager* assets);
    void playSound(const std::vector<CombatSample>& library, float volumeMultiplier = 1.0f);
    void playRandomSound(const std::vector<CombatSample>& library, float volumeMultiplier = 1.0f);
};

} // namespace audio
} // namespace wowee
