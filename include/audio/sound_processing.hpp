#pragma once

// The client DBCs that shape how a sound plays rather than which sound plays:
//
//   SoundEntriesAdvanced      per-sound 2-D radius, repeat interval, ducking, cone
//                             (reached through SoundEntries field 29 SoundEntriesAdvancedID)
//   SoundFilter / SoundFilterElem
//                             the 20 death knight voice filters (one per race and gender),
//                             each an ordered chain of DSP elements
//   SoundProviderPreferences  the reverb environments (EAX2/I3DL2 presets) that AreaTable
//                             fields 5/6 and WMOAreaTable fields 4/5 name, outdoors and underwater
//   SoundSamplePreferences    the per-sound reverb send rows that SoundEntries field 28 (EAXDef) names
//
// Everything here is answered without the audio engine, so the tables and the DSP can be
// tested on synthetic records and against the user's own client tables. AudioEngine applies
// the answers to the PCM it plays (src/audio/audio_engine.cpp).
//
// Where the client's meaning of a column is not documented, the comment at its reader says
// what this client reads it as. Nothing here is checked against the original client's output.

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace wowee {
namespace pipeline { class DBCFile; }

namespace audio {

struct SoundAdvanced {
    uint32_t id = 0;
    uint32_t soundId = 0;               ///< 1 SoundEntryID
    float innerRadius2D = 0.0f;         ///< 2 inside this distance the sound plays without position
    uint32_t randomOffsetRange = 0;     ///< 7 ms
    uint32_t usage = 0;                 ///< 8
    uint32_t timeIntervalMin = 0;       ///< 9 ms between repeats of an emitter (0 = not set)
    uint32_t timeIntervalMax = 0;       ///< 10 ms
    uint32_t volumeSliderCategory = 0;  ///< 11
    float duckToSfx = 1.0f;             ///< 12 volume factor the other effects drop to while it plays
    float duckToMusic = 1.0f;           ///< 13 the music
    float duckToAmbience = 1.0f;        ///< 14 the ambience beds
    float innerRadiusOfInfluence = 0.0f;///< 15 full ducking inside this distance
    float outerRadiusOfInfluence = 0.0f;///< 16 no ducking beyond it
    uint32_t timeToDuck = 0;            ///< 17 ms
    uint32_t timeToUnduck = 0;          ///< 18 ms
    float insideAngle = 360.0f;         ///< 19 degrees
    float outsideAngle = 360.0f;        ///< 20 degrees
    float outsideVolume = 1.0f;         ///< 21
    float outerRadius2D = 0.0f;         ///< 22 beyond this distance the sound is fully positional
    std::string name;                   ///< 23
};

struct SoundFilterElem {
    uint32_t id = 0;
    uint32_t filterId = 0;  ///< 1 SoundFilterID
    uint32_t order = 0;     ///< 2 OrderIndex
    uint32_t type = 0;      ///< 3 FilterType
    float params[9] = {};   ///< 4..12 Params (params[0] is 1 on every row: read as "enabled")
};

struct SoundProviderPref {
    uint32_t id = 0;
    std::string description;      ///< 1
    uint32_t flags = 0;           ///< 2
    int32_t environment = 0;      ///< 3 EAX environment (-1 = off)
    float decayTime = 1.49f;      ///< 4 s
    float environmentSize = 7.5f; ///< 5 m
    float diffusion = 1.0f;       ///< 6
    int32_t room = -1000;         ///< 7 mB
    int32_t roomHF = -100;        ///< 8 mB
    float decayHFRatio = 0.83f;   ///< 9
    int32_t reflections = -2602;  ///< 10 mB
    float reflectionsDelay = 0.007f; ///< 11 s
    int32_t reverb = 200;         ///< 12 mB
    float reverbDelay = 0.011f;   ///< 13 s
    float roomRolloff = 0.0f;     ///< 14
    float airAbsorption = -5.0f;  ///< 15 mB per metre
    float eax3[8] = {};           ///< 16..23 the EAX3 extension (RoomLF .. LFReference), not applied

    /// Whether this environment adds any reverb at all.
    [[nodiscard]] bool active() const { return environment >= 0 && decayTime > 0.0f && room > -10000; }
};

struct SoundSamplePref {
    uint32_t id = 0;
    float field[17] = {};  ///< field[1..16] as stored (field[0] unused)
};

class SoundProcessingTables {
public:
    // ---- loading (each table optional; a null or malformed table leaves its answers empty)
    void loadSoundEntries(const pipeline::DBCFile* soundEntries);
    void loadAdvanced(const pipeline::DBCFile* soundEntriesAdvanced);
    void loadFilters(const pipeline::DBCFile* soundFilter, const pipeline::DBCFile* soundFilterElem);
    void loadProviderPreferences(const pipeline::DBCFile* soundProviderPreferences);
    void loadSamplePreferences(const pipeline::DBCFile* soundSamplePreferences);
    void loadAreas(const pipeline::DBCFile* areaTable, const pipeline::DBCFile* wmoAreaTable);
    void loadRaces(const pipeline::DBCFile* chrRaces);

    // ---- per sound
    /// SoundEntries id of an archive path (case and slash direction ignored); 0 when no row names it.
    [[nodiscard]] uint32_t soundIdForPath(std::string_view path) const;
    /// SoundEntries field 28 EAXDef: 0 dry, else the SoundSamplePreferences row (1 or 2 in 3.3.5a).
    [[nodiscard]] uint32_t eaxDef(uint32_t soundId) const;
    /// The SoundEntriesAdvanced row of a sound: SoundEntries field 29 first, else the row naming it.
    [[nodiscard]] const SoundAdvanced* advancedForSound(uint32_t soundId) const;
    [[nodiscard]] const SoundSamplePref* samplePref(uint32_t id) const;
    /// How much of the sound feeds the environment reverb: 0 for EAXDef 0. Otherwise the
    /// SoundSamplePreferences row's field 8, the column that separates the two rows (1.0 and
    /// 0.25) - read here as the room send. 1.0 when the row is missing.
    [[nodiscard]] float reverbSend(uint32_t soundId) const;

    // ---- voice filters
    [[nodiscard]] uint32_t filterIdByName(std::string_view name) const;
    /// "Death Knight <ChrRaces.ClientFileString> <Male|Female>", the naming of every SoundFilter row.
    [[nodiscard]] uint32_t deathKnightVoiceFilter(uint8_t race, bool female) const;
    /// The filter's elements in OrderIndex order; nullptr when unknown.
    [[nodiscard]] const std::vector<SoundFilterElem>* filterChain(uint32_t filterId) const;

    // ---- environments
    [[nodiscard]] const SoundProviderPref* providerPref(uint32_t id) const;
    /// AreaTable field 5 SoundProviderPref (field 6 underwater) of the area, else of its parents. 0 when none.
    [[nodiscard]] uint32_t providerForArea(uint32_t areaId, bool underwater) const;
    /// WMOAreaTable field 4 (field 5 underwater) of the WMO group, else of the whole WMO (group -1). 0 when none.
    [[nodiscard]] uint32_t providerForWmo(uint32_t wmoId, int32_t groupId, bool underwater) const;

    // ---- rules on an advanced row
    /// The seconds before an emitter repeats: a uniform pick in [TimeIntervalMin, TimeIntervalMax]
    /// (unit01 in [0,1] picks), or fallback when the row sets no interval.
    [[nodiscard]] float emitterInterval(uint32_t soundId, float fallback, float unit01) const;
    /// 0 = play without position (inside InnerRadius2D), 1 = fully positional (beyond OuterRadius2D,
    /// or when the row sets no 2-D radius), linear in between.
    [[nodiscard]] static float spatialBlend(const SoundAdvanced& adv, float distance);
    /// 4.1895 The direction to place a partly 2-D sound at: from straight ahead (`forward`, no
    /// panning) at blend 0 to the true direction (`toSound`) at blend 1, normalized.
    [[nodiscard]] static std::array<float, 3> spatialDirection(const std::array<float, 3>& forward,
                                                               const std::array<float, 3>& toSound, float blend);
    /// The factor a duck column brings the other voices to for a listener at this distance:
    /// the full factor inside InnerRadiusOfInfluence, none (1) beyond OuterRadiusOfInfluence.
    [[nodiscard]] static float duckFactor(float duck, const SoundAdvanced& adv, float distance);
    /// The cone: 1 inside InsideAngle/2 of the emitter's facing, OutsideVolume beyond OutsideAngle/2.
    [[nodiscard]] static float coneGain(const SoundAdvanced& adv, float angleDegrees);

    [[nodiscard]] size_t advancedCount() const { return advanced_.size(); }
    [[nodiscard]] size_t filterCount() const { return filters_.size(); }
    [[nodiscard]] size_t providerCount() const { return providers_.size(); }
    [[nodiscard]] size_t samplePrefCount() const { return samplePrefs_.size(); }

private:
    struct SoundRow { uint32_t eaxDef = 0, advancedId = 0; };
    std::unordered_map<uint32_t, SoundRow> sounds_;
    std::unordered_map<std::string, uint32_t> soundByPath_;
    std::unordered_map<uint32_t, SoundAdvanced> advanced_;       // by row id
    std::unordered_map<uint32_t, uint32_t> advancedBySound_;     // SoundEntryID -> row id
    std::unordered_map<std::string, uint32_t> filterByName_;     // upper-case name -> id
    std::unordered_map<uint32_t, std::vector<SoundFilterElem>> filters_;
    std::unordered_map<uint32_t, SoundProviderPref> providers_;
    std::unordered_map<uint32_t, SoundSamplePref> samplePrefs_;
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> areaProviders_;  // area -> (outdoor, underwater)
    std::unordered_map<uint32_t, uint32_t> areaParents_;
    std::unordered_map<uint64_t, std::pair<uint32_t, uint32_t>> wmoProviders_;   // (wmo<<32|group) -> pair
    std::unordered_map<uint32_t, std::string> raceFiles_;
};

/// Path key used by soundIdForPath: upper case, forward slashes turned to backslashes.
std::string normalizeSoundPath(std::string_view path);

namespace dsp {

/// 10^(mB/2000), the EAX millibel scale; -10000 and below are silence.
float millibelsToGain(int32_t mB);

/// Applies a SoundFilter chain to interleaved float PCM, in OrderIndex order. FilterType as read
/// from the shapes of the 51 rows (the client's enum is not documented). P19 checked against the
/// data (sound_processing_test clientTables): only types 1, 3, 4, 5 occur; params[0] is 1 on all
/// 51; every column read below lies inside the range of what it is read as (pitch 0.86..1.13,
/// cutoff 7898 Hz with Q 1, chorus delay 56..74 ms / depth 0.035..0.044 / rate 0.12..0.20 Hz /
/// wet 1, reverb HF ratio 0.84..1.11, early delay 0.015..0.133 s, late delay 0.005..0.012 s) and
/// every column not read is a constant (0, or 1 for type 4's params[1]) except type 4's
/// params[3] (0.57..1, unread). Type 4's params[5] runs 4.5..24.1: beyond the EAX decay-time
/// limit of 20 s, within its 1..100 m environment size, so it is read as the size; the decay is
/// still derived from it (size / 10 s), and that and the pitch shifter's length are what stay
/// inferred. GERATEN: decay = size / 10 s (the data gives no decay column that fits EAX limits;
/// medium sure) and the pitch shifter resampling, so the length follows the pitch (low sure; the
/// client may keep the length, but no filter row depends on it):
///   1 pitch      params[1] = pitch factor (0.86..1.13); applied by resampling, so the length
///                changes with it (the client's pitch shifter may keep the length)
///   3 low-pass   params[1] = cutoff Hz, params[2] = resonance (Q)
///   4 reverb     params[2] = wet level, params[5] = size (decay = size / 10 s, clamped),
///                params[6] = HF decay ratio, params[7] = early delay s, params[8] = late delay s
///   5 chorus     params[1] = delay ms, params[2] = depth (fraction of the delay),
///                params[3] = rate Hz, params[4] = wet level
/// Unknown types are skipped. Returns the number of elements applied.
size_t applyFilterChain(std::vector<float>& pcm, uint32_t channels, uint32_t sampleRate,
                        const std::vector<SoundFilterElem>& chain);

/// Adds the environment's reverb (early reflection + Schroeder late reverb shaped by decay time,
/// size, diffusion, HF damping and the room/reflections/reverb levels) at `send`, and appends
/// the tail (up to maxTailSeconds). No-op when the environment is inactive or send <= 0.
void applyEnvironmentReverb(std::vector<float>& pcm, uint32_t channels, uint32_t sampleRate,
                            const SoundProviderPref& env, float send, float maxTailSeconds = 3.0f);

} // namespace dsp
} // namespace audio
} // namespace wowee
