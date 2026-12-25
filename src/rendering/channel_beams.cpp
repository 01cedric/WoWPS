#include "rendering/channel_beams.hpp"
#include "rendering/vk_buffer.hpp"
#include "rendering/vk_context.hpp"
#include "rendering/vk_pipeline.hpp"
#include "rendering/vk_shader.hpp"
#include "rendering/vk_texture.hpp"
#include "rendering/vk_utils.hpp"
#include "pipeline/asset_manager.hpp"
#include "pipeline/dbc_layout.hpp"
#include "core/application.hpp"
#include "core/logger.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace wowee {
namespace rendering {

namespace {
constexpr uint32_t kSpellVisualField = 131;      // Spell.dbc SpellVisualID (3.3.5)
constexpr uint32_t kVisualChannelKit = 6;        // SpellVisual.dbc ChannelKit
constexpr uint32_t kKitCharProc0 = 17, kKitCharParamZero0 = 21;
constexpr uint32_t kChainSegLen = 1, kChainWidth = 2, kChainNoise = 3, kChainTexScale = 4, kChainSegDuration = 5, kChainTexture = 7;
constexpr uint32_t kChainWaveHeight = 19, kChainWaveFreq = 20, kChainWaveSpeed = 21, kChainMinWaveAngle = 22, kChainMaxWaveAngle = 23;
constexpr uint32_t kChainMinWaveSpin = 24, kChainMaxWaveSpin = 25;
constexpr uint32_t kChainArcHeight = 26, kChainMinArcAngle = 27, kChainMaxArcAngle = 28, kChainMinArcSpin = 29, kChainMaxArcSpin = 30;
constexpr uint32_t kChainMinFlickerOn = 32, kChainMaxFlickerOn = 33, kChainMinFlickerOff = 34, kChainMaxFlickerOff = 35;
constexpr uint32_t kChainPulseSpeed = 36, kChainPulseOn = 37, kChainPulseFade = 38;
constexpr uint32_t kChainColorByte = 156;        // Alpha, Red, Green, Blue, BlendMode: the bytes after the 39 four-byte columns
constexpr uint32_t kChainRecordSize = 177;
// The 21 bytes from kChainColorByte: Alpha, Red, Green, Blue, BlendMode (bytes), Combo (string offset), RenderLayer
// (uint32), TextureLength (float, 2.0 in 725 of 935 rows), WavePhase (float: 0 in 925 rows, else +-pi, 0.691, 1.257,
// 2.45 - radians, like every other angle of the record).
constexpr uint32_t kChainWavePhaseByte = 173;


uint32_t mix(uint32_t h) { h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16; return h; }
float unit(uint32_t h) { return float(mix(h) & 0xffffff) / float(0xffffff); }

std::unordered_map<uint32_t, uint32_t> indexRows(const pipeline::DBCFile& dbc) {
    std::unordered_map<uint32_t, uint32_t> out;
    for (uint32_t i = 0; i < dbc.getRecordCount(); ++i) out.emplace(dbc.getUInt32(i, 0), i);
    return out;
}
} // namespace

namespace {
// The chain's BlendMode is the client's EGxBlend, the M2 materials' enum (glue_scene_effects.cpp blendFor reads the
// same one): 2 Alpha, 3 Add, 4 AddAlpha, 5 Mod, 6 Mod2x. The 935 rows use 2 (165), 3 (723), 4 (31), 5 (4), 6 (12).
VkPipelineColorBlendAttachmentState chainBlend(uint8_t mode) {
    auto b = PipelineBuilder::blendAlpha();
    switch (mode) {
    case 3: b.srcColorBlendFactor = VK_BLEND_FACTOR_ONE; b.dstColorBlendFactor = VK_BLEND_FACTOR_ONE; break;
    case 4: b.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA; b.dstColorBlendFactor = VK_BLEND_FACTOR_ONE; break;
    case 5: b.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR; b.dstColorBlendFactor = VK_BLEND_FACTOR_ZERO; break;
    case 6: b.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR; b.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_COLOR; break;
    default: break;   // 2 Alpha
    }
    if (mode >= 3) { b.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO; b.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE; }
    return b;
}
} // namespace

struct ChannelBeams::Resources {
    std::array<std::unique_ptr<VkBuffer>, 2> buffers;
    std::vector<std::unique_ptr<VkTexture>> textures;
};

ChannelBeams::ChannelBeams() : res_(std::make_unique<Resources>()) {}
ChannelBeams::~ChannelBeams() { shutdown(); }

void ChannelBeams::buildPipeline(VkDevice device) {
    for (uint8_t mode = kFirstBlend; mode <= kLastBlend; ++mode) {
        VkShaderModule vert, frag;
        if (!vert.loadFromFile(device, "assets/shaders/m2_ribbon.vert.spv") ||
            !frag.loadFromFile(device, "assets/shaders/m2_ribbon.frag.spv")) return;
        VkVertexInputBindingDescription vb{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        std::vector<VkVertexInputAttributeDescription> attrs{
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, pos)}, {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, color)},
            {2, 0, VK_FORMAT_R32_SFLOAT, offsetof(Vertex, alpha)}, {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)}};
        pipelines_[mode] = PipelineBuilder()
            .setShaders(vert.stageInfo(VK_SHADER_STAGE_VERTEX_BIT), frag.stageInfo(VK_SHADER_STAGE_FRAGMENT_BIT))
            .setVertexInput({vb}, attrs)
            .setTopology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST)
            .setRasterization(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE)
            .setDepthTest(true, false, VK_COMPARE_OP_LESS) // tested, not written (the weather particles' state in this pass)
            .setColorBlendAttachment(chainBlend(mode))
            .setMultisample(vkCtx_->getMsaaSamples())
            .setLayout(pipelineLayout_)
            .setRenderPass(vkCtx_->getImGuiRenderPass())
            .setDynamicStates(viewportAndScissorDynamic())
            .build(device, vkCtx_->getPipelineCache());
    }
}

bool ChannelBeams::initialize(VkContext* ctx, VkDescriptorSetLayout perFrameLayout) {
    vkCtx_ = ctx;
    VkDevice device = vkCtx_->getDevice();
    VkDescriptorSetLayoutBinding textureBinding{};
    textureBinding.binding = 0;
    textureBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    textureBinding.descriptorCount = 1;
    textureBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dci.bindingCount = 1; dci.pBindings = &textureBinding;
    if (vkCreateDescriptorSetLayout(device, &dci, nullptr, &textureLayout_) != VK_SUCCESS) return false;
    VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kMaxChains};
    VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pci.maxSets = kMaxChains; pci.poolSizeCount = 1; pci.pPoolSizes = &poolSize;
    if (trackedVkCreateDescriptorPool(device, &pci, nullptr, &pool_) != VK_SUCCESS) return false;
    VkDescriptorSetLayout layouts[]{perFrameLayout, textureLayout_};
    VkPipelineLayoutCreateInfo lci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    lci.setLayoutCount = 2; lci.pSetLayouts = layouts;
    if (vkCreatePipelineLayout(device, &lci, nullptr, &pipelineLayout_) != VK_SUCCESS) return false;
    buildPipeline(device);
    for (uint8_t mode = kFirstBlend; mode <= kLastBlend; ++mode)
        if (pipelines_[mode] == VK_NULL_HANDLE) return false;
    for (auto& buffer : res_->buffers) {
        buffer = std::make_unique<VkBuffer>();
        if (!buffer->createMapped(vkCtx_->getAllocator(), kMaxVertices * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT)) return false;
    }
    core::Logger::getInstance().info("Channel beams initialized (SpellChainEffects ribbons)");
    return true;
}

void ChannelBeams::shutdown() {
    if (!vkCtx_) return;
    VkDevice device = vkCtx_->getDevice();
    vkDeviceWaitIdle(device);
    res_->textures.clear();
    for (auto& buffer : res_->buffers) buffer.reset();
    for (auto& p : pipelines_) { if (p) vkDestroyPipeline(device, p, nullptr); p = VK_NULL_HANDLE; }
    if (pipelineLayout_) vkDestroyPipelineLayout(device, pipelineLayout_, nullptr);
    if (pool_) vkDestroyDescriptorPool(device, pool_, nullptr);
    if (textureLayout_) vkDestroyDescriptorSetLayout(device, textureLayout_, nullptr);
    pipelineLayout_ = VK_NULL_HANDLE; pool_ = VK_NULL_HANDLE; textureLayout_ = VK_NULL_HANDLE;
    chains_.clear(); spellChain_.clear(); flicker_.clear();
    vkCtx_ = nullptr;
}

void ChannelBeams::recreatePipelines() {
    if (!vkCtx_) return;
    VkDevice device = vkCtx_->getDevice();
    for (auto& p : pipelines_) { if (p) vkDestroyPipeline(device, p, nullptr); p = VK_NULL_HANDLE; }
    buildPipeline(device);
}

bool ChannelBeams::loadTables() {
    if (tablesTried_) return chainDbc_ != nullptr;
    auto* assets = core::Application::getInstance().getAssetManager();
    if (!assets) return false; // assets not up yet: try again next frame
    tablesTried_ = true;
    spellDbc_ = assets->loadDBC("Spell.dbc");
    visualDbc_ = assets->loadDBC("SpellVisual.dbc");
    kitDbc_ = assets->loadDBC("SpellVisualKit.dbc");
    chainDbc_ = assets->loadDBC("SpellChainEffects.dbc");
    if (!spellDbc_ || !visualDbc_ || !kitDbc_ || !chainDbc_ || !spellDbc_->isLoaded() || !visualDbc_->isLoaded() ||
        !kitDbc_->isLoaded() || !chainDbc_->isLoaded() || spellDbc_->getFieldCount() <= kSpellVisualField ||
        visualDbc_->getFieldCount() <= kVisualChannelKit || kitDbc_->getFieldCount() <= kKitCharParamZero0 ||
        chainDbc_->getFieldCount() <= kChainPulseFade || chainDbc_->getRecordSize() != kChainRecordSize) {
        LOG_WARNING("Channel beams: chain tables unavailable - no beams");
        chainDbc_.reset();
        return false;
    }
    if (const auto* layout = pipeline::getActiveDBCLayout())
        if (const auto* spellLayout = layout->getLayout("Spell"); spellLayout && (*spellLayout)["SpellVisualID"] != kSpellVisualField) {
            LOG_WARNING("Channel beams: Spell.dbc layout is not 3.3.5's - no beams");
            chainDbc_.reset();
            return false;
        }
    spellRow_ = indexRows(*spellDbc_); visualRow_ = indexRows(*visualDbc_); kitRow_ = indexRows(*kitDbc_); chainRow_ = indexRows(*chainDbc_);
    return true;
}

const ChannelBeams::Chain* ChannelBeams::loadChain(uint32_t chainId) {
    if (auto it = chains_.find(chainId); it != chains_.end()) return it->second.valid ? &it->second : nullptr;
    Chain& chain = chains_[chainId];
    const auto row = chainRow_.find(chainId);
    auto* assets = core::Application::getInstance().getAssetManager();
    if (row == chainRow_.end() || !assets || res_->textures.size() >= kMaxChains) return nullptr;
    const uint32_t r = row->second;
    const std::string path = chainDbc_->getString(r, kChainTexture);
    if (path.empty()) return nullptr;
    auto image = assets->loadTexture(path, true);
    if (!image.isValid() || image.width > 1024 || image.height > 1024) { LOG_WARNING("Channel beams: no texture ", path); return nullptr; }
    auto texture = std::make_unique<VkTexture>();
    if (!texture->uploadBLP(*vkCtx_, image)) {
        image = assets->loadTexture(path, false);
        if (!image.isValid() || !texture->uploadBLP(*vkCtx_, image)) return nullptr;
    }
    if (!texture->createSampler(vkCtx_->getDevice(), VK_FILTER_LINEAR, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT) ||
        !texture->isValid()) return nullptr;
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = pool_; ai.descriptorSetCount = 1; ai.pSetLayouts = &textureLayout_;
    if (trackedVkAllocateDescriptorSets(vkCtx_->getDevice(), &ai, &chain.set) != VK_SUCCESS) return nullptr;
    auto info = texture->descriptorInfo();
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = chain.set; write.dstBinding = 0; write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; write.pImageInfo = &info;
    vkUpdateDescriptorSets(vkCtx_->getDevice(), 1, &write, 0, nullptr);
    res_->textures.push_back(std::move(texture));
    const auto finite = [](float v, float lo, float hi, float fallback) { return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback; };
    chain.segLen = finite(chainDbc_->getFloat(r, kChainSegLen), 0.05f, 50.0f, 1.0f);
    chain.width = finite(chainDbc_->getFloat(r, kChainWidth), 0.02f, 10.0f, 0.5f);
    chain.noise = finite(chainDbc_->getFloat(r, kChainNoise), 0.0f, 2.0f, 0.0f);
    chain.texScale = finite(chainDbc_->getFloat(r, kChainTexScale), -50.0f, 50.0f, 1.0f);
    chain.segMs = std::clamp<uint32_t>(chainDbc_->getUInt32(r, kChainSegDuration), 50u, 60000u);
    const auto field = [&](uint32_t column, float lo, float hi) { return finite(chainDbc_->getFloat(r, column), lo, hi, 0.0f); };
    chain.waveHeight = field(kChainWaveHeight, 0.0f, 20.0f); chain.waveFreq = field(kChainWaveFreq, -20.0f, 20.0f);
    chain.waveSpeed = field(kChainWaveSpeed, -200.0f, 200.0f);
    chain.waveAngle = 0.5f * (field(kChainMinWaveAngle, -7.0f, 7.0f) + field(kChainMaxWaveAngle, -7.0f, 7.0f));
    chain.waveSpin = 0.5f * (field(kChainMinWaveSpin, -20.0f, 20.0f) + field(kChainMaxWaveSpin, -20.0f, 20.0f));
    chain.arcHeight = field(kChainArcHeight, 0.0f, 10.0f);
    chain.arcSpin = 0.5f * (field(kChainMinArcSpin, -20.0f, 20.0f) + field(kChainMaxArcSpin, -20.0f, 20.0f));
    chain.arcAngle = 0.5f * (field(kChainMinArcAngle, -7.0f, 7.0f) + field(kChainMaxArcAngle, -7.0f, 7.0f));
    chain.flickerOn[0] = field(kChainMinFlickerOn, 0.0f, 60.0f); chain.flickerOn[1] = std::max(chain.flickerOn[0], field(kChainMaxFlickerOn, 0.0f, 60.0f));
    chain.flickerOff[0] = field(kChainMinFlickerOff, 0.0f, 60.0f); chain.flickerOff[1] = std::max(chain.flickerOff[0], field(kChainMaxFlickerOff, 0.0f, 60.0f));
    chain.pulseSpeed = field(kChainPulseSpeed, -500.0f, 500.0f); chain.pulseOn = field(kChainPulseOn, 0.0f, 100.0f);
    chain.pulseFade = field(kChainPulseFade, 0.0f, 100.0f);
    if (const uint8_t* record = chainDbc_->getRecord(r)) {
        const uint8_t* c = record + kChainColorByte;
        chain.alpha = float(c[0]) / 255.0f;
        chain.color = glm::vec3(float(c[1]), float(c[2]), float(c[3])) / 255.0f;
        chain.blend = c[4] >= kFirstBlend && c[4] <= kLastBlend ? c[4] : 3;
        float phase = 0.0f;
        std::memcpy(&phase, record + kChainWavePhaseByte, sizeof(phase));
        chain.wavePhase = std::isfinite(phase) ? std::clamp(phase, -7.0f, 7.0f) : 0.0f;
    }
    chain.valid = true;
    LOG_INFO("Channel beams: chain ", chainId, " texture ", path);
    return &chain;
}

const ChannelBeams::Chain* ChannelBeams::chainForSpell(uint32_t spellId, uint32_t* chainId) {
    if (!loadTables()) return nullptr;
    auto [it, fresh] = spellChain_.try_emplace(spellId, 0u);
    if (fresh) {
        const auto spell = spellRow_.find(spellId);
        const uint32_t visual = spell != spellRow_.end() ? spellDbc_->getUInt32(spell->second, kSpellVisualField) : 0;
        const auto visualRow = visualRow_.find(visual);
        const uint32_t kit = visual && visualRow != visualRow_.end() ? visualDbc_->getUInt32(visualRow->second, kVisualChannelKit) : 0;
        const auto kitRow = kitRow_.find(kit);
        if (kit && kitRow != kitRow_.end() && kitDbc_->getUInt32(kitRow->second, kKitCharProc0) == 0) {
            const float param = kitDbc_->getFloat(kitRow->second, kKitCharParamZero0);
            if (std::isfinite(param) && param >= 1.0f && param < 100000.0f) it->second = uint32_t(std::lround(param));
        }
    }
    if (chainId) *chainId = it->second;
    return it->second ? loadChain(it->second) : nullptr;
}

bool ChannelBeams::chainVisible(uint32_t chainId, const Chain& chain) {
    if (chain.flickerOn[1] <= 0.0f || chain.flickerOff[1] <= 0.0f) return true;
    Flicker& f = flicker_[chainId];
    // a random duration within [min, max] per phase, the next phase when it runs out (bounded catch-up)
    for (int guard = 0; guard < 64 && time_ >= f.until; ++guard) {
        const bool nextOn = f.until == 0.0 ? true : !f.on;
        const float* range = nextOn ? chain.flickerOn : chain.flickerOff;
        const float length = range[0] + (range[1] - range[0]) * unit(chainId * 2654435761u ^ ++f.cycle);
        f.until = std::max(double(time_), f.until) + std::max(0.02, double(length));
        f.on = nextOn;
    }
    return f.on;
}

void ChannelBeams::render(VkCommandBuffer cmd, VkDescriptorSet perFrameSet) {
    if (pipelines_[kFirstBlend] == VK_NULL_HANDLE || beams_.empty() || !vkCtx_) return;
    auto& buffer = res_->buffers[vkCtx_->getCurrentFrame() % res_->buffers.size()];
    if (!buffer || !buffer->getMappedData()) return;
    auto* out = static_cast<Vertex*>(buffer->getMappedData());
    struct Draw { VkDescriptorSet set; uint32_t first, count; uint8_t blend; };
    std::vector<Draw> draws;
    uint32_t used = 0;
    for (const auto& beam : beams_) {
        uint32_t chainId = 0;
        const Chain* chain = chainForSpell(beam.spellId, &chainId);
        if (!chain || !chainVisible(chainId, *chain)) continue;
        const glm::vec3 span = beam.to - beam.from;
        const float length = glm::length(span);
        if (length < 0.05f) continue;
        const uint32_t segments = std::clamp<uint32_t>(uint32_t(std::ceil(length / chain->segLen)), 1u, 48u);
        if (used + segments * 6 > kMaxVertices) break;
        const glm::vec3 dir = span / length;
        // The noise renews every SegDuration: a per-segment sideways offset, zero at both ends.
        const uint32_t epoch = uint32_t(time_ * 1000.0f / float(chain->segMs));
        const auto jitter = [&](uint32_t i) {
            if (i == 0 || i == segments || chain->noise <= 0.0f) return 0.0f;
            uint32_t h = (i * 2654435761u) ^ (epoch * 40503u) ^ beam.spellId;
            h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
            return (float(h & 0xffff) / 65535.0f * 2.0f - 1.0f) * chain->noise * chain->segLen;
        };
        // a unit vector across the beam turned by `angle` around it, from the camera-facing side (wave) or from up (arc)
        const auto turned = [&](const glm::vec3& from, float angle) {
            glm::vec3 base = from - dir * glm::dot(from, dir);
            const float l = glm::length(base);
            base = l > 0.0001f ? base / l : glm::vec3(1.0f, 0.0f, 0.0f);
            return base * std::cos(angle) + glm::cross(dir, base) * std::sin(angle);
        };
        const glm::vec3 midSide = glm::cross(dir, camera_ - (beam.from + span * 0.5f));
        const glm::vec3 waveDir = turned(midSide, chain->waveAngle + chain->waveSpin * time_),
                        arcDir = turned(glm::vec3(0.0f, 0.0f, 1.0f), chain->arcAngle + chain->arcSpin * time_);
        const auto point = [&](uint32_t i, glm::vec3& side) {
            const float t = float(i) / float(segments);
            glm::vec3 p = beam.from + span * t;
            const float envelope = std::sin(t * 3.14159265f); // zero at both ends
            if (chain->waveHeight > 0.0f)
                p += waveDir * (chain->waveHeight * envelope *
                                std::sin(chain->waveFreq * (t * length - chain->waveSpeed * time_) + chain->wavePhase));
            if (chain->arcHeight > 0.0f) p += arcDir * (chain->arcHeight * length * t * (1.0f - t));
            glm::vec3 toCamera = camera_ - p;
            side = glm::cross(dir, toCamera);
            const float sideLength = glm::length(side);
            side = sideLength > 0.0001f ? side / sideLength : glm::vec3(0.0f, 0.0f, 1.0f);
            return p + side * jitter(i);
        };
        // the pulse: a band travelling along the beam (yards from the caster), the colour doubled inside it
        const float pulseSpan = chain->pulseOn + 2.0f * chain->pulseFade;
        const bool pulsing = chain->pulseSpeed != 0.0f && pulseSpan > 0.0f;
        const float cycle = length + pulseSpan;
        float centre = std::fmod(std::abs(chain->pulseSpeed) * time_, cycle);
        if (chain->pulseSpeed < 0.0f) centre = cycle - centre;
        centre -= pulseSpan * 0.5f;
        const auto colorAt = [&](uint32_t i) {
            float boost = 0.0f;
            if (pulsing) {
                const float d = std::abs(float(i) / float(segments) * length - centre);
                boost = d <= chain->pulseOn * 0.5f ? 1.0f : chain->pulseFade > 0.0f ? std::clamp(1.0f - (d - chain->pulseOn * 0.5f) / chain->pulseFade, 0.0f, 1.0f) : 0.0f;
            }
            return chain->color * (1.0f + boost);
        };
        const float halfWidth = chain->width * 0.5f;
        const float scroll = time_ * 1000.0f / float(chain->segMs);
        const uint32_t first = used;
        glm::vec3 sideA, sideB;
        glm::vec3 a = point(0, sideA);
        for (uint32_t i = 0; i < segments; ++i) {
            const glm::vec3 b = point(i + 1, sideB);
            const float u0 = (float(i) - scroll) * chain->texScale, u1 = (float(i + 1) - scroll) * chain->texScale;
            const glm::vec3 ca = colorAt(i), cb = colorAt(i + 1);
            const Vertex a0{a - sideA * halfWidth, ca, chain->alpha, {u0, 0.0f}}, a1{a + sideA * halfWidth, ca, chain->alpha, {u0, 1.0f}};
            const Vertex b0{b - sideB * halfWidth, cb, chain->alpha, {u1, 0.0f}}, b1{b + sideB * halfWidth, cb, chain->alpha, {u1, 1.0f}};
            out[used++] = a0; out[used++] = b0; out[used++] = a1;
            out[used++] = a1; out[used++] = b0; out[used++] = b1;
            a = b; sideA = sideB;
        }
        draws.push_back({chain->set, first, used - first, chain->blend});
    }
    if (draws.empty()) return;
    const ::VkBuffer vertexBuffer = buffer->getBuffer();
    VkDeviceSize offset = 0;
    int bound = -1;
    for (const auto& draw : draws) {
        if (int(draw.blend) != bound) { // the pipeline of the chain's BlendMode; the sets and buffer bound again with it
            bound = int(draw.blend);
            countedCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines_[draw.blend]);
            countedCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 0, 1, &perFrameSet, 0, nullptr);
            vkCmdBindVertexBuffers(cmd, 0, 1, &vertexBuffer, &offset);
        }
        countedCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 1, 1, &draw.set, 0, nullptr);
        countedCmdDraw(cmd, draw.count, 1, draw.first, 0);
    }
}

} // namespace rendering
} // namespace wowee
