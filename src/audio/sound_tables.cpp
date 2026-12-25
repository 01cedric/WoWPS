#include "audio/sound_tables.hpp"
#include "pipeline/dbc_loader.hpp"

#include <algorithm>
#include <cctype>

namespace wowee {
namespace audio {

namespace {
std::string upper(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}
bool usable(const pipeline::DBCFile* dbc, uint32_t minFields) {
    return dbc && dbc->isLoaded() && dbc->getFieldCount() >= minFields;
}
} // namespace

// 3.3.5a SoundEntries: 0 ID, 1 SoundType, 2 Name, 3..12 File, 13..22 Freq, 23 DirectoryBase,
// 24 Volume, 25 Flags, 26 MinDistance, 27 DistanceCutoff, 28 EAXDef, 29 SoundEntriesAdvancedID.
void SoundTables::loadSoundEntries(const pipeline::DBCFile* dbc) {
    if (!usable(dbc, 28)) return;
    for (uint32_t r = 0; r < dbc->getRecordCount(); ++r) {
        Entry e;
        const std::string dir = dbc->getString(r, 23);
        for (uint32_t f = 3; f <= 12; ++f) {
            const std::string file = dbc->getString(r, f);
            if (!file.empty()) e.paths.push_back(dir.empty() ? file : dir + "\\" + file);
        }
        if (e.paths.empty()) continue;
        e.volume = dbc->getFloat(r, 24);
        e.minDistance = dbc->getFloat(r, 26);
        e.distanceCutoff = dbc->getFloat(r, 27);
        entries_[dbc->getUInt32(r, 0)] = std::move(e);
    }
}

// FootstepTerrainLookup: 0 ID, 1 CreatureFootstepID, 2 TerrainSoundID, 3 SoundID, 4 SoundIDSplash.
// TerrainType: 0 ID, 1 TerrainDesc, 2 FootstepSprayRun, 3 FootstepSprayWalk, 4 SoundID, 5 Flags.
// TerrainTypeSounds: 0 ID. Read against the user's tables: the lookup's terrain column holds
// TerrainType.SoundID (1 Dirt, 2 Metallic, 3 Stone, 4 Snow, 5 Wood, 6 Grass/DustyGrass, 7 Leaves,
// 8 Sand, 9 Soggy, 10 Water) and TerrainTypeSounds lists exactly those ids.
void SoundTables::loadFootsteps(const pipeline::DBCFile* lookup, const pipeline::DBCFile* terrainType,
                                const pipeline::DBCFile* terrainTypeSounds) {
    if (usable(terrainTypeSounds, 1)) {
        for (uint32_t r = 0; r < terrainTypeSounds->getRecordCount(); ++r)
            validTerrainSounds_[terrainTypeSounds->getUInt32(r, 0)] = true;
    }
    if (usable(terrainType, 5)) {
        for (uint32_t r = 0; r < terrainType->getRecordCount(); ++r)
            terrainSounds_[terrainType->getUInt32(r, 0)] = terrainType->getUInt32(r, 4);
    }
    if (usable(lookup, 5)) {
        for (uint32_t r = 0; r < lookup->getRecordCount(); ++r) {
            footsteps_[key(lookup->getUInt32(r, 1), lookup->getUInt32(r, 2))] =
                {lookup->getUInt32(r, 3), lookup->getUInt32(r, 4)};
        }
    }
}

// ChrRaces: 4 MaleDisplayId, 5 FemaleDisplayId. CreatureDisplayInfo: 1 ModelID, 2 SoundID.
// CreatureModelData: 13 SoundID. CreatureSoundData: 9 SoundFootstepID.
void SoundTables::loadCreatureSounds(const pipeline::DBCFile* chrRaces, const pipeline::DBCFile* displayInfo,
                                     const pipeline::DBCFile* modelData, const pipeline::DBCFile* soundData) {
    if (!usable(displayInfo, 3) || !usable(modelData, 14) || !usable(soundData, 10)) return;
    std::unordered_map<uint32_t, uint32_t> modelSound, footstepBySound;
    for (uint32_t r = 0; r < modelData->getRecordCount(); ++r)
        modelSound[modelData->getUInt32(r, 0)] = modelData->getUInt32(r, 13);
    for (uint32_t r = 0; r < soundData->getRecordCount(); ++r)
        footstepBySound[soundData->getUInt32(r, 0)] = soundData->getUInt32(r, 9);
    for (uint32_t r = 0; r < displayInfo->getRecordCount(); ++r) {
        uint32_t sound = displayInfo->getUInt32(r, 2);
        if (!sound) {
            auto it = modelSound.find(displayInfo->getUInt32(r, 1));
            if (it != modelSound.end()) sound = it->second;
        }
        auto fs = footstepBySound.find(sound);
        if (fs != footstepBySound.end()) displayFootstep_[displayInfo->getUInt32(r, 0)] = fs->second;
    }
    if (usable(chrRaces, 6)) {
        for (uint32_t r = 0; r < chrRaces->getRecordCount(); ++r)
            raceDisplays_[chrRaces->getUInt32(r, 0)] = {chrRaces->getUInt32(r, 4), chrRaces->getUInt32(r, 5)};
    }
}

// UISoundLookups: 0 ID, 1 SoundEntriesID, 2 SoundName.
void SoundTables::loadUiLookups(const pipeline::DBCFile* dbc) {
    if (!usable(dbc, 3)) return;
    for (uint32_t r = 0; r < dbc->getRecordCount(); ++r) {
        const std::string name = dbc->getString(r, 2);
        if (!name.empty()) uiLookups_.emplace(upper(name), dbc->getUInt32(r, 1));
    }
}

// LiquidType: 0 ID, 1 Name, 2 Flags, 3 Type (0 water, 1 ocean, 2 magma, 3 slime), 4 SoundID.
// SoundWaterType: 0 ID, 1 SoundType (liquid kind), 2 SoundSubtype (fluid speed 0/4/8), 3 SoundID.
void SoundTables::loadLiquids(const pipeline::DBCFile* liquidType, const pipeline::DBCFile* soundWaterType) {
    if (usable(liquidType, 5)) {
        for (uint32_t r = 0; r < liquidType->getRecordCount(); ++r)
            liquids_[liquidType->getUInt32(r, 0)] = {static_cast<int>(liquidType->getUInt32(r, 3)),
                                                     liquidType->getUInt32(r, 4)};
    }
    if (usable(soundWaterType, 4)) {
        for (uint32_t r = 0; r < soundWaterType->getRecordCount(); ++r)
            waterTypes_.emplace(key(soundWaterType->getUInt32(r, 1), soundWaterType->getUInt32(r, 2)),
                                soundWaterType->getUInt32(r, 3));
    }
}

// SoundEmitters: 0 ID, 1..3 Position, 4..6 Direction, 7 SoundEntriesID, 8 MapID, 9 Name.
void SoundTables::loadEmitters(const pipeline::DBCFile* dbc) {
    if (!usable(dbc, 10)) return;
    emitters_.reserve(dbc->getRecordCount());
    for (uint32_t r = 0; r < dbc->getRecordCount(); ++r) {
        Emitter e;
        e.id = dbc->getUInt32(r, 0);
        e.x = dbc->getFloat(r, 1);
        e.y = dbc->getFloat(r, 2);
        e.z = dbc->getFloat(r, 3);
        e.soundId = dbc->getUInt32(r, 7);
        e.mapId = dbc->getUInt32(r, 8);
        e.name = dbc->getString(r, 9);
        if (e.soundId) emitters_.push_back(std::move(e));
    }
}

void SoundTables::loadWeather(const pipeline::DBCFile* dbc) {
    if (!usable(dbc, 2)) return;
    for (uint32_t r = 0; r < dbc->getRecordCount(); ++r)
        if (const uint32_t sound = dbc->getUInt32(r, 1)) weatherSounds_[dbc->getUInt32(r, 0)] = sound;
}

uint32_t SoundTables::weatherSound(uint32_t weatherState) const {
    auto it = weatherSounds_.find(weatherState);
    return it == weatherSounds_.end() ? 0 : it->second;
}

const SoundTables::Entry* SoundTables::entry(uint32_t soundId) const {
    auto it = entries_.find(soundId);
    return it == entries_.end() ? nullptr : &it->second;
}

uint32_t SoundTables::terrainSound(uint32_t terrainTypeId) const {
    auto it = terrainSounds_.find(terrainTypeId);
    if (it == terrainSounds_.end() || it->second == 0) return 0;
    if (!validTerrainSounds_.empty() && !validTerrainSounds_.count(it->second)) return 0;
    return it->second;
}

uint32_t SoundTables::footstepSound(uint32_t creatureFootstepId, uint32_t terrainTypeId, bool splash) const {
    const uint32_t ts = terrainSound(terrainTypeId);
    if (!ts) return 0;
    auto it = footsteps_.find(key(creatureFootstepId, ts));
    if (it == footsteps_.end()) return 0;
    return splash ? it->second.second : it->second.first;
}

uint32_t SoundTables::footstepIdForDisplay(uint32_t displayId) const {
    auto it = displayFootstep_.find(displayId);
    return it == displayFootstep_.end() ? 0 : it->second;
}

uint32_t SoundTables::footstepIdForRace(uint8_t race, bool female) const {
    auto it = raceDisplays_.find(race);
    if (it == raceDisplays_.end()) return 0;
    return footstepIdForDisplay(female ? it->second.second : it->second.first);
}

uint32_t SoundTables::uiLookup(std::string_view name) const {
    auto it = uiLookups_.find(upper(name));
    return it == uiLookups_.end() ? 0 : it->second;
}

int SoundTables::liquidKind(uint32_t liquidTypeId) const {
    auto it = liquids_.find(liquidTypeId);
    return it == liquids_.end() ? -1 : it->second.first;
}

uint32_t SoundTables::waterTypeSound(uint32_t liquidKind, uint32_t fluidSpeed) const {
    auto it = waterTypes_.find(key(liquidKind, fluidSpeed));
    return it == waterTypes_.end() ? 0 : it->second;
}

uint32_t SoundTables::liquidSound(uint32_t liquidTypeId) const {
    auto it = liquids_.find(liquidTypeId);
    if (it != liquids_.end()) {
        if (it->second.second) return it->second.second;
        return it->second.first >= 0 ? waterTypeSound(static_cast<uint32_t>(it->second.first), 0) : 0;
    }
    // Pre-MH2O (MCLQ) chunks carry the bare kind 0..3, not a LiquidType id.
    return liquidTypeId <= 3 ? waterTypeSound(liquidTypeId, 0) : 0;
}

std::vector<const SoundTables::Emitter*> SoundTables::emittersOnMap(uint32_t mapId) const {
    std::vector<const Emitter*> out;
    for (const auto& e : emitters_)
        if (e.mapId == mapId) out.push_back(&e);
    return out;
}

} // namespace audio
} // namespace wowee
