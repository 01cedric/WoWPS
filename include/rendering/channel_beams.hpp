#pragma once

#include <vulkan/vulkan.h>
#include <glm/glm.hpp>
#include <array>
#include <memory>
#include <unordered_map>
#include <vector>

namespace wowee {
namespace pipeline { class AssetManager; class DBCFile; }
namespace rendering {

class VkContext;

/**
 * P19 channel beams: what the 3.3.5 client draws between a channelling unit and its UNIT_FIELD_CHANNEL_OBJECT while
 * UNIT_CHANNEL_SPELL is set - the channel spell's chain effect, a textured ribbon from the caster to the channel target
 * that follows both as they move. The game layer hands the current pairs (render coordinates, chest height) every frame
 * (Application::syncChannelBeams).
 *
 * The chain: Spell.dbc SpellVisualID -> SpellVisual.dbc ChannelKit (column 6) -> SpellVisualKit.dbc, whose CharProc[0]
 * (column 17) 0 names the chain in CharParamZero[0] (column 21, a float) -> SpellChainEffects.dbc: AvgSegLen (1), Width
 * (2), NoiseScale (3), TexCoordScale (4), SegDuration (5, ms), Texture (7). (Read off the 3.3.5 client data: Drain Life's
 * kit names the HealBeam chain, Drain Mana's the ShockLightning one, the Ribbon Pole channel's RopeBeam.) A spell without
 * a chain draws no beam, as in the reference.
 *
 * The ribbon is drawn with the M2 ribbon emitters' precompiled shaders (m2_ribbon: position, colour, alpha, uv, one
 * texture), camera-facing, depth-tested without depth writes (the weather particles' state in the same pass).
 *
 * P19 the chain's look, read off the record (48 columns, 177 bytes: 39 four-byte columns, then the bytes Alpha, Red,
 * Green, Blue, BlendMode, then four more; the rainbow chains 41-46 read red, yellow, green, blue, purple in that order):
 * WaveHeight / Freq / Speed (19-21) and the wave angles (22-23), ArcHeight (26) and the arc angles (27-28), the flicker
 * on / off durations (32-35, seconds), PulseSpeed / OnLength / FadeLength (36-38), the colour and BlendMode. The
 * client's formulas for these are not published; the renderer's reading of them,
 * with what the 935 rows of the 3.3.5 SpellChainEffects.dbc pin down:
 *  - colour and alpha multiply the texture; BlendMode is the client's EGxBlend (the M2 materials' enum): 2 Alpha,
 *    3 Add, 4 AddAlpha, 5 Mod, 6 Mod2x, each with its own pipeline;
 *  - every angle and spin is radians: the nonzero wave / arc angles and spins are multiples of pi/50 or of one degree
 *    (min and max columns together: WaveAngle 109/159, ArcAngle 455/520, WaveSpin 101/135, ArcSpin 321/366); the
 *    angles' midpoint turns the plane, and the spins' midpoint turns it further, radians per second;
 *  - WaveFreq is radians per yard, not cycles: 363 of its 548 nonzero values are whole multiples of 2pi/100
 *    (0.0628, 0.1257, 0.3142, 0.6283), which a cycles-per-yard field would not be - so the phase is WaveFreq x yards,
 *    with no 2pi; WaveSpeed is not radian-quantised (486 of 525 are multiples of 0.4) and is read as the yards per
 *    second the wave travels along the beam: sin(WaveFreq (x - WaveSpeed t) + WavePhase), WavePhase the record's
 *    last float (radians), zero at both ends, WaveHeight yards;
 *  - the arc bends the beam by ArcHeight x length / 4 at its middle (a parabola), upwards turned by the arc angles'
 *    midpoint around the beam;
 *  - the flicker shows the beam for a random on duration, then hides it for a random off duration (all beams of one
 *    chain flicker together);
 *  - the pulse is a bright band PulseOnLength yards long with PulseFadeLength yards of fade at each side, travelling
 *    along the beam at PulseSpeed yards per second (negative: towards the caster), doubling the colour inside it.
 * Not read: the joints (9-18), SegDelay, DelayBetweenEffects, Combo, RenderLayer and TextureLength (2.0 in 725 rows;
 * nothing in the data says how it combines with TexCoordScale). GERATEN (still estimated, with no data to decide them; each sure only to the visual shape): the
 * envelope (sin over the beam), the parabola, the angle / spin midpoints (the client may pick within [min, max]), the
 * flicker draws, the pulse's band shape and its doubled colour.
 */
class ChannelBeams {
public:
    struct Beam { glm::vec3 from, to; uint32_t spellId = 0; };

    ChannelBeams();
    ~ChannelBeams();

    [[nodiscard]] bool initialize(VkContext* ctx, VkDescriptorSetLayout perFrameLayout);
    void shutdown();
    void recreatePipelines();

    void setBeams(std::vector<Beam> beams) { beams_ = std::move(beams); }
    void update(float deltaTime, const glm::vec3& cameraPosition) { time_ += deltaTime; camera_ = cameraPosition; }
    void render(VkCommandBuffer cmd, VkDescriptorSet perFrameSet);
    [[nodiscard]] size_t beamCount() const { return beams_.size(); }

private:
    struct Chain { bool valid = false; VkDescriptorSet set = VK_NULL_HANDLE; float segLen = 1.0f, width = 0.5f, noise = 0.0f,
                   texScale = 1.0f; uint32_t segMs = 1000;
                   glm::vec3 color{1.0f}; float alpha = 1.0f; uint8_t blend = 3;
                   float waveHeight = 0.0f, waveFreq = 0.0f, waveSpeed = 0.0f, waveAngle = 0.0f, waveSpin = 0.0f,
                         wavePhase = 0.0f;
                   float arcHeight = 0.0f, arcAngle = 0.0f, arcSpin = 0.0f;
                   float flickerOn[2]{0.0f, 0.0f}, flickerOff[2]{0.0f, 0.0f};
                   float pulseSpeed = 0.0f, pulseOn = 0.0f, pulseFade = 0.0f; };
    struct Flicker { double until = 0.0; bool on = true; uint32_t cycle = 0; };
    struct Vertex { glm::vec3 pos; glm::vec3 color; float alpha; glm::vec2 uv; };

    void buildPipeline(VkDevice device);
    const Chain* chainForSpell(uint32_t spellId, uint32_t* chainId = nullptr);
    const Chain* loadChain(uint32_t chainId);
    bool loadTables();

    std::vector<Beam> beams_;
    float time_ = 0.0f;
    glm::vec3 camera_{0.0f};

    VkContext* vkCtx_ = nullptr;
    VkDescriptorSetLayout textureLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    static constexpr uint8_t kFirstBlend = 2, kLastBlend = 6;
    std::array<VkPipeline, kLastBlend + 1> pipelines_{};   // by the chain's BlendMode (2..6)
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    struct Resources; // the vertex buffers per frame in flight and the chain textures (channel_beams.cpp)
    std::unique_ptr<Resources> res_;

    bool tablesTried_ = false;
    std::shared_ptr<pipeline::DBCFile> spellDbc_, visualDbc_, kitDbc_, chainDbc_;
    std::unordered_map<uint32_t, uint32_t> spellRow_, visualRow_, kitRow_, chainRow_; // id -> record index
    std::unordered_map<uint32_t, uint32_t> spellChain_;                              // spell -> chain (0: none)
    std::unordered_map<uint32_t, Chain> chains_;
    std::unordered_map<uint32_t, Flicker> flicker_;                                   // chain -> its flicker phase
    bool chainVisible(uint32_t chainId, const Chain& chain);

    static constexpr uint32_t kMaxVertices = 64 * 6 * 48;
    static constexpr uint32_t kMaxChains = 64;
};

} // namespace rendering
} // namespace wowee
