#include "audio/ambient_sound_manager.hpp"
#include "audio/sample_load.hpp"
#include "audio/sound_processing.hpp"
#include "audio/audio_engine.hpp"
#include "pipeline/asset_manager.hpp"
#include "core/logger.hpp"
#include <random>
#include <algorithm>
#include <cmath>

namespace wowee {
namespace audio {

namespace {
    // Distance thresholds (in game units)
    constexpr float MAX_FIRE_DISTANCE = 20.0f;
    constexpr float MAX_WATER_DISTANCE = 35.0f;
    constexpr float MAX_AMBIENT_DISTANCE = 50.0f;

    // Volume settings
    constexpr float FIRE_VOLUME = 0.7f;
    constexpr float WATER_VOLUME = 0.5f;
    constexpr float BIRD_VOLUME = 0.6f;
    constexpr float CRICKET_VOLUME = 0.5f;

    // Timing settings (seconds)
    constexpr float BIRD_MIN_INTERVAL = 8.0f;
    constexpr float BIRD_MAX_INTERVAL = 20.0f;
    constexpr float CRICKET_MIN_INTERVAL = 6.0f;
    constexpr float CRICKET_MAX_INTERVAL = 15.0f;
    constexpr float FIRE_LOOP_INTERVAL = 3.0f;  // Fire crackling loop length

    std::random_device rd;
    std::mt19937 gen(rd());

    float randomFloat(float min, float max) {
        std::uniform_real_distribution<float> dist(min, max);
        return dist(gen);
    }
}

bool AmbientSoundManager::initialize(pipeline::AssetManager* assets) {
    if (!assets) {
        LOG_ERROR("AmbientSoundManager: AssetManager is null");
        return false;
    }

    LOG_INFO("AmbientSoundManager: Initializing...");

    // SoundEntries, LiquidType / SoundWaterType and SoundEmitters for TABLE_SOUND emitters.
    assets_ = assets;
    tables_ = SoundTables{};
    tableSamples_.clear();
    {
        auto soundEntries = assets->loadDBCOptional("SoundEntries.dbc");
        auto liquidType = assets->loadDBCOptional("LiquidType.dbc");
        auto soundWaterType = assets->loadDBCOptional("SoundWaterType.dbc");
        auto soundEmitters = assets->loadDBCOptional("SoundEmitters.dbc");
        auto weatherDbc = assets->loadDBCOptional("Weather.dbc");   // 4.1894
        tables_.loadWeather(weatherDbc.get());
        tables_.loadSoundEntries(soundEntries.get());
        tables_.loadLiquids(liquidType.get(), soundWaterType.get());
        tables_.loadEmitters(soundEmitters.get());
        LOG_INFO("AmbientSoundManager: ", tables_.emitterCount(), " SoundEmitters.dbc emitters");
    }

    // Load fire sounds
    fireSoundsSmall_.resize(1);
    loadSound("Sound\\Doodad\\CampFireSmallLoop.wav", fireSoundsSmall_[0], assets);

    fireSoundsLarge_.resize(1);
    loadSound("Sound\\Doodad\\CampFireLargeLoop.wav", fireSoundsLarge_[0], assets);

    torchSounds_.resize(1);
    loadSound("Sound\\Doodad\\TorchFireLoop.wav", torchSounds_[0], assets);

    // Load water sounds
    waterSounds_.resize(1);
    loadSound("Sound\\Ambience\\Water\\River_LakeStillA.wav", waterSounds_[0], assets);

    riverSounds_.resize(1);
    loadSound("Sound\\Ambience\\Water\\RiverSlowA.wav", riverSounds_[0], assets);

    waterfallSounds_.resize(1);
    loadSound("Sound\\Doodad\\WaterFallSmall.wav", waterfallSounds_[0], assets);

    // Load fountain sounds
    fountainSounds_.resize(1);
    loadSound("Sound\\Doodad\\FountainSmallMediumLoop.wav", fountainSounds_[0], assets);

    // Load wind/ambience sounds
    windSounds_.resize(1);
    bool windLoaded = loadSound("Sound\\Ambience\\ZoneAmbience\\ForestNormalDay.wav", windSounds_[0], assets);

    tavernSounds_.resize(1);
    bool tavernLoaded = loadSound("Sound\\Ambience\\WMOAmbience\\Tavern.wav", tavernSounds_[0], assets);

    // Load blacksmith ambience loop
    blacksmithSounds_.resize(1);
    bool blacksmithLoaded = loadSound("Sound\\Ambience\\WMOAmbience\\BlackSmith.wav", blacksmithSounds_[0], assets);

    // Load bird chirp sounds (daytime periodic) - up to 6 variants
    {
        static constexpr const char* birdPaths[] = {
            "Sound\\Ambience\\BirdAmbience\\BirdChirp01.wav",
            "Sound\\Ambience\\BirdAmbience\\BirdChirp02.wav",
            "Sound\\Ambience\\BirdAmbience\\BirdChirp03.wav",
            "Sound\\Ambience\\BirdAmbience\\BirdChirp04.wav",
            "Sound\\Ambience\\BirdAmbience\\BirdChirp05.wav",
            "Sound\\Ambience\\BirdAmbience\\BirdChirp06.wav",
        };
        for (const char* p : birdPaths) {
            birdSounds_.emplace_back();
            if (!loadSound(p, birdSounds_.back(), assets)) birdSounds_.pop_back();
        }
    }

    // Load cricket/insect sounds (nighttime periodic)
    {
        static constexpr const char* cricketPaths[] = {
            "Sound\\Ambience\\Insect\\InsectMorning.wav",
            "Sound\\Ambience\\Insect\\InsectNight.wav",
        };
        for (const char* p : cricketPaths) {
            cricketSounds_.emplace_back();
            if (!loadSound(p, cricketSounds_.back(), assets)) cricketSounds_.pop_back();
        }
    }

    // Load weather sounds
    rainLightSounds_.resize(1);
    bool rainLightLoaded = loadSound("Sound\\Ambience\\Weather\\RainLight.wav", rainLightSounds_[0], assets);

    rainMediumSounds_.resize(1);
    bool rainMediumLoaded = loadSound("Sound\\Ambience\\Weather\\RainMedium.wav", rainMediumSounds_[0], assets);

    rainHeavySounds_.resize(1);
    bool rainHeavyLoaded = loadSound("Sound\\Ambience\\Weather\\RainHeavy.wav", rainHeavySounds_[0], assets);

    snowLightSounds_.resize(1);
    bool snowLightLoaded = loadSound("Sound\\Ambience\\Weather\\SnowLight.wav", snowLightSounds_[0], assets);

    snowMediumSounds_.resize(1);
    bool snowMediumLoaded = loadSound("Sound\\Ambience\\Weather\\SnowMedium.wav", snowMediumSounds_[0], assets);

    snowHeavySounds_.resize(1);
    bool snowHeavyLoaded = loadSound("Sound\\Ambience\\Weather\\SnowHeavy.wav", snowHeavySounds_[0], assets);

    // Load water ambience sounds

    underwaterSounds_.resize(1);
    bool underwaterLoaded = loadSound("Sound\\Ambience\\Water\\UnderwaterSwim.wav", underwaterSounds_[0], assets);

    // Load zone ambience sounds (day and night)
    forestNormalDaySounds_.resize(1);
    bool forestDayLoaded = loadSound("Sound\\Ambience\\ZoneAmbience\\ForestNormalDay.wav", forestNormalDaySounds_[0], assets);

    forestNormalNightSounds_.resize(1);
    bool forestNightLoaded = loadSound("Sound\\Ambience\\ZoneAmbience\\ForestNormalNight.wav", forestNormalNightSounds_[0], assets);

    forestSnowDaySounds_.resize(1);
    loadSound("Sound\\Ambience\\ZoneAmbience\\ForestSnowDay.wav", forestSnowDaySounds_[0], assets);

    forestSnowNightSounds_.resize(1);
    loadSound("Sound\\Ambience\\ZoneAmbience\\ForestSnowNight.wav", forestSnowNightSounds_[0], assets);

    beachDaySounds_.resize(1);
    bool beachDayLoaded = loadSound("Sound\\Ambience\\ZoneAmbience\\BeachDay.wav", beachDaySounds_[0], assets);

    beachNightSounds_.resize(1);
    bool beachNightLoaded = loadSound("Sound\\Ambience\\ZoneAmbience\\BeachNight.wav", beachNightSounds_[0], assets);

    grasslandsDaySounds_.resize(1);
    loadSound("Sound\\Ambience\\ZoneAmbience\\GrasslandsDay.wav", grasslandsDaySounds_[0], assets);

    grasslandsNightSounds_.resize(1);
    loadSound("Sound\\Ambience\\ZoneAmbience\\GrassLandsNight.wav", grasslandsNightSounds_[0], assets);

    jungleDaySounds_.resize(1);
    loadSound("Sound\\Ambience\\ZoneAmbience\\JungleDay.wav", jungleDaySounds_[0], assets);

    jungleNightSounds_.resize(1);
    loadSound("Sound\\Ambience\\ZoneAmbience\\JungleNight.wav", jungleNightSounds_[0], assets);

    marshDaySounds_.resize(1);
    loadSound("Sound\\Ambience\\ZoneAmbience\\MarshDay.wav", marshDaySounds_[0], assets);

    marshNightSounds_.resize(1);
    loadSound("Sound\\Ambience\\ZoneAmbience\\MarshNight.wav", marshNightSounds_[0], assets);

    desertCanyonDaySounds_.resize(1);
    bool desertCanyonDayLoaded = loadSound("Sound\\Ambience\\ZoneAmbience\\CanyonDesertDay.wav", desertCanyonDaySounds_[0], assets);

    desertCanyonNightSounds_.resize(1);
    loadSound("Sound\\Ambience\\ZoneAmbience\\CanyonDesertNight.wav", desertCanyonNightSounds_[0], assets);

    desertPlainsDaySounds_.resize(1);
    bool desertPlainsDayLoaded = loadSound("Sound\\Ambience\\ZoneAmbience\\PlainsDesertDay.wav", desertPlainsDaySounds_[0], assets);

    desertPlainsNightSounds_.resize(1);
    loadSound("Sound\\Ambience\\ZoneAmbience\\PlainsDesertNight.wav", desertPlainsNightSounds_[0], assets);

    // Load city ambience sounds (day and night where available)
    stormwindDaySounds_.resize(1);
    bool stormwindDayLoaded = loadSound("Sound\\Ambience\\WMOAmbience\\StormwindDay.wav", stormwindDaySounds_[0], assets);

    stormwindNightSounds_.resize(1);
    bool stormwindNightLoaded = loadSound("Sound\\Ambience\\WMOAmbience\\StormwindNight.wav", stormwindNightSounds_[0], assets);

    ironforgeSounds_.resize(1);
    bool ironforgeLoaded = loadSound("Sound\\Ambience\\WMOAmbience\\Ironforge.wav", ironforgeSounds_[0], assets);

    darnassusDaySounds_.resize(1);
    loadSound("Sound\\Ambience\\WMOAmbience\\DarnassusDay.wav", darnassusDaySounds_[0], assets);

    darnassusNightSounds_.resize(1);
    loadSound("Sound\\Ambience\\WMOAmbience\\DarnassusNight.wav", darnassusNightSounds_[0], assets);

    orgrimmarDaySounds_.resize(1);
    bool orgrimmarDayLoaded = loadSound("Sound\\Ambience\\WMOAmbience\\OrgrimmarDay.wav", orgrimmarDaySounds_[0], assets);

    orgrimmarNightSounds_.resize(1);
    bool orgrimmarNightLoaded = loadSound("Sound\\Ambience\\WMOAmbience\\OrgrimmarNight.wav", orgrimmarNightSounds_[0], assets);

    undercitySounds_.resize(1);
    loadSound("Sound\\Ambience\\WMOAmbience\\Undercity.wav", undercitySounds_[0], assets);

    thunderbluffDaySounds_.resize(1);
    loadSound("Sound\\Ambience\\WMOAmbience\\ThunderBluffDay.wav", thunderbluffDaySounds_[0], assets);

    thunderbluffNightSounds_.resize(1);
    loadSound("Sound\\Ambience\\WMOAmbience\\ThunderBluffNight.wav", thunderbluffNightSounds_[0], assets);

    // Load bell toll sounds
    bellAllianceSounds_.resize(1);
    bool bellAllianceLoaded = loadSound("Sound\\Doodad\\BellTollAlliance.wav", bellAllianceSounds_[0], assets);

    bellHordeSounds_.resize(1);
    bool bellHordeLoaded = loadSound("Sound\\Doodad\\BellTollHorde.wav", bellHordeSounds_[0], assets);

    bellNightElfSounds_.resize(1);
    bool bellNightElfLoaded = loadSound("Sound\\Doodad\\BellTollNightElf.wav", bellNightElfSounds_[0], assets);

    bellTribalSounds_.resize(1);
    bool bellTribalLoaded = loadSound("Sound\\Doodad\\BellTollTribal.wav", bellTribalSounds_[0], assets);

    LOG_INFO("AmbientSoundManager: Wind loaded: ", windLoaded ? "YES" : "NO",
             ", Tavern loaded: ", tavernLoaded ? "YES" : "NO",
             ", Blacksmith loaded: ", blacksmithLoaded ? "YES" : "NO");
    LOG_INFO("AmbientSoundManager: Weather sounds - Rain: ", (rainLightLoaded && rainMediumLoaded && rainHeavyLoaded) ? "YES" : "NO",
             ", Snow: ", (snowLightLoaded && snowMediumLoaded && snowHeavyLoaded) ? "YES" : "NO");
    LOG_INFO("AmbientSoundManager: Water sounds - Underwater: ",
             underwaterLoaded ? "YES" : "NO");
    LOG_INFO("AmbientSoundManager: Zone sounds - Forest: ", (forestDayLoaded && forestNightLoaded) ? "YES" : "NO",
             ", Beach: ", (beachDayLoaded && beachNightLoaded) ? "YES" : "NO",
             ", Desert: ", (desertCanyonDayLoaded && desertPlainsDayLoaded) ? "YES" : "NO");
    LOG_INFO("AmbientSoundManager: City sounds - Stormwind: ", (stormwindDayLoaded && stormwindNightLoaded) ? "YES" : "NO",
             ", Ironforge: ", ironforgeLoaded ? "YES" : "NO",
             ", Orgrimmar: ", (orgrimmarDayLoaded && orgrimmarNightLoaded) ? "YES" : "NO");
    LOG_INFO("AmbientSoundManager: Bell tolls - Alliance: ", bellAllianceLoaded ? "YES" : "NO",
             ", Horde: ", bellHordeLoaded ? "YES" : "NO",
             ", NightElf: ", bellNightElfLoaded ? "YES" : "NO",
             ", Tribal: ", bellTribalLoaded ? "YES" : "NO");

    // Initialize timers with random offsets
    birdTimer_ = randomFloat(0.0f, 5.0f);
    cricketTimer_ = randomFloat(0.0f, 5.0f);

    initialized_ = true;
    LOG_INFO("AmbientSoundManager: Initialization complete");
    return true;
}

void AmbientSoundManager::resetWorldState() {
    emitters_.clear();
    activeSounds_.clear();
    // Preserve emitter ID monotonicity: a stale world handle must never name a new emitter.
    birdTimer_ = cricketTimer_ = windLoopTime_ = blacksmithLoopTime_ = 0.0f;
    weatherLoopTime_ = oceanLoopTime_ = zoneLoopTime_ = cityLoopTime_ = bellTollTime_ = 0.0f;
    wasIndoor_ = wasBlacksmith_ = wasSwimming_ = false;
    currentWeather_ = WeatherType::NONE;
    currentZoneId_ = 0;
    currentZone_ = ZoneType::NONE;
    areaAmbience_[0].clear(); areaAmbience_[1].clear(); areaAmbienceSound_ = 0; areaAmbienceLoopTime_ = 0.0f;
    currentCity_ = CityType::NONE;
    gameTimeHours_ = 12.0f;
    currentMapId_ = 0xFFFFFFFFu;   // emitters_ was cleared; the next setMap places the map's emitters again
}

void AmbientSoundManager::shutdown() {
    resetWorldState();
    initialized_ = false;
}

bool AmbientSoundManager::loadSound(const std::string& path, AmbientSample& sample, pipeline::AssetManager* assets) {
    return loadSampleFile(path, sample, assets, "AmbientSoundManager");
}

void AmbientSoundManager::update(float deltaTime, const glm::vec3& cameraPos, bool isIndoor, bool isSwimming, bool isBlacksmith) {
    if (!initialized_) return;

    // Update all emitter systems
    updatePositionalEmitters(deltaTime, cameraPos);

    // Don't play outdoor periodic sounds (birds) when indoors OR in blacksmith
    if (!isIndoor && !isBlacksmith) {
        updatePeriodicSounds(deltaTime, isIndoor, isSwimming);
    }

    // Handle state changes
    if (wasBlacksmith_ && !isBlacksmith) {
        LOG_INFO("Ambient: EXITED BLACKSMITH");
        blacksmithLoopTime_ = 0.0f;  // Reset timer when leaving
    }

    // Blacksmith takes priority over tavern
    if (isBlacksmith) {
        updateBlacksmithAmbience(deltaTime);
    } else {
        updateWindAmbience(deltaTime, isIndoor);
    }

    // Update weather, water, zone, and city ambience
    updateWeatherAmbience(deltaTime, isIndoor);
    updateWaterAmbience(deltaTime, isSwimming);
    updateZoneAmbience(deltaTime, isIndoor);
    updateCityAmbience(deltaTime);
    updateBellTolls(deltaTime);

    // Track indoor state changes
    wasIndoor_ = isIndoor;
    wasBlacksmith_ = isBlacksmith;
}

void AmbientSoundManager::updatePositionalEmitters(float deltaTime, const glm::vec3& cameraPos) {
    // First pass: mark emitters as active/inactive based on distance
    int activeFireCount = 0;
    int activeWaterCount = 0;
    const int MAX_ACTIVE_FIRE = 5;      // Max 5 fire sounds at once
    const int MAX_ACTIVE_WATER = 3;     // Max 3 water sounds at once

    for (auto& emitter : emitters_) {
        const glm::vec3 delta = emitter.position - cameraPos;
        const float distSq = glm::dot(delta, delta);

        // Determine max distance based on type
        float maxDist = MAX_AMBIENT_DISTANCE;
        bool isFire = false;
        bool isWater = false;

        if (emitter.type == AmbientType::FIREPLACE_SMALL ||
            emitter.type == AmbientType::FIREPLACE_LARGE ||
            emitter.type == AmbientType::TORCH) {
            maxDist = MAX_FIRE_DISTANCE;
            isFire = true;
        } else if (emitter.type == AmbientType::TABLE_SOUND) {
            maxDist = emitter.maxDistance > 0.0f ? emitter.maxDistance : MAX_WATER_DISTANCE;
            isWater = true;
        } else if (emitter.type == AmbientType::WATER_SURFACE ||
                   emitter.type == AmbientType::RIVER ||
                   emitter.type == AmbientType::WATERFALL ||
                   emitter.type == AmbientType::FOUNTAIN) {
            maxDist = MAX_WATER_DISTANCE;
            isWater = true;
        }

        // Update active state based on distance AND limits
        const float maxDistSq = maxDist * maxDist;
        const bool withinRange = (distSq < maxDistSq);

        if (isFire && withinRange && activeFireCount < MAX_ACTIVE_FIRE) {
            emitter.active = true;
            activeFireCount++;
        } else if (isWater && withinRange && activeWaterCount < MAX_ACTIVE_WATER) {
            emitter.active = true;
            activeWaterCount++;
        } else if (!isFire && !isWater && withinRange) {
            emitter.active = true;  // Other types (fountain, etc)
        } else {
            emitter.active = false;
        }

        if (!emitter.active) continue;

        // Update play timer
        emitter.lastPlayTime += deltaTime;

        // We only need the true distance for volume attenuation once the emitter is active.
        const float distance = std::sqrt(distSq);

        // Handle different emitter types
        switch (emitter.type) {
            case AmbientType::FIREPLACE_SMALL:
                if (emitter.lastPlayTime >= FIRE_LOOP_INTERVAL && !fireSoundsSmall_.empty() && fireSoundsSmall_[0].loaded) {
                    float volume = FIRE_VOLUME * volumeScale_ * (1.0f - (distance / maxDist));
                    AudioEngine::instance().playSound3D(samplePlaybackSource(fireSoundsSmall_[0]), emitter.position, volume);
                    emitter.lastPlayTime = 0.0f;
                }
                break;

            case AmbientType::FIREPLACE_LARGE:
                if (emitter.lastPlayTime >= FIRE_LOOP_INTERVAL && !fireSoundsLarge_.empty() && fireSoundsLarge_[0].loaded) {
                    float volume = FIRE_VOLUME * volumeScale_ * (1.0f - (distance / maxDist));
                    AudioEngine::instance().playSound3D(samplePlaybackSource(fireSoundsLarge_[0]), emitter.position, volume);
                    emitter.lastPlayTime = 0.0f;
                }
                break;

            case AmbientType::TORCH:
                if (emitter.lastPlayTime >= FIRE_LOOP_INTERVAL && !torchSounds_.empty() && torchSounds_[0].loaded) {
                    float volume = FIRE_VOLUME * 0.7f * volumeScale_ * (1.0f - (distance / maxDist));
                    AudioEngine::instance().playSound3D(samplePlaybackSource(torchSounds_[0]), emitter.position, volume);
                    emitter.lastPlayTime = 0.0f;
                }
                break;

            case AmbientType::WATER_SURFACE:
                if (emitter.lastPlayTime >= 5.0f && !waterSounds_.empty() && waterSounds_[0].loaded) {
                    float volume = WATER_VOLUME * volumeScale_ * (1.0f - (distance / maxDist));
                    AudioEngine::instance().playSound3D(samplePlaybackSource(waterSounds_[0]), emitter.position, volume);
                    emitter.lastPlayTime = 0.0f;
                }
                break;

            case AmbientType::RIVER:
                if (emitter.lastPlayTime >= 5.0f && !riverSounds_.empty() && riverSounds_[0].loaded) {
                    float volume = WATER_VOLUME * volumeScale_ * (1.0f - (distance / maxDist));
                    AudioEngine::instance().playSound3D(samplePlaybackSource(riverSounds_[0]), emitter.position, volume);
                    emitter.lastPlayTime = 0.0f;
                }
                break;

            case AmbientType::WATERFALL:
                if (emitter.lastPlayTime >= 4.0f && !waterfallSounds_.empty() && waterfallSounds_[0].loaded) {
                    float volume = WATER_VOLUME * 1.2f * volumeScale_ * (1.0f - (distance / maxDist));
                    AudioEngine::instance().playSound3D(samplePlaybackSource(waterfallSounds_[0]), emitter.position, volume);
                    emitter.lastPlayTime = 0.0f;
                }
                break;

            case AmbientType::TABLE_SOUND:
                if (emitter.lastPlayTime >= emitter.loopInterval) {
                    const auto& clips = tableSample(emitter.soundId);
                    if (!clips.empty()) {
                        const auto* entry = tables_.entry(emitter.soundId);
                        const float entryVolume = entry && entry->volume > 0.0f ? entry->volume : 1.0f;
                        std::uniform_int_distribution<size_t> pick(0, clips.size() - 1);
                        float volume = WATER_VOLUME * entryVolume * volumeScale_ * (1.0f - (distance / maxDist));
                        AudioEngine::instance().playSound3D(samplePlaybackSource(clips[pick(gen)]), emitter.position, volume);
                    }
                    emitter.lastPlayTime = 0.0f;
                    // SoundEntriesAdvanced TimeIntervalMin/Max set the repeat when the row has one.
                    if (const auto* proc = AudioEngine::instance().soundProcessing())
                        emitter.loopInterval = proc->emitterInterval(emitter.soundId, 5.0f, randomFloat(0.0f, 1.0f));
                }
                break;

            case AmbientType::FOUNTAIN:
                if (emitter.lastPlayTime >= 6.0f && !fountainSounds_.empty() && fountainSounds_[0].loaded) {
                    float volume = WATER_VOLUME * 0.8f * volumeScale_ * (1.0f - (distance / maxDist));
                    AudioEngine::instance().playSound3D(samplePlaybackSource(fountainSounds_[0]), emitter.position, volume);
                    emitter.lastPlayTime = 0.0f;
                }
                break;

            default:
                break;
        }
    }
}

void AmbientSoundManager::updatePeriodicSounds(float deltaTime, bool isIndoor, bool isSwimming) {
    // Only play outdoor periodic sounds when outdoors and not swimming/underwater
    if (isIndoor || isSwimming) return;

    // Bird sounds during daytime
    if (isDaytime() && currentZoneId_ != 10) {
        birdTimer_ += deltaTime;
        if (birdTimer_ >= randomFloat(BIRD_MIN_INTERVAL, BIRD_MAX_INTERVAL)) {
            birdTimer_ = 0.0f;
            if (!birdSounds_.empty()) {
                std::uniform_int_distribution<size_t> pick(0, birdSounds_.size() - 1);
                const auto& snd = birdSounds_[pick(gen)];
                if (snd.loaded)
                    AudioEngine::instance().playSound2D(samplePlaybackSource(snd), BIRD_VOLUME, 1.0f);
            }
        }
    }

    // Cricket sounds during nighttime
    if (isNighttime()) {
        cricketTimer_ += deltaTime;
        if (cricketTimer_ >= randomFloat(CRICKET_MIN_INTERVAL, CRICKET_MAX_INTERVAL)) {
            cricketTimer_ = 0.0f;
            if (!cricketSounds_.empty()) {
                std::uniform_int_distribution<size_t> pick(0, cricketSounds_.size() - 1);
                const auto& snd = cricketSounds_[pick(gen)];
                if (snd.loaded)
                    AudioEngine::instance().playSound2D(samplePlaybackSource(snd), CRICKET_VOLUME, 1.0f);
            }
        }
    }
}

void AmbientSoundManager::updateBlacksmithAmbience(float deltaTime) {
    bool stateChanged = !wasBlacksmith_;

    if (stateChanged) {
        LOG_INFO("Ambient: ENTERED BLACKSMITH");
        blacksmithLoopTime_ = 1.5f;  // Play first hammer soon
    }

    // Only play if we have loaded sounds
    bool hasSound = false;
    for (const auto& sound : blacksmithSounds_) {
        if (sound.loaded) {
            hasSound = true;
            break;
        }
    }

    if (hasSound && blacksmithSounds_[0].loaded) {
        blacksmithLoopTime_ += deltaTime;
        // Play blacksmith ambience loop every 15 seconds
        if (blacksmithLoopTime_ >= 15.0f) {
            float volume = 0.6f * volumeScale_;  // Ambient loop volume
            AudioEngine::instance().playSound2D(samplePlaybackSource(blacksmithSounds_[0]), volume, 1.0f);
            LOG_INFO("Playing blacksmith ambience loop");
            blacksmithLoopTime_ = 0.0f;
        }
    }
}

void AmbientSoundManager::updateWindAmbience(float deltaTime, bool isIndoor) {
    // Always track indoor state for next frame
    bool stateChanged = (wasIndoor_ != isIndoor);

    if (stateChanged) {
        LOG_INFO("Ambient: ", isIndoor ? "ENTERED BUILDING" : "EXITED TO OUTDOORS");
        // Start timer at 10 seconds so ambience plays after ~5 seconds
        if (isIndoor) {
            windLoopTime_ = 10.0f;  // Play tavern ambience soon
        } else {
            windLoopTime_ = 25.0f;  // Play outdoor ambience soon
        }
    }

    wasIndoor_ = isIndoor;

    // Indoor ambience (tavern sounds) - glass clinking, chatter
    if (isIndoor) {
        if (!tavernSounds_.empty() && tavernSounds_[0].loaded) {
            windLoopTime_ += deltaTime;
            // Play every 15 seconds for ambient atmosphere
            if (windLoopTime_ >= 15.0f) {
                float volume = 0.5f * volumeScale_;
                if (AudioEngine::instance().playSound2D(samplePlaybackSource(tavernSounds_[0]), volume, 1.0f))
                    LOG_INFO("Playing tavern ambience (glasses clinking)");
                windLoopTime_ = 0.0f;
            }
        }
    }
    // Outdoor wind ambience
    else {
        // This generic loop is ForestNormalDay.wav and contains prominent
        // birdsong. Duskwood already has its authored night forest ambience.
        if (currentZoneId_ == 10) {
            windLoopTime_ = 0.0f;
            return;
        }
        if (!windSounds_.empty() && windSounds_[0].loaded) {
            windLoopTime_ += deltaTime;
            if (windLoopTime_ >= 30.0f) {
                float volume = 0.3f * volumeScale_;
                AudioEngine::instance().playSound2D(samplePlaybackSource(windSounds_[0]), volume, 1.0f);
                LOG_INFO("Playing outdoor ambience");
                windLoopTime_ = 0.0f;
            }
        }
    }
}

uint64_t AmbientSoundManager::addEmitter(const glm::vec3& position, AmbientType type, uint64_t owner) {
    // Retrying incomplete buildings must not register the same sound again.
    if (owner) for (const auto& existing : emitters_) {
        const auto delta = existing.position - position;
        if (existing.owner == owner && existing.type == type && glm::dot(delta, delta) < 0.0001f)
            return existing.id;
    }
    AmbientEmitter emitter;
    emitter.id = nextEmitterId_++;
    emitter.owner = owner;
    emitter.type = type;
    emitter.position = position;
    emitter.active = false;
    emitter.lastPlayTime = randomFloat(0.0f, 2.0f);  // Random initial offset
    emitter.loopInterval = FIRE_LOOP_INTERVAL;

    emitters_.push_back(emitter);
    return emitter.id;
}
namespace {
// Owner of the SoundEmitters.dbc emitters of the current map; terrain tiles use tileKey + 1 (well below).
constexpr uint64_t kWorldEmitterOwner = 0xFFFFFFFF00000000ull;
}

const std::vector<AmbientSoundManager::AmbientSample>& AmbientSoundManager::tableSample(uint32_t soundId) {
    auto it = tableSamples_.find(soundId);
    if (it != tableSamples_.end()) return it->second;
    std::vector<AmbientSample> clips;
    if (const auto* entry = tables_.entry(soundId)) {
        for (const auto& path : entry->paths) {
            AmbientSample sample;
            if (loadSampleFile(path, sample, assets_, nullptr)) clips.push_back(std::move(sample));
        }
    }
    return tableSamples_.emplace(soundId, std::move(clips)).first->second;
}

bool AmbientSoundManager::addLiquidEmitter(const glm::vec3& position, uint32_t liquidType, uint64_t owner) {
    const uint32_t soundId = tables_.liquidSound(liquidType);
    if (!soundId || !tables_.entry(soundId)) return false;
    if (owner) for (const auto& existing : emitters_) {
        const auto delta = existing.position - position;
        if (existing.owner == owner && existing.type == AmbientType::TABLE_SOUND &&
            existing.soundId == soundId && glm::dot(delta, delta) < 0.0001f)
            return true;
    }
    AmbientEmitter emitter{};
    emitter.id = nextEmitterId_++;
    emitter.owner = owner;
    emitter.type = AmbientType::TABLE_SOUND;
    emitter.position = position;
    emitter.lastPlayTime = randomFloat(0.0f, 2.0f);
    emitter.loopInterval = 5.0f;
    emitter.soundId = soundId;
    emitters_.push_back(emitter);
    return true;
}

void AmbientSoundManager::setMap(uint32_t mapId) {
    if (mapId == currentMapId_) return;
    currentMapId_ = mapId;
    removeEmitters(kWorldEmitterOwner);
    if (mapId == 0xFFFFFFFFu) return;
    for (const auto* e : tables_.emittersOnMap(mapId)) {
        const auto* entry = tables_.entry(e->soundId);
        if (!entry) continue;
        AmbientEmitter emitter{};
        emitter.id = nextEmitterId_++;
        emitter.owner = kWorldEmitterOwner;
        emitter.type = AmbientType::TABLE_SOUND;
        // DBC positions are canonical (X north, Y west); the renderer's space swaps X and Y.
        emitter.position = glm::vec3(e->y, e->x, e->z);
        emitter.lastPlayTime = randomFloat(0.0f, 2.0f);
        emitter.loopInterval = 5.0f;
        emitter.soundId = e->soundId;
        emitter.maxDistance = entry->distanceCutoff;
        emitters_.push_back(emitter);
    }
}

void AmbientSoundManager::removeEmitters(uint64_t owner) {
    if (!owner) return;
    std::erase_if(emitters_, [owner](const auto& emitter) { return emitter.owner == owner; });
    // Already playing one-shots finish normally; no new sounds are scheduled.
    // Session teardown additionally stops all voices through AudioCoordinator.
}
void AmbientSoundManager::setGameTime(float hours) {
    gameTimeHours_ = std::fmod(hours, 24.0f);
    if (gameTimeHours_ < 0.0f) gameTimeHours_ += 24.0f;
}

void AmbientSoundManager::setVolumeScale(float scale) {
    volumeScale_ = std::max(0.0f, std::min(1.0f, scale));
}

void AmbientSoundManager::setWeatherState(uint32_t state) {
    if (state == weatherState_) return;
    weatherState_ = state;
    weatherLoopTime_ = 20.0f;   // the new weather's bed starts at once
}

void AmbientSoundManager::setWeather(WeatherType type) {
    if (currentWeather_ != type) {
        LOG_INFO("AmbientSoundManager: Weather changed from ", static_cast<int>(currentWeather_),
                 " to ", static_cast<int>(type));
        currentWeather_ = type;
        weatherLoopTime_ = 0.0f;  // Reset timer on weather change
    }
}

void AmbientSoundManager::setZoneType(ZoneType type) {
    if (currentZone_ != type) {
        LOG_INFO("AmbientSoundManager: Zone changed from ", static_cast<int>(currentZone_),
                 " to ", static_cast<int>(type));
        currentZone_ = type;
        zoneLoopTime_ = 15.0f;  // Play zone ambience soon after entering
    }
}

void AmbientSoundManager::setZoneId(uint32_t zoneId) {
    currentZoneId_ = zoneId;

    // Map WoW zone ID to ZoneType + CityType.
    // City zones: set CityType and clear ZoneType.
    // Outdoor zones: set ZoneType and clear CityType.
    CityType city = CityType::NONE;
    ZoneType zone = ZoneType::NONE;

    switch (zoneId) {
        // ---- Major cities ----
        case 1519: city = CityType::STORMWIND;    break;
        case 1537: city = CityType::IRONFORGE;    break;
        case 1657: city = CityType::DARNASSUS;    break;
        case 1637: city = CityType::ORGRIMMAR;    break;
        case 1497: city = CityType::UNDERCITY;    break;
        case 1638: city = CityType::THUNDERBLUFF; break;

        // ---- Forest / snowy forest ----
        case 12:   // Elwynn Forest
        case 141:  // Teldrassil
        case 148:  // Darkshore
        case 493:  // Moonglade
        case 361:  // Felwood
        case 331:  // Ashenvale
        case 394:  // Grizzly Hills
        case 357:  // Feralas
        case 15:   // Dustwallow Marsh (lush)
        case 267:  // Hillsbrad Foothills
        case 36:   // Alterac Mountains
        case 45:   // Arathi Highlands
        case 10:   // Duskwood (forced to the night library by its visual clock)
            zone = ZoneType::FOREST_NORMAL; break;

        case 1:    // Dun Morogh
        case 618:  // Winterspring
        case 3:    // Badlands (actually dry but close enough)
        case 2817: // Crystalsong Forest
        case 66:   // Zul'Drak
        case 67:   // The Storm Peaks
        case 210:  // Icecrown
        case 65:   // Dragonblight
        case 495:  // Howling Fjord
        case 3537: // Borean Tundra
            zone = ZoneType::FOREST_SNOW; break;

        // ---- Grasslands / plains ----
        case 40:   // Westfall
        case 215:  // Mulgore
        case 44:   // Redridge Mountains
        case 38:   // Loch Modan
            zone = ZoneType::GRASSLANDS; break;

        // ---- Desert ----
        case 17:   // The Barrens
        case 14:   // Durotar
        case 440:  // Tanaris
        case 400:  // Thousand Needles
            zone = ZoneType::DESERT_PLAINS; break;

        case 46:   // Burning Steppes
        case 51:   // Searing Gorge
        case 4:    // Blasted Lands
        case 28:   // Western Plaguelands
            zone = ZoneType::DESERT_CANYON; break;

        // ---- Jungle ----
        case 33:   // Stranglethorn Vale
        case 490:  // Un'Goro Crater
        case 1377: // Silithus (arid but closest)
            zone = ZoneType::JUNGLE; break;

        // ---- Marsh / swamp ----
        case 8:    // Swamp of Sorrows
        case 11:   // Wetlands
        case 139:  // Eastern Plaguelands
        case 3521: // Zangarmarsh
            zone = ZoneType::MARSH; break;

        // ---- Beach / coast ----
        //
        // Every id here is AreaTable's, checked against the file rather than
        // remembered. Eleven of them were not: 4 was labelled a Barrens coast
        // and is the Blasted Lands, which is how a blighted red waste came to
        // have seabirds and surf over it; 210 was labelled Uldaman and is
        // Icecrown; four Northrend ids each named the zone belonging to
        // another; 78 and 763 name nothing at all.
        case 3524: // Azuremyst Isle
        case 3525: // Bloodmyst Isle
            zone = ZoneType::BEACH; break;

        default: break;
    }

    setCityType(city);
    setZoneType(zone);
}

void AmbientSoundManager::setCityType(CityType type) {
    if (currentCity_ != type) {
        LOG_INFO("AmbientSoundManager: City changed from ", static_cast<int>(currentCity_),
                 " to ", static_cast<int>(type));
        currentCity_ = type;
        cityLoopTime_ = 12.0f;  // Play city ambience soon after entering

        bellTollTime_ = randomFloat(60.0f, 90.0f);  // First bell after 1-1.5 minutes
    }
}

void AmbientSoundManager::updateWeatherAmbience(float deltaTime, bool isIndoor) {
    // Don't play weather sounds when indoors
    if (isIndoor) return;
    // the WeatherState's own Weather.dbc AmbienceID (rain, snow, sandstorm, thunders, black rain);
    // the hand-picked rain/snow files below only when the table names no sound for the state.
    if (const uint32_t weatherSoundId = tables_.weatherSound(weatherState_)) {
        weatherLoopTime_ += deltaTime;
        const auto& clips = tableSample(weatherSoundId);
        if (!clips.empty() && weatherLoopTime_ >= 20.0f) {
            const auto* entry = tables_.entry(weatherSoundId);
            const float entryVolume = entry && entry->volume > 0.0f ? entry->volume : 1.0f;
            std::uniform_int_distribution<size_t> pick(0, clips.size() - 1);
            AudioEngine::instance().playSound2D(samplePlaybackSource(clips[pick(gen)]), 0.4f * entryVolume * volumeScale_, 1.0f);
            weatherLoopTime_ = 0.0f;
        }
        return;
    }
    if (currentWeather_ == WeatherType::NONE) return;

    weatherLoopTime_ += deltaTime;

    // Select appropriate sound library based on weather type
    const std::vector<AmbientSample>* weatherLibrary = nullptr;
    float loopInterval = 20.0f;  // Default 20 second loop for weather

    switch (currentWeather_) {
        case WeatherType::RAIN_LIGHT:
            weatherLibrary = &rainLightSounds_;
            loopInterval = 25.0f;
            break;
        case WeatherType::RAIN_MEDIUM:
            weatherLibrary = &rainMediumSounds_;
            loopInterval = 20.0f;
            break;
        case WeatherType::RAIN_HEAVY:
            weatherLibrary = &rainHeavySounds_;
            loopInterval = 18.0f;
            break;
        case WeatherType::SNOW_LIGHT:
            weatherLibrary = &snowLightSounds_;
            loopInterval = 30.0f;
            break;
        case WeatherType::SNOW_MEDIUM:
            weatherLibrary = &snowMediumSounds_;
            loopInterval = 25.0f;
            break;
        case WeatherType::SNOW_HEAVY:
            weatherLibrary = &snowHeavySounds_;
            loopInterval = 22.0f;
            break;
        default:
            return;
    }

    // Play weather sound if library is loaded and timer expired
    if (weatherLibrary && !weatherLibrary->empty() && (*weatherLibrary)[0].loaded) {
        if (weatherLoopTime_ >= loopInterval) {
            float volume = 0.4f * volumeScale_;  // Weather ambience at moderate volume
            AudioEngine::instance().playSound2D(samplePlaybackSource((*weatherLibrary)[0]), volume, 1.0f);
            LOG_INFO("Playing weather ambience: type ", static_cast<int>(currentWeather_));
            weatherLoopTime_ = 0.0f;
        }
    }
}

void AmbientSoundManager::updateWaterAmbience(float deltaTime, bool isSwimming) {
    bool stateChanged = (wasSwimming_ != isSwimming);

    if (stateChanged) {
        LOG_INFO("Ambient: ", isSwimming ? "ENTERED WATER" : "EXITED WATER");
        oceanLoopTime_ = 0.0f;  // Reset timer on state change
    }

    wasSwimming_ = isSwimming;

    // Play underwater sounds when swimming
    if (isSwimming) {
        if (!underwaterSounds_.empty() && underwaterSounds_[0].loaded) {
            oceanLoopTime_ += deltaTime;
            // Play every 18 seconds for underwater ambience
            if (oceanLoopTime_ >= 18.0f) {
                float volume = 0.5f * volumeScale_;
                AudioEngine::instance().playSound2D(samplePlaybackSource(underwaterSounds_[0]), volume, 1.0f);
                LOG_INFO("Playing underwater ambience");
                oceanLoopTime_ = 0.0f;
            }
        }
    }
    // Ocean ambience for standing beside water, rather than in it, is not
    // played and its sample is no longer loaded for it.
    //
    // It wants a distance to the nearest water surface, which nothing here
    // measures: isSwimming says in or out and nothing about how far away it is
    // when out. Being near the sea is already covered approximately by the
    // BEACH zone ambience above, which is why this was never missed. Whoever
    // adds the proximity query can load Sound\\Ambience\\Water\\OceanDeepDay.wav
    // here again - keeping it in memory until then bought nothing.
}

void AmbientSoundManager::setAreaAmbience(const std::vector<std::string>* day, const std::vector<std::string>* night, bool indoor) {
    std::vector<std::string> d = day ? *day : std::vector<std::string>{};
    std::vector<std::string> n = night ? *night : std::vector<std::string>{};
    if (d == areaAmbience_[0] && n == areaAmbience_[1] && indoor == areaAmbienceIndoor_) return;
    areaAmbienceIndoor_ = indoor;
    areaAmbience_[0] = std::move(d);
    areaAmbience_[1] = std::move(n);
    // A new area's bed starts at once; the old one is cut, as the client cross-fades the ambience emitter.
    if (areaAmbienceSound_) { AudioEngine::instance().stopSound(areaAmbienceSound_); areaAmbienceSound_ = 0; }
    areaAmbienceLoopTime_ = 1000.0f;
}

void AmbientSoundManager::updateZoneAmbience(float deltaTime, bool isIndoor) {
    // the area's own SoundAmbience bed when the client data names one (subarea first, then its parent):
    // Goldshire, the Valley of Heroes and every other area play what AreaTable assigns instead of the eight
    // hand-picked zone families, and cities use theirs. (The 30 s restart and the missing WMOAreaTable beds of
    // are replaced below.)
    // the bed now loops on one voice (the engine's looping stoppable sound) and is only restarted when the
    // area, the day/night half or the indoor/outdoor state changes, or when the voice was ended from outside
    // (stopAllSounds on a world change). A WMOAreaTable bed (areaAmbienceIndoor_) plays indoors; the area bed stops
    // there, as before. Deviation: the existing tavern / forge one-shots still play inside those WMOs on top of the
    // group's bed (the client has only the bed and the SoundProviderPreferences reverb, which is not applied).
    const bool night = !isDaytime();
    const auto& dbc = areaAmbience_[night ? 1 : 0];
    if (!dbc.empty()) {
        auto& engine = AudioEngine::instance();
        if (isIndoor != areaAmbienceIndoor_) {
            if (areaAmbienceSound_) { engine.stopSound(areaAmbienceSound_); areaAmbienceSound_ = 0; }
            areaAmbienceLoopTime_ = 1000.0f;
            return;
        }
        areaAmbienceLoopTime_ += deltaTime;
        const bool alive = areaAmbienceSound_ && engine.isSoundActive(areaAmbienceSound_);
        // A failed start (no voice free, file missing) is retried after a short pause rather than every frame.
        if ((!alive || night != areaAmbienceNight_) && areaAmbienceLoopTime_ >= 2.0f) {
            const auto& path = dbc[dbc.size() > 1 ? size_t(randomFloat(0.0f, float(dbc.size()) - 0.001f)) : 0];
            if (areaAmbienceSound_) engine.stopSound(areaAmbienceSound_);
            areaAmbienceSound_ = engine.playSound2DStoppable(path, 0.35f * volumeScale_, /*loop=*/true);
            areaAmbienceNight_ = night;
            areaAmbienceLoopTime_ = 0.0f;
        }
        return;
    }
    // Don't play zone ambience when indoors or in cities
    if (isIndoor || currentZone_ == ZoneType::NONE || currentCity_ != CityType::NONE) return;

    zoneLoopTime_ += deltaTime;

    // Select appropriate sound library based on zone type and time of day
    const std::vector<AmbientSample>* zoneLibrary = nullptr;
    bool isDay = isDaytime();

    switch (currentZone_) {
        case ZoneType::FOREST_NORMAL:
            zoneLibrary = isDay ? &forestNormalDaySounds_ : &forestNormalNightSounds_;
            break;
        case ZoneType::FOREST_SNOW:
            zoneLibrary = isDay ? &forestSnowDaySounds_ : &forestSnowNightSounds_;
            break;
        case ZoneType::BEACH:
            zoneLibrary = isDay ? &beachDaySounds_ : &beachNightSounds_;
            break;
        case ZoneType::GRASSLANDS:
            zoneLibrary = isDay ? &grasslandsDaySounds_ : &grasslandsNightSounds_;
            break;
        case ZoneType::JUNGLE:
            zoneLibrary = isDay ? &jungleDaySounds_ : &jungleNightSounds_;
            break;
        case ZoneType::MARSH:
            zoneLibrary = isDay ? &marshDaySounds_ : &marshNightSounds_;
            break;
        case ZoneType::DESERT_CANYON:
            zoneLibrary = isDay ? &desertCanyonDaySounds_ : &desertCanyonNightSounds_;
            break;
        case ZoneType::DESERT_PLAINS:
            zoneLibrary = isDay ? &desertPlainsDaySounds_ : &desertPlainsNightSounds_;
            break;
        default:
            return;
    }

    // Play zone ambience sound if library is loaded and timer expired
    if (zoneLibrary && !zoneLibrary->empty() && (*zoneLibrary)[0].loaded) {
        // Play every 30 seconds for zone ambience (longer intervals for background atmosphere)
        if (zoneLoopTime_ >= 30.0f) {
            float volume = 0.35f * volumeScale_;  // Zone ambience at moderate-low volume
            AudioEngine::instance().playSound2D(samplePlaybackSource((*zoneLibrary)[0]), volume, 1.0f);
            LOG_INFO("Playing zone ambience: type ", static_cast<int>(currentZone_),
                     " (", isDay ? "day" : "night", ")");
            zoneLoopTime_ = 0.0f;
        }
    }
}

void AmbientSoundManager::updateCityAmbience(float deltaTime) {
    // Only play city ambience when actually in a city
    if (currentCity_ == CityType::NONE) return;
    // a city with its own AreaTable ambience plays that (updateZoneAmbience); the bells stay.
    if (!areaAmbience_[0].empty() || !areaAmbience_[1].empty()) return;

    cityLoopTime_ += deltaTime;

    // Select appropriate sound library based on city type and time of day
    const std::vector<AmbientSample>* cityLibrary = nullptr;
    bool isDay = isDaytime();

    switch (currentCity_) {
        case CityType::STORMWIND:
            cityLibrary = isDay ? &stormwindDaySounds_ : &stormwindNightSounds_;
            break;
        case CityType::IRONFORGE:
            cityLibrary = &ironforgeSounds_;  // No day/night (underground)
            break;
        case CityType::DARNASSUS:
            cityLibrary = isDay ? &darnassusDaySounds_ : &darnassusNightSounds_;
            break;
        case CityType::ORGRIMMAR:
            cityLibrary = isDay ? &orgrimmarDaySounds_ : &orgrimmarNightSounds_;
            break;
        case CityType::UNDERCITY:
            cityLibrary = &undercitySounds_;  // No day/night (underground)
            break;
        case CityType::THUNDERBLUFF:
            cityLibrary = isDay ? &thunderbluffDaySounds_ : &thunderbluffNightSounds_;
            break;
        default:
            return;
    }

    // Play city ambience sound if library is loaded and timer expired
    if (cityLibrary && !cityLibrary->empty() && (*cityLibrary)[0].loaded) {
        // Play every 20 seconds for city ambience (moderate intervals for urban atmosphere)
        if (cityLoopTime_ >= 20.0f) {
            float volume = 0.4f * volumeScale_;  // City ambience at moderate volume
            if (AudioEngine::instance().playSound2D(samplePlaybackSource((*cityLibrary)[0]), volume, 1.0f))
                LOG_INFO("Playing city ambience: type ", static_cast<int>(currentCity_),
                         " (", isDay ? "day" : "night", ")");
            cityLoopTime_ = 0.0f;
        }
    }
}

void AmbientSoundManager::updateBellTolls(float deltaTime) {
    // Only play bells when in a city
    if (currentCity_ == CityType::NONE) return;

    bellTollTime_ += deltaTime;

    // Select appropriate bell sound based on city faction
    const std::vector<AmbientSample>* bellLibrary = nullptr;

    switch (currentCity_) {
        case CityType::STORMWIND:
        case CityType::IRONFORGE:
            bellLibrary = &bellAllianceSounds_;
            break;
        case CityType::DARNASSUS:
            bellLibrary = &bellNightElfSounds_;
            break;
        case CityType::ORGRIMMAR:
        case CityType::UNDERCITY:
            bellLibrary = &bellHordeSounds_;
            break;
        case CityType::THUNDERBLUFF:
            bellLibrary = &bellTribalSounds_;
            break;
        default:
            return;
    }

    // The authored sample already contains its complete bell phrase. Play it
    // once at a sparse ambient interval instead of replaying the whole sample
    // once per clock hour count.
    const float bellInterval = randomFloat(120.0f, 180.0f);
    if (bellLibrary && !bellLibrary->empty() && (*bellLibrary)[0].loaded) {
        if (bellTollTime_ >= bellInterval) {
            // Bells have their own "Capital City Bells" slider (bellVolumeScale_)
            // and must be independent of the ambient slider (volumeScale_) - the
            // engine still applies master volume. Coupling to volumeScale_ made the
            // bell control appear dead whenever ambient was turned down.
            float volume = 0.5f * bellVolumeScale_;
            AudioEngine::instance().playSound2D(samplePlaybackSource((*bellLibrary)[0]), volume, 1.0f);
            LOG_INFO("Bell toll ringing in city: type ", static_cast<int>(currentCity_));
            bellTollTime_ = 0.0f;
        }
    }
}

} // namespace audio
} // namespace wowee
