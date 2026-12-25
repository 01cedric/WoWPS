#pragma once

#include <cstdint>
#include <random>
#include <string>
#include <vector>
#include <chrono>
#include <unordered_map>

#include "audio/sound_tables.hpp"

namespace wowee {
namespace pipeline { class AssetManager; }

namespace audio {

enum class FootstepSurface : uint8_t {
    STONE = 0,
    DIRT,
    GRASS,
    WOOD,
    METAL,
    WATER,
    SNOW
};

// Which sample bank a step draws from.
// Note: the heavy bank is named HEAVY (not HUGE) because Windows math headers
// define HUGE as a macro.
enum class FootstepBank : uint8_t {
    CHARACTER = 0,  // medium/large biped footsteps (also padded mounts: wolf/tiger/raptor)
    HORSE,          // hoofed mounts (horse/skeletal horse/ram)
    HEAVY           // heavy mounts (kodo) - mFootHuge* sample set
};

class FootstepManager {
public:
    FootstepManager();
    ~FootstepManager();

    bool initialize(pipeline::AssetManager* assets);
    void shutdown();
    void resetWorldState() { lastPlayTime = {}; }

    void update(float deltaTime);
    void playFootstep(FootstepSurface surface, bool sprinting);
    void playMountFootstep(FootstepSurface surface, FootstepBank bank);

    /// 4.1868 The original chain: the player's model footstep id (ChrRaces -> CreatureDisplayInfo ->
    /// CreatureModelData -> CreatureSoundData.SoundFootstepID) and the ground's TerrainType pick a
    /// FootstepTerrainLookup row, whose SoundEntries files play (its splash column in shallow water).
    /// False when no row names the pair or its files do not load - the caller keeps the surface banks.
    bool playTerrainFootstep(uint32_t terrainTypeId, bool splash, bool sprinting);
    void setPlayerModel(uint8_t race, bool female);
    [[nodiscard]] uint32_t playerFootstepId() const { return playerFootstepId_; }
    [[nodiscard]] const SoundTables& tables() const { return tables_; }
    void setVolumeScale(float scale) { volumeScale = scale; }
    [[nodiscard]] float getVolumeScale() const { return volumeScale; }

    [[nodiscard]] bool isInitialized() const { return assetManager != nullptr; }
    [[nodiscard]] bool hasAnySamples() const { return sampleCount > 0; }

private:
    struct Sample {
        std::string path;
        std::vector<uint8_t> data;
    };

    struct SurfaceSamples {
        std::vector<Sample> clips;
    };

    void preloadSurface(SurfaceSamples* bank, FootstepSurface surface,
                        const std::vector<std::string>& candidates, const char* bankName);
    bool playRandomStep(FootstepSurface surface, FootstepBank bank,
                        float minInterval, float volumeMul);
    static const char* surfaceName(FootstepSurface surface);

    pipeline::AssetManager* assetManager = nullptr;
    SurfaceSamples surfaces[7];
    SurfaceSamples horseSurfaces[7];
    SurfaceSamples hugeSurfaces[7];
    size_t sampleCount = 0;

    std::chrono::steady_clock::time_point lastPlayTime = std::chrono::steady_clock::time_point{};

    SoundTables tables_;
    uint32_t playerFootstepId_ = 0;
    uint8_t playerRace_ = 0;
    bool playerFemale_ = false;
    /// SoundEntries id -> its loaded files (empty when none loaded, so a missing file is looked for once).
    std::unordered_map<uint32_t, std::vector<Sample>> tableSamples_;

    std::mt19937 rng;
    float volumeScale = 1.0f;
};

} // namespace audio
} // namespace wowee
