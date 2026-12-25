#include "audio/footstep_manager.hpp"
#include "audio/footstep_paths.hpp"
#include "audio/audio_engine.hpp"
#include "pipeline/asset_manager.hpp"
#include "core/logger.hpp"
#include <algorithm>
#include <string>

namespace wowee {
namespace audio {


FootstepManager::FootstepManager() : rng(std::random_device{}()) {}

FootstepManager::~FootstepManager() {
    shutdown();
}

bool FootstepManager::initialize(pipeline::AssetManager* assets) {
    assetManager = assets;
    sampleCount = 0;
    for (auto& surface : surfaces) {
        surface.clips.clear();
    }
    for (auto& surface : horseSurfaces) {
        surface.clips.clear();
    }
    for (auto& surface : hugeSurfaces) {
        surface.clips.clear();
    }

    if (!assetManager) {
        return false;
    }

    preloadSurface(surfaces, FootstepSurface::STONE, classicFootstepPaths("Stone"), "character");
    preloadSurface(surfaces, FootstepSurface::DIRT, classicFootstepPaths("Dirt"), "character");
    preloadSurface(surfaces, FootstepSurface::GRASS, classicFootstepPaths("Grass"), "character");
    preloadSurface(surfaces, FootstepSurface::WOOD, classicFootstepPaths("Wood"), "character");
    preloadSurface(surfaces, FootstepSurface::SNOW, classicFootstepPaths("Snow"), "character");
    preloadSurface(surfaces, FootstepSurface::WATER, waterFootstepPaths(), "character");

    // Alternate naming seen in some builds (especially metals).
    preloadSurface(surfaces, FootstepSurface::METAL,
                   altFootstepPaths("MediumLargeMetalFootsteps", "MediumLargeFootstepMetal"), "character");
    if (surfaces[static_cast<size_t>(FootstepSurface::METAL)].clips.empty()) {
        preloadSurface(surfaces, FootstepSurface::METAL, classicFootstepPaths("Metal"), "character");
    }

    preloadSurface(horseSurfaces, FootstepSurface::STONE, horseFootstepPaths("Stone"), "horse");
    preloadSurface(horseSurfaces, FootstepSurface::DIRT, horseFootstepPaths("Dirt"), "horse");
    preloadSurface(horseSurfaces, FootstepSurface::GRASS, horseFootstepPaths("Grass"), "horse");
    preloadSurface(horseSurfaces, FootstepSurface::WOOD, horseFootstepPaths("Wood"), "horse");
    preloadSurface(horseSurfaces, FootstepSurface::SNOW, horseFootstepPaths("Snow"), "horse");

    preloadSurface(hugeSurfaces, FootstepSurface::STONE, hugeFootstepPaths("Stone"), "huge");
    preloadSurface(hugeSurfaces, FootstepSurface::DIRT, hugeFootstepPaths("Dirt"), "huge");
    preloadSurface(hugeSurfaces, FootstepSurface::GRASS, hugeFootstepPaths("Grass"), "huge");
    preloadSurface(hugeSurfaces, FootstepSurface::WOOD, hugeFootstepPaths("Wood"), "huge");
    preloadSurface(hugeSurfaces, FootstepSurface::SNOW, hugeFootstepPaths("Snow"), "huge");
    preloadSurface(hugeSurfaces, FootstepSurface::WATER, hugeWaterFootstepPaths(), "huge");

    // FootstepTerrainLookup and the tables that lead to it.
    tables_ = SoundTables{};
    tableSamples_.clear();
    {
        auto dbc = [&](const char* name) { return assetManager->loadDBCOptional(name); };
        auto soundEntries = dbc("SoundEntries.dbc");
        auto lookup = dbc("FootstepTerrainLookup.dbc");
        auto terrainType = dbc("TerrainType.dbc");
        auto terrainTypeSounds = dbc("TerrainTypeSounds.dbc");
        auto chrRaces = dbc("ChrRaces.dbc");
        auto displayInfo = dbc("CreatureDisplayInfo.dbc");
        auto modelData = dbc("CreatureModelData.dbc");
        auto soundData = dbc("CreatureSoundData.dbc");
        tables_.loadSoundEntries(soundEntries.get());
        tables_.loadFootsteps(lookup.get(), terrainType.get(), terrainTypeSounds.get());
        tables_.loadCreatureSounds(chrRaces.get(), displayInfo.get(), modelData.get(), soundData.get());
        if (playerRace_) playerFootstepId_ = tables_.footstepIdForRace(playerRace_, playerFemale_);
    }

    LOG_INFO("Footstep manager initialized (", sampleCount, " clips",
             tables_.hasFootsteps() ? ", FootstepTerrainLookup" : "", ")");
    return sampleCount > 0;
}

void FootstepManager::shutdown() {
    for (auto& surface : surfaces) {
        surface.clips.clear();
    }
    for (auto& surface : horseSurfaces) {
        surface.clips.clear();
    }
    for (auto& surface : hugeSurfaces) {
        surface.clips.clear();
    }
    sampleCount = 0;
    assetManager = nullptr;
}

void FootstepManager::update(float) {
    // No longer needed - AudioEngine handles cleanup internally
}

void FootstepManager::playFootstep(FootstepSurface surface, bool sprinting) {
    if (!assetManager || sampleCount == 0 || !AudioEngine::instance().isInitialized()) {
        return;
    }
    playRandomStep(surface, FootstepBank::CHARACTER,
                   sprinting ? 0.09f : 0.14f,
                   sprinting ? 1.0f : 0.88f);
}

void FootstepManager::playMountFootstep(FootstepSurface surface, FootstepBank bank) {
    if (!assetManager || sampleCount == 0 || !AudioEngine::instance().isInitialized()) {
        return;
    }
    // Gallop hoofbeats land close together - allow a tighter interval than
    // on-foot steps, and soften padded paws (wolf/tiger/raptor) slightly.
    const float volumeMul = (bank == FootstepBank::CHARACTER) ? 0.85f : 1.0f;
    playRandomStep(surface, bank, 0.06f, volumeMul);
}

void FootstepManager::setPlayerModel(uint8_t race, bool female) {
    if (race == playerRace_ && female == playerFemale_ && (playerFootstepId_ || !race)) return;
    playerRace_ = race;
    playerFemale_ = female;
    playerFootstepId_ = tables_.footstepIdForRace(race, female);
}

bool FootstepManager::playTerrainFootstep(uint32_t terrainTypeId, bool splash, bool sprinting) {
    if (!assetManager || !playerFootstepId_ || !AudioEngine::instance().isInitialized()) return false;
    const uint32_t soundId = tables_.footstepSound(playerFootstepId_, terrainTypeId, splash);
    if (!soundId) return false;

    auto it = tableSamples_.find(soundId);
    if (it == tableSamples_.end()) {
        std::vector<Sample> clips;
        if (const auto* entry = tables_.entry(soundId)) {
            for (const std::string& path : entry->paths) {
                if (!assetManager->fileExists(path)) continue;
                auto data = assetManager->readFile(path);
                if (!data.empty()) clips.push_back({path, std::move(data)});
            }
        }
        it = tableSamples_.emplace(soundId, std::move(clips)).first;
    }
    if (it->second.empty()) return false;

    auto now = std::chrono::steady_clock::now();
    const float minInterval = sprinting ? 0.09f : 0.14f;
    if (lastPlayTime.time_since_epoch().count() != 0 &&
        std::chrono::duration<float>(now - lastPlayTime).count() < minInterval) {
        return true;   // a step was due and is skipped by the cadence guard - not a reason to fall back
    }
    std::uniform_int_distribution<size_t> clipDist(0, it->second.size() - 1);
    std::uniform_real_distribution<float> pitchDist(0.97f, 1.05f);
    const auto* entry = tables_.entry(soundId);
    const float entryVolume = entry && entry->volume > 0.0f ? entry->volume : 1.0f;
    float volume = entryVolume * (sprinting ? 1.0f : 0.88f) * volumeScale;
    volume = std::clamp(volume, 0.1f, 1.0f);
    if (AudioEngine::instance().playSound2D(it->second[clipDist(rng)].data, volume, pitchDist(rng))) {
        lastPlayTime = now;
        return true;
    }
    return false;
}

void FootstepManager::preloadSurface(SurfaceSamples* bank, FootstepSurface surface,
                                     const std::vector<std::string>& candidates,
                                     const char* bankName) {
    if (!assetManager) {
        return;
    }

    auto& list = bank[static_cast<size_t>(surface)].clips;
    for (const std::string& path : candidates) {
        if (!assetManager->fileExists(path)) {
            continue;
        }
        auto data = assetManager->readFile(path);
        if (data.empty()) {
            continue;
        }
        list.push_back({path, std::move(data)});
        sampleCount++;
    }

    if (!list.empty()) {
        LOG_INFO("Footsteps ", bankName, "/", surfaceName(surface), ": loaded ", list.size(), " clips");
    }
}

bool FootstepManager::playRandomStep(FootstepSurface surface, FootstepBank bank,
                                     float minInterval, float volumeMul) {
    auto now = std::chrono::steady_clock::now();
    if (lastPlayTime.time_since_epoch().count() != 0) {
        float elapsed = std::chrono::duration<float>(now - lastPlayTime).count();
        if (elapsed < minInterval) {
            return false;
        }
    }

    const auto surfaceIndex = static_cast<size_t>(surface);
    const std::vector<Sample>* list = nullptr;
    switch (bank) {
        case FootstepBank::HORSE: list = &horseSurfaces[surfaceIndex].clips; break;
        case FootstepBank::HEAVY: list = &hugeSurfaces[surfaceIndex].clips; break;
        default:                  list = &surfaces[surfaceIndex].clips; break;
    }

    if (list->empty() && bank != FootstepBank::CHARACTER) {
        // Mount archives do not author metal or water variants everywhere.
        // Hooves on metal are closest to the stone bank; water keeps the
        // normal splash bank.
        if (surface == FootstepSurface::WATER) {
            list = &surfaces[surfaceIndex].clips;
        } else if (bank == FootstepBank::HORSE) {
            list = &horseSurfaces[static_cast<size_t>(FootstepSurface::STONE)].clips;
        } else {
            list = &hugeSurfaces[static_cast<size_t>(FootstepSurface::STONE)].clips;
        }
    }
    if (list->empty()) {
        list = &surfaces[static_cast<size_t>(FootstepSurface::STONE)].clips;
        if (list->empty()) return false;
    }

    // Pick a random clip
    std::uniform_int_distribution<size_t> clipDist(0, list->size() - 1);
    const Sample& sample = (*list)[clipDist(rng)];

    // Subtle variation for less repetitive cadence
    std::uniform_real_distribution<float> pitchDist(0.97f, 1.05f);
    std::uniform_real_distribution<float> volumeDist(0.92f, 1.00f);
    float pitch = pitchDist(rng);
    float volume = volumeDist(rng) * volumeMul * volumeScale;
    if (volume > 1.0f) volume = 1.0f;
    if (volume < 0.1f) volume = 0.1f;

    // Play using AudioEngine (non-blocking, no process spawn!)
    bool success = AudioEngine::instance().playSound2D(sample.data, volume, pitch);

    if (success) {
        lastPlayTime = now;
        return true;
    }

    return false;
}

const char* FootstepManager::surfaceName(FootstepSurface surface) {
    switch (surface) {
        case FootstepSurface::STONE: return "stone";
        case FootstepSurface::DIRT: return "dirt";
        case FootstepSurface::GRASS: return "grass";
        case FootstepSurface::WOOD: return "wood";
        case FootstepSurface::METAL: return "metal";
        case FootstepSurface::WATER: return "water";
        case FootstepSurface::SNOW: return "snow";
        default: return "unknown";
    }
}

} // namespace audio
} // namespace wowee
