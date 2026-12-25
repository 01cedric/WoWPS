#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <cstdint>
#include <random>
#include <chrono>
#include <glm/glm.hpp>

namespace wowee {
namespace pipeline { class AssetManager; }

namespace audio {

struct VoiceSample {
    std::string path;
    std::vector<uint8_t> data;
};

// NPC voice types (based on creature model/gender)
enum class VoiceType {
    HUMAN_MALE,
    HUMAN_FEMALE,
    DWARF_MALE,
    DWARF_FEMALE,
    NIGHTELF_MALE,
    NIGHTELF_FEMALE,
    ORC_MALE,
    ORC_FEMALE,
    TAUREN_MALE,
    TAUREN_FEMALE,
    TROLL_MALE,
    TROLL_FEMALE,
    UNDEAD_MALE,
    UNDEAD_FEMALE,
    GNOME_MALE,
    GNOME_FEMALE,
    GOBLIN_MALE,
    GOBLIN_FEMALE,
    BLOODELF_MALE,
    BLOODELF_FEMALE,
    DRAENEI_MALE,
    DRAENEI_FEMALE,
    GENERIC,  // Fallback
};

class NpcVoiceManager {
public:
    NpcVoiceManager();
    ~NpcVoiceManager();

    bool initialize(pipeline::AssetManager* assets);
    void shutdown();
    void resetWorldState();

    // Play NPC interaction sounds
    // displayId: CreatureDisplayInfo.NPCSoundID -> NPCSounds.dbc names
    // the display's own greeting / farewell / pissed SoundEntries (guards,
    // officials, warriors, named NPCs); the race banks are the fallback.
    void playGreeting(uint64_t npcGuid, VoiceType voiceType, const glm::vec3& position, uint32_t displayId = 0);
    void playFarewell(uint64_t npcGuid, VoiceType voiceType, const glm::vec3& position, uint32_t displayId = 0);
    void playVendor(uint64_t npcGuid, VoiceType voiceType, const glm::vec3& position, uint32_t displayId = 0);
    void playPissed(uint64_t npcGuid, VoiceType voiceType, const glm::vec3& position, uint32_t displayId = 0);

    // Play NPC combat sounds
    void playAggro(uint64_t npcGuid, uint32_t displayId, VoiceType voiceType,
                   const glm::vec3& position);
    void playCombatAttack(uint64_t npcGuid, uint32_t displayId,
                          const glm::vec3& position);

    void playCombatWound(uint64_t npcGuid, uint32_t displayId, const glm::vec3& position);
    void playCombatDeath(uint64_t npcGuid, uint32_t displayId, const glm::vec3& position);
    /// 4.1922 SMSG_PET_ACTION_SOUND: CreatureSoundData SoundPetAttackID (action 1, PET_ACTION_ATTACK) or
    /// SoundPetOrderID (action 0, PET_ACTION_SPECIAL_SPELL) of the pet's display.
    bool playPetAction(uint32_t displayId, int32_t action, const glm::vec3& position);
    /// 4.1922 SMSG_PET_DISMISS_SOUND: SoundPetDismissID of the model's sound set (CreatureModelData.SoundID).
    bool playPetDismiss(uint32_t modelId, const glm::vec3& position);

    void setVolumeScale(float scale) { volumeScale_ = scale; }
    [[nodiscard]] float getVolumeScale() const { return volumeScale_; }

private:
    enum class SoundCategory {
        GREETING,
        FAREWELL,
        VENDOR,
        PISSED,
        AGGRO,
        FLEE
    };

public:
    // CreatureTextMgr::SendSound: SMSG_PLAY_SOUND of a creature_text line's
    // SoundEntries.dbc id - the client plays it unpositioned.
    bool playCreatureTextSound(uint32_t soundId);
private:
    void loadVoiceSounds();
    void loadCreatureAggroSounds();
    bool loadSound(const std::string& path, VoiceSample& sample);
    bool playSoundEntry(uint32_t soundId, const glm::vec3& position, float referenceDistance = 1.0f);
    void playSound(uint64_t npcGuid, VoiceType voiceType, SoundCategory category, const glm::vec3& position,
                   uint32_t displayId = 0);
    // CreatureDisplayInfo field 12 (NPCSoundID) -> NPCSounds.dbc
    // {greeting, farewell, pissed} SoundEntries ids.
    struct NpcSoundSet { uint32_t greeting = 0, farewell = 0, pissed = 0; };
    std::unordered_map<uint32_t, NpcSoundSet> npcSoundsByDisplay_;

    pipeline::AssetManager* assetManager_ = nullptr;
    float volumeScale_ = 1.0f;

    // Voice samples grouped by type and category
    std::unordered_map<VoiceType, std::vector<VoiceSample>> greetingLibrary_;
    std::unordered_map<VoiceType, std::vector<VoiceSample>> farewellLibrary_;
    std::unordered_map<VoiceType, std::vector<VoiceSample>> vendorLibrary_;
    std::unordered_map<VoiceType, std::vector<VoiceSample>> pissedLibrary_;
    std::unordered_map<VoiceType, std::vector<VoiceSample>> aggroLibrary_;
    std::unordered_map<VoiceType, std::vector<VoiceSample>> fleeLibrary_;

    // CreatureDisplayInfo/CreatureModelData sound set ->
    // CreatureSoundData.SoundAggroID. These are the model-specific combat
    // barks used by hostile creatures; the race voice library above is only
    // a fallback for incomplete DBC rows.
    std::unordered_map<uint32_t, uint32_t> creatureAggroSoundByDisplay_;
    // CreatureSoundData fields 28-30 (3.3.5a): SoundPetAttackID, SoundPetOrderID, SoundPetDismissID.
    std::unordered_map<uint32_t, uint32_t> petAttackSoundByDisplay_, petOrderSoundByDisplay_, petDismissSoundByModel_;
    std::unordered_map<uint32_t, uint32_t> creatureAttackSoundByDisplay_;
    std::unordered_map<uint32_t, uint32_t> creatureWoundSoundByDisplay_;
    std::unordered_map<uint32_t, uint32_t> creatureDeathSoundByDisplay_;
    std::unordered_set<uint64_t> missingCombatMappings_;
    void playCombatEvent(uint64_t npcGuid, uint32_t displayId, const glm::vec3& position,
                         const std::unordered_map<uint32_t, uint32_t>& mappings,
                         std::unordered_map<uint64_t, std::chrono::steady_clock::time_point>& cooldowns,
                         float cooldownSeconds, uint32_t category, const char* label);

    // Cooldown tracking (prevent spam clicking same NPC)
    std::unordered_map<uint64_t, std::chrono::steady_clock::time_point> lastPlayTime_;
    std::unordered_map<uint64_t, std::chrono::steady_clock::time_point> lastAggroTime_;
    std::unordered_map<uint64_t, std::chrono::steady_clock::time_point> lastCombatVocalTime_;
    std::unordered_map<uint64_t, std::chrono::steady_clock::time_point> lastWoundTime_;
    std::unordered_map<uint64_t, std::chrono::steady_clock::time_point> lastDeathTime_;
    std::unordered_map<uint64_t, int> clickCount_;  // Track clicks for pissed sounds
    static constexpr float GREETING_COOLDOWN = 2.0f;  // seconds
    static constexpr float AGGRO_COOLDOWN = 5.0f;     // duplicate AI_REACTION/ATTACKSTART guard
    static constexpr float COMBAT_VOCAL_COOLDOWN = 1.25f;
    static constexpr int PISSED_CLICK_THRESHOLD = 5;  // clicks before pissed

    std::mt19937 rng_;
};

} // namespace audio
} // namespace wowee
