#pragma once

#include <string>
#include <cstdint>
#include <unordered_map>
#include <vector>
#include <array>
#include <utility>

namespace wowee {
namespace pipeline { class AssetManager; class DBCFile; }
namespace game {

// Conservative tile fallback for Duskwood's interior. Northern Duskwood and
// southern Elwynn share ADTs, so their bank areas must be distinguished through
// AreaTable parentage rather than broad tile rectangles.
constexpr bool isDuskwoodAdtTile(int tileX, int tileY) {
    const bool runtime = tileX >= 33 && tileX <= 35 && tileY >= 52 && tileY <= 53;
    const bool transposed = tileX >= 52 && tileX <= 53 && tileY >= 33 && tileY <= 35;
    return runtime || transposed;
}

struct ZoneInfo {
    uint32_t id = 0;
    std::string name;
    std::vector<std::string> musicPaths;  // fallback MPQ paths
    std::array<std::vector<std::string>,2> dbcMusicPaths; // day, night
    bool hasDbcMusic = false;
    // ZoneMusic.dbc SilenceIntervalMin[2] / SilenceIntervalMax[2] (ms, day / night): the client waits a
    // random time in this range after a track ends before it starts the next one.
    std::array<uint32_t,2> silenceMinMs{}, silenceMaxMs{};
};

/// 4.1503 AreaTable.IntroSound -> ZoneIntroMusicTable: the sting played on entering the area, at most once per
/// MinDelayMinutes.
struct ZoneIntroMusic {
    uint32_t id = 0;
    std::vector<std::string> paths;
    uint32_t minDelayMinutes = 0;
};

class ZoneManager {
public:
    void initialize();

    // Supplement zone music paths using AreaTable → ZoneMusic → SoundEntries DBC chain.
    // Original day/night lists take precedence over fallback tracks; safe to reload.
    void enrichFromDBC(pipeline::AssetManager* assets);
    // Shared by the archive loader and deterministic database regression tests.
    void enrichFromTables(const pipeline::DBCFile* areas, const pipeline::DBCFile* music, const pipeline::DBCFile* sounds);

    // AreaTable.AmbienceID -> SoundAmbience (day / night) -> SoundEntries, and AreaTable.IntroSound ->
    // ZoneIntroMusicTable -> SoundEntries. Shared by enrichFromDBC and the regression tests.
    void enrichAmbienceFromTables(const pipeline::DBCFile* areas, const pipeline::DBCFile* ambience, const pipeline::DBCFile* sounds);
    void enrichIntroFromTables(const pipeline::DBCFile* areas, const pipeline::DBCFile* intros, const pipeline::DBCFile* sounds);
    /// The area's ambience files for day (night=false) or night, from the area or its nearest parent with an
    /// AmbienceID; nullptr when no area in the chain has one.
    [[nodiscard]] const std::vector<std::string>* getAmbiencePaths(uint32_t areaId, bool night) const;
    /// 4.1507 WMOAreaTable (WMOID, WMOGroupID) -> AmbienceID -> SoundAmbience (day / night) -> SoundEntries.
    void enrichWmoAmbienceFromTables(const pipeline::DBCFile* wmoAreas, const pipeline::DBCFile* ambience, const pipeline::DBCFile* sounds);
    /// The WMO group's ambience files (its own row, else the WMO's group -1 row), or nullptr.
    [[nodiscard]] const std::vector<std::string>* getWmoAmbiencePaths(uint32_t wmoId, int32_t groupId, bool night) const;
    /// The area's intro sting (the area or its nearest parent with an IntroSound), or nullptr.
    [[nodiscard]] const ZoneIntroMusic* getZoneIntro(uint32_t areaId) const;
    /// The silence after a track of the area's playlist, in ms: {min, max} for the period, {0, 0} without DBC music.
    [[nodiscard]] std::pair<uint32_t,uint32_t> getMusicSilenceMs(uint32_t areaId, float gameTimeHours) const;

    /// 4.1866 WorldStateZoneSounds.dbc: while a world state holds a value in an area, that row's ZoneMusic and
    /// SoundAmbience replace the area's own (fields 0 WorldStateID, 1 WorldStateValue, 2 AreaID, 3 WMOAreaID,
    /// 4 ZoneIntroMusicID, 5 ZoneMusicID, 6 SoundAmbienceID, 7 SoundProviderPreferencesID).
    struct WorldStateSound {
        uint32_t worldState = 0, value = 0, areaId = 0;
        std::array<std::vector<std::string>,2> music;     // day, night (empty: the area's own music stays)
        std::array<std::vector<std::string>,2> ambience;  // day, night (empty: the area's own bed stays)
    };
    void enrichWorldStateSoundsFromTables(const pipeline::DBCFile* worldStateSounds, const pipeline::DBCFile* music,
                                          const pipeline::DBCFile* ambience, const pipeline::DBCFile* sounds);
    /// The row whose world state currently holds its value for the area or its nearest parent, or nullptr.
    [[nodiscard]] const WorldStateSound* getWorldStateSound(uint32_t areaId,
        const std::unordered_map<uint32_t, uint32_t>& worldStates) const;

    [[nodiscard]] uint32_t getZoneId(int tileX, int tileY) const;
    [[nodiscard]] uint32_t resolveAreaZoneId(uint32_t areaId) const;

    /// Whether an area is a world PvP objective - one of the eleven the
    /// AREA_FLAG_OUTDOOR_PVP bit marks, or anywhere in Wintergrasp, which
    /// carries a flag of its own instead.
    ///
    /// Field 4 of AreaTable.dbc, verified against two rows rather than taken
    /// from the position: Wintergrasp's own area carries 0x01000000 there and
    /// Shattrath carries the sanctuary bit, and neither would hold if the
    /// column were something else.
    [[nodiscard]] bool isOutdoorPvpArea(uint32_t areaId) const;
    [[nodiscard]] const ZoneInfo* getZoneInfo(uint32_t zoneId) const;
    std::string getRandomMusic(uint32_t areaId, float gameTimeHours = 12.0f);
    [[nodiscard]] uint32_t resolveMusicZoneId(uint32_t areaId, float gameTimeHours = 12.0f) const;
    static bool isMusicNight(float hours);
    [[nodiscard]] std::vector<std::string> getAllMusicPaths() const;

    // When false, file: (original soundtrack) tracks are excluded from the pool
    void setUseOriginalSoundtrack(bool use) { useOriginalSoundtrack_ = use; }
    [[nodiscard]] bool getUseOriginalSoundtrack() const { return useOriginalSoundtrack_; }

private:
    // tile key = tileX * 100 + tileY
    std::unordered_map<int, uint32_t> tileToZone;
    std::unordered_map<uint32_t, ZoneInfo> zones;
    std::unordered_map<uint32_t, uint32_t> areaParents_;
    /// AreaTable's Flags column, by area id. Read in the same pass as the
    /// parents; the file is walked once either way.
    std::unordered_map<uint32_t, uint32_t> areaFlags_;
    std::unordered_map<uint32_t, std::array<std::vector<std::string>,2>> areaAmbience_; // 4.1503
    std::unordered_map<uint64_t, std::array<std::vector<std::string>,2>> wmoAmbience_; // 4.1507 (wmoId<<32 | group)
    std::unordered_map<uint32_t, ZoneIntroMusic> areaIntro_; // 4.1503
    std::vector<WorldStateSound> worldStateSounds_; // 4.1866
    std::string lastPlayedMusic_;
    bool useOriginalSoundtrack_ = true;
};

} // namespace game
} // namespace wowee
