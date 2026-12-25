#include "audio/sound_processing.hpp"
#include "pipeline/dbc_loader.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace wowee {
namespace audio {

namespace {
constexpr float kPi = 3.14159265358979f;

bool usable(const pipeline::DBCFile* dbc, uint32_t minFields) {
    return dbc && dbc->isLoaded() && dbc->getFieldCount() >= minFields;
}
std::string upper(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}
uint64_t wmoKey(uint32_t wmoId, int32_t group) { return (uint64_t(wmoId) << 32) | uint32_t(group); }
} // namespace

std::string normalizeSoundPath(std::string_view path) {
    std::string out = upper(path);
    std::replace(out.begin(), out.end(), '/', '\\');
    return out;
}

// SoundEntries (3.3.5a, 30 fields): 3..12 File, 23 DirectoryBase, 28 EAXDef, 29 SoundEntriesAdvancedID.
void SoundProcessingTables::loadSoundEntries(const pipeline::DBCFile* dbc) {
    if (!usable(dbc, 30)) return;
    for (uint32_t r = 0; r < dbc->getRecordCount(); ++r) {
        const uint32_t id = dbc->getUInt32(r, 0);
        sounds_[id] = {dbc->getUInt32(r, 28), dbc->getUInt32(r, 29)};
        const std::string dir = dbc->getString(r, 23);
        for (uint32_t f = 3; f <= 12; ++f) {
            const std::string file = dbc->getString(r, f);
            if (file.empty()) continue;
            // The first row naming a file keeps it: a file shared by several entries plays with the
            // settings of the lowest id, the order the table is stored in.
            soundByPath_.emplace(normalizeSoundPath(dir.empty() ? file : dir + "\\" + file), id);
        }
    }
}

// SoundEntriesAdvanced (24 fields): see SoundAdvanced for the columns.
void SoundProcessingTables::loadAdvanced(const pipeline::DBCFile* dbc) {
    if (!usable(dbc, 24)) return;
    for (uint32_t r = 0; r < dbc->getRecordCount(); ++r) {
        SoundAdvanced a;
        a.id = dbc->getUInt32(r, 0);
        a.soundId = dbc->getUInt32(r, 1);
        a.innerRadius2D = dbc->getFloat(r, 2);
        a.randomOffsetRange = dbc->getUInt32(r, 7);
        a.usage = dbc->getUInt32(r, 8);
        a.timeIntervalMin = dbc->getUInt32(r, 9);
        a.timeIntervalMax = dbc->getUInt32(r, 10);
        a.volumeSliderCategory = dbc->getUInt32(r, 11);
        a.duckToSfx = dbc->getFloat(r, 12);
        a.duckToMusic = dbc->getFloat(r, 13);
        a.duckToAmbience = dbc->getFloat(r, 14);
        a.innerRadiusOfInfluence = dbc->getFloat(r, 15);
        a.outerRadiusOfInfluence = dbc->getFloat(r, 16);
        a.timeToDuck = dbc->getUInt32(r, 17);
        a.timeToUnduck = dbc->getUInt32(r, 18);
        a.insideAngle = dbc->getFloat(r, 19);
        a.outsideAngle = dbc->getFloat(r, 20);
        a.outsideVolume = dbc->getFloat(r, 21);
        a.outerRadius2D = dbc->getFloat(r, 22);
        a.name = dbc->getString(r, 23);
        if (a.soundId) advancedBySound_.emplace(a.soundId, a.id);
        advanced_[a.id] = std::move(a);
    }
}

// SoundFilter: 0 ID, 1 Name. SoundFilterElem: 0 ID, 1 SoundFilterID, 2 OrderIndex, 3 FilterType, 4..12 Params.
void SoundProcessingTables::loadFilters(const pipeline::DBCFile* filter, const pipeline::DBCFile* elem) {
    if (usable(filter, 2)) {
        for (uint32_t r = 0; r < filter->getRecordCount(); ++r) {
            const std::string name = filter->getString(r, 1);
            if (!name.empty()) filterByName_.emplace(upper(name), filter->getUInt32(r, 0));
        }
    }
    if (!usable(elem, 13)) return;
    for (uint32_t r = 0; r < elem->getRecordCount(); ++r) {
        SoundFilterElem e;
        e.id = elem->getUInt32(r, 0);
        e.filterId = elem->getUInt32(r, 1);
        e.order = elem->getUInt32(r, 2);
        e.type = elem->getUInt32(r, 3);
        for (uint32_t p = 0; p < 9; ++p) e.params[p] = elem->getFloat(r, 4 + p);
        filters_[e.filterId].push_back(e);
    }
    for (auto& [id, chain] : filters_)
        std::stable_sort(chain.begin(), chain.end(),
                         [](const SoundFilterElem& a, const SoundFilterElem& b) { return a.order < b.order; });
}

// SoundProviderPreferences (24 fields): the EAX2 listener properties in the order of SoundProviderPref.
void SoundProcessingTables::loadProviderPreferences(const pipeline::DBCFile* dbc) {
    if (!usable(dbc, 16)) return;
    for (uint32_t r = 0; r < dbc->getRecordCount(); ++r) {
        SoundProviderPref p;
        p.id = dbc->getUInt32(r, 0);
        p.description = dbc->getString(r, 1);
        p.flags = dbc->getUInt32(r, 2);
        p.environment = dbc->getInt32(r, 3);
        p.decayTime = dbc->getFloat(r, 4);
        p.environmentSize = dbc->getFloat(r, 5);
        p.diffusion = dbc->getFloat(r, 6);
        p.room = dbc->getInt32(r, 7);
        p.roomHF = dbc->getInt32(r, 8);
        p.decayHFRatio = dbc->getFloat(r, 9);
        p.reflections = dbc->getInt32(r, 10);
        p.reflectionsDelay = dbc->getFloat(r, 11);
        p.reverb = dbc->getInt32(r, 12);
        p.reverbDelay = dbc->getFloat(r, 13);
        p.roomRolloff = dbc->getFloat(r, 14);
        p.airAbsorption = dbc->getFloat(r, 15);
        for (uint32_t i = 0; i < 8 && 16 + i < dbc->getFieldCount(); ++i) p.eax3[i] = dbc->getFloat(r, 16 + i);
        providers_[p.id] = std::move(p);
    }
}

// SoundSamplePreferences (17 fields): 0 ID, 1..16 as stored.
void SoundProcessingTables::loadSamplePreferences(const pipeline::DBCFile* dbc) {
    if (!usable(dbc, 9)) return;
    for (uint32_t r = 0; r < dbc->getRecordCount(); ++r) {
        SoundSamplePref s;
        s.id = dbc->getUInt32(r, 0);
        for (uint32_t f = 1; f < 17 && f < dbc->getFieldCount(); ++f) s.field[f] = dbc->getFloat(r, f);
        samplePrefs_[s.id] = s;
    }
}

// AreaTable: 0 ID, 2 ParentAreaID, 5 SoundProviderPref, 6 SoundProviderPrefUnderwater.
// WMOAreaTable: 1 WMOID, 3 WMOGroupID (-1 = the whole WMO), 4 SoundProviderPref, 5 ...Underwater.
// A value of 0 or 0xFFFFFFFF names no environment (144 WMO rows carry -1).
void SoundProcessingTables::loadAreas(const pipeline::DBCFile* areas, const pipeline::DBCFile* wmoAreas) {
    auto clean = [](uint32_t v) { return v == 0xFFFFFFFFu ? 0u : v; };
    if (usable(areas, 7)) {
        for (uint32_t r = 0; r < areas->getRecordCount(); ++r) {
            const uint32_t id = areas->getUInt32(r, 0);
            if (const uint32_t parent = areas->getUInt32(r, 2)) areaParents_[id] = parent;
            const uint32_t out = clean(areas->getUInt32(r, 5)), under = clean(areas->getUInt32(r, 6));
            if (out || under) areaProviders_[id] = {out, under};
        }
    }
    if (usable(wmoAreas, 6)) {
        for (uint32_t r = 0; r < wmoAreas->getRecordCount(); ++r) {
            const uint32_t wmo = wmoAreas->getUInt32(r, 1);
            const uint32_t out = clean(wmoAreas->getUInt32(r, 4)), under = clean(wmoAreas->getUInt32(r, 5));
            if (!wmo || (!out && !under)) continue;
            // Name set 0 first in storage order; the first row of a group keeps it.
            wmoProviders_.emplace(wmoKey(wmo, wmoAreas->getInt32(r, 3)), std::make_pair(out, under));
        }
    }
}

// ChrRaces field 11 ClientFileString (Human, Orc, Dwarf, NightElf, Scourge, ...).
void SoundProcessingTables::loadRaces(const pipeline::DBCFile* chrRaces) {
    if (!usable(chrRaces, 12)) return;
    for (uint32_t r = 0; r < chrRaces->getRecordCount(); ++r)
        raceFiles_[chrRaces->getUInt32(r, 0)] = chrRaces->getString(r, 11);
}

uint32_t SoundProcessingTables::soundIdForPath(std::string_view path) const {
    auto it = soundByPath_.find(normalizeSoundPath(path));
    return it == soundByPath_.end() ? 0 : it->second;
}

uint32_t SoundProcessingTables::eaxDef(uint32_t soundId) const {
    auto it = sounds_.find(soundId);
    return it == sounds_.end() ? 0 : it->second.eaxDef;
}

const SoundAdvanced* SoundProcessingTables::advancedForSound(uint32_t soundId) const {
    if (!soundId) return nullptr;
    if (auto s = sounds_.find(soundId); s != sounds_.end() && s->second.advancedId) {
        if (auto a = advanced_.find(s->second.advancedId); a != advanced_.end()) return &a->second;
    }
    if (auto b = advancedBySound_.find(soundId); b != advancedBySound_.end()) {
        if (auto a = advanced_.find(b->second); a != advanced_.end()) return &a->second;
    }
    return nullptr;
}

const SoundSamplePref* SoundProcessingTables::samplePref(uint32_t id) const {
    auto it = samplePrefs_.find(id);
    return it == samplePrefs_.end() ? nullptr : &it->second;
}

float SoundProcessingTables::reverbSend(uint32_t soundId) const {
    const uint32_t def = eaxDef(soundId);
    if (!def) return 0.0f;
    const auto* row = samplePref(def);
    if (!row) return 1.0f;
    return std::clamp(row->field[8], 0.0f, 1.0f);
}

uint32_t SoundProcessingTables::filterIdByName(std::string_view name) const {
    auto it = filterByName_.find(upper(name));
    return it == filterByName_.end() ? 0 : it->second;
}

uint32_t SoundProcessingTables::deathKnightVoiceFilter(uint8_t race, bool female) const {
    auto it = raceFiles_.find(race);
    if (it == raceFiles_.end() || it->second.empty()) return 0;
    return filterIdByName("Death Knight " + it->second + (female ? " Female" : " Male"));
}

const std::vector<SoundFilterElem>* SoundProcessingTables::filterChain(uint32_t filterId) const {
    auto it = filters_.find(filterId);
    return it == filters_.end() ? nullptr : &it->second;
}

const SoundProviderPref* SoundProcessingTables::providerPref(uint32_t id) const {
    auto it = providers_.find(id);
    return it == providers_.end() ? nullptr : &it->second;
}

uint32_t SoundProcessingTables::providerForArea(uint32_t areaId, bool underwater) const {
    for (unsigned depth = 0; areaId && depth < 16; ++depth) {
        if (auto it = areaProviders_.find(areaId); it != areaProviders_.end()) {
            const uint32_t v = underwater ? it->second.second : it->second.first;
            if (v) return v;
        }
        auto p = areaParents_.find(areaId);
        areaId = p == areaParents_.end() ? 0 : p->second;
    }
    return 0;
}

uint32_t SoundProcessingTables::providerForWmo(uint32_t wmoId, int32_t groupId, bool underwater) const {
    if (!wmoId) return 0;
    for (const int32_t g : {groupId, int32_t(-1)}) {
        auto it = wmoProviders_.find(wmoKey(wmoId, g));
        if (it == wmoProviders_.end()) continue;
        const uint32_t v = underwater ? it->second.second : it->second.first;
        if (v) return v;
    }
    return 0;
}

float SoundProcessingTables::emitterInterval(uint32_t soundId, float fallback, float unit01) const {
    const auto* a = advancedForSound(soundId);
    if (!a || (!a->timeIntervalMin && !a->timeIntervalMax)) return fallback;
    const float lo = a->timeIntervalMin / 1000.0f;
    const float hi = std::max(lo, a->timeIntervalMax / 1000.0f);
    return lo + (hi - lo) * std::clamp(unit01, 0.0f, 1.0f);
}

float SoundProcessingTables::spatialBlend(const SoundAdvanced& adv, float distance) {
    const float inner = std::max(0.0f, adv.innerRadius2D);
    const float outer = std::max(inner, adv.outerRadius2D);
    if (inner <= 0.0f && outer <= 0.0f) return 1.0f;
    if (distance <= inner) return 0.0f;
    if (distance >= outer || outer <= inner) return 1.0f;
    return (distance - inner) / (outer - inner);
}

std::array<float, 3> SoundProcessingTables::spatialDirection(const std::array<float, 3>& forward,
                                                             const std::array<float, 3>& toSound, float blend) {
    auto norm = [](std::array<float, 3> v) {
        const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (l > 1e-6f) for (float& c : v) c /= l;
        return v;
    };
    const auto f = norm(forward), t = norm(toSound);
    blend = std::clamp(blend, 0.0f, 1.0f);
    std::array<float, 3> d{f[0] + (t[0] - f[0]) * blend, f[1] + (t[1] - f[1]) * blend, f[2] + (t[2] - f[2]) * blend};
    // Straight behind blended with straight ahead cancels out: fall back to the true direction.
    const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    return l > 1e-4f ? norm(d) : t;
}

float SoundProcessingTables::duckFactor(float duck, const SoundAdvanced& adv, float distance) {
    duck = std::clamp(duck, 0.0f, 1.0f);
    if (duck >= 1.0f) return 1.0f;
    const float inner = std::max(0.0f, adv.innerRadiusOfInfluence);
    const float outer = std::max(inner, adv.outerRadiusOfInfluence);
    if (outer <= 0.0f) return 1.0f;      // no radius of influence: the row ducks nothing
    if (distance <= inner) return duck;
    if (distance >= outer) return 1.0f;
    const float t = (distance - inner) / (outer - inner);
    return duck + (1.0f - duck) * t;
}

float SoundProcessingTables::coneGain(const SoundAdvanced& adv, float angleDegrees) {
    const float a = std::fabs(angleDegrees);
    const float inside = std::clamp(adv.insideAngle, 0.0f, 360.0f) * 0.5f;
    const float outside = std::max(inside, std::clamp(adv.outsideAngle, 0.0f, 360.0f) * 0.5f);
    if (inside >= 180.0f || a <= inside) return 1.0f;
    const float outsideVol = std::clamp(adv.outsideVolume, 0.0f, 1.0f);
    if (a >= outside || outside <= inside) return outsideVol;
    const float t = (a - inside) / (outside - inside);
    return 1.0f + (outsideVol - 1.0f) * t;
}

// ---------------------------------------------------------------------------------------------
namespace dsp {

float millibelsToGain(int32_t mB) {
    if (mB <= -10000) return 0.0f;
    return std::pow(10.0f, static_cast<float>(mB) / 2000.0f);
}

namespace {

void pitchByResampling(std::vector<float>& pcm, uint32_t ch, float factor) {
    if (factor <= 0.0f || std::fabs(factor - 1.0f) < 1e-4f || ch == 0) return;
    const size_t frames = pcm.size() / ch;
    if (frames < 2) return;
    const size_t outFrames = std::max<size_t>(1, static_cast<size_t>(frames / factor));
    std::vector<float> out(outFrames * ch);
    for (size_t i = 0; i < outFrames; ++i) {
        const double src = i * static_cast<double>(factor);
        const size_t i0 = std::min(frames - 1, static_cast<size_t>(src));
        const size_t i1 = std::min(frames - 1, i0 + 1);
        const float t = static_cast<float>(src - static_cast<double>(i0));
        for (uint32_t c = 0; c < ch; ++c)
            out[i * ch + c] = pcm[i0 * ch + c] * (1.0f - t) + pcm[i1 * ch + c] * t;
    }
    pcm.swap(out);
}

// RBJ biquad low-pass.
void lowPass(std::vector<float>& pcm, uint32_t ch, uint32_t rate, float cutoff, float q) {
    if (ch == 0 || rate == 0) return;
    cutoff = std::clamp(cutoff, 10.0f, rate * 0.49f);
    q = std::max(0.1f, q);
    const float w0 = 2.0f * kPi * cutoff / rate;
    const float alpha = std::sin(w0) / (2.0f * q);
    const float cosw = std::cos(w0);
    const float a0 = 1.0f + alpha;
    const float b0 = (1.0f - cosw) * 0.5f / a0, b1 = (1.0f - cosw) / a0, b2 = b0;
    const float a1 = -2.0f * cosw / a0, a2 = (1.0f - alpha) / a0;
    for (uint32_t c = 0; c < ch; ++c) {
        float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (size_t i = c; i < pcm.size(); i += ch) {
            const float x = pcm[i];
            const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            pcm[i] = y;
        }
    }
}

void chorus(std::vector<float>& pcm, uint32_t ch, uint32_t rate, float delayMs, float depth, float rateHz, float wet) {
    if (ch == 0 || rate == 0 || delayMs <= 0.0f) return;
    const size_t frames = pcm.size() / ch;
    const float base = delayMs * 0.001f * rate;
    const float swing = base * std::clamp(depth, 0.0f, 1.0f);
    wet = std::clamp(wet, 0.0f, 1.0f);
    const std::vector<float> dry = pcm;
    for (size_t i = 0; i < frames; ++i) {
        const float d = base + swing * std::sin(2.0f * kPi * rateHz * i / rate);
        const double src = static_cast<double>(i) - d;
        if (src < 0.0) continue;
        const size_t i0 = static_cast<size_t>(src);
        const size_t i1 = std::min(frames - 1, i0 + 1);
        const float t = static_cast<float>(src - static_cast<double>(i0));
        for (uint32_t c = 0; c < ch; ++c) {
            const float delayed = dry[i0 * ch + c] * (1.0f - t) + dry[i1 * ch + c] * t;
            pcm[i * ch + c] = dry[i * ch + c] * (1.0f - 0.5f * wet) + delayed * 0.5f * wet;
        }
    }
}

// Mono late reverb: four damped feedback combs in parallel, two all-passes in series.
struct Reverb {
    struct Comb { std::vector<float> buf; size_t pos = 0; float fb = 0, damp = 0, store = 0; };
    struct AllPass { std::vector<float> buf; size_t pos = 0; float g = 0.7f; };
    Comb combs[4];
    AllPass aps[2];

    Reverb(uint32_t rate, float decay, float size, float diffusion, float hfRatio, float hfGain) {
        static const float kCombMs[4] = {29.7f, 37.1f, 41.1f, 43.7f};
        static const float kApMs[2] = {5.0f, 1.7f};
        const float scale = std::clamp(size / 7.5f, 0.2f, 4.0f);
        decay = std::max(0.05f, decay);
        // Less high-frequency decay (a low ratio) and a lower RoomHF damp the tail more.
        const float damp = std::clamp((1.0f - std::clamp(hfRatio, 0.1f, 2.0f) * 0.5f) * 0.6f +
                                      (1.0f - hfGain) * 0.35f, 0.0f, 0.95f);
        for (int i = 0; i < 4; ++i) {
            const float delayS = kCombMs[i] * 0.001f * scale;
            combs[i].buf.assign(std::max<size_t>(1, static_cast<size_t>(delayS * rate)), 0.0f);
            combs[i].fb = std::pow(10.0f, -3.0f * delayS / decay);   // -60 dB after `decay` seconds
            combs[i].damp = damp;
        }
        for (int i = 0; i < 2; ++i) {
            aps[i].buf.assign(std::max<size_t>(1, static_cast<size_t>(kApMs[i] * 0.001f * rate)), 0.0f);
            aps[i].g = 0.5f + 0.2f * std::clamp(diffusion, 0.0f, 1.0f);
        }
    }
    float process(float x) {
        float sum = 0.0f;
        for (auto& c : combs) {
            const float y = c.buf[c.pos];
            c.store = y * (1.0f - c.damp) + c.store * c.damp;
            c.buf[c.pos] = x + c.store * c.fb;
            if (++c.pos >= c.buf.size()) c.pos = 0;
            sum += y;
        }
        float y = sum * 0.25f;
        for (auto& a : aps) {
            const float b = a.buf[a.pos];
            const float out = -a.g * y + b;
            a.buf[a.pos] = y + a.g * b;
            if (++a.pos >= a.buf.size()) a.pos = 0;
            y = out;
        }
        return y;
    }
};

void addReverb(std::vector<float>& pcm, uint32_t ch, uint32_t rate, float decay, float size, float diffusion,
               float hfRatio, float hfGain, float earlyGain, float earlyDelay, float lateGain, float lateDelay,
               float send, float maxTail) {
    if (ch == 0 || rate == 0 || send <= 0.0f || (earlyGain <= 0.0f && lateGain <= 0.0f)) return;
    const size_t frames = pcm.size() / ch;
    const size_t tail = static_cast<size_t>(std::clamp(decay, 0.0f, maxTail) * rate);
    const size_t early = static_cast<size_t>(std::max(0.0f, earlyDelay) * rate);
    const size_t late = early + static_cast<size_t>(std::max(0.0f, lateDelay) * rate);
    const size_t total = frames + tail;
    std::vector<float> mono(total, 0.0f);
    for (size_t i = 0; i < frames; ++i) {
        float s = 0.0f;
        for (uint32_t c = 0; c < ch; ++c) s += pcm[i * ch + c];
        mono[i] = s / ch;
    }
    Reverb rv(rate, decay, size, diffusion, hfRatio, hfGain);
    std::vector<float> wet(total, 0.0f);
    for (size_t i = 0; i < total; ++i) {
        const float in = i >= late ? mono[i - late] : 0.0f;
        float y = rv.process(in) * lateGain;
        if (i >= early) y += mono[i - early] * earlyGain;
        wet[i] = y * send;
    }
    pcm.resize(total * ch, 0.0f);
    for (size_t i = 0; i < total; ++i)
        for (uint32_t c = 0; c < ch; ++c) pcm[i * ch + c] += wet[i];
}

} // namespace

size_t applyFilterChain(std::vector<float>& pcm, uint32_t channels, uint32_t sampleRate,
                        const std::vector<SoundFilterElem>& chain) {
    size_t applied = 0;
    for (const auto& e : chain) {
        if (e.params[0] == 0.0f) continue;   // read as "enabled"
        switch (e.type) {
        case 1: pitchByResampling(pcm, channels, e.params[1]); ++applied; break;
        case 3: lowPass(pcm, channels, sampleRate, e.params[1], e.params[2]); ++applied; break;
        case 4: {
            const float size = std::max(0.5f, e.params[5]);
            addReverb(pcm, channels, sampleRate, std::clamp(size / 10.0f, 0.1f, 3.0f), size, 1.0f,
                      e.params[6], 1.0f, std::clamp(e.params[2], 0.0f, 1.0f) * 0.5f, e.params[7],
                      std::clamp(e.params[2], 0.0f, 1.0f), e.params[8], 1.0f, 1.0f);
            ++applied;
            break;
        }
        case 5: chorus(pcm, channels, sampleRate, e.params[1], e.params[2], e.params[3], e.params[4]); ++applied; break;
        default: break;
        }
    }
    return applied;
}

void applyEnvironmentReverb(std::vector<float>& pcm, uint32_t channels, uint32_t sampleRate,
                            const SoundProviderPref& env, float send, float maxTailSeconds) {
    if (!env.active() || send <= 0.0f) return;
    const float room = millibelsToGain(env.room);
    addReverb(pcm, channels, sampleRate, env.decayTime, env.environmentSize, env.diffusion, env.decayHFRatio,
              millibelsToGain(env.roomHF), room * millibelsToGain(env.reflections), env.reflectionsDelay,
              room * millibelsToGain(env.reverb), env.reverbDelay, std::clamp(send, 0.0f, 1.0f), maxTailSeconds);
}

} // namespace dsp
} // namespace audio
} // namespace wowee
