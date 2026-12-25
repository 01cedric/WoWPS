#include "rendering/grass_renderer.hpp"

#include <array>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <vector>

#include "core/logger.hpp"
#include "rendering/camera.hpp"
#include "rendering/frustum.hpp"
#include "rendering/vk_pipeline.hpp"
#include "rendering/vk_shader.hpp"
#include "pipeline/grass_profile.hpp"
#include "rendering/vk_utils.hpp"

namespace wowee {
namespace rendering {

namespace {

// Cull bound and fade band live on the class - the generation window is
// sized against them, and 120 here against a 55 yard window was exactly the
// bug: a hard field edge closer than the eye could see, popping forward on
// every rebuild.

/// Five segments, six rows of two vertices, so a blade can curve instead of
/// hinging. The top row's width tapers to nothing, which makes its quad a
/// triangle and gives the blade a point rather than a cut-off end.
constexpr uint32_t kBladeSegments = 5;
constexpr uint32_t kBladeVertices = (kBladeSegments + 1) * 2;
constexpr uint32_t kBladeIndexCount = kBladeSegments * 6;

// The highest index the list below generates is the last vertex of the top
// row. If the two ever disagree the draw reads past the rows the vertex shader
// builds, which the shader cannot detect - it just returns garbage positions.
static_assert(kBladeSegments * 2 + 1 == kBladeVertices - 1,
              "the index list must reference exactly the rows that exist");

std::array<uint16_t, kBladeIndexCount> bladeIndices() {
    std::array<uint16_t, kBladeIndexCount> indices{};
    for (uint32_t seg = 0; seg < kBladeSegments; ++seg) {
        const auto a = static_cast<uint16_t>(seg * 2);
        const auto b = static_cast<uint16_t>(seg * 2 + 1);
        const auto c = static_cast<uint16_t>(seg * 2 + 2);
        const auto d = static_cast<uint16_t>(seg * 2 + 3);
        const uint32_t o = seg * 6;
        indices[o + 0] = a; indices[o + 1] = b; indices[o + 2] = d;
        indices[o + 3] = a; indices[o + 4] = d; indices[o + 5] = c;
    }
    return indices;
}

bool createGpuBuffer(VmaAllocator allocator, VkDeviceSize size, VkBufferUsageFlags usage,
                     VkBuffer& outBuffer, VmaAllocation& outAlloc) {
    VkBufferCreateInfo bci{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = size;
    bci.usage = usage;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_GPU_ONLY;
    return trackedVmaCreateBuffer(allocator, &bci, &aci, &outBuffer, &outAlloc, nullptr) == VK_SUCCESS;
}

// Keep the fixed destination allocation; only the temporary copy source changes.
bool uploadGrassBuffer(VkContext& ctx, VkBuffer destination, const void* data,
                       VkDeviceSize bytes) {
    // A barrier on the diagnostic second queue cannot order reads submitted
    // earlier on graphics. Establish that completion before overwriting a
    // shared allocation. Normal graphics-queue uploads need no CPU idle.
    static const bool asyncUploadQueue = [] {
        const char* v = std::getenv("WOWEE_VK_ASYNC_UPLOAD_QUEUE");
        return v && *v && *v != '0';
    }();
    if (ctx.isInUploadBatch() && ctx.hasDedicatedTransferQueue() && asyncUploadQueue &&
        !ctx.waitIdleForResourceChange("grass shared-buffer overwrite")) return false;
    const VmaAllocator allocator = ctx.getAllocator();
    AllocatedBuffer staging = createBuffer(allocator, bytes,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY);
    if (!staging.buffer || !staging.allocation) {
        destroyBuffer(allocator, staging);
        return false;
    }
    try {
        void* mapped = nullptr;
        const VkResult mapping = vmaMapMemory(allocator, staging.allocation, &mapped);
        if (mapping != VK_SUCCESS || !mapped) {
            if (mapping == VK_SUCCESS) vmaUnmapMemory(allocator, staging.allocation);
            destroyBuffer(allocator, staging);
            return false;
        }
        std::memcpy(mapped, data, bytes);
        const VkResult flushed = vmaFlushAllocation(allocator, staging.allocation, 0, bytes);
        vmaUnmapMemory(allocator, staging.allocation);
        if (flushed != VK_SUCCESS) {
            destroyBuffer(allocator, staging);
            return false;
        }
        const VkBuffer source = staging.buffer;
        if (!ctx.isInUploadBatch()) {
            // Register before recording, so allocation failure cannot destroy
            // a source referenced by a submitted command. Retain on failed wait.
            ctx.deferAfterAllFrameFences([allocator, pending = staging]() mutable {
                destroyBuffer(allocator, pending);
            });
            staging = {};
        }
        const bool uploaded = ctx.immediateSubmit([&](VkCommandBuffer cmd) {
            if (ctx.isInUploadBatch()) {
                // The command buffer exists now. Fallible ownership admission
                // precedes the copy, and makes a grass-only batch nonempty.
                ctx.deferStagingCleanup(staging);
                staging = {};
            }
            VkBufferCopy region{};
            region.size = bytes;
            VkBufferMemoryBarrier2 barrier{.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
            barrier.srcAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.buffer = destination;
            barrier.size = bytes;
            VkDependencyInfo dependency{.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dependency.bufferMemoryBarrierCount = 1;
            dependency.pBufferMemoryBarriers = &barrier;
            cmdPipelineBarrier2(cmd, dependency);
            vkCmdCopyBuffer(cmd, source, destination, 1, &region);
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT;
            cmdPipelineBarrier2(cmd, dependency);
        });
        destroyBuffer(allocator, staging);
        return uploaded;
    } catch (...) {
        destroyBuffer(allocator, staging);
        throw;
    }
}

bool readGrassCounter(VkContext& ctx, VkBuffer source, VkDrawIndexedIndirectCommand& out) {
    // immediateSubmit only records inside a batch; there is nothing to read yet.
    if (ctx.isInUploadBatch()) return false;
    const auto allocator = ctx.getAllocator();
    auto readback = createBuffer(allocator, sizeof(out), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                 VMA_MEMORY_USAGE_GPU_TO_CPU);
    if (!readback.buffer || !readback.allocation) {
        destroyBuffer(allocator, readback);
        return false;
    }
    const auto buffer = readback.buffer;
    const auto allocation = readback.allocation;
    try {
        ctx.deferAfterAllFrameFences([allocator, pending = readback]() mutable {
            destroyBuffer(allocator, pending);
        });
        readback = {};
        if (!ctx.immediateSubmit([&](VkCommandBuffer cmd) {
            VkMemoryBarrier2 barrier{.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
            barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
            VkDependencyInfo dependency{.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dependency.memoryBarrierCount = 1;
            dependency.pMemoryBarriers = &barrier;
            cmdPipelineBarrier2(cmd, dependency);
            VkBufferCopy region{};
            region.size = sizeof(out);
            vkCmdCopyBuffer(cmd, source, buffer, 1, &region);
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
            cmdPipelineBarrier2(cmd, dependency);
        })) return false;
        void* mapped = nullptr;
        if (vmaMapMemory(allocator, allocation, &mapped) != VK_SUCCESS) return false;
        const bool valid = mapped &&
            vmaInvalidateAllocation(allocator, allocation, 0, sizeof(out)) == VK_SUCCESS;
        if (valid) std::memcpy(&out, mapped, sizeof(out));
        vmaUnmapMemory(allocator, allocation);
        return valid;
    } catch (...) {
        destroyBuffer(allocator, readback);
        throw;
    }
}

bool createMappedBuffer(VmaAllocator allocator, VkDeviceSize size, VkBufferUsageFlags usage,
                        VkBuffer& outBuffer, VmaAllocation& outAlloc, void*& outMapped) {
    VkBufferCreateInfo bci{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = size;
    bci.usage = usage;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_CPU_TO_GPU;
    aci.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo ai{};
    if (trackedVmaCreateBuffer(allocator, &bci, &aci, &outBuffer, &outAlloc, &ai) != VK_SUCCESS) {
        return false;
    }
    // A successful allocation does not prove the requested persistent mapping
    // exists. Do not publish an unusable uniform buffer to the frame uploader.
    if (!outBuffer || !outAlloc || !ai.pMappedData) {
        if (outBuffer || outAlloc) trackedVmaDestroyBuffer(allocator, outBuffer, outAlloc);
        outBuffer = VK_NULL_HANDLE;
        outAlloc = nullptr;
        outMapped = nullptr;
        return false;
    }
    outMapped = ai.pMappedData;
    return true;
}

} // namespace

GrassRenderer::~GrassRenderer() {
    shutdown();
}

bool GrassRenderer::initialize(VkContext* ctx, VkDescriptorSetLayout perFrameLayout) {
    if (!ctx) return false;
    vkCtx_ = ctx;

    if (!createSourceBuffer()) {
        LOG_ERROR("GrassRenderer: failed to create source buffers");
        shutdown();
        return false;
    }
    if (!createPerFrameBuffers()) {
        LOG_ERROR("GrassRenderer: failed to create per-frame buffers");
        shutdown();
        return false;
    }
    if (!createCullPipeline()) {
        LOG_ERROR("GrassRenderer: failed to create cull pipeline");
        shutdown();
        return false;
    }
    if (!createDrawPipeline(perFrameLayout)) {
        LOG_ERROR("GrassRenderer: failed to create draw pipeline");
        shutdown();
        return false;
    }

    LOG_INFO("GrassRenderer initialized (GPU-driven, capacity ", kMaxBlades,
             " blades) - population arrives once terrain has loaded");
    return true;
}

bool GrassRenderer::createSourceBuffer() {
    // Allocated once at full capacity and never resized. The population is
    // replaced whenever the player leaves the window it was generated for, and
    // reallocating a device-local buffer on that cadence would mean stalling
    // the queue or deferring a destroy on every rebuild.
    const std::vector<GrassBladeGPU> empty(kMaxBlades);
    AllocatedBuffer source = uploadBuffer(*vkCtx_, empty.data(),
                                          sizeof(GrassBladeGPU) * kMaxBlades,
                                          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (source.buffer == VK_NULL_HANDLE) return false;
    sourceBuffer_ = source.buffer;
    sourceAlloc_ = source.allocation;
    bladeCount_ = 0;
    setObjectName(vkCtx_->getDevice(), VK_OBJECT_TYPE_BUFFER,
                  reinterpret_cast<uint64_t>(sourceBuffer_), "grass source blades");

    // One profile per distinct vegetation mix. Uploaded with a meadow default
    // so a draw before the table is built is green rather than black.
    std::vector<GrassProfileGPU> defaults(kMaxProfiles);
    const pipeline::GrassProfile meadow;
    for (auto& g : defaults) {
        g.rootColor = glm::vec4(meadow.rootColor, 0.0f);
        g.tipColor = glm::vec4(meadow.tipColor, 0.0f);
        g.params = glm::vec4(meadow.colorVariation, meadow.stiffness,
                             meadow.bloomChance, meadow.seedChance);
        g.bloomColorA = glm::vec4(meadow.bloomColorA, 0.0f);
        g.bloomColorB = glm::vec4(meadow.bloomColorB, 0.0f);
        g.headColorA = glm::vec4(meadow.headColorA, 0.0f);
        g.headColorB = glm::vec4(meadow.headColorB, 0.0f);
    }
    AllocatedBuffer profiles = uploadBuffer(*vkCtx_, defaults.data(),
                                            sizeof(GrassProfileGPU) * kMaxProfiles,
                                            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (profiles.buffer == VK_NULL_HANDLE) return false;
    profileBuffer_ = profiles.buffer;
    profileAlloc_ = profiles.allocation;

    // One index list, shared by every blade.
    const auto indexData = bladeIndices();
    AllocatedBuffer indices = uploadBuffer(*vkCtx_, indexData.data(),
                                           sizeof(uint16_t) * indexData.size(),
                                           VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    if (indices.buffer == VK_NULL_HANDLE) return false;
    indexBuffer_ = indices.buffer;
    indexAlloc_ = indices.allocation;

    return true;
}

bool GrassRenderer::setPopulation(const pipeline::GrassBladeSample* blades, size_t count) {
    if (!vkCtx_ || sourceBuffer_ == VK_NULL_HANDLE) return false;

    const bool complete = count <= kMaxBlades;
    count = std::min<size_t>(count, kMaxBlades);
    if (count == 0) {
        bladeCount_ = 0;
        return complete;
    }

    std::vector<GrassBladeGPU> packed(count);
    for (size_t i = 0; i < count; ++i) {
        const auto& b = blades[i];
        packed[i].positionHeight = glm::vec4(b.x, b.y, b.z, b.height);
        packed[i].facingWidthPhase =
            glm::vec4(b.facing, b.width, static_cast<float>(b.profileIndex), b.phase);
        packed[i].groundShadow = glm::vec4(b.groundShadow, b.hasGroundColor ? 1.0f : 0.0f);
        // w carries the blade's own fade distance, its sign the submerged
        // flag. A fade of zero means "range cap only" and is sent as a value
        // past any range, so the shaders need no special case.
        float fade = b.fadeDistance > 0.0f ? b.fadeDistance : 1.0e6f;
        packed[i].groundHighlight = glm::vec4(b.groundHighlight, b.submerged ? -fade : fade);
    }

    const VkDeviceSize bytes = sizeof(GrassBladeGPU) * count;
    if (!uploadGrassBuffer(*vkCtx_, sourceBuffer_, packed.data(), bytes)) return false;

    bladeCount_ = static_cast<uint32_t>(count);
    framesSincePopulated_ = 0;
    return complete;
}

bool GrassRenderer::createPerFrameBuffers() {
    VmaAllocator allocator = vkCtx_->getAllocator();
    // Sized to the source buffer's capacity, not to the live blade count. The
    // count is zero here - the population arrives later, once terrain has
    // loaded - and it changes on every rebuild, while this buffer is written
    // once and must hold the worst case: every blade surviving the cull.
    const VkDeviceSize visibleSize = sizeof(uint32_t) * kMaxBlades;

    for (uint32_t i = 0; i < kFrames; ++i) {
        if (!createMappedBuffer(allocator, sizeof(GrassCullUniformsGPU),
                                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                cullUniform_[i], cullUniformAlloc_[i], cullUniformMapped_[i])) {
            return false;
        }
        // Device-local: written by the cull dispatch and read by the draw, both
        // on the GPU. Nothing maps these.
        if (!createGpuBuffer(allocator, visibleSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                             visibleBuffer_[i], visibleAlloc_[i])) {
            return false;
        }
        // The constant fields of the draw command, written once here. Only
        // instanceCount changes afterwards, and only the GPU changes it -
        // TRANSFER_DST is for the per-frame vkCmdFillBuffer that resets it.
        VkDrawIndexedIndirectCommand command{};
        command.indexCount = kBladeIndexCount;
        command.instanceCount = 0;
        command.firstIndex = 0;
        command.vertexOffset = 0;
        command.firstInstance = 0;
        AllocatedBuffer indirect = uploadBuffer(*vkCtx_, &command, sizeof(command),
                                                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                                    VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                                                    VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        if (indirect.buffer == VK_NULL_HANDLE) return false;
        indirectBuffer_[i] = indirect.buffer;
        indirectAlloc_[i] = indirect.allocation;
    }
    return true;
}

bool GrassRenderer::createCullPipeline() {
    VkDevice device = vkCtx_->getDevice();

    // Descriptor pool covers both sets: cull (1 UBO + 3 SSBO) and draw (2 SSBO),
    // per frame in flight.
    VkDescriptorPoolSize poolSizes[2]{};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[0].descriptorCount = kFrames;
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSizes[1].descriptorCount = kFrames * 6;

    VkDescriptorPoolCreateInfo poolCi{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolCi.maxSets = kFrames * 2;
    poolCi.poolSizeCount = 2;
    poolCi.pPoolSizes = poolSizes;
    if (trackedVkCreateDescriptorPool(device, &poolCi, nullptr, &descPool_) != VK_SUCCESS) {
        return false;
    }

    VkDescriptorSetLayoutBinding bindings[4]{};
    for (uint32_t b = 0; b < 4; ++b) {
        bindings[b].binding = b;
        bindings[b].descriptorType = (b == 0) ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                                              : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[b].descriptorCount = 1;
        bindings[b].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }

    VkDescriptorSetLayoutCreateInfo layoutCi{
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layoutCi.bindingCount = 4;
    layoutCi.pBindings = bindings;
    if (vkCreateDescriptorSetLayout(device, &layoutCi, nullptr, &cullSetLayout_) != VK_SUCCESS) {
        return false;
    }

    VkPipelineLayoutCreateInfo plCi{.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plCi.setLayoutCount = 1;
    plCi.pSetLayouts = &cullSetLayout_;
    if (vkCreatePipelineLayout(device, &plCi, nullptr, &cullPipelineLayout_) != VK_SUCCESS) {
        return false;
    }

    VkShaderModule cullComp;
    if (!cullComp.loadFromFile(device, "assets/shaders/grass_cull.comp.spv")) {
        LOG_ERROR("GrassRenderer: failed to load grass_cull.comp.spv");
        return false;
    }
    VkComputePipelineCreateInfo cpCi{.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    cpCi.stage = cullComp.stageInfo(VK_SHADER_STAGE_COMPUTE_BIT);
    cpCi.layout = cullPipelineLayout_;
    const VkResult cullResult = vkCreateComputePipelines(
        device, vkCtx_->getPipelineCache(), 1, &cpCi, nullptr, &cullPipeline_);
    cullComp.destroy();
    if (cullResult != VK_SUCCESS) {
        cullPipeline_ = VK_NULL_HANDLE;
        return false;
    }

    for (uint32_t i = 0; i < kFrames; ++i) {
        VkDescriptorSetAllocateInfo setAi{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        setAi.descriptorPool = descPool_;
        setAi.descriptorSetCount = 1;
        setAi.pSetLayouts = &cullSetLayout_;
        if (trackedVkAllocateDescriptorSets(device, &setAi, &cullSet_[i]) != VK_SUCCESS) {
            return false;
        }

        VkDescriptorBufferInfo uboInfo{
            .buffer = cullUniform_[i], .offset = 0, .range = sizeof(GrassCullUniformsGPU)};
        VkDescriptorBufferInfo sourceInfo{
            .buffer = sourceBuffer_, .offset = 0, .range = VK_WHOLE_SIZE};
        VkDescriptorBufferInfo visibleInfo{
            .buffer = visibleBuffer_[i], .offset = 0, .range = VK_WHOLE_SIZE};
        VkDescriptorBufferInfo indirectInfo{
            .buffer = indirectBuffer_[i], .offset = 0, .range = VK_WHOLE_SIZE};
        const VkDescriptorBufferInfo* infos[4] = {&uboInfo, &sourceInfo, &visibleInfo,
                                                  &indirectInfo};

        VkWriteDescriptorSet writes[4]{};
        for (uint32_t b = 0; b < 4; ++b) {
            writes[b] = {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            writes[b].dstSet = cullSet_[i];
            writes[b].dstBinding = b;
            writes[b].descriptorCount = 1;
            writes[b].descriptorType = (b == 0) ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                                                : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            writes[b].pBufferInfo = infos[b];
        }
        vkUpdateDescriptorSets(device, 4, writes, 0, nullptr);
    }
    return true;
}

bool GrassRenderer::createDrawPipeline(VkDescriptorSetLayout perFrameLayout) {
    VkDevice device = vkCtx_->getDevice();

    // Set 1: the source blades and this frame's visible list. Set 0 stays the
    // per-frame UBO, as everywhere else.
    VkDescriptorSetLayoutBinding bindings[3]{};
    for (uint32_t b = 0; b < 3; ++b) {
        bindings[b].binding = b;
        bindings[b].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[b].descriptorCount = 1;
        bindings[b].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    }
    VkDescriptorSetLayoutCreateInfo layoutCi{
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layoutCi.bindingCount = 3;
    layoutCi.pBindings = bindings;
    if (vkCreateDescriptorSetLayout(device, &layoutCi, nullptr, &drawSetLayout_) != VK_SUCCESS) {
        return false;
    }

    for (uint32_t i = 0; i < kFrames; ++i) {
        VkDescriptorSetAllocateInfo setAi{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        setAi.descriptorPool = descPool_;
        setAi.descriptorSetCount = 1;
        setAi.pSetLayouts = &drawSetLayout_;
        if (trackedVkAllocateDescriptorSets(device, &setAi, &drawSet_[i]) != VK_SUCCESS) {
            return false;
        }
        VkDescriptorBufferInfo sourceInfo{
            .buffer = sourceBuffer_, .offset = 0, .range = VK_WHOLE_SIZE};
        VkDescriptorBufferInfo visibleInfo{
            .buffer = visibleBuffer_[i], .offset = 0, .range = VK_WHOLE_SIZE};
        VkDescriptorBufferInfo profileInfo{
            .buffer = profileBuffer_, .offset = 0, .range = VK_WHOLE_SIZE};
        VkWriteDescriptorSet writes[3]{};
        writes[0] = {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[0].dstSet = drawSet_[i];
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[0].pBufferInfo = &sourceInfo;
        writes[1] = {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[1].dstSet = drawSet_[i];
        writes[1].dstBinding = 1;
        writes[1].descriptorCount = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[1].pBufferInfo = &visibleInfo;
        writes[2] = {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[2].dstSet = drawSet_[i];
        writes[2].dstBinding = 2;
        writes[2].descriptorCount = 1;
        writes[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[2].pBufferInfo = &profileInfo;
        vkUpdateDescriptorSets(device, 3, writes, 0, nullptr);
    }

    perFrameLayout_ = perFrameLayout;
    return buildDrawPipeline();
}

bool GrassRenderer::buildDrawPipeline() {
    VkDevice device = vkCtx_->getDevice();
    destroyPipeline(device, pipeline_, pipelineLayout_);

    auto shaders = loadShaderPair(device, "assets/shaders/grass.vert.spv",
                                  "assets/shaders/grass.frag.spv", "grass");
    if (!shaders) return false;

    // The fade band, which tracks the grass distance setting rather than
    // living in the shader as numbers that had to be changed alongside it.
    VkPushConstantRange fadeRange{};
    fadeRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    fadeRange.offset = 0;
    fadeRange.size = sizeof(float) * 2;
    pipelineLayout_ = createPipelineLayout(device, {perFrameLayout_, drawSetLayout_}, {fadeRange});
    if (pipelineLayout_ == VK_NULL_HANDLE) return false;

    // No vertex input: the shader builds the quad from gl_VertexIndex and reads
    // everything else from the two storage buffers.
    pipeline_ = PipelineBuilder()
                    .setShaders(shaders.vertStage, shaders.fragStage)
                    .setVertexInput({}, {})
                    .setTopology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST)
                    // Two-sided: a blade is a single quad and is seen from both
                    // faces as the camera moves around it.
                    .setRasterization(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE)
                    .setDepthTest(true, true, VK_COMPARE_OP_LESS)
                    .setColorBlendAttachment(PipelineBuilder::blendDisabled())
                    .setMultisample(vkCtx_->getMsaaSamples())
                    .setLayout(pipelineLayout_)
                    .setRenderPass(vkCtx_->getImGuiRenderPass())
                    .setDynamicStates(viewportAndScissorDynamic())
                    .build(device, vkCtx_->getPipelineCache());

    return pipeline_ != VK_NULL_HANDLE;
}

void GrassRenderer::dispatchCull(VkCommandBuffer cmd, uint32_t frameIndex, const Camera& camera,
                                 const glm::vec3& rangeCenter) {
    if (frameIndex < kFrames) cullReady_[frameIndex] = false;
    if (!isReady() || frameIndex >= kFrames || bladeCount_ == 0) return;

    // WOWEE_GRASS_DEBUG=1: every couple of seconds, read back how many blades
    // the previous cull kept and where the two centres are. Rotating the
    // camera while watching this line splits the remaining suspects: a count
    // that swings with orientation convicts the compute cull; a steady count
    // while grass visibly vanishes convicts the draw side.
    static const bool debug = envFlagEnabled("WOWEE_GRASS_DEBUG");
    if (debug) {
        static uint32_t tick = 0;
        if (++tick % 120 == 0) {
            const uint32_t slot = (frameIndex + kFrames - 1) % kFrames;
            VkDrawIndexedIndirectCommand command{};
            if (readGrassCounter(*vkCtx_, indirectBuffer_[slot], command)) {
                    const glm::vec3 camPos = camera.getPosition();
                    LOG_INFO("Grass debug: ", command.instanceCount, " of ", bladeCount_,
                             " kept, player=(", rangeCenter.x, ",", rangeCenter.y,
                             ") camera=(", camPos.x, ",", camPos.y, ",", camPos.z, ")");
                    // The main log is bounded and has rotated these lines away
                    // before they could be read, three runs in a row. A debug
                    // flag's whole output has to survive to the end of the
                    // session, so it also goes to its own file.
                    static std::ofstream debugFile("grass_debug.log", std::ios::app);
                    if (debugFile) {
                        debugFile << command.instanceCount << " of " << bladeCount_
                                  << " kept, player=(" << rangeCenter.x << ","
                                  << rangeCenter.y << ") camera=(" << camPos.x << ","
                                  << camPos.y << "," << camPos.z << ")\n";
                        debugFile.flush();
                    }
            }
        }
    }

    // Cull parameters for this frame.
    if (cullUniformMapped_[frameIndex]) {
        GrassCullUniformsGPU uniforms{};
        // The same extractor the M2 cull uploads from, rather than a second
        // derivation. Deriving the planes by hand here got the near plane wrong
        // - the textbook form assumes OpenGL's [-1,1] depth and Vulkan clips to
        // [0,1] - which culled the whole field while looking like a draw that
        // never ran.
        const glm::mat4 viewProj = camera.getProjectionMatrix() * camera.getViewMatrix();
        Frustum frustum;
        frustum.extractFromMatrix(viewProj);
        for (int i = 0; i < 6; ++i) {
            const auto& plane = frustum.getPlane(static_cast<Frustum::Side>(i));
            uniforms.frustumPlanes[i] = glm::vec4(plane.normal, plane.distance);
        }
        // Frustum from the camera; range from the player the window is built
        // around. Two different centres on purpose - see the shader comment.
        uniforms.cameraPos = glm::vec4(rangeCenter, cullDistance_ * cullDistance_);
        // Read once, the way every rendering diagnostic flag is.
        static const bool noFrustum = envFlagEnabled("WOWEE_GRASS_NOCULL");
        static const bool noDistance = envFlagEnabled("WOWEE_GRASS_NODIST");
        uniforms.debugFlags = (noFrustum ? 1u : 0u) | (noDistance ? 2u : 0u);
        uniforms.bladeCount = bladeCount_;
        std::memcpy(cullUniformMapped_[frameIndex], &uniforms, sizeof(uniforms));
        if (vmaFlushAllocation(vkCtx_->getAllocator(), cullUniformAlloc_[frameIndex],
                               0, sizeof(uniforms)) != VK_SUCCESS) {
            LOG_ERROR("Grass cull uniform flush failed; skipping this frame");
            return;
        }
    } else {
        return;
    }

    // Reset the compaction counter. Only instanceCount is zeroed; the rest of
    // the command was written once at creation and never changes.
    vkCmdFillBuffer(cmd, indirectBuffer_[frameIndex],
                    offsetof(VkDrawIndexedIndirectCommand, instanceCount), sizeof(uint32_t), 0);

    // The fill has to land before the shader starts adding to it.
    {
        VkBufferMemoryBarrier2 barrier{.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT |
                                VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.buffer = indirectBuffer_[frameIndex];
        barrier.offset = 0;
        barrier.size = VK_WHOLE_SIZE;
        VkDependencyInfo dep{.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.bufferMemoryBarrierCount = 1;
        dep.pBufferMemoryBarriers = &barrier;
        cmdPipelineBarrier2(cmd, dep);
    }

    countedCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cullPipeline_);
    countedCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cullPipelineLayout_, 0, 1,
                            &cullSet_[frameIndex], 0, nullptr);
    countedCmdDispatch(cmd, (bladeCount_ + 63) / 64, 1, 1);

    // Hand the results to the draw: the index list is read by the vertex stage,
    // the command itself by the indirect draw. No host access anywhere.
    {
        VkMemoryBarrier2 barrier{.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT |
                               VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT |
                                VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        VkDependencyInfo dep{.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &barrier;
        cmdPipelineBarrier2(cmd, dep);
    }
    cullReady_[frameIndex] = true;
}

bool GrassRenderer::setProfiles(const std::vector<pipeline::GrassProfile>& profiles) {
    if (!vkCtx_ || profileBuffer_ == VK_NULL_HANDLE || profiles.empty()) return false;
    const size_t count = std::min<size_t>(profiles.size(), kMaxProfiles);

    std::vector<GrassProfileGPU> packed(count);
    for (size_t i = 0; i < count; ++i) {
        packed[i].rootColor = glm::vec4(profiles[i].rootColor, 0.0f);
        packed[i].tipColor = glm::vec4(profiles[i].tipColor, 0.0f);
        packed[i].params = glm::vec4(profiles[i].colorVariation, profiles[i].stiffness,
                                     profiles[i].bloomChance, profiles[i].seedChance);
        packed[i].bloomColorA = glm::vec4(profiles[i].bloomColorA, 0.0f);
        packed[i].bloomColorB = glm::vec4(profiles[i].bloomColorB, 0.0f);
        packed[i].headColorA = glm::vec4(profiles[i].headColorA, 0.0f);
        packed[i].headColorB = glm::vec4(profiles[i].headColorB, 0.0f);
    }

    const VkDeviceSize bytes = sizeof(GrassProfileGPU) * count;
    return uploadGrassBuffer(*vkCtx_, profileBuffer_, packed.data(), bytes);
}

void GrassRenderer::recreatePipelines() {
    // The graphics pipeline embeds the render pass's sample count, and the
    // scene's pass is rebuilt whenever MSAA changes. Without this the pipeline
    // keeps the count it was built with and every draw is a render-pass
    // incompatibility - which the driver here executed anyway, so it showed up
    // only as validation errors rather than as anything visible.
    //
    // The compute pipeline has no render pass and is left alone.
    if (!vkCtx_ || pipelineLayout_ == VK_NULL_HANDLE) return;
    if (!buildDrawPipeline()) {
        LOG_ERROR("GrassRenderer: failed to rebuild the draw pipeline");
    }
}

void GrassRenderer::reportCullResult() {
    // One-shot, and the only host read of the counter anywhere. A draw that
    // records nothing and a cull that keeps nothing are the same silence from
    // outside, and telling them apart by reasoning has already cost several
    // runs. Reads the slot the previous frame wrote, so no waiting is needed
    // beyond the submit this makes.
    if (cullReported_ || bladeCount_ == 0) return;
    // Not on the first frame the population exists. Until then every dispatch
    // early-returned on a zero blade count, so this slot's counter still holds
    // the value it was created with - which is zero, and indistinguishable
    // from a cull that kept nothing. Wait for both slots to have run.
    if (++framesSincePopulated_ < 4) return;
    VkDrawIndexedIndirectCommand command{};
    if (readGrassCounter(*vkCtx_, indirectBuffer_[0], command)) {
        cullReported_ = true;
        LOG_INFO("Grass cull result: ", command.instanceCount, " of ", bladeCount_,
                 " blades survived, indexCount=", command.indexCount);
    }
}

void GrassRenderer::render(VkCommandBuffer cmd, uint32_t frameIndex,
                           VkDescriptorSet perFrameSet) {
    if (!isReady() || frameIndex >= kFrames || bladeCount_ == 0 || !cullReady_[frameIndex]) return;

    if (!drawReported_) {
        drawReported_ = true;
        LOG_INFO("Grass draw recorded: frame ", frameIndex, ", ", bladeCount_,
                 " blades in the source buffer");
    }

    countedCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    countedCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 0, 1,
                            &perFrameSet, 0, nullptr);
    countedCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 1, 1,
                            &drawSet_[frameIndex], 0, nullptr);
    const float fade[2] = {cullDistance_ * kFadeStartFraction, cullDistance_};
    vkCmdPushConstants(cmd, pipelineLayout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(fade), fade);
    vkCmdBindIndexBuffer(cmd, indexBuffer_, 0, VK_INDEX_TYPE_UINT16);
    // One command, and its instance count came from the GPU.
    countedCmdDrawIndexedIndirect(cmd, indirectBuffer_[frameIndex], 0, 1,
                             sizeof(VkDrawIndexedIndirectCommand));
}

void GrassRenderer::shutdown() {
    if (!vkCtx_) return;
    VkDevice device = vkCtx_->getDevice();
    VmaAllocator allocator = vkCtx_->getAllocator();

    destroyPipeline(device, pipeline_, pipelineLayout_);
    destroy(device, cullPipeline_);
    destroy(device, cullPipelineLayout_);
    destroy(device, cullSetLayout_);
    destroy(device, drawSetLayout_);
    // The sets go with the pool; freeing them individually would need
    // FREE_DESCRIPTOR_SET on it.
    destroy(device, descPool_);

    for (uint32_t i = 0; i < kFrames; ++i) {
        destroy(allocator, cullUniform_[i], cullUniformAlloc_[i]);
        cullUniformMapped_[i] = nullptr;
        cullReady_[i] = false;
        destroy(allocator, visibleBuffer_[i], visibleAlloc_[i]);
        destroy(allocator, indirectBuffer_[i], indirectAlloc_[i]);
        cullSet_[i] = VK_NULL_HANDLE;
        drawSet_[i] = VK_NULL_HANDLE;
    }
    destroy(allocator, sourceBuffer_, sourceAlloc_);
    destroy(allocator, indexBuffer_, indexAlloc_);
    destroy(allocator, profileBuffer_, profileAlloc_);

    bladeCount_ = 0;
    vkCtx_ = nullptr;
}

} // namespace rendering
} // namespace wowee
