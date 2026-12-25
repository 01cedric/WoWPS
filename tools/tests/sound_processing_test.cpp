// 4.1894 SoundProcessingTables and the DSP behind them: SoundEntriesAdvanced, SoundFilter /
// SoundFilterElem, SoundProviderPreferences and SoundSamplePreferences, first on synthetic
// records, then (when present) against the user's own client tables.
#include "audio/sound_processing.hpp"
#include "pipeline/dbc_loader.hpp"
#include "game/weather_state.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <variant>
#include <vector>

using wowee::audio::SoundAdvanced;
using wowee::audio::SoundProcessingTables;
using wowee::audio::SoundProviderPref;
using wowee::pipeline::DBCFile;
namespace dsp = wowee::audio::dsp;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

// A field is an integer, a float or a string.
using Field = std::variant<int64_t, float, std::string>;

std::unique_ptr<DBCFile> makeDbc(uint32_t fields, const std::vector<std::vector<Field>>& rows) {
    std::vector<uint8_t> strings{0};
    std::vector<uint32_t> cells;
    for (const auto& row : rows) {
        for (uint32_t f = 0; f < fields; ++f) {
            uint32_t v = 0;
            if (f < row.size()) {
                if (auto* i = std::get_if<int64_t>(&row[f])) v = static_cast<uint32_t>(*i);
                else if (auto* x = std::get_if<float>(&row[f])) std::memcpy(&v, x, 4);
                else {
                    const auto& s = std::get<std::string>(row[f]);
                    v = static_cast<uint32_t>(strings.size());
                    strings.insert(strings.end(), s.begin(), s.end());
                    strings.push_back(0);
                }
            }
            cells.push_back(v);
        }
    }
    std::vector<uint8_t> bytes = {'W', 'D', 'B', 'C'};
    auto put = [&](uint32_t v) { for (int i = 0; i < 4; ++i) bytes.push_back(uint8_t(v >> (8 * i))); };
    put(static_cast<uint32_t>(rows.size()));
    put(fields);
    put(fields * 4);
    put(static_cast<uint32_t>(strings.size()));
    for (uint32_t c : cells) put(c);
    bytes.insert(bytes.end(), strings.begin(), strings.end());
    auto dbc = std::make_unique<DBCFile>();
    if (!dbc->load(bytes)) return nullptr;
    return dbc;
}

std::unique_ptr<DBCFile> loadFile(const std::string& dir, const char* name) {
    std::ifstream in(dir + "/" + name, std::ios::binary);
    if (!in) return nullptr;
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto dbc = std::make_unique<DBCFile>();
    if (!dbc->load(bytes)) return nullptr;
    return dbc;
}

float energy(const std::vector<float>& v, size_t from = 0, size_t to = SIZE_MAX) {
    double e = 0;
    for (size_t i = from; i < std::min(to, v.size()); ++i) e += double(v[i]) * v[i];
    return static_cast<float>(e);
}

std::vector<float> sine(float hz, uint32_t rate, size_t frames, uint32_t ch = 1) {
    std::vector<float> v(frames * ch);
    for (size_t i = 0; i < frames; ++i)
        for (uint32_t c = 0; c < ch; ++c) v[i * ch + c] = 0.5f * std::sin(2.0f * 3.14159265f * hz * i / rate);
    return v;
}

std::vector<Field> advancedRow(int64_t id, int64_t sound, float inner2D, int64_t tmin, int64_t tmax, float duckMusic,
                               float innerInf, float outerInf, float outer2D) {
    return {id, sound, inner2D, int64_t(0), int64_t(0), int64_t(0), int64_t(0), int64_t(0), int64_t(2), tmin, tmax,
            int64_t(0), 0.3f, duckMusic, 1.0f, innerInf, outerInf, int64_t(1000), int64_t(3000), 90.0f, 270.0f, 0.25f,
            outer2D, std::string("Synthetic")};
}

void synthetic() {
    // SoundEntries: 30 fields; files at 3, directory at 23, EAXDef 28, advanced id 29.
    std::vector<std::vector<Field>> se(3, std::vector<Field>(30, int64_t(0)));
    se[0][0] = int64_t(100); se[0][3] = std::string("Boom.wav"); se[0][23] = std::string("Sound\\Test");
    se[0][28] = int64_t(2); se[0][29] = int64_t(7);
    se[1][0] = int64_t(101); se[1][3] = std::string("Quiet.wav"); se[1][23] = std::string("Sound\\Test");
    se[2][0] = int64_t(102); se[2][3] = std::string("Loud.wav"); se[2][23] = std::string("Sound\\Test");
    se[2][28] = int64_t(1);
    auto seDbc = makeDbc(30, se);
    auto adv = makeDbc(24, {advancedRow(7, 100, 8.0f, 0, 0, 0.75f, 20.0f, 200.0f, 20.0f),
                            advancedRow(8, 101, 0.0f, 20000, 60000, 1.0f, 0.0f, 0.0f, 0.0f)});
    auto filt = makeDbc(2, {{int64_t(1), std::string("Death Knight Human Male")},
                            {int64_t(2), std::string("Death Knight Scourge Female")}});
    auto elem = makeDbc(13, {
        {int64_t(1), int64_t(1), int64_t(2), int64_t(5), 1.0f, 67.0f, 0.035f, 0.16f, 1.0f},
        {int64_t(2), int64_t(1), int64_t(0), int64_t(1), 1.0f, 0.9f},
        {int64_t(3), int64_t(1), int64_t(1), int64_t(3), 1.0f, 1000.0f, 1.0f},
        {int64_t(4), int64_t(2), int64_t(0), int64_t(4), 1.0f, 1.0f, 0.878f, 1.0f, 0.0f, 22.0f, 0.838f, 0.03f, 0.005f},
    });
    auto prov = makeDbc(24, {
        {int64_t(67), std::string("PRESET_GENERIC"), int64_t(63), int64_t(0), 1.49f, 7.5f, 1.0f, int64_t(-1000),
         int64_t(-100), 0.83f, int64_t(-2602), 0.007f, int64_t(200), 0.011f, 0.0f, -5.0f},
        {int64_t(66), std::string("PRESET_OFF"), int64_t(831), int64_t(-1), 1.0f, 7.5f, 1.0f, int64_t(-10000),
         int64_t(-10000), 1.0f, int64_t(-2602), 0.007f, int64_t(200), 0.011f, 0.0f, -5.0f},
        {int64_t(11), std::string("Underwater"), int64_t(4), int64_t(15), 1.0f, 1.8f, 1.0f, int64_t(-1000),
         int64_t(-10000), 0.1f, int64_t(-449), 0.007f, int64_t(1700), 0.0131f, 10.0f, -100.0f},
    });
    auto samp = makeDbc(17, {{int64_t(1), 1000.0f, 0.0f, 1000.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 10.0f},
                             {int64_t(2), 1000.0f, 0.0f, 1000.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.25f, 1.5f}});
    // AreaTable: 0 ID, 2 parent, 5 pref, 6 underwater (36 fields in 3.3.5a; 7 are enough here).
    auto area = makeDbc(7, {{int64_t(12), int64_t(0), int64_t(0), int64_t(0), int64_t(0), int64_t(67), int64_t(11)},
                            {int64_t(9), int64_t(0), int64_t(12), int64_t(0), int64_t(0), int64_t(0), int64_t(0)}});
    // WMOAreaTable: 1 WMOID, 3 group, 4 pref, 5 underwater.
    auto wmo = makeDbc(7, {{int64_t(1), int64_t(500), int64_t(0), int64_t(-1), int64_t(75), int64_t(0)},
                           {int64_t(2), int64_t(500), int64_t(0), int64_t(3), int64_t(73), int64_t(11)},
                           {int64_t(3), int64_t(501), int64_t(0), int64_t(-1), int64_t(-1), int64_t(0)}});
    std::vector<std::vector<Field>> races(2, std::vector<Field>(12, int64_t(0)));
    races[0][0] = int64_t(1); races[0][11] = std::string("Human");
    races[1][0] = int64_t(5); races[1][11] = std::string("Scourge");
    auto race = makeDbc(12, races);
    if (!seDbc || !adv || !filt || !elem || !prov || !samp || !area || !wmo || !race) {
        check(false, "synthetic tables build");
        return;
    }
    SoundProcessingTables t;
    t.loadSoundEntries(seDbc.get());
    t.loadAdvanced(adv.get());
    t.loadFilters(filt.get(), elem.get());
    t.loadProviderPreferences(prov.get());
    t.loadSamplePreferences(samp.get());
    t.loadAreas(area.get(), wmo.get());
    t.loadRaces(race.get());

    check(t.soundIdForPath("sound/test/boom.WAV") == 100, "a path finds its SoundEntries row whatever the case and slashes");
    check(t.soundIdForPath("Sound\\Test\\Nope.wav") == 0, "an unknown path finds nothing");
    check(t.eaxDef(100) == 2 && t.eaxDef(101) == 0, "EAXDef is read from field 28");
    check(std::fabs(t.reverbSend(100) - 0.25f) < 1e-6f && t.reverbSend(101) == 0.0f && t.reverbSend(102) == 1.0f,
          "EAXDef 2 sends 0.25, EAXDef 1 sends 1.0, EAXDef 0 is dry");
    const SoundAdvanced* a = t.advancedForSound(100);
    check(a && a->id == 7, "SoundEntries field 29 names the advanced row");
    check(t.advancedForSound(101) && t.advancedForSound(101)->id == 8, "else the advanced row naming the sound");
    check(SoundProcessingTables::spatialBlend(*a, 5.0f) == 0.0f, "inside InnerRadius2D the sound is not positional");
    check(std::fabs(SoundProcessingTables::spatialBlend(*a, 14.0f) - 0.5f) < 1e-5f, "halfway between the 2-D radii");
    check(SoundProcessingTables::spatialBlend(*a, 30.0f) == 1.0f, "beyond OuterRadius2D fully positional");
    check(SoundProcessingTables::spatialBlend(*t.advancedForSound(101), 0.0f) == 1.0f, "no 2-D radius: always positional");
    {
        const auto ahead = SoundProcessingTables::spatialDirection({0, 0, -1}, {1, 0, 0}, 0.0f);
        const auto full = SoundProcessingTables::spatialDirection({0, 0, -1}, {5, 0, 0}, 1.0f);
        const auto half = SoundProcessingTables::spatialDirection({0, 0, -1}, {1, 0, 0}, 0.5f);
        check(std::fabs(ahead[2] + 1.0f) < 1e-5f && std::fabs(full[0] - 1.0f) < 1e-5f,
              "blend 0 places the sound straight ahead, blend 1 at its true direction");
        check(std::fabs(half[0] - half[2] * -1.0f) < 1e-5f && std::fabs(half[0] * half[0] + half[2] * half[2] - 1.0f) < 1e-4f,
              "halfway: between the two, normalized");
        const auto behind = SoundProcessingTables::spatialDirection({0, 0, -1}, {0, 0, 1}, 0.5f);
        check(std::fabs(behind[2] - 1.0f) < 1e-5f, "straight behind at half blend falls back to the true direction");
    }
    check(std::fabs(SoundProcessingTables::duckFactor(a->duckToMusic, *a, 10.0f) - 0.75f) < 1e-6f, "full duck inside the inner radius of influence");
    check(std::fabs(SoundProcessingTables::duckFactor(a->duckToMusic, *a, 110.0f) - 0.875f) < 1e-5f, "half duck halfway out");
    check(SoundProcessingTables::duckFactor(a->duckToMusic, *a, 250.0f) == 1.0f, "no duck beyond the outer radius");
    check(SoundProcessingTables::coneGain(*a, 30.0f) == 1.0f && std::fabs(SoundProcessingTables::coneGain(*a, 170.0f) - 0.25f) < 1e-6f,
          "cone: full inside InsideAngle/2, OutsideVolume beyond OutsideAngle/2");
    check(std::fabs(t.emitterInterval(101, 5.0f, 0.5f) - 40.0f) < 1e-4f, "emitter repeat inside TimeIntervalMin..Max");
    check(t.emitterInterval(100, 5.0f, 0.5f) == 5.0f, "no interval on the row: the fallback");

    check(t.deathKnightVoiceFilter(1, false) == 1 && t.deathKnightVoiceFilter(5, true) == 2, "DK filters by ChrRaces file name and gender");
    check(t.deathKnightVoiceFilter(1, true) == 0, "no row for that gender: no filter");
    const auto* chain = t.filterChain(1);
    check(chain && chain->size() == 3 && (*chain)[0].type == 1 && (*chain)[1].type == 3 && (*chain)[2].type == 5,
          "elements ordered by OrderIndex");

    check(t.providerForArea(9, false) == 67 && t.providerForArea(9, true) == 11, "a subarea takes its zone's environment");
    check(t.providerForWmo(500, 3, false) == 73 && t.providerForWmo(500, 3, true) == 11, "a WMO group's own row");
    check(t.providerForWmo(500, 8, false) == 75 && t.providerForWmo(500, 8, true) == 0, "else the whole WMO's row");
    check(t.providerForWmo(501, 0, false) == 0, "-1 names no environment");
    check(t.providerPref(67) && t.providerPref(67)->active() && !t.providerPref(66)->active(), "PRESET_OFF adds no reverb");

    // DSP.
    const uint32_t rate = 22050;
    auto dry = sine(440.0f, rate, rate / 2);
    auto pitched = dry;
    dsp::applyFilterChain(pitched, 1, rate, {{0, 0, 0, 1, {1.0f, 0.9f}}});
    check(pitched.size() == static_cast<size_t>(dry.size() / 0.9f), "pitch 0.9 resamples (lower and longer)");
    auto high = sine(6000.0f, rate, rate / 2);
    auto lp = high;
    dsp::applyFilterChain(lp, 1, rate, {{0, 0, 0, 3, {1.0f, 1000.0f, 1.0f}}});
    check(energy(lp) < energy(high) * 0.05f, "low-pass at 1 kHz removes a 6 kHz tone");
    auto lpLow = dry;
    dsp::applyFilterChain(lpLow, 1, rate, {{0, 0, 0, 3, {1.0f, 7900.0f, 1.0f}}});
    check(energy(lpLow) > energy(dry) * 0.8f, "low-pass at 7.9 kHz keeps a 440 Hz tone");
    auto ch = dry;
    dsp::applyFilterChain(ch, 1, rate, {{0, 0, 0, 5, {1.0f, 67.0f, 0.035f, 0.16f, 1.0f}}});
    check(ch.size() == dry.size() && energy(ch) != energy(dry), "chorus mixes a delayed copy");
    auto off = dry;
    check(dsp::applyFilterChain(off, 1, rate, {{0, 0, 0, 3, {0.0f, 100.0f, 1.0f}}}) == 0 && off == dry, "a disabled element is skipped");
    auto real = dry;
    check(dsp::applyFilterChain(real, 1, rate, *chain) == 3, "the whole chain applies");

    // Reverb: a click gets a decaying tail.
    std::vector<float> click(rate / 10, 0.0f);
    click[0] = 1.0f;
    auto rv = click;
    dsp::applyEnvironmentReverb(rv, 1, rate, *t.providerPref(67), 1.0f);
    check(rv.size() > click.size(), "reverb appends a tail");
    const size_t q = rate / 4;
    check(energy(rv, 1, q) > 0.0f && energy(rv, q, 2 * q) < energy(rv, 1, q), "the tail decays");
    auto none = click;
    dsp::applyEnvironmentReverb(none, 1, rate, *t.providerPref(66), 1.0f);
    check(none == click, "an inactive environment leaves the clip alone");
    auto dryShot = click;
    dsp::applyEnvironmentReverb(dryShot, 1, rate, *t.providerPref(67), 0.0f);
    check(dryShot == click, "send 0 (EAXDef 0) stays dry");
    auto quarter = click;
    dsp::applyEnvironmentReverb(quarter, 1, rate, *t.providerPref(67), 0.25f);
    check(energy(quarter, 1) < energy(rv, 1) * 0.1f, "send 0.25 gives a much quieter tail");
    check(std::fabs(dsp::millibelsToGain(-2000) - 0.1f) < 1e-5f && dsp::millibelsToGain(-10000) == 0.0f, "millibel scale");
    auto stereo = sine(440.0f, rate, rate / 4, 2);
    const size_t before = stereo.size();
    dsp::applyEnvironmentReverb(stereo, 2, rate, *t.providerPref(11), 1.0f);
    check(stereo.size() > before && stereo.size() % 2 == 0, "stereo clips keep their channel layout");
}

void weatherStates() {
    using namespace wowee::game;
    check(weatherCategory(3) == 1 && weatherCategory(5) == 1 && weatherCategory(86) == 1 && weatherCategory(90) == 1,
          "rain, thunders and black rain draw rain");
    check(weatherCategory(6) == 2 && weatherCategory(106) == 2, "snow and black snow draw snow");
    check(weatherCategory(22) == 3 && weatherCategory(42) == 3, "sandstorms draw the storm");
    check(weatherCategory(1) == 0 && weatherCategory(0) == 0, "fog and fine draw nothing (1 is fog, not rain)");
    check(weatherStateFor(1, 0.2f) == 0 && weatherStateFor(1, 0.3f) == 3 && weatherStateFor(1, 0.5f) == 4 &&
          weatherStateFor(1, 0.9f) == 5, "AzerothCore GetWeatherState grade steps for rain");
    check(weatherStateFor(2, 0.5f) == 7 && weatherStateFor(3, 0.39f) == 22 && weatherStateFor(3, 0.75f) == 42,
          "snow and sandstorm steps");
    check(isWeatherState(41) && !isWeatherState(2) && !isWeatherState(9), "only AzerothCore's states are accepted");
}

void clientTables(const std::string& dir) {
    auto se = loadFile(dir, "SoundEntries.dbc");
    auto adv = loadFile(dir, "SoundEntriesAdvanced.dbc");
    auto filt = loadFile(dir, "SoundFilter.dbc");
    auto elem = loadFile(dir, "SoundFilterElem.dbc");
    auto prov = loadFile(dir, "SoundProviderPreferences.dbc");
    auto samp = loadFile(dir, "SoundSamplePreferences.dbc");
    auto area = loadFile(dir, "AreaTable.dbc");
    auto wmo = loadFile(dir, "WMOAreaTable.dbc");
    auto race = loadFile(dir, "ChrRaces.dbc");
    if (!se || !adv || !filt || !elem || !prov || !samp || !area || !wmo || !race) {
        std::printf("SKIP no client DBCs in %s\n", dir.c_str());
        return;
    }
    SoundProcessingTables t;
    t.loadSoundEntries(se.get());
    t.loadAdvanced(adv.get());
    t.loadFilters(filt.get(), elem.get());
    t.loadProviderPreferences(prov.get());
    t.loadSamplePreferences(samp.get());
    t.loadAreas(area.get(), wmo.get());
    t.loadRaces(race.get());
    check(t.advancedCount() == adv->getRecordCount(), "client: every SoundEntriesAdvanced row read");
    check(t.filterCount() == 20, "client: 20 voice filters");
    check(t.providerCount() == prov->getRecordCount() && t.samplePrefCount() == 2, "client: environments and sample rows read");
    // Every death knight race and gender has its filter.
    int found = 0;
    for (uint8_t r : {1, 2, 3, 4, 5, 6, 7, 8, 10, 11})
        for (bool f : {false, true}) found += t.deathKnightVoiceFilter(r, f) != 0;
    check(found == 20, "client: a filter for each of the ten races and both genders");
    // P19 the FilterType reading held against all 51 SoundFilterElem rows (sound_processing.hpp applyFilterChain):
    // each column the DSP reads lies in the range of what it is read as, each column it leaves alone holds a constant.
    // Type 4's params[5] reaches 24.093: past EAX's 20 s decay limit, inside its 1..100 m environment size - so it is
    // a size, not a decay time.
    {
        size_t rows = 0, outside = 0;
        float reverbSizeMax = 0.0f;
        const auto in = [&](float v, float lo, float hi) { if (!(v >= lo && v <= hi)) ++outside; };
        for (uint8_t r : {1, 2, 3, 4, 5, 6, 7, 8, 10, 11})
            for (bool f : {false, true})
                if (const auto* chain = t.filterChain(t.deathKnightVoiceFilter(r, f)))
                    for (const auto& e : *chain) {
                        ++rows;
                        in(e.params[0], 1.0f, 1.0f);
                        switch (e.type) {
                        case 1: in(e.params[1], 0.5f, 2.0f); for (int k = 2; k < 9; ++k) in(e.params[k], 0.0f, 0.0f); break;
                        case 3: in(e.params[1], 10.0f, 22000.0f); in(e.params[2], 1.0f, 10.0f);
                                for (int k = 3; k < 9; ++k) in(e.params[k], 0.0f, 0.0f); break;
                        case 4: in(e.params[1], 1.0f, 1.0f); in(e.params[2], 0.0f, 1.0f); in(e.params[3], 0.0f, 1.0f);
                                in(e.params[4], 0.0f, 0.0f); in(e.params[5], 1.0f, 100.0f);
                                reverbSizeMax = std::max(reverbSizeMax, e.params[5]);
                                in(e.params[6], 0.1f, 2.0f); in(e.params[7], 0.0f, 0.3f); in(e.params[8], 0.0f, 0.1f); break;
                        case 5: in(e.params[1], 0.1f, 100.0f); in(e.params[2], 0.0f, 1.0f); in(e.params[3], 0.0f, 20.0f);
                                in(e.params[4], 0.0f, 1.0f); for (int k = 5; k < 9; ++k) in(e.params[k], 0.0f, 0.0f); break;
                        default: ++outside; break;
                        }
                    }
        check(rows == 51 && outside == 0, "client: every SoundFilterElem column within what it is read as");
        check(reverbSizeMax > 20.0f, "client: a reverb element past the 20 s decay limit (so params[5] is a size)");
    }
    const auto* human = t.filterChain(t.deathKnightVoiceFilter(1, false));
    check(human && human->size() == 3 && human->front().type == 1, "client: the human male chain starts with its pitch");
    check(t.providerPref(11) && t.providerPref(11)->description == "Underwater" && t.providerPref(11)->active(),
          "client: the underwater environment");
    check(t.providerPref(67) && t.providerPref(67)->room == -1000 && std::fabs(t.providerPref(67)->decayTime - 1.49f) < 1e-3f,
          "client: PRESET_GENERIC holds the EAX generic values");
    // Most areas carry the underwater environment; Elwynn Forest (12) is one.
    check(t.providerForArea(12, true) == 11, "client: Elwynn Forest under water -> Underwater");
    const auto* first = t.advancedForSound(12938);
    check(first && first->name == "DeathKnightFlybyNarration", "client: a sound reaches its advanced row");
    std::vector<float> click(22050 / 10, 0.0f);
    click[0] = 1.0f;
    size_t reverbed = 0;
    for (uint32_t id = 67; id <= 92; ++id) {
        if (const auto* p = t.providerPref(id)) {
            auto v = click;
            dsp::applyEnvironmentReverb(v, 1, 22050, *p, 1.0f);
            reverbed += v.size() > click.size();
        }
    }
    check(reverbed == 26, "client: every EAX preset 67..92 yields a tail");
}
} // namespace

int main(int argc, char** argv) {
    synthetic();
    weatherStates();
    const char* env = std::getenv("WOWPS_DBC_DIR");
    clientTables(argc > 1 ? argv[1] : env ? env : "Data/dbc");
    std::printf("%s (%d failures)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}
