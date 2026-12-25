// Channel beams: which SpellChainEffects row a channelled spell draws, and the
// flicker of a chain with on/off phases (src/rendering/channel_beams.cpp).
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <unordered_map>
#include <glm/glm.hpp>
#include "pipeline/dbc_loader.hpp"
#include "core/logger.hpp"

namespace wowee { namespace rendering {
struct ChannelBeams {
    struct Chain { bool valid = false; float flickerOn[2]{0.0f, 0.0f}, flickerOff[2]{0.0f, 0.0f}; };
    struct Flicker { double until = 0.0; bool on = true; uint32_t cycle = 0; };
    const Chain* chainForSpell(uint32_t spellId, uint32_t* chainId = nullptr);
    bool chainVisible(uint32_t chainId, const Chain& chain);
    bool loadTables() { return true; }
    const Chain* loadChain(uint32_t id) { static Chain c; c.valid = true; loaded = id; return &c; }
    std::shared_ptr<pipeline::DBCFile> spellDbc_, visualDbc_, kitDbc_, chainDbc_;
    std::unordered_map<uint32_t, uint32_t> spellRow_, visualRow_, kitRow_, chainRow_, spellChain_;
    std::unordered_map<uint32_t, Flicker> flicker_;
    float time_ = 0.0f;
    uint32_t loaded = 0;
};
#include "channel_beams_source.inc"
}}  // namespace wowee::rendering

using namespace wowee;
static std::shared_ptr<pipeline::DBCFile> load(const std::string& dir, const char* name) {
    std::ifstream in(dir + "/" + name, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
    auto dbc = std::make_shared<pipeline::DBCFile>();
    assert(dbc->load(bytes) && "DBC did not load");
    return dbc;
}

int main(int argc, char** argv) {
    assert(argc > 1);
    rendering::ChannelBeams beams;
    beams.spellDbc_ = load(argv[1], "Spell.dbc");
    beams.visualDbc_ = load(argv[1], "SpellVisual.dbc");
    beams.kitDbc_ = load(argv[1], "SpellVisualKit.dbc");
    beams.chainDbc_ = load(argv[1], "SpellChainEffects.dbc");
    beams.spellRow_ = rendering::indexRows(*beams.spellDbc_);
    beams.visualRow_ = rendering::indexRows(*beams.visualDbc_);
    beams.kitRow_ = rendering::indexRows(*beams.kitDbc_);
    beams.chainRow_ = rendering::indexRows(*beams.chainDbc_);

    // Every channelled spell whose kit names a chain resolves to a real chain row;
    // a spell without a channel kit (Fireball 133) draws none.
    uint32_t withChain = 0, missingRow = 0, chainId = 0;
    for (uint32_t i = 0; i < beams.spellDbc_->getRecordCount(); ++i) {
        const uint32_t spell = beams.spellDbc_->getUInt32(i, 0);
        chainId = 0;
        beams.chainForSpell(spell, &chainId);
        if (!chainId) continue;
        ++withChain;
        if (!beams.chainRow_.count(chainId)) ++missingRow;
    }
    assert(withChain > 50 && missingRow < withChain / 10);
    chainId = 1;
    assert(beams.chainForSpell(133, &chainId) == nullptr && chainId == 0);
    // Drain Life (689) draws a beam.
    chainId = 0;
    assert(beams.chainForSpell(689, &chainId) != nullptr && chainId != 0 && beams.loaded == chainId);

    // Flicker: a chain without phases is always on; one with phases alternates
    // within its [min, max] lengths, deterministically per chain.
    rendering::ChannelBeams::Chain steady;
    assert(beams.chainVisible(7, steady));
    rendering::ChannelBeams::Chain flick;
    flick.flickerOn[0] = 0.10f; flick.flickerOn[1] = 0.20f; flick.flickerOff[0] = 0.05f; flick.flickerOff[1] = 0.10f;
    int changes = 0; bool last = true; double onTime = 0, offTime = 0;
    for (int ms = 0; ms < 10000; ++ms) {
        beams.time_ = ms / 1000.0f;
        const bool on = beams.chainVisible(42, flick);
        if (on != last) ++changes;
        (on ? onTime : offTime) += 0.001;
        last = on;
    }
    // About 10 s / (0.15 + 0.075) s per cycle ~ 44 cycles, two changes each.
    assert(changes > 60 && changes < 120);
    assert(onTime > offTime * 1.4 && onTime < offTime * 2.8);
    // P19 the units the renderer reads off the data (channel_beams.hpp): WaveFreq quantised in 2pi/100 (radians per
    // yard), every BlendMode an EGxBlend 2..6, and the record's last float (WavePhase) zero but for a few radian values.
    const auto& chains = *beams.chainDbc_;
    uint32_t freqNonzero = 0, freqRadian = 0, blendOutside = 0, phaseNonzero = 0, phaseOutside = 0;
    for (uint32_t r = 0; r < chains.getRecordCount(); ++r) {
        const float freq = chains.getFloat(r, 20);
        if (freq != 0.0f) {
            ++freqNonzero;
            const float k = freq / (6.2831853f / 100.0f);
            if (std::abs(k - std::round(k)) < 0.02f) ++freqRadian;
        }
        const uint8_t* record = chains.getRecord(r);
        if (record[160] < 2 || record[160] > 6) ++blendOutside;
        float phase = 0.0f;
        std::memcpy(&phase, record + rendering::kChainWavePhaseByte, sizeof(phase));
        if (phase != 0.0f) { ++phaseNonzero; if (std::abs(phase) > 3.1416f) ++phaseOutside; }
    }
    assert(chains.getRecordSize() == rendering::kChainRecordSize);
    assert(freqNonzero > 400 && freqRadian * 100 >= freqNonzero * 60);   // 363 of 548
    assert(blendOutside == 0);
    assert(phaseNonzero > 0 && phaseNonzero < 20 && phaseOutside == 0);
    std::printf("units: WaveFreq %u/%u in 2pi/100 steps, BlendMode all 2..6, WavePhase nonzero in %u rows\n",
                freqRadian, freqNonzero, phaseNonzero);
    std::printf("PASS channel beams: %u spells resolve a chain (%u without a chain row), Drain Life -> chain %u, Fireball none; flicker %d phase changes in 10 s, on %.2f s / off %.2f s\n",
                withChain, missingRow, chainId, changes, onTime, offTime);
    return 0;
}
