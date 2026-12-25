#pragma once

#include <vector>
#include <memory>
#include <string>
#include <cstdint>
#include <array>
#include <unordered_map>

namespace wowee {
namespace pipeline {
class AssetManager;
}

namespace audio {

class SpellSoundManager {
public:
    SpellSoundManager() = default;
    ~SpellSoundManager() = default;

    // Initialization
    bool initialize(pipeline::AssetManager* assets);
    void shutdown();

    // Volume control
    void setVolumeScale(float scale);
    [[nodiscard]] float getVolumeScale() const { return volumeScale_; }

    // Magic school types
    enum class MagicSchool {
        FIRE,
        FROST,
        HOLY,
        NATURE,
        SHADOW,
        ARCANE,
        PHYSICAL  // Non-magical abilities
    };

    // Spell power level
    enum class SpellPower {
        LOW,      // Weak spells, low level
        MEDIUM,   // Standard spells
        HIGH      // Powerful spells
    };

    // Spell casting sounds
    // 4.1503 `visualId` is the spell's SpellVisualID (Spell.dbc column 131): when its precast / cast / impact kit
    // names a sound (SpellVisualKit.SoundID -> SoundEntries), that original sound plays - Fireball's impact is
    // "Molten Blast Impact", Flash Heal's "Flash Heal" - and the school library is only the fallback for spells
    // whose visual is unknown.
    void playPrecast(MagicSchool school, SpellPower power, uint32_t visualId);
    void playCast(MagicSchool school, uint32_t visualId);
    void playImpact(MagicSchool school, SpellPower power, uint32_t visualId);
    void playPrecast(MagicSchool school, SpellPower power);  // Channeling/preparation
    void stopPrecast();                                       // Stop precast sound early
    void playCast(MagicSchool school);                        // When spell fires
    void playImpact(MagicSchool school, SpellPower power);    // When spell hits target


private:
    struct SpellSample {
        std::string path;
        std::vector<uint8_t> data;
        bool loaded;
    };

    // Precast sound libraries (channeling)
    std::vector<SpellSample> precastFireLowSounds_;
    std::vector<SpellSample> precastFireMediumSounds_;
    std::vector<SpellSample> precastFireHighSounds_;
    std::vector<SpellSample> precastFrostLowSounds_;
    std::vector<SpellSample> precastFrostMediumSounds_;
    std::vector<SpellSample> precastFrostHighSounds_;
    std::vector<SpellSample> precastHolyLowSounds_;
    std::vector<SpellSample> precastHolyMediumSounds_;
    std::vector<SpellSample> precastHolyHighSounds_;
    std::vector<SpellSample> precastNatureLowSounds_;
    std::vector<SpellSample> precastNatureMediumSounds_;
    std::vector<SpellSample> precastNatureHighSounds_;
    std::vector<SpellSample> precastShadowLowSounds_;
    std::vector<SpellSample> precastShadowMediumSounds_;
    std::vector<SpellSample> precastShadowHighSounds_;
    std::vector<SpellSample> precastArcaneSounds_;

    // Cast sound libraries (spell release)
    std::vector<SpellSample> castFireSounds_;
    std::vector<SpellSample> castFrostSounds_;
    std::vector<SpellSample> castHolySounds_;
    std::vector<SpellSample> castNatureSounds_;
    std::vector<SpellSample> castShadowSounds_;

    // Impact sound libraries (spell hits)
    std::vector<SpellSample> impactFireballSounds_;
    std::vector<SpellSample> impactBlizzardSounds_;
    std::vector<SpellSample> impactHolySounds_;
    std::vector<SpellSample> impactArcaneMissileSounds_;

    // State tracking
    float volumeScale_ = 1.0f;
    bool initialized_ = false;
    // SpellVisual -> SpellVisualKit -> SoundEntries, loaded on first use.
    enum class KitSlot : uint8_t { Precast = 0, Cast = 1, Impact = 2 };
    void loadVisualKitSounds();
    [[nodiscard]] const std::vector<std::string>* visualKitSoundPaths(uint32_t visualId, KitSlot slot);
    pipeline::AssetManager* assets_ = nullptr;
    bool visualKitsLoaded_ = false;
    std::unordered_map<uint32_t, std::array<uint32_t,3>> visualKitSounds_; // visual -> SoundEntries id per slot
    std::unordered_map<uint32_t, std::vector<std::string>> soundEntryPaths_;
    uint32_t activePrecastId_ = 0;  // Handle from AudioEngine::playSound2DStoppable()

    // Helper methods
    bool loadSound(const std::string& path, SpellSample& sample, pipeline::AssetManager* assets);
    void playSound(const std::vector<SpellSample>& library, float volumeMultiplier = 1.0f);
    void playRandomSound(const std::vector<SpellSample>& library, float volumeMultiplier = 1.0f);
};

} // namespace audio
} // namespace wowee
