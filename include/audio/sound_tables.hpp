#pragma once

// The original client's sound lookup tables, read once from the
// client DBCs and answered without the audio engine, so they can be tested
// against the user's own tables.
//
//   SoundEntries            id -> files, volume, min distance, cutoff
//   FootstepTerrainLookup   (creature footstep id, terrain sound) -> step and splash sound
//   TerrainType             ground type (GroundEffectTexture field 10) -> terrain sound
//   TerrainTypeSounds       the valid terrain sound ids
//   ChrRaces / CreatureDisplayInfo / CreatureModelData / CreatureSoundData
//                           race and gender -> the model's footstep id
//                           (CreatureSoundData.SoundFootstepID)
//   UISoundLookups          interface event name -> SoundEntries id
//   LiquidType / SoundWaterType
//                           liquid -> its ambience (LiquidType.SoundID, else the
//                           SoundWaterType row of its liquid kind at still speed)
//   SoundEmitters           fixed world sound emitters per map

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace wowee {
namespace pipeline { class DBCFile; }

namespace audio {

class SoundTables {
public:
    struct Entry {
        std::vector<std::string> paths;   ///< DirectoryBase + File[0..9], empty files skipped
        float volume = 1.0f;
        float minDistance = 0.0f;
        float distanceCutoff = 0.0f;
    };

    struct Emitter {
        uint32_t id = 0;
        float x = 0.0f, y = 0.0f, z = 0.0f;   ///< world (server) coordinates
        uint32_t soundId = 0;
        uint32_t mapId = 0;
        std::string name;
    };

    // ---- loading (each table is optional; a null or malformed table leaves its answers empty)
    void loadSoundEntries(const pipeline::DBCFile* soundEntries);
    void loadFootsteps(const pipeline::DBCFile* footstepTerrainLookup,
                       const pipeline::DBCFile* terrainType,
                       const pipeline::DBCFile* terrainTypeSounds);
    void loadCreatureSounds(const pipeline::DBCFile* chrRaces,
                            const pipeline::DBCFile* creatureDisplayInfo,
                            const pipeline::DBCFile* creatureModelData,
                            const pipeline::DBCFile* creatureSoundData);
    void loadUiLookups(const pipeline::DBCFile* uiSoundLookups);
    void loadLiquids(const pipeline::DBCFile* liquidType, const pipeline::DBCFile* soundWaterType);
    void loadEmitters(const pipeline::DBCFile* soundEmitters);
    /// 4.1894 Weather.dbc: 0 ID (= the WeatherState SMSG_WEATHER sends), 1 AmbienceID (SoundEntries).
    void loadWeather(const pipeline::DBCFile* weather);

    // ---- answers
    const Entry* entry(uint32_t soundId) const;

    /// TerrainType.SoundID of a ground type (TerrainType id); 0 when unknown or None.
    uint32_t terrainSound(uint32_t terrainTypeId) const;
    /// SoundEntries id of a step: the FootstepTerrainLookup row for the creature's
    /// footstep id and the ground's terrain sound; the splash column in shallow water.
    /// 0 when no row names that pair.
    uint32_t footstepSound(uint32_t creatureFootstepId, uint32_t terrainTypeId, bool splash) const;

    /// CreatureSoundData.SoundFootstepID of a display: CreatureDisplayInfo.SoundID,
    /// else CreatureModelData.SoundID of its model. 0 when unknown.
    uint32_t footstepIdForDisplay(uint32_t displayId) const;
    /// The player model's footstep id from ChrRaces Male/FemaleDisplayId.
    uint32_t footstepIdForRace(uint8_t race, bool female) const;

    /// UISoundLookups name (case-insensitive) -> SoundEntries id; 0 when not listed.
    uint32_t uiLookup(std::string_view name) const;

    /// A liquid's ambience. MH2O liquids name a LiquidType id; its SoundID wins.
    /// legacyKind (0 water, 1 ocean, 2 magma, 3 slime) is used for MCLQ liquids and
    /// when the LiquidType row has no sound: the SoundWaterType row of that kind at
    /// fluid speed 0. 0 when nothing names a sound.
    uint32_t liquidSound(uint32_t liquidTypeId) const;
    uint32_t waterTypeSound(uint32_t liquidKind, uint32_t fluidSpeed) const;
    /// LiquidType.Type (0..3) of a LiquidType id, or -1 when unknown.
    int liquidKind(uint32_t liquidTypeId) const;

    /// The SoundEntries id a WeatherState plays (Weather.dbc AmbienceID); 0 when none.
    uint32_t weatherSound(uint32_t weatherState) const;

    /// The fixed emitters of one map.
    std::vector<const Emitter*> emittersOnMap(uint32_t mapId) const;

    bool hasFootsteps() const { return !footsteps_.empty(); }
    size_t emitterCount() const { return emitters_.size(); }
    size_t uiLookupCount() const { return uiLookups_.size(); }

private:
    static uint64_t key(uint32_t a, uint32_t b) { return (uint64_t(a) << 32) | b; }

    std::unordered_map<uint32_t, Entry> entries_;
    std::unordered_map<uint64_t, std::pair<uint32_t, uint32_t>> footsteps_;  // (footstepId, terrainSound) -> (step, splash)
    std::unordered_map<uint32_t, uint32_t> terrainSounds_;                    // TerrainType id -> SoundID
    std::unordered_map<uint32_t, bool> validTerrainSounds_;
    std::unordered_map<uint32_t, uint32_t> displayFootstep_;                  // display id -> footstep id
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> raceDisplays_;// race -> (male, female)
    std::unordered_map<std::string, uint32_t> uiLookups_;
    std::unordered_map<uint32_t, std::pair<int, uint32_t>> liquids_;          // LiquidType id -> (kind, sound)
    std::unordered_map<uint64_t, uint32_t> waterTypes_;                       // (kind, speed) -> sound
    std::vector<Emitter> emitters_;
    std::unordered_map<uint32_t, uint32_t> weatherSounds_;
};

} // namespace audio
} // namespace wowee
