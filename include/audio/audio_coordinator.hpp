#pragma once

#include <cstdint>
#include <chrono>
#include <memory>
#include <string>
#include <unordered_map>
#include <glm/vec3.hpp>

namespace wowee {
namespace pipeline { class AssetManager; }
namespace game { class ZoneManager; }
namespace audio {

class MusicManager;
class FootstepManager;
class ActivitySoundManager;
class MountSoundManager;
class NpcVoiceManager;
class PlayerVoiceManager;
class AmbientSoundManager;
class UiSoundManager;
class CombatSoundManager;
class SpellSoundManager;
class MovementSoundManager;
class SoundProcessingTables;

/// Flat context passed from Renderer into updateZoneAudio() each frame.
/// All values are pre-queried so AudioCoordinator needs no rendering pointers.
struct ZoneAudioContext {
    float deltaTime = 0.0f;
    glm::vec3 cameraPosition{0.0f};
    bool isSwimming = false;
    bool insideWmo = false;
    uint32_t insideWmoId = 0;
    // the WMOAreaTable keys of the WMO group the camera is in (MOHD wmoID, MOGP groupID); 0 / -1 outside.
    uint32_t wmoAreaWmoId = 0;
    int32_t wmoAreaGroupId = -1;
    // Visual weather state for ambient audio sync
    int weatherType = 0;      // 0=none, 1=rain, 2=snow, 3=storm
    float weatherIntensity = 0.0f;
    // the WeatherState (AzerothCore Weather.h / Weather.dbc id) the weather comes from; 0 = fine
    uint32_t weatherState = 0;
    // Visible sky clock after zone ambience overrides (hours in [0, 24)).
    float gameTimeHours = 12.0f;
    // Terrain tile for offline zone lookup
    int tileX = 0, tileY = 0;
    bool hasTile = false;
    // Server-authoritative zone (from SMSG_INIT_WORLD_STATES); 0 = offline
    uint32_t serverZoneId = 0;
    // Zone manager pointer (for zone info and music queries)
    game::ZoneManager* zoneManager = nullptr;
    // the world states the client holds (WorldStateZoneSounds.dbc); nullptr when none are known
    const std::unordered_map<uint32_t, uint32_t>* worldStates = nullptr;
    // the map the player is on (SoundEmitters.dbc); 0xFFFFFFFF when unknown
    uint32_t mapId = 0xFFFFFFFFu;
};

/// Coordinates all audio subsystems.
/// Extracted from Renderer to separate audio lifecycle from rendering.
/// Owned by Application; Renderer and UI components access through Application.
class AudioCoordinator {
public:
    /// Loop Music, from the audio options. Takes effect on the next
    /// track; a track already running is not restarted to obey it.
    void setZoneMusicLooping(bool loop);

    AudioCoordinator();
    ~AudioCoordinator();

    /// Initialize the audio engine and all managers.
    /// @return true if audio is available (engine initialized successfully)
    [[nodiscard]] bool initialize();


    /// Shutdown all audio managers and engine.
    void shutdown();

    // Call after world jobs stop, before restarting glue music. No bank reload.
    void stopWorldAudio();
    void beginWorldAudio();
    void setTransportMusic(uint32_t entry, bool zeppelin, pipeline::AssetManager* assets);

    /// Per-frame zone detection, music transitions, and ambient weather sync.
    /// Called from Renderer::update() with a pre-filled context.
    void updateZoneAudio(const ZoneAudioContext& ctx);

    /// 4.1894 SoundEntriesAdvanced, SoundFilter(Elem), SoundProviderPreferences and
    /// SoundSamplePreferences, handed to the AudioEngine; once the asset manager is up.
    void loadSoundProcessing(pipeline::AssetManager* assets);
    /// The SoundProviderPreferences id for where the listener is (0 = none).
    [[nodiscard]] uint32_t environmentFor(const ZoneAudioContext& ctx, uint32_t areaId) const;
    /// The SoundFilter of a death knight's voice for this race and gender (0 when none).
    [[nodiscard]] uint32_t deathKnightVoiceFilter(uint8_t race, bool female) const;

    [[nodiscard]] const std::string& getCurrentZoneName() const { return currentZoneName_; }
    [[nodiscard]] uint32_t getCurrentZoneId() const { return currentZoneId_; }

    /// Called when the "Enable WoWee Music" setting is turned off. If one of
    /// the WoWee (file-based) tracks is currently playing, crossfade to a
    /// stock track so the disable takes effect immediately instead of waiting
    /// for the track to end.
    void onOriginalSoundtrackDisabled(game::ZoneManager* zm);

    /// 4.1547 the interface's PlayMusic(file) / StopMusic(): a script track
    /// that holds the music voice, looping, until StopMusic; the zone
    /// playlist then resumes from a fresh pick.
    bool playScriptMusic(const std::string& path);
    void stopScriptMusic();
    [[nodiscard]] bool isScriptMusicActive() const { return scriptMusicActive_; }

    // Accessors for all audio managers (same interface as Renderer had)
    MusicManager* getMusicManager() { return musicManager_.get(); }
    FootstepManager* getFootstepManager() { return footstepManager_.get(); }
    ActivitySoundManager* getActivitySoundManager() { return activitySoundManager_.get(); }
    MountSoundManager* getMountSoundManager() { return mountSoundManager_.get(); }
    NpcVoiceManager* getNpcVoiceManager() { return npcVoiceManager_.get(); }
    PlayerVoiceManager* getPlayerVoiceManager() { return playerVoiceManager_.get(); }
    AmbientSoundManager* getAmbientSoundManager() { return ambientSoundManager_.get(); }
    UiSoundManager* getUiSoundManager() { return uiSoundManager_.get(); }
    CombatSoundManager* getCombatSoundManager() { return combatSoundManager_.get(); }
    SpellSoundManager* getSpellSoundManager() { return spellSoundManager_.get(); }
    MovementSoundManager* getMovementSoundManager() { return movementSoundManager_.get(); }

private:
    void playZoneMusic(const std::string& music);
    /// 4.1866 A track for the area: the music a WorldStateZoneSounds row switches in while its world state holds,
    /// else the area's own ZoneMusic (ZoneManager::getRandomMusic).
    std::string randomZoneMusic(game::ZoneManager* zm, uint32_t areaId, float gameTimeHours);
    std::unordered_map<uint32_t, uint32_t> worldStates_; // 4.1866 copied from the last ZoneAudioContext

    std::unique_ptr<MusicManager> musicManager_;
    std::unique_ptr<FootstepManager> footstepManager_;
    std::unique_ptr<ActivitySoundManager> activitySoundManager_;
    std::unique_ptr<MountSoundManager> mountSoundManager_;
    std::unique_ptr<NpcVoiceManager> npcVoiceManager_;
    std::unique_ptr<PlayerVoiceManager> playerVoiceManager_;
    std::unique_ptr<AmbientSoundManager> ambientSoundManager_;
    std::unique_ptr<UiSoundManager> uiSoundManager_;
    std::unique_ptr<CombatSoundManager> combatSoundManager_;
    std::unique_ptr<SpellSoundManager> spellSoundManager_;
    std::unique_ptr<MovementSoundManager> movementSoundManager_;

    uint32_t musicTransport_ = 0;
    bool scriptMusicActive_ = false; // 4.1547 PlayMusic until StopMusic
    std::shared_ptr<const SoundProcessingTables> soundProcessing_;  // 4.1894
    std::string transportMusicPath_;
    std::string transportTracks_[2];
    bool transportTrackScanned_[2] = {};
    std::chrono::steady_clock::time_point transportMusicRetryAt_{};
    bool audioAvailable_ = false;
    bool worldAudioActive_ = true;

    // Zone/music state - moved from Renderer
    uint32_t playingMusicArea_ = 0;
    int playingMusicPeriod_ = -1;
    float musicTimeHours_ = 12;
    uint32_t currentZoneId_ = 0;
    std::string currentZoneName_;
    bool inTavern_ = false;
    bool inBlacksmith_ = false;
    float musicSwitchCooldown_ = 0.0f;
    // ZoneMusic's silence after a track (seconds left; negative: no silence pending) and the intro stings
    // (ZoneIntroMusicTable) last played, by intro id, for their MinDelayMinutes.
    float musicSilenceRemaining_ = -1.0f;
    uint32_t lastMusicAreaId_ = 0;
    std::unordered_map<uint32_t, std::chrono::steady_clock::time_point> introPlayedAt_;
};

} // namespace audio
} // namespace wowee
