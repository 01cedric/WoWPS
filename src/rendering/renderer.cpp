#include "rendering/sun_visibility.hpp"
#include "rendering/world_visibility.hpp"
#ifdef WOWEE_PS4
#include "platform/ps4/ps4_platform.hpp"
#include "platform/ps4/heap_growth.hpp"
#include "platform/ps4/cpu_memory.hpp"
#include <cstdio>
#include <vk_ps4.h>
#include "rendering/ps4_shadow_memory.hpp"
#endif
#include "rendering/sun_direction.hpp"
#include "rendering/celestial_lighting.hpp"
#include "rendering/environment_weather.hpp"
#include "core/future_wait_guard.hpp"
#include "rendering/renderer.hpp"
#include "game/weather_state.hpp"
#include "rendering/local_light_budget.hpp"
#include "rendering/volumetric_eligibility.hpp"

#include <fstream>
#include <iterator>
#include "addons/lua_api_registrations.hpp"
#include "core/config_paths.hpp"
#include "core/env_flag.hpp"
#include "rendering/sky_params_from_lighting.hpp"
#include "core/coordinates.hpp"
#include "rendering/camera.hpp"
#include "rendering/camera_controller.hpp"
#include "rendering/terrain_renderer.hpp"
#include "rendering/terrain_manager.hpp"
#include "pipeline/custom_zone_discovery.hpp"
#include "rendering/performance_hud.hpp"
#include "rendering/water_renderer.hpp"
#include "rendering/skybox.hpp"
#include "rendering/celestial.hpp"
#include "rendering/starfield.hpp"
#include "rendering/clouds.hpp"
#include "rendering/lens_flare.hpp"
#include "rendering/weather.hpp"
#include "rendering/lightning.hpp"
#include "rendering/channel_beams.hpp" // P19
#include "rendering/lighting_manager.hpp"
#include "core/profiler.hpp"
#include "core/thread_pool.hpp"
#include "rendering/sky_system.hpp"
#include "rendering/swim_effects.hpp"
#include "rendering/mount_dust.hpp"
#include "rendering/charge_effect.hpp"
#include "rendering/levelup_effect.hpp"
#include "rendering/character_renderer.hpp"
#include "rendering/character_preview.hpp"
#include "rendering/wmo_renderer.hpp"
#include "rendering/m2_renderer.hpp"
#include "pipeline/grass_profile.hpp"
#include "pipeline/grass_population.hpp"
#include "pipeline/grass_terrain.hpp"
#include "rendering/grass_renderer.hpp"
#include "rendering/hiz_system.hpp"
#include "rendering/render_setting_bridge.hpp"
#include "rendering/shadow_fit.hpp"
#include "rendering/shadow_quality.hpp"
#include "rendering/minimap.hpp"
#include "rendering/world_map.hpp"
#include "rendering/quest_marker_renderer.hpp"
#include "rendering/footprint_renderer.hpp"
#include "game/game_handler.hpp"
#include "pipeline/m2_loader.hpp"
#include <algorithm>
#include "pipeline/asset_manager.hpp"
#include "pipeline/dbc_loader.hpp"
#include "pipeline/dbc_layout.hpp"
#include "pipeline/wmo_loader.hpp"
#include "pipeline/adt_loader.hpp"
#include "pipeline/terrain_mesh.hpp"
#include "core/application.hpp"
#include "core/window.hpp"
#include "core/logger.hpp"
#include "game/world.hpp"
#include "game/zone_manager.hpp"
#include "audio/audio_coordinator.hpp"
#include "audio/audio_engine.hpp"
#include "audio/music_manager.hpp"
#include "audio/footstep_manager.hpp"
#include "audio/activity_sound_manager.hpp"
#include "audio/mount_sound_manager.hpp"
#include "audio/npc_voice_manager.hpp"
#include "audio/player_voice_manager.hpp"
#include "audio/ambient_sound_manager.hpp"
#include "audio/ui_sound_manager.hpp"
#include "audio/combat_sound_manager.hpp"
#include "audio/spell_sound_manager.hpp"
#include "audio/movement_sound_manager.hpp"
#include "rendering/vk_context.hpp"
#include "rendering/vk_frame_data.hpp"
#include "rendering/vk_shader.hpp"
#include "rendering/vk_pipeline.hpp"
#include "rendering/vk_utils.hpp"
#include "rendering/shadow_atlas.hpp"
#include "rendering/amd_fsr3_runtime.hpp"
#include "rendering/spell_visual_system.hpp"
#include "rendering/post_process_pipeline.hpp"
#include "rendering/animation_controller.hpp"
#include "rendering/render_graph.hpp"
#include "rendering/overlay_system.hpp"
#include <imgui.h>
#include <imgui_impl_vulkan.h>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cctype>
#include <cmath>
#include <chrono>
#include <filesystem>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#include <cstdlib>
#include <cstring>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <set>
#include <future>
#if defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

namespace wowee {
namespace rendering {



Renderer::Renderer() = default;
Renderer::~Renderer() = default;

bool Renderer::createPerFrameResources() {
#ifdef WOWEE_PS4
    shadowDepthRecorded_ = false;
    shadowDepthReceiptFrames_ = 0;
    for (uint32_t i = 0; i < MAX_FRAMES; ++i) shadowDepthReceiptReady_[i] = false;
#endif
    VkDevice device = vkCtx->getDevice();

    // --- Create per-frame shadow depth images (one per in-flight frame) ---
    // Each frame slot has its own depth image so that frame N's shadow read and
    // frame N+1's shadow write cannot race on the same image.
    VkImageCreateInfo imgCI{};
    imgCI.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgCI.imageType = VK_IMAGE_TYPE_2D;
    imgCI.format = VK_FORMAT_D32_SFLOAT;
    imgCI.extent = {.width = SHADOW_MAP_SIZE * 2, .height = SHADOW_MAP_SIZE, .depth = 1};
    imgCI.mipLevels = 1;
    imgCI.arrayLayers = 1;
    imgCI.samples = VK_SAMPLE_COUNT_1_BIT;
    imgCI.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgCI.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    VmaAllocationCreateInfo imgAllocCI{};
    imgAllocCI.usage = VMA_MEMORY_USAGE_GPU_ONLY;
#ifdef WOWEE_PS4
    VkPhysicalDeviceMemoryProperties shadowMemoryProperties{};
    vkGetPhysicalDeviceMemoryProperties(vkCtx->getPhysicalDevice(), &shadowMemoryProperties);
    imgAllocCI.memoryTypeBits = ps4ShadowMemoryTypeBits(shadowMemoryProperties);
    if (!imgAllocCI.memoryTypeBits) {
        LOG_ERROR("Shadow atlas: no uncached GPU-local memory type available");
        return false; // VMA interprets a zero mask as unrestricted, so fail closed.
    }
#endif
    for (uint32_t i = 0; i < MAX_FRAMES; i++) {
        if (trackedVmaCreateImage(vkCtx->getAllocator(), &imgCI, &imgAllocCI,
                &shadowDepthImage[i], &shadowDepthAlloc[i], nullptr) != VK_SUCCESS) {
            LOG_ERROR("Failed to create shadow depth image [", i, "]");
            return false;
        }
#ifdef WOWEE_PS4
        VmaAllocationInfo shadowAllocationInfo{};
        vmaGetAllocationInfo(vkCtx->getAllocator(), shadowDepthAlloc[i], &shadowAllocationInfo);
        LOG_INFO("[SHADOW_MEMORY] slot=", i,
                 " type=", shadowAllocationInfo.memoryType,
                 " flags=", shadowMemoryProperties.memoryTypes[shadowAllocationInfo.memoryType].propertyFlags,
                 " allowedTypes=", imgAllocCI.memoryTypeBits,
                 " bytes=", shadowAllocationInfo.size,
                 "; uncached GPU-local atlas; retired depth inspection supported");
#endif
        shadowDepthLayout_[i] = VK_IMAGE_LAYOUT_UNDEFINED;
#ifdef WOWEE_PS4
        shadowDepthReceiptReady_[i] = false;
#endif
    }

    // --- Create per-frame shadow depth image views ---
    VkImageViewCreateInfo viewCI{};
    viewCI.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewCI.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewCI.format = VK_FORMAT_D32_SFLOAT;
    viewCI.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT, .baseMipLevel = 0, .levelCount = 1, .baseArrayLayer = 0, .layerCount = 1};
    for (uint32_t i = 0; i < MAX_FRAMES; i++) {
        viewCI.image = shadowDepthImage[i];
        if (vkCreateImageView(device, &viewCI, nullptr, &shadowDepthView[i]) != VK_SUCCESS) {
            LOG_ERROR("Failed to create shadow depth image view [", i, "]");
            return false;
        }
    }

    // --- Create shadow sampler (shared - read-only, no per-frame needed) ---
    VkSamplerCreateInfo sampCI{};
    sampCI.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampCI.magFilter = VK_FILTER_LINEAR;
    sampCI.minFilter = VK_FILTER_LINEAR;
    sampCI.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampCI.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    sampCI.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    sampCI.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    sampCI.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    sampCI.compareEnable = VK_TRUE;
    sampCI.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    shadowSampler = vkCtx->getOrCreateSampler(sampCI);
    if (shadowSampler == VK_NULL_HANDLE) {
        LOG_ERROR("Failed to create shadow sampler");
        return false;
    }

    // --- Create shadow render pass (depth-only) ---
    VkAttachmentDescription depthAtt{};
    depthAtt.format = VK_FORMAT_D32_SFLOAT;
    depthAtt.samples = VK_SAMPLE_COUNT_1_BIT;
    depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depthAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAtt.initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depthAtt.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference depthRef{};
    depthRef.attachment = 0;
    depthRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.pDepthStencilAttachment = &depthRef;

    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dep.dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dep.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    dep.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo rpCI{};
    rpCI.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpCI.attachmentCount = 1;
    rpCI.pAttachments = &depthAtt;
    rpCI.subpassCount = 1;
    rpCI.pSubpasses = &subpass;
    rpCI.dependencyCount = 1;
    rpCI.pDependencies = &dep;
    if (vkCreateRenderPass(device, &rpCI, nullptr, &shadowRenderPass) != VK_SUCCESS) {
        LOG_ERROR("Failed to create shadow render pass");
        return false;
    }

    // --- Create per-frame shadow framebuffers ---
    VkFramebufferCreateInfo fbCI{};
    fbCI.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbCI.renderPass = shadowRenderPass;
    fbCI.attachmentCount = 1;
    fbCI.width = SHADOW_MAP_SIZE * 2;
    fbCI.height = SHADOW_MAP_SIZE;
    fbCI.layers = 1;
    for (uint32_t i = 0; i < MAX_FRAMES; i++) {
        fbCI.pAttachments = &shadowDepthView[i];
        if (vkCreateFramebuffer(device, &fbCI, nullptr, &shadowFramebuffer[i]) != VK_SUCCESS) {
            LOG_ERROR("Failed to create shadow framebuffer [", i, "]");
            return false;
        }
    }

    // --- Create descriptor set layout for set 0 (per-frame UBO + shadow sampler) ---
    VkDescriptorSetLayoutBinding bindings[2]{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    // Immutable, because this one compares. Portability implementations may
    // report VkPhysicalDevicePortabilitySubsetFeaturesKHR::mutableComparisonSamplers
    // as false -- MoltenVK does -- and then a sampler with compareEnable set is
    // only legal here, baked into the layout, rather than written into the
    // descriptor per frame. shadowSampler is created above this point.
    //
    // ps4_vulkan's vk_ps4_CreateDescriptorSetLayout rejects any binding with
    // pImmutableSamplers set at all (VK_ERROR_FEATURE_NOT_PRESENT) - GNM's
    // LCUE binding tables have no notion of a sampler baked into the layout
    // at compile time. shadowSampler is still a real compare-enabled sampler;
    // on PS4 it is written into each descriptor set explicitly instead (see
    // the vkUpdateDescriptorSets calls below and in character_preview.cpp).
#if !defined(__ORBIS__) && !defined(PS4) && !defined(WOWEE_PS4)
    bindings[1].pImmutableSamplers = &shadowSampler;
#endif

    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 2;
    layoutInfo.pBindings = bindings;

    if (vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &perFrameSetLayout) != VK_SUCCESS) {
        LOG_ERROR("Failed to create per-frame descriptor set layout");
        return false;
    }

    // --- Create descriptor pool for UBO + image sampler (normal frames + reflection) ---
    VkDescriptorPoolSize poolSizes[2]{};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[0].descriptorCount = MAX_FRAMES * 2; // normal frames + reflection frames
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[1].descriptorCount = MAX_FRAMES * 2;

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = MAX_FRAMES * 2; // normal frames + reflection frames
    poolInfo.poolSizeCount = 2;
    poolInfo.pPoolSizes = poolSizes;

    if (trackedVkCreateDescriptorPool(device, &poolInfo, nullptr, &sceneDescriptorPool) != VK_SUCCESS) {
        LOG_ERROR("Failed to create scene descriptor pool");
        return false;
    }

    // --- Create per-frame UBOs and descriptor sets ---
    for (uint32_t i = 0; i < MAX_FRAMES; i++) {
        // Create mapped UBO
        VkBufferCreateInfo bufInfo{};
        bufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufInfo.size = sizeof(GPUPerFrameData);
        bufInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = VMA_MEMORY_USAGE_CPU_TO_GPU;
        allocInfo.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VmaAllocationInfo mapInfo{};
        if (trackedVmaCreateBuffer(vkCtx->getAllocator(), &bufInfo, &allocInfo,
                &perFrameUBOs[i], &perFrameUBOAllocs[i], &mapInfo) != VK_SUCCESS) {
            LOG_ERROR("Failed to create per-frame UBO ", i);
            return false;
        }
        perFrameUBOMapped[i] = mapInfo.pMappedData;

        // Allocate descriptor set
        VkDescriptorSetAllocateInfo setAlloc{};
        setAlloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        setAlloc.descriptorPool = sceneDescriptorPool;
        setAlloc.descriptorSetCount = 1;
        setAlloc.pSetLayouts = &perFrameSetLayout;

        if (trackedVkAllocateDescriptorSets(device, &setAlloc, &perFrameDescSets[i]) != VK_SUCCESS) {
            LOG_ERROR("Failed to allocate per-frame descriptor set ", i);
            return false;
        }

        // Write binding 0 (UBO) and binding 1 (shadow sampler)
        VkDescriptorBufferInfo descBuf{};
        descBuf.buffer = perFrameUBOs[i];
        descBuf.offset = 0;
        descBuf.range = sizeof(GPUPerFrameData);

        VkDescriptorImageInfo shadowImgInfo{};
        // sampler is ignored on every platform but PS4: binding 1 declares it
        // immutable in the layout there. PS4 has no immutable samplers (see
        // the layout creation above), so it needs the real handle here.
        shadowImgInfo.imageView = shadowDepthView[i];
        shadowImgInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
#if defined(__ORBIS__) || defined(PS4) || defined(WOWEE_PS4)
        shadowImgInfo.sampler = shadowSampler;
#endif

        VkWriteDescriptorSet writes[2]{};
        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = perFrameDescSets[i];
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[0].pBufferInfo = &descBuf;
        writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[1].dstSet = perFrameDescSets[i];
        writes[1].dstBinding = 1;
        writes[1].descriptorCount = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[1].pImageInfo = &shadowImgInfo;

        vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);
    }

    // --- Create reflection per-frame UBO and descriptor set ---
    {
        VkBufferCreateInfo bufInfo{};
        bufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufInfo.size = sizeof(GPUPerFrameData);
        bufInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = VMA_MEMORY_USAGE_CPU_TO_GPU;
        allocInfo.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VmaAllocationInfo mapInfo{};
        if (trackedVmaCreateBuffer(vkCtx->getAllocator(), &bufInfo, &allocInfo,
                &reflPerFrameUBO, &reflPerFrameUBOAlloc, &mapInfo) != VK_SUCCESS) {
            LOG_ERROR("Failed to create reflection per-frame UBO");
            return false;
        }
        reflPerFrameUBOMapped = mapInfo.pMappedData;

        VkDescriptorSetLayout layouts[MAX_FRAMES];
        for (auto& layout : layouts) layout = perFrameSetLayout;

        VkDescriptorSetAllocateInfo setAlloc{};
        setAlloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        setAlloc.descriptorPool = sceneDescriptorPool;
        setAlloc.descriptorSetCount = MAX_FRAMES;
        setAlloc.pSetLayouts = layouts;

        if (trackedVkAllocateDescriptorSets(device, &setAlloc, reflPerFrameDescSet) != VK_SUCCESS) {
            LOG_ERROR("Failed to allocate reflection per-frame descriptor sets");
            return false;
        }

        // Bind each reflection descriptor to the same UBO but its own frame's shadow view
        for (uint32_t i = 0; i < MAX_FRAMES; i++) {
            VkDescriptorBufferInfo descBuf{};
            descBuf.buffer = reflPerFrameUBO;
            descBuf.offset = 0;
            descBuf.range = sizeof(GPUPerFrameData);

            VkDescriptorImageInfo shadowImgInfo{};
            // sampler is ignored on every platform but PS4: binding 1
            // declares it immutable in the layout there - see above.
            shadowImgInfo.imageView = shadowDepthView[i];
            shadowImgInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
#if defined(__ORBIS__) || defined(PS4) || defined(WOWEE_PS4)
            shadowImgInfo.sampler = shadowSampler;
#endif

            VkWriteDescriptorSet writes[2]{};
            writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[0].dstSet = reflPerFrameDescSet[i];
            writes[0].dstBinding = 0;
            writes[0].descriptorCount = 1;
            writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            writes[0].pBufferInfo = &descBuf;
            writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[1].dstSet = reflPerFrameDescSet[i];
            writes[1].dstBinding = 1;
            writes[1].descriptorCount = 1;
            writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[1].pImageInfo = &shadowImgInfo;

            vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);
        }
    }

    LOG_INFO("Per-frame Vulkan resources created (shadow atlas ", SHADOW_MAP_SIZE * 2,
             "x", SHADOW_MAP_SIZE, "; near=", SHADOW_MAP_SIZE, " far=", SHADOW_MAP_SIZE / 2, ")");
    return true;
}

void Renderer::destroyPerFrameResources() {
#ifdef WOWEE_PS4
    shadowDepthRecorded_ = false;
    shadowDepthReceiptFrames_ = 0;
    for (uint32_t i = 0; i < MAX_FRAMES; ++i) shadowDepthReceiptReady_[i] = false;
#endif
    if (!vkCtx) return;
    vkDeviceWaitIdle(vkCtx->getDevice());
    VkDevice device = vkCtx->getDevice();

    for (uint32_t i = 0; i < MAX_FRAMES; i++) {
        destroy(vkCtx->getAllocator(), perFrameUBOs[i], perFrameUBOAllocs[i]);
    }
    if (reflPerFrameUBO) {
        trackedVmaDestroyBuffer(vkCtx->getAllocator(), reflPerFrameUBO, reflPerFrameUBOAlloc);
        reflPerFrameUBO = VK_NULL_HANDLE;
        reflPerFrameUBOMapped = nullptr;
    }
    destroy(device, sceneDescriptorPool);
    destroy(device, perFrameSetLayout);

    // Destroy per-frame shadow resources
    for (uint32_t i = 0; i < MAX_FRAMES; i++) {
        if (shadowFramebuffer[i]) { vkDestroyFramebuffer(device, shadowFramebuffer[i], nullptr); shadowFramebuffer[i] = VK_NULL_HANDLE; }
        if (shadowDepthView[i]) { vkDestroyImageView(device, shadowDepthView[i], nullptr); shadowDepthView[i] = VK_NULL_HANDLE; }
        if (shadowDepthImage[i]) { trackedVmaDestroyImage(vkCtx->getAllocator(), shadowDepthImage[i], shadowDepthAlloc[i]); shadowDepthImage[i] = VK_NULL_HANDLE; shadowDepthAlloc[i] = VK_NULL_HANDLE; }
        shadowDepthLayout_[i] = VK_IMAGE_LAYOUT_UNDEFINED;
#ifdef WOWEE_PS4
        shadowDepthReceiptReady_[i] = false;
#endif
    }
    if (shadowRenderPass) { vkDestroyRenderPass(device, shadowRenderPass, nullptr); shadowRenderPass = VK_NULL_HANDLE; }
    shadowSampler = VK_NULL_HANDLE; // Owned by VkContext sampler cache
}

void Renderer::updatePerFrameUBO() {
    if (!camera) return;

    currentFrameData.view = camera->getViewMatrix();
    currentFrameData.projection = camera->getProjectionMatrix();
    currentFrameData.viewPos = glm::vec4(camera->getPosition(), 1.0f);
    currentFrameData.fogParams.z = globalTime;

    // Lighting from LightingManager
    if (lightingManager) {
        const auto& lp = lightingManager->getLightingParams();
        currentFrameData.lightDir = glm::vec4(outdoorKeyLightTravelDirection(lp.directionalDir), 0.0f);
        currentFrameData.lightColor = glm::vec4(lp.diffuseColor * celestialKeyStrength(lp.directionalDir), 1.0f);
        currentFrameData.ambientColor = glm::vec4(lp.ambientColor, 1.0f);
        currentFrameData.fogColor = glm::vec4(lp.fogColor, 1.0f);
        currentFrameData.fogParams.x = lp.fogStart;
        currentFrameData.fogParams.y = lp.fogEnd;

        // MFOG: inside a WMO group the model's own fog takes over, faded by
        // its radii (wmo_fog.hpp).
        if (wmoRenderer && camera) {
            if (const auto wmoFog = wmoRenderer->fogAt(camera->getPosition())) {
                glm::vec3 fogColor = lp.fogColor;
                applyWmoFog(*wmoFog, fogColor, currentFrameData.fogParams.x, currentFrameData.fogParams.y);
                currentFrameData.fogColor = glm::vec4(fogColor, 1.0f);
            }
        }

        // Shift fog to blue when camera is significantly underwater (terrain water only).
        if (waterRenderer && camera) {
            glm::vec3 camPos = camera->getPosition();
            auto waterSample = waterRenderer->getNearestWaterSampleAt(
                camPos.x, camPos.y, camPos.z);
            if (waterSample && cameraIndoors_ && !waterSample->fromWmo())
                waterSample.reset();
            constexpr float MIN_SUBMERSION = 2.0f;
            if (waterSample && camPos.z < (waterSample->height - MIN_SUBMERSION)
                            && !waterSample->fromWmo()) {
                float depth = waterSample->height - camPos.z - MIN_SUBMERSION;
                float blend = glm::clamp(1.0f - std::exp(-depth * 0.08f), 0.0f, 0.7f);
                glm::vec3 underwaterFog(0.03f, 0.09f, 0.18f);
                glm::vec3 blendedFog = glm::mix(lp.fogColor, underwaterFog, blend);
                currentFrameData.fogColor = glm::vec4(blendedFog, 1.0f);
                currentFrameData.fogParams.x = glm::mix(lp.fogStart, 20.0f, blend);
                currentFrameData.fogParams.y = glm::mix(lp.fogEnd, 200.0f, blend);
            }
        }
    }

#ifdef WOWEE_PS4
    // Hide the bounded draw horizon in the zone's existing fog colour, while
    // preserving denser indoor/underwater fog. Always keep a nonzero range.
    currentFrameData.fogParams.y = std::max(1.0f,
        std::min(currentFrameData.fogParams.y, viewDistance_ * 0.95f));
    currentFrameData.fogParams.x = std::max(0.0f,
        std::min(currentFrameData.fogParams.x, currentFrameData.fogParams.y * 0.7f));
#endif
    currentFrameData.lightSpaceMatrix = lightSpaceMatrix;
    currentFrameData.nearLightSpaceMatrix = nearLightSpaceMatrix_;
    currentFrameData.shadowAtlasParams = glm::vec4(
        2.0f * nearShadowHalfExtent_ / SHADOW_MAP_SIZE,
        4.0f * shadowHalfExtent_ / SHADOW_MAP_SIZE, kNearShadowDistance, 1.0f);
    // This channel is occlusion strength, not depth bias. Map extent must not
    // make a blocker translucent; ambient light remains unshadowed in shaders.
    constexpr float shadowStrength = 1.0f;
    // z is the world the four receiving shaders do their PCF in: one over the
    // shadow map's side, so a tap offset of one texel is one texel.
    //
    // All four had 1.0/4096 compiled into them, from when that was the only
    // size this renderer built. It has not been since extShadowQuality picked
    // the size, and the console never uses it: at 1024 a three-by-three kernel
    // stepping in 4096ths spans three quarters of one texel, so all nine taps
    // land in the same one and the filter does nothing at all - which is a hard
    // aliased shadow edge on exactly the platform this was tuned for. The same
    // constant scales the normal offset that keeps a surface from shadowing
    // itself, so it was a quarter of what it should be there too, which is the
    // other half of the same report: stair-stepped edges and acne together.
    const float shadowTexel = 1.0f / static_cast<float>(std::max(1u, SHADOW_MAP_SIZE));
    const bool inspectSurfaceShadow = postProcessPipeline_ &&
        postProcessPipeline_->getVolumetricDebug() == 4;
    currentFrameData.shadowParams =
        glm::vec4(shadowsEnabled ? 1.0f : 0.0f, shadowStrength, shadowTexel,
            inspectSurfaceShadow ? 1.0f : 0.0f);

    for (uint32_t i = 0; i < MAX_LOCAL_LIGHTS; ++i) {
        currentFrameData.localLightPosRadius[i] = glm::vec4(0.0f);
        currentFrameData.localLightColorIntensity[i] = glm::vec4(0.0f);
    }
    uint32_t localLightCount = wmoRenderer
        ? wmoRenderer->gatherLavaLights(camera->getPosition(),
              currentFrameData.localLightPosRadius,
              currentFrameData.localLightColorIntensity,
              MAX_LOCAL_LIGHTS)
        : 0;
    if (m2Renderer && localLightCount < MAX_LOCAL_LIGHTS) {
        localLightCount += m2Renderer->gatherLocalLights(camera->getPosition(),
            currentFrameData.localLightPosRadius + localLightCount,
            currentFrameData.localLightColorIntensity + localLightCount,
            MAX_LOCAL_LIGHTS - localLightCount);
    }
#ifdef WOWEE_PS4
    // The supplied run sent 49 local lights to every lit terrain/WMO/M2 pixel.
    // Keep the nearest eight; global zone/directional lighting is unaffected.
    localLightCount = nearestLocalLights(camera->getPosition(),
        currentFrameData.localLightPosRadius, currentFrameData.localLightColorIntensity,
        localLightCount, ps4budget::kMaxLocalLights);
#endif
    currentFrameData.localLightMeta = glm::ivec4(static_cast<int32_t>(localLightCount), 0, 0, 0);

    // What the local lights are actually doing, throttled to a line every few
    // seconds. These are gathered around the camera rather than the player, so
    // which ones are in the set changes as the view is orbited - and they are
    // the warm ones: braziers, torches, forges, lava. A warm cast that moves
    // with the camera and nothing else would look exactly like this, so it is
    // worth being able to read the count rather than reason about it.
    {
        static double lastLightLog = 0.0;
        if (localLightCount > 0 && (globalTime - lastLightLog) > 3.0) {
            lastLightLog = globalTime;
            const glm::vec4& c0 = currentFrameData.localLightColorIntensity[0];
            const glm::vec4& p0 = currentFrameData.localLightPosRadius[0];
            LOG_INFO("localLights: count=", localLightCount, " of ", MAX_LOCAL_LIGHTS,
                     " first rgb=(", c0.r, ",", c0.g, ",", c0.b, ") intensity=", c0.w,
                     " radius=", p0.w);
        }
    }

    // Player motion, consumed by water ripples and by the foliage brush in
    // m2.vert. Horizontal speed only: a fall shouldn't read as running.
    {
        const float dt = std::max(lastDeltaTime_, 0.0f);
        if (!playerMotionTracked_) {
            prevPlayerPos_ = characterPosition;
            playerWakePos_ = characterPosition;
            playerMotionTracked_ = true;
        }
        if (dt > 0.0f) {
            const glm::vec2 step(characterPosition.x - prevPlayerPos_.x,
                                 characterPosition.y - prevPlayerPos_.y);
            // A teleport is not a sprint. Anything past a gallop is discarded
            // rather than smoothed, or one map change flattens a whole field.
            constexpr float MAX_TRACKED_SPEED = 30.0f;
            const float rawSpeed = glm::length(step) / dt;
            playerSpeed_ = (rawSpeed > MAX_TRACKED_SPEED) ? 0.0f
                                                          : glm::mix(playerSpeed_, rawSpeed, 0.25f);

            // Exponential chase, framerate independent.
            constexpr float WAKE_TIME_CONSTANT = 0.30f;  // seconds of springback
            const float k = 1.0f - std::exp(-dt / WAKE_TIME_CONSTANT);
            playerWakePos_ += (characterPosition - playerWakePos_) * k;
            if (rawSpeed > MAX_TRACKED_SPEED) playerWakePos_ = characterPosition;
        }
        prevPlayerPos_ = characterPosition;
    }
    currentFrameData.playerPos = glm::vec4(characterPosition, playerSpeed_);
    currentFrameData.playerWake = glm::vec4(playerWakePos_, 0.0f);

    // Water ripple gate: swimming and actually moving.
    if (cameraController) {
        bool inWater = cameraController->isSwimming();
        bool moving = cameraController->isMoving();
        currentFrameData.fogParams.w = (inWater && moving) ? 1.0f : 0.0f;
    } else {
        currentFrameData.fogParams.w = 0.0f;
    }

    // Copy to current frame's mapped UBO
    uint32_t frame = vkCtx->getCurrentFrame();
    std::memcpy(perFrameUBOMapped[frame], &currentFrameData, sizeof(GPUPerFrameData));
}

bool Renderer::initialize(core::Window* win) {
    // Fixed stack buffer + the boot writer keep the last attempted subsystem
    // visible even if the normal C++ logger cannot allocate during bad_alloc.
    const auto checkpoint = [](const char* stage) {
#ifdef WOWEE_PS4
        const auto heap = platform::ps4::heapGrowthStats();
        const auto memory = platform::ps4::queryAvailableCpuMemory();
        char text[320];
        std::snprintf(text, sizeof(text),
            "renderer init: %s; flexibleBytes=%zu measured=%d arenaMappedCumulative=%zu extensions=%zu mappingFailures=%zu",
            stage, memory.bytes, int(memory.measured), heap.mappedBytes,
            heap.extensions, heap.mappingFailures);
        platform::ps4::reportBootStage(text);
#else
        (void)stage;
#endif
    };
    checkpoint("camera/settings");
    window = win;
    vkCtx = win->getVkContext();
    deferredWorldInitEnabled_ = core::envFlagEnabled("WOWEE_DEFER_WORLD_SYSTEMS", true);
    LOG_INFO("Initializing renderer (Vulkan)");

    // Create camera (in front of Stormwind gate, looking north)
    camera = std::make_unique<Camera>();
    camera->setPosition(glm::vec3(-8900.0f, -170.0f, 150.0f));
    camera->setRotation(0.0f, -5.0f);
    camera->setAspectRatio(window->getAspectRatio());
    camera->setFov(60.0f);

    // Create camera controller
    cameraController = std::make_unique<CameraController>(camera.get());
    cameraController->setUseWoWSpeed(true);  // Use realistic WoW movement speed
    cameraController->setMouseSensitivity(0.15f);

    // Create performance HUD
    performanceHUD = std::make_unique<PerformanceHUD>();
    performanceHUD->setPosition(PerformanceHUD::Position::TOP_LEFT);

    // What the player last chose for shadow quality, before the resources that
    // bake it in are built. Read from the CVar file rather than waited for:
    // the interface that would normally hand it over does not load until well
    // after this, and by then the shadow map exists at whatever size it was
    // given here. See Renderer::SHADOW_MAP_SIZE.
    {
        // The top two levels are the same size on purpose, and it is worth
        // saying why before someone raises the last one to 8192 as an easy win
        // for modern hardware. Each level doubles the side, so it quadruples
        // the image: at 4096 a depth map is 64 MB and there are two of them,
        // one per frame in flight, which is 128 MB. 8192 would be 512 MB of
        // VRAM for shadows alone - not a step a machine that can run this is
        // certain to have spare, and the allocation failing at start-up is not
        // a path this renderer handles gently. setShadowMapSize clamps to 4096
        // for the same reason.
        //
        // Level 0 no longer means a 512 map. It means no casters at all - see
        // setShadowQuality - so the size it names is never filled and exists
        // only because the images are built unconditionally, the pass still
        // clears them, and the readers still sample them. 512 is the cheapest
        // thing to keep valid.
        //
        // On the console the top of the range is held at 1024 rather than
        // following the desktop ladder. What limits shadows there is fill
        // bandwidth rather than memory, one 1080p frame at a time, and the
        // frustum fit added in computeLightSpaceMatrix roughly halves the
        // world span the map covers - so 1024 now resolves about what 2048
        // resolved before it, at a quarter of the fill. Spending that back on
        // a larger map is the one change most likely to put this client under
        // 30 fps again.
#if defined(WOWEE_PS4)
        constexpr uint32_t kShadowSideForLevel[] = {512, 1024, 1024, 1024, 1024};
#else
        constexpr uint32_t kShadowSideForLevel[] = {512, 1024, 2048, 4096, 4096};
#endif
        // 4096 was the default, and the arithmetic above says what that costs:
        // 64 MB a map, two of them in flight, 128 MB of depth before anything
        // is drawn, refilled every frame. That is a lot to ask of a machine
        // nobody checked, and a good part of the reports of this client running
        // badly are hardware that was never going to carry it. 2048 is a
        // quarter of the fill and 32 MB for the pair, and the slider still
        // reaches the top for anyone who wants to spend it.
        //
        // A phone starts lower again: its GPU memory is the system's memory.
        //
        // The shipped level, and what it means, are in shadow_quality.hpp:
        // GetCVar answers a panel the player has never opened from the same
        // constant this reads, and the two disagreeing is a dropdown that shows
        // one thing while the world draws another.
        const int level = std::clamp(
            std::atoi(addons::storedCVarValue("extShadowQuality",
                                              kShadowQualityDefaultCVar).c_str()),
            0, kShadowQualityMaxLevel);
        setShadowMapSize(kShadowSideForLevel[level]);
        setShadowQuality(level);
    }

    // The scope is the value the player logged in with. Moving the control
    // afterwards writes the CVar store and nothing else, so without this the
    // dropdown did nothing until the next run - and it does not need a restart
    // to mean something, because the shadow pass reads the scope every frame.
    // The map's own resolution genuinely does need one, which is why only the
    // scope is routed here.
    //
    // Volumetric sunlight reuses the world's depth and shadow map. It is an
    // optional enhancement with its own bounded quality setting, independent
    // of the original Light.dbc sky and ordinary surface lighting.
    renderSettingSinks().setShadowQuality = [this](int level) { setShadowQuality(level); };
    renderSettingSinks().setVolumetricQuality = [this](int level) {
        if (postProcessPipeline_) postProcessPipeline_->setVolumetricQuality(level);
    };
    renderSettingSinks().setVolumetricFogIntensity = [this](float intensity) {
        if (postProcessPipeline_) postProcessPipeline_->setVolumetricFogIntensity(intensity);
    };
    renderSettingSinks().setVolumetricRaysEnabled = [this](bool value) {
        if (postProcessPipeline_) postProcessPipeline_->setVolumetricRaysEnabled(value);
    };
    renderSettingSinks().setVolumetricFogEnabled = [this](bool value) {
        if (postProcessPipeline_) postProcessPipeline_->setVolumetricFogEnabled(value);
    };
    renderSettingSinks().setBloomEnabled = [this](bool value) {
        if (postProcessPipeline_) postProcessPipeline_->setBloomEnabled(value);
    };
    renderSettingSinks().setBloomIntensity = [this](float value) {
        if (postProcessPipeline_) postProcessPipeline_->setBloomIntensity(value);
    };
    renderSettingSinks().setVolumetricIntensity = [this](float intensity) {
        if (postProcessPipeline_) postProcessPipeline_->setVolumetricIntensity(intensity);
    };
    renderSettingSinks().setVolumetricDebug = [this](int mode) {
        if (postProcessPipeline_) postProcessPipeline_->setVolumetricDebug(mode);
    };

    // Create per-frame UBO and descriptor sets
    checkpoint("per-frame resources");
    if (!createPerFrameResources()) {
        LOG_ERROR("Failed to create per-frame Vulkan resources");
        return false;
    }

    // Initialize Vulkan sub-renderers (Phase 3)

    // Sky system (owns skybox, starfield, celestial, clouds, lens flare)
    checkpoint("sky");
    skySystem = std::make_unique<SkySystem>();
    if (!skySystem->initialize(vkCtx, perFrameSetLayout)) {
        LOG_ERROR("Failed to initialize sky system");
        return false;
    }
    // Expose sub-components via renderer accessors
    skybox = nullptr;  // Owned by skySystem; access via skySystem->getSkybox()
    celestial = nullptr;
    starField = nullptr;
    clouds = nullptr;
    lensFlare = nullptr;

    checkpoint("weather");
    weather = std::make_unique<Weather>();
    if (!weather->initialize(vkCtx, perFrameSetLayout))
        LOG_WARNING("Weather effect initialization failed (non-fatal)");

    checkpoint("lightning");
    lightning = std::make_unique<Lightning>();
    if (!lightning->initialize(vkCtx, perFrameSetLayout))
        LOG_WARNING("Lightning effect initialization failed (non-fatal)");

    checkpoint("channel beams"); // P19
    channelBeams = std::make_unique<ChannelBeams>();
    if (!channelBeams->initialize(vkCtx, perFrameSetLayout)) {
        LOG_WARNING("Channel beam initialization failed (non-fatal)");
        channelBeams.reset();
    }

    checkpoint("swim");
    swimEffects = std::make_unique<SwimEffects>();
    syncSwimEffectsTargetPass();
    if (!swimEffects->initialize(vkCtx, perFrameSetLayout))
        LOG_WARNING("Swim effect initialization failed (non-fatal)");

    checkpoint("mount dust");
    mountDust = std::make_unique<MountDust>();
    if (!mountDust->initialize(vkCtx, perFrameSetLayout))
        LOG_WARNING("Mount dust effect initialization failed (non-fatal)");

    checkpoint("charge");
    chargeEffect = std::make_unique<ChargeEffect>();
    if (!chargeEffect->initialize(vkCtx, perFrameSetLayout))
        LOG_WARNING("Charge effect initialization failed (non-fatal)");

    checkpoint("level up");
    levelUpEffect = std::make_unique<LevelUpEffect>();

    // Non-fatal like the effects above: a device that cannot build the compute
    // pipeline still gets everything else, and isReady() gates both call sites.
    checkpoint("grass");
    grassRenderer_ = std::make_unique<GrassRenderer>();
    if (!grassRenderer_->initialize(vkCtx, perFrameSetLayout))
        LOG_WARNING("Grass renderer initialization failed (non-fatal)");
    // The distance setting may have been applied before this existed.
    grassRenderer_->setCullDistance(grassDistance_);

    checkpoint("quest markers");
    questMarkerRenderer = std::make_unique<QuestMarkerRenderer>();
    checkpoint("footprints");
    footprintRenderer = std::make_unique<FootprintRenderer>();

    LOG_INFO("Vulkan sub-renderers initialized (Phase 3)");

    // LightingManager doesn't use GL - initialize for data-only use
    checkpoint("lighting");
    lightingManager = std::make_unique<LightingManager>();
    auto* assetManager = core::Application::getInstance().getAssetManager();

    // Create zone manager; enrich music paths from DBC if available
    checkpoint("zone database");
    zoneManager = std::make_unique<game::ZoneManager>();
    zoneManager->initialize();
    if (assetManager) {
        zoneManager->enrichFromDBC(assetManager);
    }

    // Audio is now owned by AudioCoordinator (created by Application).
    // Renderer receives AudioCoordinator* via setAudioCoordinator().

    // Create secondary command buffer resources for multithreaded rendering.
    //
    // Not on PS4: ps4_vulkan's vkCmdExecuteCommands copies each secondary's
    // raw PM4 stream into the primary's without honoring
    // VkCommandBufferInheritanceInfo (documented as a known limitation in
    // its own source, vk_ps4_command.c). Multithreaded rendering records
    // its per-object-type secondaries expecting the primary's active render
    // pass/framebuffer to carry over by inheritance; without that, hardware
    // testing showed the very first submitted frame hangs the GPU for the
    // full 5-second fence timeout and takes the whole device down
    // (VK_ERROR_DEVICE_LOST) rather than rendering or failing cleanly. The
    // single-threaded fallback below is the same one already used when
    // secondary buffer allocation itself fails on any platform.
#if defined(__ORBIS__) || defined(PS4) || defined(WOWEE_PS4)
    LOG_INFO("PS4: multithreaded rendering disabled (ps4_vulkan does not "
             "implement secondary command buffer render-pass inheritance)");
#else
    if (!createSecondaryCommandResources()) {
        LOG_WARNING("Failed to create secondary command buffers - falling back to single-threaded rendering");
    }
#endif

    // Create PostProcessPipeline (§4.3 - owns FSR/FXAA/FSR2/FSR3/brightness)
    checkpoint("post process");
    postProcessPipeline_ = std::make_unique<PostProcessPipeline>();
    postProcessPipeline_->initialize(vkCtx);
    postProcessPipeline_->setVolumetricQuality(std::atoi(
        addons::storedCVarValue("extVolumetricQuality", rendering::kVolumetricQualityDefaultCVar).c_str()));
    postProcessPipeline_->setVolumetricFogIntensity(std::atof(
        addons::storedCVarValue("extVolumetricFogIntensity", "0.35").c_str()));
    postProcessPipeline_->setVolumetricRaysEnabled(std::atoi(addons::storedCVarValue("extVolumetricRaysEnabled", "1").c_str()) != 0);
    postProcessPipeline_->setVolumetricFogEnabled(std::atoi(addons::storedCVarValue("extVolumetricFogEnabled", "1").c_str()) != 0);
    postProcessPipeline_->setBloomEnabled(std::atoi(addons::storedCVarValue("extBloomEnabled", "1").c_str()) != 0);
    postProcessPipeline_->setBloomIntensity(std::atof(addons::storedCVarValue("extBloomIntensity", "0.25").c_str()));
    postProcessPipeline_->setVolumetricIntensity(std::atof(
        addons::storedCVarValue("extVolumetricIntensity", "1.35").c_str()));
    postProcessPipeline_->setVolumetricDebug(std::atoi(
        addons::storedCVarValue("extVolumetricDebug", "0").c_str()));


    // Create render graph and register virtual resources
    checkpoint("render graph");
    renderGraph_ = std::make_unique<RenderGraph>();

    // Create overlay system (selection circle + fullscreen overlay)
    checkpoint("overlay");
    overlaySystem_ = std::make_unique<OverlaySystem>(vkCtx);
    renderGraph_->registerResource("shadow_depth");
    renderGraph_->registerResource("reflection_texture");
    renderGraph_->registerResource("scene_color");
    renderGraph_->registerResource("scene_depth");
    renderGraph_->registerResource("final_image");

    checkpoint("complete");
    LOG_INFO("Renderer initialized");
    return true;
}

void Renderer::shutdown() {
    if (terrainManager) terrainManager->stopWorkers();
    if (vkCtx && !vkCtx->isDeviceLost() && !vkCtx->waitIdleAndDrainCleanup("renderer shutdown"))
        LOG_WARNING("[SESSION_RESET] GPU drain failed during renderer destruction");
    destroySecondaryCommandResources();

    LOG_DEBUG("Renderer::shutdown - terrainManager stopWorkers...");
    if (terrainManager) {
        terrainManager->stopWorkers();
        LOG_DEBUG("Renderer::shutdown - terrainManager reset...");
        terrainManager.reset();
    }

    LOG_DEBUG("Renderer::shutdown - terrainRenderer...");
    if (terrainRenderer) {
        terrainRenderer->shutdown();
        terrainRenderer.reset();
    }

    LOG_DEBUG("Renderer::shutdown - waterRenderer...");
    if (waterRenderer) {
        waterRenderer->shutdown();
        waterRenderer.reset();
    }

    LOG_DEBUG("Renderer::shutdown - minimap...");
    if (minimap) {
        minimap->shutdown();
        minimap.reset();
    }

    LOG_DEBUG("Renderer::shutdown - worldMap...");
    if (worldMap) {
        worldMap->shutdown();
        worldMap.reset();
    }

    LOG_DEBUG("Renderer::shutdown - skySystem...");
    if (skySystem) {
        skySystem->shutdown();
        skySystem.reset();
    }

    // Individual sky components are owned by skySystem; just null the aliases
    skybox = nullptr;
    celestial = nullptr;
    starField = nullptr;
    clouds = nullptr;
    lensFlare = nullptr;

    if (weather) {
        weather.reset();
    }

    if (lightning) {
        lightning->shutdown();
        lightning.reset();
    }
    if (channelBeams) { channelBeams->shutdown(); channelBeams.reset(); } // P19

    if (swimEffects) {
        swimEffects->shutdown();
        swimEffects.reset();
    }

    if (footprintRenderer) {
        footprintRenderer->shutdown();
        footprintRenderer.reset();
    }

    // Dependents must release references/instances before the renderers they use.
    animationController_.reset();
    levelUpEffect.reset();
    if (chargeEffect) { chargeEffect->shutdown(); chargeEffect.reset(); }
    if (mountDust) { mountDust->shutdown(); mountDust.reset(); }
    if (questMarkerRenderer) { questMarkerRenderer->shutdown(); questMarkerRenderer.reset(); }
    lightingManager.reset();
    activePreviews_.clear();

    LOG_DEBUG("Renderer::shutdown - characterRenderer...");
    if (characterRenderer) {
        characterRenderer->shutdown();
        characterRenderer.reset();
    }

    // Shutdown AnimationController before renderers it references (§4.2)
    animationController_.reset();

    LOG_DEBUG("Renderer::shutdown - wmoRenderer...");
    if (wmoRenderer) {
        wmoRenderer->shutdown();
        wmoRenderer.reset();
    }

    // Shutdown SpellVisualSystem before M2Renderer (it holds M2Renderer pointer) (§4.4)
    if (spellVisualSystem_) {
        spellVisualSystem_->shutdown();
        spellVisualSystem_.reset();
    }

    if (grassRenderer_) {
        // The whole session in one line, at the end where the bounded log
        // cannot rotate it away before anyone reads it.
        if (grassRebuilds_ > 0) {
            LOG_INFO("Grass session: ", grassRebuilds_, " rebuilds, last population ",
                     grassLastCount_, " blades, ", grassProfiles_.size(),
                     " profiles derived, worst generate ",
                     static_cast<int>(grassWorstGenerateMs_), "ms");
        }
        grassRenderer_->shutdown();
        grassRenderer_.reset();
    }

    LOG_DEBUG("Renderer::shutdown - m2Renderer...");
    if (hizSystem_) {
        hizSystem_->shutdown();
        hizSystem_.reset();
    }
    if (m2Renderer) {
        m2Renderer->shutdown();
        m2Renderer.reset();
    }
    if (skyboxModelRenderer_) {
        skyboxModelRenderer_->shutdown();
        skyboxModelRenderer_.reset();
        skyboxModelInstanceId_ = 0;
        skyboxModelPath_.clear();
    }

    // Audio shutdown is handled by AudioCoordinator (owned by Application).
    audioCoordinator_ = nullptr;

    // Cleanup selection circle + overlay resources
    if (overlaySystem_) {
        overlaySystem_->cleanup();
        overlaySystem_.reset();
    }

    // The live graphics CVar captured `this`. Logging out tears the renderer
    // down and builds a new one, and a SetCVar arriving in the gap - the
    // options panel replays its stored values whenever the interface reloads -
    // would otherwise call into the one that is gone.
    renderSettingSinks() = {};

    // Shutdown post-process pipeline (FSR/FXAA/FSR2 resources) (§4.3)
    if (postProcessPipeline_) {
        postProcessPipeline_->shutdown();
        postProcessPipeline_.reset();
    }

    // Destroy render graph
    renderGraph_.reset();

    destroyPerFrameResources();

    zoneManager.reset();

    performanceHUD.reset();
    cameraController.reset();
    camera.reset();

    LOG_INFO("Renderer shutdown");
}

void Renderer::registerPreview(CharacterPreview* preview) {
    if (!preview) return;
    auto it = std::find(activePreviews_.begin(), activePreviews_.end(), preview);
    if (it == activePreviews_.end()) {
        activePreviews_.push_back(preview);
    }
}

void Renderer::unregisterPreview(CharacterPreview* preview) {
    auto it = std::find(activePreviews_.begin(), activePreviews_.end(), preview);
    if (it != activePreviews_.end()) {
        activePreviews_.erase(it);
    }
}

void Renderer::setWaterRefractionEnabled(bool /*enabled*/) {
    // Always on. Kept as a call rather than deleted because saved settings and
    // the CVar bridge still reach it, and a config written before this that says
    // 0 should not be able to turn it off again.
    if (waterRenderer) waterRenderer->setRefractionEnabled(true);
}
void Renderer::setMsaaSamples(VkSampleCountFlagBits samples) {
    if (!vkCtx) return;

    // FSR2 requires non-MSAA render pass - block MSAA changes while FSR2 is active
    if (postProcessPipeline_ && postProcessPipeline_->isFsr2BlockingMsaa() && samples > VK_SAMPLE_COUNT_1_BIT) return;

    // Clamp to device maximum
    VkSampleCountFlagBits maxSamples = vkCtx->getMaxUsableSampleCount();
    if (samples > maxSamples) samples = maxSamples;

    if (samples == vkCtx->getMsaaSamples()) return;

    // Defer to between frames - cannot destroy render pass/framebuffers mid-frame
    pendingMsaaSamples_ = samples;
    msaaChangePending_ = true;
}

void Renderer::applyMsaaChange() {
    VkSampleCountFlagBits samples = pendingMsaaSamples_;
    msaaChangePending_ = false;

    // FSR2 requires non-MSAA render pass - if FSR2 was enabled after the MSAA
    // change was queued (startup race), force 1x to avoid framebuffer mismatch.
    if (samples > VK_SAMPLE_COUNT_1_BIT &&
        postProcessPipeline_ && postProcessPipeline_->isFsr2BlockingMsaa()) {
        samples = VK_SAMPLE_COUNT_1_BIT;
    }

    VkSampleCountFlagBits current = vkCtx->getMsaaSamples();
    if (samples == current) return;

    // Single GPU wait - all subsequent operations are CPU-side object creation
    vkDeviceWaitIdle(vkCtx->getDevice());

    // Set new MSAA and recreate swapchain (render pass, depth, MSAA image, framebuffers)
    vkCtx->setMsaaSamples(samples);
    if (!vkCtx->recreateSwapchain(window->getWidth(), window->getHeight())) {
        LOG_ERROR("MSAA change failed - reverting to 1x");
        vkCtx->setMsaaSamples(VK_SAMPLE_COUNT_1_BIT);
        if (!vkCtx->recreateSwapchain(window->getWidth(), window->getHeight())) return;
    }

    // Recreate all sub-renderer pipelines (they embed sample count from render pass)
    if (terrainRenderer) terrainRenderer->recreatePipelines();
    if (grassRenderer_) grassRenderer_->recreatePipelines();
    if (waterRenderer) {
        waterRenderer->recreatePipelines();
        // Under MSAA the water draws single-sampled in its own pass, after the
        // scene has resolved - it is a large alpha-blended surface whose edges
        // MSAA does nothing for, and drawing it there also keeps it out of its
        // own refraction copy.
        waterRenderer->destroyWater1xResources();
        setupWater1xPass();
    }
    if (wmoRenderer) wmoRenderer->recreatePipelines();
    if (m2Renderer) m2Renderer->recreatePipelines();
    if (skyboxModelRenderer_) skyboxModelRenderer_->recreatePipelines();
    if (characterRenderer) characterRenderer->recreatePipelines();
    if (questMarkerRenderer) questMarkerRenderer->recreatePipelines();
    if (footprintRenderer) footprintRenderer->recreatePipelines();
    if (weather) weather->recreatePipelines();
    if (lightning) lightning->recreatePipelines();
    if (channelBeams) channelBeams->recreatePipelines(); // P19
    if (swimEffects) {
        syncSwimEffectsTargetPass();
        swimEffects->recreatePipelines();
    }
    if (mountDust) mountDust->recreatePipelines();
    if (chargeEffect) chargeEffect->recreatePipelines();

    // Sky system sub-renderers
    if (skySystem) {
        if (auto* sb = skySystem->getSkybox()) sb->recreatePipelines();
        if (auto* sf = skySystem->getStarField()) sf->recreatePipelines();
        if (auto* ce = skySystem->getCelestial()) ce->recreatePipelines();
        if (auto* cl = skySystem->getClouds()) cl->recreatePipelines();
        if (auto* lf = skySystem->getLensFlare()) lf->recreatePipelines();
    }

    if (minimap) {
        // After syncSwimEffectsTargetPass above, which is what decides the pass
        // this is built against.
        minimap->recreatePipelines();
    }

    // Resize HiZ pyramid (depth format/MSAA may have changed)
    if (hizSystem_) {
        auto ext = vkCtx->getSwapchainExtent();
        if (!hizSystem_->resize(ext.width, ext.height)) {
            LOG_WARNING("HiZ resize failed after MSAA change");
            if (m2Renderer) m2Renderer->setHiZSystem(nullptr);
            hizSystem_->shutdown();
            hizSystem_.reset();
        }
    }

    // Selection circle + overlay + FSR use lazy init, just destroy them
    if (overlaySystem_) overlaySystem_->recreatePipelines();
    if (postProcessPipeline_) postProcessPipeline_->destroyAllResources(); // Will be lazily recreated in beginFrame()

    // ImGui is deliberately not restarted here.
    //
    // It always initialises at one sample into the overlay pass, which is
    // itself always single-sampled and depends only on the swapchain format -
    // so a change of scene anti-aliasing does not change anything ImGui built.
    // Recreating the swapchain produces a new overlay pass handle, but a
    // structurally identical one, and Vulkan requires a pipeline's render pass
    // to be compatible rather than the same object.
    //
    // Tearing the backend down destroyed its descriptor pool, and every UI
    // texture in the client - item and spell icons, raid icons, the talent
    // background, the world map layers, the widget renderer - holds a
    // descriptor set allocated from it. Nothing was told, so the next frame
    // drew with freed descriptors and the GPU was reset: the log shows the
    // swapchain and pipelines rebuilt, then the fence wait failing with
    // VK_ERROR_DEVICE_LOST a fraction of a second later. Applying a saved
    // anti-aliasing setting at startup made that look like a crash on launch.

}

void Renderer::beginFrame() {
#ifdef WOWEE_PS4
    // CPU wall-time stages, deliberately not labelled as GPU timings. Only
    // completed beginFrame calls join a window; skipped acquisitions do not.
    using BeginClock = std::chrono::steady_clock;
    const auto beginTimingStart = BeginClock::now();
    auto beginTimingMark = beginTimingStart;
    double beginStages[9]{};
    auto markBeginStage = [&](unsigned stage) {
        const auto now = BeginClock::now();
        beginStages[stage] = std::chrono::duration<double, std::milli>(now - beginTimingMark).count();
        beginTimingMark = now;
    };
#endif
    minimapOverlayPending_ = false;
    minimapOverlayGameHandler_ = nullptr;
    ZoneScopedN("Renderer::beginFrame");
    currentCmd = VK_NULL_HANDLE;
#ifdef WOWEE_PS4
    shadowDepthRecorded_ = false;
#endif
    if (!vkCtx) return;
    if (vkCtx->isDeviceLost()) return;

    // Apply deferred MSAA change between frames (before any rendering state is used)
    if (msaaChangePending_ && !vkCtx->hasAcquiredFrameImage()) {
        applyMsaaChange();
        // Successful swapchain recreation resets frame ownership itself.
        // A failed recreation must not allocate another set of sync objects.
        if (vkCtx->isDeviceLost()) return;
    }

    // Retire finished upload batches every frame.
    //
    // This was polled only from the terrain manager, so batches submitted by
    // anything else retired only while terrain happened to be streaming. A
    // rebuild reported 1423 submitted against 1241 retired - 182 outstanding,
    // each holding a fence, a command buffer and its staging buffers. With
    // FrameXML uploading hundreds of textures the backlog is much larger than
    // it was, and nothing bounded it.
    if (vkCtx) vkCtx->pollUploadBatches();

    // Handle swapchain recreation if needed
    if (vkCtx->isSwapchainDirty()) {
        // Skip recreation while window is minimized (0×0 extent is a Vulkan spec violation)
        if (window->getWidth() == 0 || window->getHeight() == 0) return;
        // A failed VideoOut rebuild has no usable extent/views. Rebuilding
        // water/FXAA after that failure allocated replacements every frame
        // until the CPU heap failed, hiding the original recording error.
        if (!vkCtx->recreateSwapchain(window->getWidth(), window->getHeight())) return;
        // Rebuild water resources that reference swapchain extent/views
        if (waterRenderer) {
            waterRenderer->recreatePipelines();
            waterRenderer->destroyWater1xResources();
            setupWater1xPass();
        }
        // Recreate post-process resources for new swapchain dimensions
        if (postProcessPipeline_) postProcessPipeline_->handleSwapchainResize();
        // Resize HiZ depth pyramid for new swapchain dimensions
        if (hizSystem_) {
            auto ext = vkCtx->getSwapchainExtent();
            if (!hizSystem_->resize(ext.width, ext.height)) {
                LOG_WARNING("HiZ resize failed - disabling occlusion culling");
                if (m2Renderer) m2Renderer->setHiZSystem(nullptr);
                hizSystem_->shutdown();
                hizSystem_.reset();
            }
        }
    }

    // Only create resources against a successfully established swapchain.
    if (postProcessPipeline_) postProcessPipeline_->manageResources();
#ifdef WOWEE_PS4
    if (vkCtx->isDeviceLost()) return;
    // Match history to the actual scene target, including native fallback
    // after an offscreen allocation failure. Never resize during recording.
    if (waterRenderer) {
        waterRenderer->prepareSceneHistory(postProcessPipeline_
            ? postProcessPipeline_->getSceneRenderExtent()
            : vkCtx->getSwapchainExtent());
    }
    if (vkCtx->isDeviceLost()) return;
#endif

#ifdef WOWEE_PS4
    markBeginStage(0); // resource retirement/recreation and scene history
#endif
    // Acquire swapchain image and begin command buffer
    currentCmd = vkCtx->beginFrame(currentImageIndex);
    if (currentCmd == VK_NULL_HANDLE) {
        // Swapchain out of date, will retry next frame
        return;
    }

#ifdef WOWEE_PS4
    markBeginStage(1); // image acquire, slot fence, command reset
    // beginFrame has retired this slot's fence. Inspect its previous shadow
    // writes now, before any new pass can write the image. Never wait here.
    const uint32_t receiptFrame = vkCtx->getCurrentFrame();
    if (shadowDepthReceiptReady_[receiptFrame]) {
        shadowDepthReceiptReady_[receiptFrame] = false;
        const uint32_t receiptNumber = ++shadowDepthReceiptFrames_;
        if (receiptNumber <= 4u || receiptNumber % 300u == 0u) {
            for (uint32_t cascade = 0; cascade < 2; ++cascade) {
                const auto region = shadowAtlasRegion(SHADOW_MAP_SIZE, cascade);
                const VkRect2D rect{{static_cast<int32_t>(region.x), 0},
                                    {region.side, region.side}};
                VkPs4DepthInspection receipt{};
                const auto receiptStart = std::chrono::steady_clock::now();
                const VkResult inspected = vk_ps4_InspectRetiredDepthImage(
                    vkCtx->getDevice(), shadowDepthImage[receiptFrame], &rect, &receipt);
                const auto receiptUs = std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::steady_clock::now() - receiptStart).count();
                LOG_INFO("[SHADOW_DEPTH_RECEIPT] sequence=", receiptNumber,
                         " slot=", receiptFrame, " sampleUs=", receiptUs,
                         " cascade=", cascade, " result=", static_cast<int>(inspected),
                         " rejectReason=", receipt.rejectionReason,
                         " memoryType=", receipt.memoryTypeIndex,
                         " samples=", receipt.sampleCount, " finite=", receipt.finiteCount,
                         " nonClear=", receipt.nonClearCount, " invalid=", receipt.invalidCount,
                         " min=", receipt.minDepth, " max=", receipt.maxDepth,
                         " expectedPlayerDepth=", shadowDepthExpectedPlayer_[receiptFrame][cascade],
                         " quality=", shadowDepthReceiptQuality_[receiptFrame],
                         " castersEnabled=", shadowDepthReceiptCasters_[receiptFrame],
                         "; retired GPU image sample grid, not full coverage");
            }
        }
    }
#endif

#ifdef WOWEE_PS4
    markBeginStage(2); // periodic retired depth receipt
#endif
    // FSR2 jitter pattern (§4.3 - delegates to PostProcessPipeline)
    if (postProcessPipeline_ && camera) postProcessPipeline_->applyJitter(camera.get());

    // Compute fresh shadow matrix BEFORE UBO update so shaders get current-frame data.
    lightSpaceMatrix = computeLightSpaceMatrix();

    // Update per-frame UBO with current camera/lighting state
    updatePerFrameUBO();

#ifdef WOWEE_PS4
    markBeginStage(3); // jitter, light matrix and per-frame uniforms
#endif
    // ── Early compute: M2 frustum culling ──
    // beginFrame() has already waited for this frame slot's previous fence, so
    // its mapped visibility output is complete and safe for the CPU to reuse.
    // Read/invalidate that completed output, then record the next cull dispatch
    // directly into the normal frame command buffer. The old path submitted a
    // separate command buffer and synchronously waited on a fence every frame,
    // serializing CPU and GPU work solely to obtain same-frame cull results.
#ifndef WOWEE_PS4
    if (m2Renderer && camera && vkCtx) {
        uint32_t frame = vkCtx->getCurrentFrame();
        m2Renderer->invalidateCullOutput(frame);
        m2Renderer->dispatchCullCompute(currentCmd, frame, *camera);
    }
#else
    // PS4 render() deliberately ignores delayed GPU visibility and computes
    // current-camera visibility plus stable distance on the CPU. Its former
    // dispatch uploaded every instance and ran a compute job with no consumer.
    // Keep desktop GPU culling and PS4 visible geometry unchanged.
    markBeginStage(4);
#endif

    // Grass culls here too, for the same reason: a dispatch has to be recorded
    // outside a render pass. Unlike the M2 path nothing reads the result back -
    // the count it produces is consumed by the indirect draw on the GPU.
    if (grassRenderer_ && camera && vkCtx) {
        updateGrassPopulation();
        grassRenderer_->reportCullResult();
        grassRenderer_->dispatchCull(currentCmd, vkCtx->getCurrentFrame(), *camera,
                                     characterPosition);
    }

#ifdef WOWEE_PS4
    markBeginStage(5); // grass population and cull recording
#endif
    // --- Off-screen pre-passes ---
    // Build frame graph: registers pre-passes as graph nodes with dependencies.
    // compile() topologically sorts; execute() runs them with auto barriers.
    buildFrameGraph(nullptr);
#ifdef WOWEE_PS4
    markBeginStage(6); // graph construction only
#endif
    if (renderGraph_) {
        renderGraph_->execute(currentCmd);
    }

#ifdef WOWEE_PS4
    markBeginStage(7); // minimap, previews, shadows and reflection recording
#endif
    // --- Begin render pass ---
    // Select framebuffer: PP off-screen target or swapchain (§4.3 - PostProcessPipeline)
    VkRenderPassBeginInfo rpInfo{};
    rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rpInfo.renderPass = vkCtx->getImGuiRenderPass();

    VkExtent2D renderExtent;
    VkFramebuffer ppFB = postProcessPipeline_ ? postProcessPipeline_->getSceneFramebuffer() : VK_NULL_HANDLE;
    if (ppFB != VK_NULL_HANDLE) {
        rpInfo.framebuffer = ppFB;
        renderExtent = postProcessPipeline_->getSceneRenderExtent();
    } else {
        rpInfo.framebuffer = vkCtx->getSwapchainFramebuffers()[currentImageIndex];
        renderExtent = vkCtx->getSwapchainExtent();
    }
#if defined(__ORBIS__) || defined(PS4) || defined(WOWEE_PS4)
    {
        static bool loggedOnce = false;
        if (!loggedOnce) {
            loggedOnce = true;
            LOG_INFO("PS4: first scene pass: target=", (ppFB != VK_NULL_HANDLE ? "postprocess-offscreen" : "swapchain-direct"),
                     " extent=", renderExtent.width, "x", renderExtent.height,
                     " img=", currentImageIndex, " msaa=", (int)vkCtx->getMsaaSamples());
        }
    }
#endif

    rpInfo.renderArea.offset = {.x = 0, .y = 0};
    rpInfo.renderArea.extent = renderExtent;

    // Clear values must match attachment count: 2 (no MSAA), 3 (MSAA), or 4 (MSAA+depth resolve)
    VkClearValue clearValues[4]{};
    clearValues[0].color = {{0.0f, 0.0f, 0.0f, 1.0f}};
    clearValues[1].depthStencil = {.depth = 1.0f, .stencil = 0};
    clearValues[2].color = {{0.0f, 0.0f, 0.0f, 1.0f}};
    clearValues[3].depthStencil = {.depth = 1.0f, .stencil = 0};
    bool msaaOn = (vkCtx->getMsaaSamples() > VK_SAMPLE_COUNT_1_BIT);
    if (msaaOn) {
        bool depthRes = (vkCtx->getDepthResolveImageView() != VK_NULL_HANDLE);
        rpInfo.clearValueCount = depthRes ? 4 : 3;
    } else {
        rpInfo.clearValueCount = 2;
    }
    rpInfo.pClearValues = clearValues;

    // Cache render pass state for secondary command buffer inheritance
    activeRenderPass_ = rpInfo.renderPass;
    activeFramebuffer_ = rpInfo.framebuffer;
    activeRenderExtent_ = renderExtent;

    VkSubpassContents subpassMode = parallelRecordingEnabled_
        ? VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS
        : VK_SUBPASS_CONTENTS_INLINE;
    vkCmdBeginRenderPass(currentCmd, &rpInfo, subpassMode);

    if (!parallelRecordingEnabled_) {
        // Fallback: set dynamic viewport and scissor on primary (inline mode)
        VkViewport viewport{};
        viewport.width = static_cast<float>(renderExtent.width);
        viewport.height = static_cast<float>(renderExtent.height);
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(currentCmd, 0, 1, &viewport);

        VkRect2D scissor{};
        scissor.extent = renderExtent;
        vkCmdSetScissor(currentCmd, 0, 1, &scissor);
    }
#ifdef WOWEE_PS4
    markBeginStage(8); // scene render-pass setup/recording
    struct BeginWindow {
        double sums[9]{};
        double total = 0.0;
        uint32_t frames = 0;
        BeginClock::time_point start = BeginClock::now();
    };
    static BeginWindow beginWindow;
    for (unsigned i = 0; i < 9; ++i) beginWindow.sums[i] += beginStages[i];
    beginWindow.total += std::chrono::duration<double, std::milli>(BeginClock::now() - beginTimingStart).count();
    ++beginWindow.frames;
    if (BeginClock::now() - beginWindow.start >= std::chrono::seconds(5)) {
        const double n = static_cast<double>(beginWindow.frames);
        LOG_INFO("[BEGIN_FRAME_CPU] frames=", beginWindow.frames,
                 " totalMeanMs=", beginWindow.total / n,
                 " resourcesMeanMs=", beginWindow.sums[0] / n,
                 " acquireMeanMs=", beginWindow.sums[1] / n,
                 " depthReceiptMeanMs=", beginWindow.sums[2] / n,
                 " uniformsMeanMs=", beginWindow.sums[3] / n,
                 " m2CullMeanMs=", beginWindow.sums[4] / n,
                 " grassMeanMs=", beginWindow.sums[5] / n,
                 " graphBuildMeanMs=", beginWindow.sums[6] / n,
                 " prepassesMeanMs=", beginWindow.sums[7] / n,
                 " sceneBeginMeanMs=", beginWindow.sums[8] / n,
                 " m2CullPolicy=current-camera-cpu gpuCullDispatch=0 gpuTimingValid=0");
        beginWindow = BeginWindow{};
    }
#endif
}

void Renderer::endFrame() {
    ZoneScopedN("Renderer::endFrame");
    if (!vkCtx || currentCmd == VK_NULL_HANDLE) return;

    logViewDistanceDiag();

    // Post-process execution (§4.3 - delegates to PostProcessPipeline). Whether
    // it swapped the scene pass for an INLINE one no longer matters to the
    // caller: the UI is drawn in the overlay pass, which this function opens
    // itself once whichever pass is current has been closed.
    if (postProcessPipeline_) {
        const uint32_t frame = vkCtx->getCurrentFrame();
        bool cameraSubmerged = false;
        if (waterRenderer && camera) {
            const glm::vec3 eye = camera->getPosition();
            auto sample = waterRenderer->getNearestWaterSampleAt(eye.x, eye.y, eye.z);
            if (sample && cameraIndoors_ && !sample->fromWmo()) sample.reset();
            cameraSubmerged = sample && eye.z < sample->height - 0.1f;
        }
        const bool inspectSurfaceShadow = postProcessPipeline_->getVolumetricDebug() == 4;
        const auto volumeEligibility = volumetricEligibility(cameraSubmerged,
            shadowsEnabled, shadowQuality_, shadowDepthView[frame] != VK_NULL_HANDLE &&
                shadowDepthLayout_[frame] == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        const float fogGround = terrainManager ? terrainManager->getHeightAt(characterPosition.x, characterPosition.y).value_or(characterPosition.z) : characterPosition.z;
        postProcessPipeline_->setVolumetricFogEnvironment(glm::vec3(currentFrameData.fogColor),
            fogGround, lastDeltaTime_);
        // Floating structures (including Acherus) sit far above the ADT
        // ground. Reduce only the added shafts there, not authored surface
        // light or the globally halved sun/moon exposure. A missing terrain
        // height resolves to player height above, so streaming cannot darken
        // the image merely because a tile is unavailable.
        const float elevation = characterPosition.z - fogGround;
        const float elevatedBlend = glm::smoothstep(20.0f, 50.0f, elevation);
        const float sourceAbove = glm::smoothstep(-0.05f, 0.0f, -currentFrameData.lightDir.z);
        float localShaftScale = 1.0f - 0.30f * elevatedBlend * sourceAbove;
        // The camera-to-sun probe controls lens flare only. Shafts integrate
        // light against the two shadow maps up to each pixel's own surface.
        // A gate post covering the disk must not extinguish the adjacent gaps.
        postProcessPipeline_->setVolumetricLighting(lightSpaceMatrix, nearLightSpaceMatrix_,
            glm::vec3(currentFrameData.lightDir), glm::vec3(currentFrameData.lightColor) * localShaftScale,
            shadowDepthView[frame], volumeEligibility.allowed && !inspectSurfaceShadow,
            inspectSurfaceShadow ? "surface-shadow-inspection" : volumeEligibility.reason);
        postProcessPipeline_->executePostProcessing(
            currentCmd, currentImageIndex, camera.get(), lastDeltaTime_);
    }

    // The scene is complete: close its pass so the water refraction copy can run
    // (a copy is illegal inside a render pass), then draw the UI in the overlay
    // pass. Capturing after the UI instead is what refracted the interface into
    // the water. The overlay pass is single-sampled and colour-only, which is
    // also why the UI costs the same here whatever MSAA the scene uses.
    vkCmdEndRenderPass(currentCmd);
    if (postProcessPipeline_) postProcessPipeline_->finishVolumetricFrame(currentCmd);

    // Only when water could not be moved out of the scene pass (MSAA). Otherwise
    // renderWorld already took the copy at the one point in the frame where the
    // scene is finished but the water is not yet over it; copying again here
    // would replace that with an image containing the water.
    if (!waterDrawsInContinuePass()
        && waterRenderer && waterRenderer->isRefractionEnabled() && waterRenderer->hasSurfaces()
        && currentImageIndex < vkCtx->getSwapchainImages().size()) {
        waterRenderer->captureSceneHistory(
            currentCmd,
            vkCtx->getSwapchainImages()[currentImageIndex],
            vkCtx->getDepthCopySourceImage(),
            vkCtx->getSwapchainExtent(),
            vkCtx->isDepthCopySourceMsaa(),
            vkCtx->getCurrentFrame());
    }

    const auto& overlayFbs = vkCtx->getOverlayFramebuffers();
    if (vkCtx->getOverlayRenderPass() != VK_NULL_HANDLE && currentImageIndex < overlayFbs.size()) {
        VkRenderPassBeginInfo overlayRp{};
        overlayRp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        overlayRp.renderPass = vkCtx->getOverlayRenderPass();
        overlayRp.framebuffer = overlayFbs[currentImageIndex];
        overlayRp.renderArea.extent = vkCtx->getSwapchainExtent();
        vkCmdBeginRenderPass(currentCmd, &overlayRp, VK_SUBPASS_CONTENTS_INLINE);

        VkExtent2D ext = vkCtx->getSwapchainExtent();
        VkViewport vp{};
        vp.width = static_cast<float>(ext.width);
        vp.height = static_cast<float>(ext.height);
        vp.maxDepth = 1.0f;
        vkCmdSetViewport(currentCmd, 0, 1, &vp);
        VkRect2D sc{};
        sc.extent = ext;
        vkCmdSetScissor(currentCmd, 0, 1, &sc);

#if defined(__ORBIS__) || defined(PS4) || defined(WOWEE_PS4)
        // Keep the fullscreen diagnostic opt-in: it replaces the scene's
        // pixels and must never obscure the real client in normal play.
        static const bool drawDiagnostic = [] {
            const char* value = std::getenv("WOWEE_PS4_DEBUG_SOLID");
            return value && std::strcmp(value, "1") == 0;
        }();
        if (drawDiagnostic) vkCtx->ps4DebugSolidDraw(currentCmd);
#endif

        // ImGui's pipelines are built against the overlay pass, so it always
        // records inline here rather than into a scene-pass secondary buffer.
#if defined(__ORBIS__) || defined(PS4) || defined(WOWEE_PS4)
        {
            static bool loggedOnce = false;
            if (!loggedOnce) {
                loggedOnce = true;
                ImDrawData* dd = ImGui::GetDrawData();
                LOG_INFO("PS4: first overlay draw data: lists=", dd ? dd->CmdListsCount : -1,
                         " vtx=", dd ? dd->TotalVtxCount : -1,
                         " idx=", dd ? dd->TotalIdxCount : -1,
                         " valid=", dd ? dd->Valid : false,
                         " img=", currentImageIndex);
            }
        }
#endif
        // Native map pixels are HUD too: submit after world lighting/bloom,
        // before FrameXML/ImGui draws the border, markers and overlapping panels.
        if (minimapOverlayPending_) {
            renderMinimapOverlay(currentCmd, minimapOverlayGameHandler_);
            minimapOverlayPending_ = false;
            minimapOverlayGameHandler_ = nullptr;
        }
        ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), currentCmd);
        vkCmdEndRenderPass(currentCmd);
    } else {
        LOG_ERROR("Overlay render pass missing - UI not drawn this frame");
    }

    // Water now renders in the main pass (renderWorld), no separate 1x pass needed.

#if defined(__ORBIS__) || defined(PS4) || defined(WOWEE_PS4)
    // Black-screen investigation: the compute-shader test (writing directly
    // into the swapchain image's memory via an aliased storage buffer) is
    // parked for this round. It targets the exact same physical memory as
    // the overlay pass's CB writes and the new ps4DebugSolidDraw() above;
    // running both in the same frame would let whichever runs last clobber
    // the other's pixels, muddying which path actually produced what's on
    // screen. Re-enable once the minimal-draw result is in.
    // vkCtx->ps4DebugComputeDispatch(currentCmd, currentImageIndex);
#endif

    // Submit and present
#ifdef WOWEE_PS4
    const uint32_t submittedShadowSlot = vkCtx->getCurrentFrame();
    const uint64_t discardedBefore = vkCtx->getDiscardedFrameCount();
#endif
    vkCtx->endFrame(currentCmd, currentImageIndex);
#ifdef WOWEE_PS4
    shadowDepthReceiptReady_[submittedShadowSlot] = shadowDepthRecorded_ &&
        !vkCtx->isDeviceLost() && vkCtx->getDiscardedFrameCount() == discardedBefore;
    shadowDepthRecorded_ = false;
#endif
    currentCmd = VK_NULL_HANDLE;
    // close the frame's CPU-side cost counters (draws, binds, dispatches, uploads); the
    // performance HUD and the [WORLD_PERF] log line read the closed frame.
    RenderFrameCounterSink::instance().endFrame();
}

void Renderer::setCharacterFollow(uint32_t instanceId) {
    characterInstanceId = instanceId;
    if (cameraController && instanceId > 0) {
        cameraController->setFollowTarget(&characterPosition);
    }
    if (animationController_) animationController_->onCharacterFollow(instanceId);
}

bool Renderer::captureScreenshot(const std::string& outputPath) {
    if (!vkCtx) return false;

    VkDevice device     = vkCtx->getDevice();
    VmaAllocator alloc  = vkCtx->getAllocator();
    VkExtent2D extent   = vkCtx->getSwapchainExtent();
    const auto& images  = vkCtx->getSwapchainImages();

    if (images.empty() || currentImageIndex >= images.size()) return false;

    VkImage srcImage = images[currentImageIndex];
    uint32_t w = extent.width;
    uint32_t h = extent.height;
    VkDeviceSize bufSize = static_cast<VkDeviceSize>(w) * h * 4;

    // Stall GPU so the swapchain image is idle
    vkDeviceWaitIdle(device);

    // Create staging buffer
    VkBufferCreateInfo bufInfo{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bufInfo.size  = bufSize;
    bufInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;

    VmaAllocationCreateInfo allocCI{};
    allocCI.usage = VMA_MEMORY_USAGE_CPU_ONLY;

    VkBuffer stagingBuf = VK_NULL_HANDLE;
    VmaAllocation stagingAlloc = VK_NULL_HANDLE;
    if (trackedVmaCreateBuffer(alloc, &bufInfo, &allocCI, &stagingBuf, &stagingAlloc, nullptr) != VK_SUCCESS) {
        LOG_WARNING("Screenshot: failed to create staging buffer");
        return false;
    }

    // Record copy commands
    VkCommandBuffer cmd = vkCtx->beginSingleTimeCommands();

    // Transition swapchain image: PRESENT_SRC → TRANSFER_SRC
    VkImageMemoryBarrier2 toTransfer{.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    toTransfer.srcStageMask = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    toTransfer.dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT;
    toTransfer.srcAccessMask       = VK_ACCESS_MEMORY_READ_BIT;
    toTransfer.dstAccessMask       = VK_ACCESS_TRANSFER_READ_BIT;
    toTransfer.oldLayout           = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    toTransfer.newLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    toTransfer.image               = srcImage;
    toTransfer.subresourceRange    = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .baseMipLevel = 0, .levelCount = 1, .baseArrayLayer = 0, .layerCount = 1};
    VkDependencyInfo toTransferDep{.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    toTransferDep.dependencyFlags = 0;
    toTransferDep.imageMemoryBarrierCount = 1;
    toTransferDep.pImageMemoryBarriers = &toTransfer;
    cmdPipelineBarrier2(cmd, toTransferDep);

    // Copy image to buffer
    VkBufferImageCopy region{};
    region.imageSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .mipLevel = 0, .baseArrayLayer = 0, .layerCount = 1};
    region.imageExtent      = {.width = w, .height = h, .depth = 1};
    vkCmdCopyImageToBuffer(cmd, srcImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           stagingBuf, 1, &region);

    // Transition back: TRANSFER_SRC → PRESENT_SRC
    VkImageMemoryBarrier2 toPresent = toTransfer;
    toPresent.srcStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT;
    toPresent.dstStageMask = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    toPresent.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    toPresent.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
    toPresent.oldLayout     = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    toPresent.newLayout     = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    VkDependencyInfo toPresentDep{.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    toPresentDep.imageMemoryBarrierCount = 1;
    toPresentDep.pImageMemoryBarriers = &toPresent;
    cmdPipelineBarrier2(cmd, toPresentDep);

    vkCtx->endSingleTimeCommands(cmd);

    // Map and convert BGRA → RGBA
    void* mapped = nullptr;
    vmaMapMemory(alloc, stagingAlloc, &mapped);
    auto* pixels = static_cast<uint8_t*>(mapped);
    for (uint32_t i = 0; i < w * h; ++i) {
        std::swap(pixels[i * 4 + 0], pixels[i * 4 + 2]); // B ↔ R
    }

    // Ensure output directory exists
    std::filesystem::path outPath(outputPath);
    if (outPath.has_parent_path())
        std::filesystem::create_directories(outPath.parent_path());

    int ok = stbi_write_png(outputPath.c_str(),
                            static_cast<int>(w), static_cast<int>(h),
                            4, pixels, static_cast<int>(w * 4));

    vmaUnmapMemory(alloc, stagingAlloc);
    trackedVmaDestroyBuffer(alloc, stagingBuf, stagingAlloc);

    if (ok) {
        LOG_INFO("Screenshot saved: ", outputPath);
    } else {
        LOG_WARNING("Screenshot: stbi_write_png failed for ", outputPath);
    }
    return ok != 0;
}

void Renderer::resetCombatVisualState() {
    if (animationController_) animationController_->resetCombatVisualState();
    if (spellVisualSystem_) spellVisualSystem_->reset();
}

const std::string& Renderer::getCurrentZoneName() const {
    static const std::string empty;
    return audioCoordinator_ ? audioCoordinator_->getCurrentZoneName() : empty;
}

bool Renderer::ensureSkyboxModel() {
    skyboxMatchesLighting_ = false;
    // Which skybox model a place uses is Light.dbc's answer, not a map id:
    // LightParams names a LightSkybox row and LightSkybox names the model, and
    // getActiveSkyboxPath already walks that for whatever map the player is
    // on. This was restricted to Outland, so every other zone that defines one
    // - Tirisfal's night sky among them - fell back to the procedural sky.
    //
    // A zone that names no skybox leaves the path empty and is unaffected.
    // WOWEE_NO_SKY_M2=1 draws the procedural sky alone.
    //
    // There are two skies over the player - this client's own gradient dome and
    // the original client's sky model on top of it - and a report about the sky
    // cannot say which. Everything measurable about the model is right: the
    // lighting inputs behind it hold still, its clock advances at wall speed
    // with no restart, and the frame time beside it is steady. So the next
    // thing worth knowing is whether taking it away takes the fault with it,
    // and that is one bit that no amount of reading the code will supply.
    static const bool noSkyM2 = std::getenv("WOWEE_NO_SKY_M2") != nullptr;
    if (noSkyM2) return false;

    if (!skyboxModelRenderer_ || !lightingManager || !cachedAssetManager ||
        !camera) {
        return false;
    }

    std::string path = lightingManager->getActiveSkyboxPath();
    if (path.empty()) return false;
    std::replace(path.begin(), path.end(), '/', '\\');
    if (path == skyboxModelPath_) return skyboxMatchesLighting_ = (skyboxModelInstanceId_ != 0);
    if (failedSkyboxPaths_.count(path)) return false;

    // The sky that is up stays up until the next one is known to be loadable.
    //
    // This used to clear the renderer and blank the path before reading a
    // byte, so any path that did not resolve left no sky at all - and the
    // instance is dropped and rebuilt on every change, which restarts the
    // model's animation. While the active path was changing as the player
    // walked, that was a sky whose clouds kept jumping back to the start and
    // vanishing in between. The path churn is fixed in LightingManager; this
    // makes the swap itself atomic, so a failure costs nothing and the old sky
    // simply stays.
    std::vector<std::string> candidates{path};
    const size_t dot = path.find_last_of('.');
    if (dot == std::string::npos) {
        candidates.push_back(path + ".m2");
    } else {
        std::string ext = path.substr(dot);
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == ".mdx" || ext == ".mdl") candidates.push_back(path.substr(0, dot) + ".m2");
    }

    std::vector<uint8_t> modelData;
    std::string resolvedPath;
    for (const auto& candidate : candidates) {
        modelData = cachedAssetManager->readFileOptional(candidate);
        if (!modelData.empty()) {
            resolvedPath = candidate;
            break;
        }
    }
    if (modelData.empty()) {
        LOG_WARNING("Outland original skybox unavailable: ", path);
        failedSkyboxPaths_.insert(path);
        return false;
    }

    pipeline::M2Model model = pipeline::M2Loader::load(modelData);
    model.name = resolvedPath + "#original-sky";
    const std::string skinPath = pipeline::skinPathForM2(resolvedPath);
    auto skinData = cachedAssetManager->readFileOptional(skinPath);
    if (!skinData.empty() && model.version >= 264) {
        pipeline::M2Loader::loadSkin(skinData, model);
    }
    if (!model.isValid()) {
        LOG_WARNING("Outland original skybox model is invalid: ", resolvedPath);
        failedSkyboxPaths_.insert(path);
        return false;
    }

    // The model is good, so the old one can go now.
    skyboxModelRenderer_->clear();
    skyboxModelPath_ = path;
    skyboxModelInstanceId_ = 0;

    const uint32_t modelId = static_cast<uint32_t>(std::hash<std::string>{}(model.name));
    if (!skyboxModelRenderer_->loadModel(model, modelId)) {
        LOG_WARNING("Failed to upload Outland original skybox: ", resolvedPath);
        failedSkyboxPaths_.insert(path);
        return false;
    }
    skyboxModelInstanceId_ = skyboxModelRenderer_->createInstance(
        modelId, camera->getPosition(), glm::vec3(0.0f), 1.0f);
    if (!skyboxModelInstanceId_) {
        failedSkyboxPaths_.insert(path);
        return false;
    }
    skyboxModelRenderer_->setSkipCollision(skyboxModelInstanceId_, true);
    skyboxMatchesLighting_ = true;
    LOG_INFO("Original zone skybox active: ", resolvedPath);
    return true;
}

bool Renderer::isOnOutdoorPvpObjective() const {
    if (!zoneManager || !terrainManager) return false;
    if (const auto areaId = terrainManager->getAreaIdAt(
            characterPosition.x, characterPosition.y)) {
        return zoneManager->isOutdoorPvpArea(*areaId);
    }
    return false;
}

uint32_t Renderer::getCurrentAreaId() const {
    if (!terrainManager) return 0;
    const auto areaId = terrainManager->getAreaIdAt(characterPosition.x, characterPosition.y);
    return areaId ? *areaId : 0u;
}

uint32_t Renderer::getCurrentZoneId() const {
    // A zone remembered from the last map is worse than none: the sticky
    // answer below would hold Duskwood's pinned midnight over a continent
    // away until the first chunk of the new one loaded.
    if (const auto* gh = core::Application::getInstance().getGameHandler()) {
        const uint32_t mapId = gh->getCurrentMapId();
        if (mapId != lastResolvedZoneMapId_) {
            lastResolvedZoneMapId_ = mapId;
            lastResolvedZoneId_ = 0;
        }
    }

    uint32_t tileZoneId = 0;
    if (zoneManager && terrainManager) {
        if (const auto areaId = terrainManager->getAreaIdAt(
                characterPosition.x, characterPosition.y)) {
            lastResolvedZoneId_ = zoneManager->resolveAreaZoneId(*areaId);
            return lastResolvedZoneId_;
        }
        const auto tile = terrainManager->getCurrentTile();
        tileZoneId = zoneManager->getZoneId(tile.x, tile.y);
    }

    // The chunk under the player did not say which area it is - either its
    // ADT is not resident yet, or its area id is zero, which a great many
    // chunks carry. That is "this chunk does not know", not "the zone
    // changed", and answering from a different source instead made the zone
    // id flip back and forth as the player walked from a chunk that knew to
    // one that did not.
    //
    // Nothing about that is quiet. The zone id picks the dark-zone ambience
    // override, which replaces the four sky colours outright, and in Duskwood
    // it also pins the visual hour to the small hours - so the sky changed
    // brightness every time a chunk boundary was crossed and held still the
    // moment the player did. Keep the last chunk that did know.
    if (lastResolvedZoneId_ != 0) return lastResolvedZoneId_;

    const auto* gh = core::Application::getInstance().getGameHandler();
    if (gh && gh->getWorldStateZoneId() != 0) {
        const uint32_t areaId = gh->getWorldStateZoneId();
        return zoneManager ? zoneManager->resolveAreaZoneId(areaId) : areaId;
    }
    if (audioCoordinator_ && audioCoordinator_->getCurrentZoneId() != 0)
        return audioCoordinator_->getCurrentZoneId();
    return tileZoneId;
}

void Renderer::update(float deltaTime) {
    ZoneScopedN("Renderer::update");
    lastUpdateStage_ = "deferred world setup";
    globalTime += deltaTime;
    runDeferredWorldInitStep(deltaTime);

    auto updateStart = std::chrono::steady_clock::now();
    lastDeltaTime_ = deltaTime;

    if (wmoRenderer) wmoRenderer->resetQueryStats();
    if (m2Renderer) m2Renderer->resetQueryStats();

    if (cameraController) {
        auto cameraStart = std::chrono::steady_clock::now();
        lastUpdateStage_ = "camera / collision";
        cameraController->update(deltaTime);
        auto cameraEnd = std::chrono::steady_clock::now();
        lastCameraUpdateMs = std::chrono::duration<double, std::milli>(cameraEnd - cameraStart).count();
        if (lastCameraUpdateMs > 50.0) {
            LOG_WARNING("SLOW cameraController->update: ", lastCameraUpdateMs, "ms");
        }

        // Update 3D audio listener position/orientation to match camera.
        // getUp() internally calls getRight() which calls getForward() again,
        // and we ask for getForward() once more on the same line - that's 3
        // independent trig sequences. Cache the basis vectors once.
        if (camera) {
            const glm::vec3 fwd = camera->getForward();
            const glm::vec3 worldUp(0.0f, 0.0f, 1.0f);
            glm::vec3 right = glm::cross(fwd, worldUp);
            float rLen = glm::length(right);
            right = (rLen < 1e-6f) ? glm::vec3(1.0f, 0.0f, 0.0f) : right / rLen;
            glm::vec3 up = glm::cross(right, fwd);
            float uLen = glm::length(up);
            up = (uLen < 1e-6f) ? glm::vec3(0.0f, 0.0f, 1.0f) : up / uLen;
            audio::AudioEngine::instance().setListenerPosition(camera->getPosition());
            audio::AudioEngine::instance().setListenerOrientation(fwd, up);
        }
    } else {
        lastCameraUpdateMs = 0.0;
    }

    // Visibility hardening: ensure player instance cannot stay hidden after
    // taxi/camera transitions, but preserve first-person self-hide.
    if (characterRenderer && characterInstanceId > 0 && cameraController) {
        if ((cameraController->isThirdPerson() && !cameraController->isFirstPersonView()) || (animationController_ && animationController_->isTaxiFlight())) {
            characterRenderer->setInstanceVisible(characterInstanceId, true);
        }
    }

    lastUpdateStage_ = "WMO containment";
    // Resolve WMO containment before weather and ambience consume it. Server
    // weather remains authoritative outdoors, but particles must not follow the
    // camera through a roof into Ironforge or other enclosed WMOs.
    const bool canQueryWmo = (camera && wmoRenderer);
    const glm::vec3 camPos = camera ? camera->getPosition() : glm::vec3(0.0f);
    uint32_t insideWmoId = 0;
    const bool insideWmo = canQueryWmo &&
        wmoRenderer->isInsideWMO(camPos.x, camPos.y, camPos.z, &insideWmoId);
    // Player gameplay/macros use the character's interior group, not the
    // camera's weather containment or outdoor WMO archways.
    const bool playerInsideInterior=wmoRenderer && wmoRenderer->isInsideInteriorWMO(
        characterPosition.x,characterPosition.y,characterPosition.z+1.f);
    // Announce the crossing. zonetext.lua and worldstateframe.lua both listen
    // for ZONE_CHANGED_INDOORS, and WoW answers the way back out with a plain
    // ZONE_CHANGED - there is no outdoors counterpart. Nothing fired either,
    // so the state was known here and never left this file.
    if (playerInsideInterior != playerIndoors_) {
        if (auto* gh = core::Application::getInstance().getGameHandler()) {
            gh->fireAddonEvent(playerInsideInterior ? "ZONE_CHANGED_INDOORS" : "ZONE_CHANGED", {});
        }
    }
    playerIndoors_ = playerInsideInterior;
    // the 3.3.5a client's own area tracking: walking into another AreaTable area raises ZONE_CHANGED
    // (zonetext.lua's subzone banner, the minimap's zone text, worldstateframe.lua) and into another zone
    // ZONE_CHANGED_NEW_AREA as well (the zone banner, map and battlefield frames). The connected path learns
    // the zone from SMSG_INIT_WORLD_STATES and raises NEW_AREA there, so only the local realm takes it from
    // here. A chunk that names no area keeps the last one (see getCurrentZoneId); a new map starts over
    // silently, PLAYER_ENTERING_WORLD having announced it.
    if (auto* gh = core::Application::getInstance().getGameHandler()) {
        const uint32_t mapNow = gh->getCurrentMapId();
        const uint32_t areaNow = getCurrentAreaId();
        if (mapNow != announcedAreaMapId_) {
            announcedAreaMapId_ = mapNow; announcedAreaId_ = 0; announcedZoneId_ = 0;
        }
        if (areaNow && areaNow != announcedAreaId_) {
            const uint32_t zoneNow = zoneManager ? zoneManager->resolveAreaZoneId(areaNow) : areaNow;
            if (announcedAreaId_) {
                if (zoneNow != announcedZoneId_ && gh->isLocalExploration())
                    gh->fireAddonEvent("ZONE_CHANGED_NEW_AREA", {});
                // the connected client tells the server the zone it walked into (CMSG_ZONEUPDATE).
                if (zoneNow != announcedZoneId_ && !gh->isLocalExploration()) gh->sendZoneUpdate(zoneNow);
                gh->fireAddonEvent("ZONE_CHANGED", {});
            }
            announcedAreaId_ = areaNow; announcedZoneId_ = zoneNow;
        }
    }

    lastUpdateStage_ = "lighting / zone";
    const auto* environmentHandler = core::Application::getInstance().getGameHandler();
    const uint32_t resolvedZoneId = getCurrentZoneId();
    const bool serverWeather = environmentHandler && ((environmentHandler->isConnected() &&
                               !environmentHandler->isLocalExploration()) || environmentHandler->localWeatherKnown()); // 4.1030
    // Select the forecast before any lighting consumer reads it. A clear
    // server forecast is authoritative too; local weather is only a fallback.
    if (weather && !serverWeather) {
        weather->updateZoneWeather(resolvedZoneId, deltaTime);
        if (resolvedZoneId == 10) {
            weather->setWeatherType(Weather::Type::NONE);
            weather->setIntensity(0.0f);
        }
    }
    const auto forecast = resolveEnvironmentWeather(serverWeather,
        environmentHandler ? environmentHandler->getWeatherType() : 0,
        environmentHandler ? environmentHandler->getWeatherIntensity() : 0.0f,
        weather ? static_cast<uint32_t>(weather->getWeatherType()) : 0,
        weather ? weather->getIntensity() : 0.0f);
    resolvedWeatherType_ = forecast.type;
    resolvedWeatherIntensity_ = forecast.intensity;
    cameraIndoors_ = canQueryWmo && wmoRenderer->isInsideInteriorWMO(camPos.x, camPos.y, camPos.z);
    if (weather) {
        weather->setWeatherType(static_cast<Weather::Type>(forecast.type));
        weather->setIntensity(forecast.intensity);
        weather->setEnabled(!insideWmo);
    }
    if (lightning) lightning->setEnabled(false);

    if (lightingManager) {
        const uint32_t mapId = environmentHandler ? environmentHandler->getCurrentMapId() : 0;
        const float gameTime = environmentHandler ? environmentHandler->getGameTime() : -1.0f;
        bool isUnderwater = false;
        if (waterRenderer && camera) {
            auto sample = waterRenderer->getNearestWaterSampleAt(camPos.x, camPos.y, camPos.z);
            if (sample && cameraIndoors_ && !sample->fromWmo()) sample.reset();
            isUnderwater = sample && camPos.z < sample->height - 0.1f;
        }
        lightingManager->update(characterPosition, mapId, resolvedZoneId,
                                gameTime, forecast.usesOvercastLighting(), isUnderwater, deltaTime);
    }

    // Sync character model position/rotation and animation with follow target
    if (characterInstanceId > 0 && characterRenderer && cameraController) {
        characterRenderer->setInstancePosition(characterInstanceId, characterPosition);

        // Movement-facing comes from camera controller and is decoupled from LMB orbit.
        bool taxiFlight = animationController_ && animationController_->isTaxiFlight();
        bool activeStrafe = (cameraController->isStrafingLeft() || cameraController->isStrafingRight())
                             && !cameraController->isMovingBackward();
        float torsoYawDeltaDeg = 0.0f;
        if (taxiFlight) {
            characterYaw = cameraController->getFacingYaw();
        } else if (cameraController->isMoving() && activeStrafe) {
            characterYaw = cameraController->getTravelYaw();
            torsoYawDeltaDeg = cameraController->getFacingYaw() - characterYaw;
        } else if (cameraController->isMoving() || cameraController->isRightMouseHeld() ||
                   cameraController->isTurningLeft() || cameraController->isTurningRight()) {
            characterYaw = cameraController->getFacingYaw();
        } else if (animationController_ && animationController_->isInCombat() &&
                   animationController_->getTargetPosition() && !animationController_->isEmoteActive() && !(animationController_ && animationController_->isMounted())) {
            glm::vec3 toTarget = *animationController_->getTargetPosition() - characterPosition;
            if (toTarget.x * toTarget.x + toTarget.y * toTarget.y > 0.01f) {
                // Go through canonical, the way spawning and the camera do.
                // Taking atan2 of the render delta directly yields a heading in
                // a different convention - a mirror about 135 degrees - so the
                // spin looked roughly right but the frame loop then converted it
                // back to a canonical yaw that pointed somewhere else, and the
                // server rejected the cast for not facing the target.
                const glm::vec3 toTargetCanonical = ::wowee::core::coords::renderToCanonical(toTarget);
                const float canonYawToTarget =
                    std::atan2(-toTargetCanonical.y, toTargetCanonical.x);
                float targetYaw = ::wowee::core::coords::canonicalToCharacterYawDeg(canonYawToTarget);
                float diff = targetYaw - characterYaw;
                while (diff > 180.0f) diff -= 360.0f;
                while (diff < -180.0f) diff += 360.0f;
                float rotSpeed = 360.0f * deltaTime;
                if (std::abs(diff) < rotSpeed) {
                    characterYaw = targetYaw;
                } else {
                    characterYaw += (diff > 0 ? rotSpeed : -rotSpeed);
                }
            }
        }
        float yawRad = glm::radians(characterYaw);
        characterRenderer->setInstanceRotation(characterInstanceId, glm::vec3(0.0f, 0.0f, yawRad));

        while (torsoYawDeltaDeg > 180.0f) torsoYawDeltaDeg -= 360.0f;
        while (torsoYawDeltaDeg < -180.0f) torsoYawDeltaDeg += 360.0f;
        characterRenderer->setInstanceTorsoYaw(characterInstanceId, glm::radians(torsoYawDeltaDeg));

        // Update animation based on movement state (delegated to AnimationController §4.2)
        if (animationController_) {
            animationController_->updateMeleeTimers(deltaTime);
            animationController_->setDeltaTime(deltaTime);
            animationController_->updateCharacterAnimation();
        }
    }

    lastUpdateStage_ = "terrain streaming / finalization";
    // Update terrain streaming
    if (terrainManager && camera) {
        auto terrStart = std::chrono::steady_clock::now();
        terrainManager->update(*camera, deltaTime);
        float terrMs = std::chrono::duration<float, std::milli>(
            std::chrono::steady_clock::now() - terrStart).count();
        if (terrMs > 50.0f) {
            LOG_WARNING("SLOW terrainManager->update: ", terrMs, "ms");
        }
    }

    lastUpdateStage_ = "sky / weather";
    // Update sky system (skybox time, star twinkle, clouds, celestial moon phases)
    if (skySystem) {
        skySystem->update(deltaTime);
    }
    if (ensureSkyboxModel() && skyboxModelRenderer_ && camera) {
        skyboxModelRenderer_->setInstancePosition(skyboxModelInstanceId_, camera->getPosition());
        skyboxModelRenderer_->update(deltaTime, camera->getPosition(),
            camera->getProjectionMatrix() * camera->getViewMatrix());
    }

    // Update weather particles
    if (weather && camera) {
        weather->update(*camera, deltaTime);
    }

    // Update lightning (storm / heavy rain)
    if (channelBeams && camera) channelBeams->update(deltaTime, camera->getPosition()); // P19
    if (lightning && camera && lightning->isEnabled()) {
        lightning->update(deltaTime, *camera);
    }

    lastUpdateStage_ = "water / effect particles";
    // Update swim effects
    if (swimEffects && camera && cameraController && waterRenderer) {
        swimEffects->update(*camera, *cameraController, *waterRenderer, deltaTime);
    }

    // Surface disturbance the character leaves in the water. The droplet spray
    // is thrown by SwimEffects above; this is the froth on the surface itself,
    // which has to come from the water shader to move and light with the water.
    if (waterRenderer && camera && cameraController) {
        glm::vec3 charPos = camera->getPosition();
        const glm::vec3* followTarget = cameraController->getFollowTarget();
        if (cameraController->isThirdPerson() && followTarget) {
            charPos = *followTarget;
        }

        const bool swimming = cameraController->isSwimming();
        float intensity = 0.0f;
        bool wading = false;

        if (cameraController->isMoving()) {
            if (auto waterH = waterRenderer->getWaterHeightAt(charPos.x, charPos.y)) {
                if (swimming) {
                    // A wake only exists where the swimmer meets the surface -
                    // diving deep leaves the surface undisturbed.
                    const float below = *waterH - charPos.z;
                    intensity = glm::clamp(1.0f - (below - 0.6f) / 1.4f, 0.0f, 1.0f);
                } else {
                    // Ankle-deep barely marks the water; thigh-deep throws the
                    // most, past which the character starts swimming anyway.
                    const float depth = *waterH - charPos.z;
                    if (depth > 0.03f && depth < 1.8f) {
                        wading = true;
                        intensity = glm::clamp(depth / 0.6f, 0.3f, 1.0f);
                    }
                }
            }
        }

        const float yawRad = glm::radians(cameraController->getYaw());
        const glm::vec2 travelDir(std::sin(yawRad), -std::cos(yawRad));
        waterRenderer->updateWake(deltaTime, glm::vec2(charPos.x, charPos.y),
                                  travelDir, intensity, wading);
    }

    // Update mount dust effects
    if (mountDust) {
        mountDust->update(deltaTime);

        // Spawn dust when mounted and moving on ground
        if ((animationController_ && animationController_->isMounted()) && camera && cameraController && !(animationController_ && animationController_->isTaxiFlight())) {
            bool isMoving = cameraController->isMoving();
            bool onGround = cameraController->isGrounded();

            if (isMoving && onGround) {
                // Calculate velocity from camera direction and speed
                glm::vec3 forward = camera->getForward();
                float speed = cameraController->getMovementSpeed();
                glm::vec3 velocity = forward * speed;
                velocity.z = 0.0f;  // Ignore vertical component

                // Spawn dust at mount's feet (slightly below character position)
                float mho = animationController_ ? animationController_->getMountHeightOffset() : 0.0f;
                glm::vec3 dustPos = characterPosition - glm::vec3(0.0f, 0.0f, mho * 0.8f);
                mountDust->spawnDust(dustPos, velocity, isMoving);
            }
        }
    }
    // Update level-up effect
    if (levelUpEffect) {
        levelUpEffect->update(deltaTime);
    }
    // Update charge effect
    if (chargeEffect) {
        chargeEffect->update(deltaTime);
    }
    // Update transient spell visual instances (delegated to SpellVisualSystem §4.4)
    if (spellVisualSystem_) spellVisualSystem_->update(deltaTime);


    lastUpdateStage_ = "M2 animation submission";
    // Launch M2 doodad animation on background thread (overlaps with character animation + audio)
    std::future<void> m2AnimFuture;
    // Character/audio update can throw before get(); the pool future itself
    // would otherwise let M2 keep touching scene data during world teardown.
    core::FutureWaitGuard m2AnimationScope(m2AnimFuture);
    bool m2AnimLaunched = false;
    if (m2Renderer && camera) {
        float m2DeltaTime = deltaTime;
        glm::vec3 m2CamPos = camera->getPosition();
        glm::mat4 m2ViewProj = camera->getProjectionMatrix() * camera->getViewMatrix();
        m2AnimFuture = core::ThreadPool::frameWorkers().submit(
            [this, m2DeltaTime, m2CamPos, m2ViewProj]() {
                m2Renderer->update(m2DeltaTime, m2CamPos, m2ViewProj);
            });
        m2AnimLaunched = true;
    }

    lastUpdateStage_ = "character animation";
    // Update character animations (runs in parallel with M2 animation above)
    if (characterRenderer && camera) {
        const auto viewProjection = camera->getViewProjectionMatrix();
        characterRenderer->update(deltaTime, camera->getPosition(), &viewProjection);
    }

    lastUpdateStage_ = "audio voice cleanup";
    // Update AudioEngine (cleanup finished sounds, etc.)
    audio::AudioEngine::instance().update(deltaTime);

    // M2Renderer::update may rebuild the instance spatial index when streaming
    // marked it dirty. Footprint spawning below performs an M2 floor query and
    // traverses that same index. Joining only after footsteps allowed the main
    // thread to walk unordered_map nodes while the animation worker cleared and
    // rebuilt them, producing a SIGSEGV in M2Renderer::gatherCandidates. Keep
    // the useful overlap with character animation and audio above, but finish
    // structural M2 work before any main-thread collision query.
    if (m2AnimLaunched) {
        lastUpdateStage_ = "M2 animation completion";
        try { m2AnimFuture.get(); }
        catch (const std::bad_alloc&) { throw; }
        catch (const std::exception& e) { LOG_ERROR("M2 animation worker: ", e.what()); }
        m2AnimLaunched = false;
    }

    lastUpdateStage_ = "footsteps / activity sound";
    // Footsteps: age visual prints, then let authored footfall events add new ones.
    if (footprintRenderer) footprintRenderer->update(deltaTime);
    if (animationController_) animationController_->updateFootsteps(deltaTime);

    // Activity SFX + mount ambient sounds: delegated to AnimationController (§4.2)
    if (animationController_) animationController_->updateSfxState(deltaTime);

    lastUpdateStage_ = "zone audio";
    // Ambient environmental sounds + zone/music transitions (delegated to AudioCoordinator)
    if (audioCoordinator_) {
        audio::ZoneAudioContext zctx;
        zctx.deltaTime = deltaTime;
        zctx.cameraPosition = camPos;
        zctx.isSwimming = cameraController ? cameraController->isSwimming() : false;
        zctx.insideWmo = insideWmo;
        zctx.insideWmoId = insideWmoId;
        if (insideWmo) wmoRenderer->getWmoAreaKeysAt(camPos.x, camPos.y, camPos.z, zctx.wmoAreaWmoId, zctx.wmoAreaGroupId);
        if (weather) {
            auto wt = weather->getWeatherType();
            if (wt == Weather::Type::RAIN)       zctx.weatherType = 1;
            else if (wt == Weather::Type::SNOW)  zctx.weatherType = 2;
            else if (wt == Weather::Type::STORM) zctx.weatherType = 3;
            zctx.weatherIntensity = weather->getIntensity();
            // the server's WeatherState when it rules the weather, else the state AzerothCore
            // would send for the local forecast's category and grade.
            const auto* weatherHandler = core::Application::getInstance().getGameHandler();
            zctx.weatherState = weatherHandler && weatherHandler->getWeatherType() == zctx.weatherType &&
                                weatherHandler->getWeatherState()
                ? weatherHandler->getWeatherState()
                : game::weatherStateFor(zctx.weatherType, zctx.weatherIntensity);
        }
        if (lightingManager) {
            zctx.gameTimeHours = lightingManager->getVisualTimeOfDayHours();
        }
        if (terrainManager) {
            auto tile = terrainManager->getCurrentTile();
            zctx.tileX = tile.x;
            zctx.tileY = tile.y;
            zctx.hasTile = true;
        }
        // Use the precise MCNK area classification when available; this avoids
        // stale server world-state zones and whole-ADT ambiguity at river banks.
        zctx.serverZoneId = getCurrentZoneId();
        zctx.zoneManager = zoneManager.get();
        // WorldStateZoneSounds.dbc switches music and ambience by world state.
        if (const auto* gh = core::Application::getInstance().getGameHandler()) {
            zctx.worldStates = &gh->getWorldStates();
            zctx.mapId = gh->getCurrentMapId();   // 4.1868 SoundEmitters.dbc
        }
        audioCoordinator_->updateZoneAudio(zctx);
    }

    lastUpdateStage_ = "performance HUD";
    // Update performance HUD
    if (performanceHUD) {
        performanceHUD->update(deltaTime);
    }

    lastUpdateStage_ = "unused model cleanup";
    // Periodic cache hygiene: drop model GPU data no longer referenced by active instances.
#ifdef WOWEE_PS4
    // Simulation time is capped at 0.1s per frame. At 2 FPS the old timer
    // retained unused assets five times longer precisely when memory was tight.
    static auto nextModelCleanup = std::chrono::steady_clock::now();
    const auto cleanupNow = std::chrono::steady_clock::now();
    if (cleanupNow >= nextModelCleanup) {
#else
    static float modelCleanupTimer = 0.0f;
    modelCleanupTimer += deltaTime;
    if (modelCleanupTimer >= 5.0f) {
#endif
        if (terrainRenderer) terrainRenderer->cleanupUnusedAlphaTextures();
        if (wmoRenderer) {
            std::unordered_set<uint32_t> preparing;
            if (terrainManager) terrainManager->collectPendingWmoModels(preparing);
            wmoRenderer->cleanupUnusedModels(preparing);
        }
        if (m2Renderer) {
            std::unordered_set<uint32_t> preparing;
            if (terrainManager) terrainManager->collectPendingM2Models(preparing);
            m2Renderer->cleanupUnusedModels(preparing);
        }
#ifdef WOWEE_PS4
        nextModelCleanup = cleanupNow + std::chrono::seconds(2);
#else
        modelCleanupTimer = 0.0f;
#endif
    }

    lastUpdateStage_ = "complete";
    auto updateEnd = std::chrono::steady_clock::now();
    lastUpdateMs = std::chrono::duration<double, std::milli>(updateEnd - updateStart).count();
}

void Renderer::runDeferredWorldInitStep(float deltaTime) {
    if (!deferredWorldInitEnabled_ || !deferredWorldInitPending_ || !cachedAssetManager) return;
    if (deferredWorldInitCooldown_ > 0.0f) {
        deferredWorldInitCooldown_ = std::max(0.0f, deferredWorldInitCooldown_ - deltaTime);
        if (deferredWorldInitCooldown_ > 0.0f) return;
    }

    switch (deferredWorldInitStage_) {
        case 0:
            if (audioCoordinator_->getAmbientSoundManager()) {
                audioCoordinator_->getAmbientSoundManager()->initialize(cachedAssetManager);
            }
            audioCoordinator_->loadSoundProcessing(cachedAssetManager);   // 4.1894
            if (terrainManager && audioCoordinator_->getAmbientSoundManager()) {
                terrainManager->setAmbientSoundManager(audioCoordinator_->getAmbientSoundManager());
            }
            break;
        case 1:
            if (audioCoordinator_->getUiSoundManager()) audioCoordinator_->getUiSoundManager()->initialize(cachedAssetManager);
            break;
        case 2:
            if (audioCoordinator_->getCombatSoundManager()) audioCoordinator_->getCombatSoundManager()->initialize(cachedAssetManager);
            break;
        case 3:
            if (audioCoordinator_->getSpellSoundManager()) audioCoordinator_->getSpellSoundManager()->initialize(cachedAssetManager);
            break;
        case 4:
            if (audioCoordinator_->getMovementSoundManager()) audioCoordinator_->getMovementSoundManager()->initialize(cachedAssetManager);
            break;
        case 5:
            if (questMarkerRenderer && !questMarkerRenderer->initialize(vkCtx, perFrameSetLayout, cachedAssetManager))
                LOG_WARNING("Quest marker renderer re-init failed (non-fatal)");
            if (footprintRenderer && !footprintRenderer->initialize(this, vkCtx, perFrameSetLayout, cachedAssetManager))
                LOG_WARNING("Footprint renderer re-init failed (non-fatal)");
            break;
        default:
            deferredWorldInitPending_ = false;
            return;
    }

    deferredWorldInitStage_++;
    deferredWorldInitCooldown_ = 0.12f;
}

void Renderer::setSelectionCircle(const glm::vec3& pos, float radius, const glm::vec3& color) {
    if (overlaySystem_) overlaySystem_->setSelectionCircle(pos, radius, color);
}

void Renderer::clearSelectionCircle() {
    if (overlaySystem_) overlaySystem_->clearSelectionCircle();
}

// ========================= PostProcessPipeline delegation stubs (§4.3) =========================

PostProcessPipeline* Renderer::getPostProcessPipeline() const {
    return postProcessPipeline_.get();
}

void Renderer::setFSREnabled(bool enabled) {
    if (!postProcessPipeline_) return;
    auto req = postProcessPipeline_->setFSREnabled(enabled);
    if (req.requested) {
        pendingMsaaSamples_ = req.samples;
        msaaChangePending_ = true;
    }
}
void Renderer::setFSR2Enabled(bool enabled) {
    if (!postProcessPipeline_) return;
    // The FSR2 compute shaders need shaderStorageImageWriteWithoutFormat and
    // shaderInt16. A device without them used to be refused at startup; now it
    // starts, so the setting has to refuse instead.
    if (enabled) {
        VkContext* ctx = VkContext::globalInstance();
        if (ctx && !ctx->areFsr2ComputeFeaturesSupported()) {
            LOG_WARNING("FSR2 needs shaderStorageImageWriteWithoutFormat and shaderInt16, "
                        "which this device does not support - leaving it off");
            return;
        }
    }
    auto req = postProcessPipeline_->setFSR2Enabled(enabled, camera.get());
    if (req.requested) {
        pendingMsaaSamples_ = req.samples;
        msaaChangePending_ = true;
    }
    // If enabling FSR2 and there's already a pending MSAA change to >1x
    // (e.g. startup settings loaded MSAA before FSR2), override it to 1x.
    if (enabled && msaaChangePending_ && pendingMsaaSamples_ > VK_SAMPLE_COUNT_1_BIT) {
        pendingMsaaSamples_ = VK_SAMPLE_COUNT_1_BIT;
    }
}
void Renderer::setGrassEnabled(bool enabled) {
    if (enabled == grassEnabled_) return;
    grassEnabled_ = enabled;
    resetGrassPopulation();
}

void Renderer::resetGrassPopulation() {
    // No upload is required for an empty population. Prevent both culling and
    // drawing old-map blades even when the new map has identical coordinates.
    if (grassRenderer_) grassRenderer_->setPopulation(nullptr, 0);
    grassBuilder_ = pipeline::GrassPopulationBuilder{};
    grassWindowValid_ = false;
    grassUploadPending_ = false;
    grassUploadedProfileCount_ = 0;
}

void Renderer::setGrassScales(float density, float height) {
    // Up to triple. Density past 1 costs generation time and can meet the
    // blade cap, which thins the whole window rather than cutting a side off
    // it; height past 1 costs nothing.
    const float d = glm::clamp(density, 0.0f, 3.0f);
    const float h = glm::clamp(height, 0.5f, 3.0f);
    if (d == grassDensityScale_ && h == grassHeightScale_) return;
    grassDensityScale_ = d;
    grassHeightScale_ = h;
    // The live population was generated with the old numbers, so it has to go
    // rather than wait for the player to walk far enough to be rebuilt - and
    // so does a build in progress, which froze them when it began.
    resetGrassPopulation();
}

void Renderer::setGrassDistance(float yards) {
    // The slider's own range. The ceiling is generosity rather than promise:
    // a 0.4 yard blade is under a pixel tall past a couple of hundred yards,
    // so the far end of a long range is carried by the taller seeded stems
    // and by density, not by every blade surviving.
    const float d = glm::clamp(yards, 30.0f, 2000.0f);
    if (d == grassDistance_) return;
    grassDistance_ = d;
    if (grassRenderer_) grassRenderer_->setCullDistance(d);
    // Regenerate: the window radius and the falloff are both functions of the
    // distance, so neither the live population nor a build in progress
    // matches it any more.
    resetGrassPopulation();
}

uint32_t Renderer::grassProfileFor(uint32_t effectId, uint32_t areaId) {
    // The biome table, read once. Its absence is fine - grass then looks the
    // way the effect data alone says - but a file that exists and does not
    // parse is an authoring error worth a line.
    if (!grassBiomesLoaded_) {
        grassBiomesLoaded_ = true;
        std::ifstream f(core::resolveRelativeAssetPath("assets/grass_biomes.json"));
        if (f) {
            const std::string text((std::istreambuf_iterator<char>(f)),
                                   std::istreambuf_iterator<char>());
            std::string parseError;
            grassBiomes_ = pipeline::loadGrassBiomes(text, parseError);
            if (!parseError.empty()) {
                LOG_WARNING("Grass biomes: ", parseError);
            } else {
                LOG_INFO("Grass biomes: ", grassBiomes_.size(), " regions");
            }
        }
    }

    // Which biome this ground belongs to, memoised per area: the zone walk
    // costs a few map lookups and this is called for every sampled blade.
    uint32_t biomeIdx = 0;
    const auto cachedBiome = grassBiomeForArea_.find(areaId);
    if (cachedBiome != grassBiomeForArea_.end()) {
        biomeIdx = cachedBiome->second;
    } else {
        const uint32_t zoneId =
            zoneManager ? zoneManager->resolveAreaZoneId(areaId) : areaId;
        biomeIdx = grassBiomes_.findFor(areaId, zoneId);
        grassBiomeForArea_[areaId] = biomeIdx;
    }

    // Derived once per (biome, effect) and kept. The table is uploaded whole
    // whenever it grows, which happens a handful of times as the player
    // crosses into ground they have not stood on before and then stops.
    const uint64_t key = (static_cast<uint64_t>(biomeIdx) << 32) | effectId;
    const auto known = grassProfileIndex_.find(key);
    if (known != grassProfileIndex_.end()) return known->second;

    std::vector<std::string> models;
    std::vector<uint32_t> weights;
    if (terrainManager) terrainManager->getGroundEffectDoodads(effectId, models, weights);

    pipeline::GrassProfile profile = pipeline::deriveProfile(models, weights);
    if (const auto* biome = grassBiomes_.biome(biomeIdx)) {
        biome->override_.apply(profile);
    }

    uint32_t index = 0;
    if (grassProfiles_.size() < GrassRenderer::kMaxProfiles) {
        index = static_cast<uint32_t>(grassProfiles_.size());
        grassProfiles_.push_back(profile);
    }
    grassProfileIndex_[key] = index;
    return index;
}

void Renderer::updateGrassPopulation() {
    if (!grassEnabled_) return;
    if (!grassRenderer_ || !grassRenderer_->isReady() || !terrainManager) return;

    // How far out blades are generated, and how far the player may walk before
    // the window is rebuilt. Both follow the grass distance setting. The
    // margin between them is the invariant: at its stalest the window centre
    // lags the player by a full step, so the grass ahead reaches
    // (radius - step) - and that must clear the cull distance, or the field
    // ends at a visible edge on one side of the player and pops forward on
    // every rebuild. The first numbers this had put the window *inside* the
    // cull distance, which is exactly how it looked; building the radius as
    // distance + step keeps the margin by construction at every distance the
    // slider allows.
    // Constant, not scaled by the distance setting: the octave walk made
    // rebuild cost grow with the log of the window rather than its area, so
    // frequent small steps beat rare big ones - and the slack every ring
    // must carry to cover a stale centre is the step, which at three
    // hundred yards would have meant full-density generation far past the
    // near field.
    const float rebuildStep = 24.0f;
    const float windowRadius = grassDistance_ + rebuildStep;
    const float rebuildStepSq = rebuildStep * rebuildStep;

    const glm::vec3 center = characterPosition;
    if (glm::dot(center, center) <= 0.0f) return;  // no character yet

    // Whether a new build has to start. While one is running the comparison
    // is against its centre rather than the live window's, so walking far
    // during a long build restarts it around where the player now is instead
    // of finishing a window they have already left.
    bool needBegin;
    if (grassBuilder_.active() || grassUploadPending_) {
        const glm::vec2 moved(center.x - grassBuildCenter_.x, center.y - grassBuildCenter_.y);
        needBegin = glm::dot(moved, moved) >= rebuildStepSq;
    } else if (grassWindowValid_) {
        const glm::vec2 moved(center.x - grassWindowCenter_.x, center.y - grassWindowCenter_.y);
        needBegin = glm::dot(moved, moved) >= rebuildStepSq;
    } else {
        needBegin = true;
    }
    if (!needBegin && !grassBuilder_.active() && !grassUploadPending_) return;

    // One chunk decoded at a time. populateArea walks cells in world order, so
    // consecutive samples land in the same chunk and this memo almost always
    // hits - without it every candidate would decode the chunk's alpha maps
    // again, which is four kilobytes a layer for each of tens of thousands.
    const pipeline::MapChunk* cached = nullptr;
    const TerrainTile* cachedTile = nullptr;
    pipeline::ChunkGrassContext context;
    auto densityFor = [this](uint32_t effectId) {
        return terrainManager->getGroundEffectDensity(effectId);
    };
    // One-shot diagnostic: which link in the chain is empty. A population of
    // zero can mean no chunk under the sample, no effect id on its layers, or
    // an effect the table grows nothing for, and the three are indistinguish-
    // able from the outside.
    static bool reportedChain = false;
    size_t noChunk = 0;
    size_t sampled = 0;

    // A chunk is 33 yards across and candidates are a third of a yard apart, so
    // a hundred consecutive samples land in the chunk the last one did. Testing
    // that chunk before searching for another is what takes this off the frame:
    // findChunkAt is a tile lookup and a 3x3 probe, and running it per sample
    // was most of the cost.
    constexpr float kUnitSize = core::coords::TILE_SIZE / 16.0f / 8.0f;

    auto sampler = [&](float wx, float wy) -> pipeline::GrassSuitability {
        float fracX = 0.0f;
        float fracY = 0.0f;
        ++sampled;
        const pipeline::MapChunk* chunk = nullptr;
        if (cached && pipeline::TerrainMeshGenerator::chunkFractionsAt(
                          cached->position, wx, wy, kUnitSize, fracX, fracY)) {
            chunk = cached;
        } else {
            chunk = terrainManager->findChunkAt(wx, wy, fracX, fracY, &cachedTile);
        }
        if (!chunk) { ++noChunk; return {}; }
        if (chunk != cached) {
            // The texture names live on the tile, which pipeline code never
            // sees, so they arrive as a lookup. build() uses them to keep
            // grass off made surfaces; nothing else can, because a road's
            // ground effect is as real as a meadow's.
            const TerrainTile* tile = cachedTile;
            auto textureNameFor = [tile](uint32_t texId) -> std::string {
                if (!tile || texId >= tile->terrain.textures.size()) return {};
                return tile->terrain.textures[texId];
            };
            context = pipeline::ChunkGrassContext{};
            context.build(*chunk, densityFor, textureNameFor);

            // Reported for the first few chunks that carry a made surface, at
            // a level the default log actually keeps. Grass on cobblestone has
            // survived two fixes that each looked right, so this is the code
            // saying what it sees rather than me saying what it should - and
            // aimed at the chunks in question rather than at whichever chunk
            // happened to be sampled first.
            static int reportedRoadChunks = 0;
            bool anyRoad = false;
            for (size_t i = 0; i < std::min<size_t>(chunk->layers.size(), 4); ++i) {
                anyRoad = anyRoad ||
                          pipeline::isRoadLikeTexture(textureNameFor(chunk->layers[i].textureId));
            }
            if (anyRoad && reportedRoadChunks < 4) {
                ++reportedRoadChunks;
                std::string detail;
                for (size_t i = 0; i < std::min<size_t>(chunk->layers.size(), 4); ++i) {
                    const std::string name = textureNameFor(chunk->layers[i].textureId);
                    detail += "\n    [" + std::to_string(i) + "] tex=" +
                              std::to_string(chunk->layers[i].textureId) + " '" +
                              (name.empty() ? std::string("<no name>") : name) + "' effect=" +
                              std::to_string(chunk->layers[i].effectId) +
                              (pipeline::isRoadLikeTexture(name) ? " ROAD" : "") +
                              (context.grows[i] ? " grows" : " bare");
                }
                LOG_WARNING("Grass road chunk: ", chunk->layers.size(), " layers", detail);
            }

            // Any water over this chunk. Sampled once here rather than per
            // blade: a pond's surface is flat, and three hundred thousand
            // height queries a rebuild is not.
            if (waterRenderer) {
                const float cx = chunk->position[0] - 4.0f * kUnitSize;
                const float cy = chunk->position[1] - 4.0f * kUnitSize;
                if (const auto level = waterRenderer->getWaterHeightAt(cx, cy)) {
                    context.waterHeight = *level;
                    context.hasWater = true;
                }
            }

            // The tones the ground is painted in, for colouring the blades.
            const size_t n = std::min<size_t>(chunk->layers.size(), 4);
            for (size_t i = 0; i < n; ++i) {
                const std::string name = textureNameFor(chunk->layers[i].textureId);
                if (name.empty()) continue;
                const auto tones = terrainManager->getTerrainTextureTones(name);
                context.layerShadow[i] = tones.shadow;
                context.layerHighlight[i] = tones.highlight;
                context.hasLayerColors = true;
            }
            cached = chunk;
            if (!reportedChain) {
                reportedChain = true;
                std::string layers;
                for (size_t i = 0; i < chunk->layers.size(); ++i) {
                    layers += " [" + std::to_string(i) +
                              "] effect=" + std::to_string(chunk->layers[i].effectId) +
                              " density=" +
                              std::to_string(terrainManager->getGroundEffectDensity(
                                  chunk->layers[i].effectId));
                }
                const auto fit = pipeline::evaluateGrass(context, *chunk, fracX, fracY);
                LOG_INFO("Grass chain: chunk at (", wx, ",", wy, ") frac=(", fracX, ",", fracY,
                         ") layers=", chunk->layers.size(), layers,
                         " -> suitability=", fit.suitability, " slope=", fit.slope);
            }
        }
        auto fit = pipeline::evaluateGrass(context, *chunk, fracX, fracY);
        // The terrain's verge eased toward roads; the placed world eases the
        // same number toward walls and wagon wheels.
        if (fit.suitability > 0.0f) {
            fit.wildness = std::min(fit.wildness, grassClearing_.wildness(wx, wy));
        }
        return fit;
    };

    pipeline::GrassPopulationParams params;
    params.densityScale = grassDensityScale_;
    params.baseHeight *= grassHeightScale_;
    // Full density out to the base range; past it the lattice coarsens by
    // octaves, so the long ranges the slider allows cost blades - and build
    // time - by the log of the radius rather than by its area. The slack
    // keeps blades in the buffer a rebuild step before they fade in, so a
    // ride toward them never outruns the window.
    params.fullDensityRadius = GrassRenderer::kCullDistance;
    params.ringSlack = rebuildStep;

    // Zero means the player turned grass off. Said out loud once: a density of
    // zero produces an empty population through a chain that is otherwise
    // working perfectly, and nothing about that looks like a setting rather
    // than a fault.
    if (params.densityScale <= 0.0f) {
        static bool warnedDisabled = false;
        if (!warnedDisabled) {
            warnedDisabled = true;
            LOG_WARNING("Grass: density is 0, so no grass will grow. "
                        "Raise Grass Density in Settings > Graphics to see any.");
        }
        grassBuilder_ = pipeline::GrassPopulationBuilder{};
        grassUploadPending_ = false;
        grassRenderer_->setPopulation(nullptr, 0);
        grassWindowCenter_ = center;
        grassWindowValid_ = true;
        return;
    }

    if (needBegin) {
        grassUploadPending_ = false;
        // Clearings around the built and the placed, gathered once per
        // rebuild: the terrain's own verges handle roads and paths, but a
        // building is a placement, and only its renderer knows where it is.
        std::vector<pipeline::GrassClearingSource> clearings;
        const float winMinX = center.x - windowRadius;
        const float winMaxX = center.x + windowRadius;
        const float winMinY = center.y - windowRadius;
        const float winMaxY = center.y + windowRadius;
        if (wmoRenderer) {
            wmoRenderer->collectGrassClearings(winMinX, winMinY, winMaxX, winMaxY, clearings);
        }
        if (m2Renderer) {
            m2Renderer->collectGrassClearings(winMinX, winMinY, winMaxX, winMaxY, clearings);
        }
        grassClearing_.build(std::move(clearings), winMinX, winMinY, winMaxX, winMaxY);

        grassBuilder_.begin(center.x, center.y, windowRadius, params,
                            GrassRenderer::kMaxBlades);
        grassBuildCenter_ = center;
    }

    // WOWEE_GRASS_DEBUG=1: everything about the ground the player is standing
    // on. Screenshots cannot say whether a stretch of cobble resolved to a
    // road layer that was suppressed, a dirt layer that was not, or a grass
    // layer underneath showing through - and those want three different fixes.
    // Once per build, not per slice.
    if (needBegin && rendering::envFlagEnabled("WOWEE_GRASS_DEBUG")) {
        float fx = 0.0f;
        float fy = 0.0f;
        const TerrainTile* tile = nullptr;
        if (const pipeline::MapChunk* here =
                terrainManager->findChunkAt(center.x, center.y, fx, fy, &tile)) {
            auto nameFor = [tile](uint32_t texId) -> std::string {
                if (!tile || texId >= tile->terrain.textures.size()) return {};
                return tile->terrain.textures[texId];
            };
            pipeline::ChunkGrassContext ctx;
            ctx.build(*here, densityFor, nameFor);
            std::string report;
            for (size_t i = 0; i < std::min<size_t>(here->layers.size(), 4); ++i) {
                const uint32_t texId = here->layers[i].textureId;
                const std::string name = nameFor(texId).empty() ? std::string("<none>")
                                                                : nameFor(texId);
                const bool road = pipeline::isRoadLikeTexture(name);
                report += "\n    [" + std::to_string(i) + "] effect=" +
                          std::to_string(here->layers[i].effectId) + " density=" +
                          std::to_string(terrainManager->getGroundEffectDensity(
                              here->layers[i].effectId)) +
                          (road ? " ROAD-SUPPRESSED " : " ") + name;
            }
            const auto fit = pipeline::evaluateGrass(ctx, *here, fx, fy);
            // The no-effect mask in full, plus the player's own quad. Stand on
            // a farm row or an abbey floor and this is the line that says
            // whether the data flags it and whether the bit order reads it
            // the right way round.
            const int qx = std::clamp(static_cast<int>(fx), 0, 7);
            const int qy = std::clamp(static_cast<int>(fy), 0, 7);
            LOG_INFO("Grass under player: frac=(", fx, ",", fy, ") suitability=",
                     fit.suitability, " growsAnything=", ctx.growsAnything ? 1 : 0,
                     " noEffectDoodad=0x", std::hex, here->noEffectDoodad, std::dec,
                     " thisQuad=", here->isEffectDisabled(qy, qx) ? "no-grow" : "grows",
                     " mappedLayer=", here->effectLayerFor(qy, qx),
                     report);
        }
    }

    auto profileFor = [this](uint32_t effectId, uint32_t areaId) {
        pipeline::GrassProfileRef ref;
        ref.index = grassProfileFor(effectId, areaId);
        const auto& p = grassProfiles_[ref.index];
        ref.heightScale = p.heightScale;
        ref.widthScale = p.widthScale;
        ref.densityScale = p.densityScale;
        return ref;
    };

    // A bounded number of lattice blocks per frame, so a rebuild costs the
    // same per frame at any window size - a large one just takes more frames
    // and the field grows in when it lands. Since the octave walk, nearly
    // every block surveyed becomes a terrain sample, so the budget is set by
    // the cost of sampling rather than of walking: small enough to stay off
    // the frame, large enough that a default window lands in a few slices.
    constexpr size_t kCellsPerSlice = 64000;
    const auto started = std::chrono::steady_clock::now();
    const bool done = grassBuilder_.step(sampler, profileFor, kCellsPerSlice);
    if (done) grassUploadPending_ = true;

    // Retry unchanged tables too: a failed upload must not publish blades
    // indexing profiles that never reached the device.
    if (grassProfiles_.size() != grassUploadedProfileCount_) {
        if (!grassRenderer_->setProfiles(grassProfiles_)) return;
        grassUploadedProfileCount_ = grassProfiles_.size();
    }
    const double generateMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    grassWorstGenerateMs_ = std::max(grassWorstGenerateMs_, generateMs);
    if (!done) return;

    std::vector<pipeline::GrassBladeSample>& blades = grassBuilder_.blades();
    const bool complete = grassBuilder_.complete();
    if (!complete) {
        // The window met the blade cap. The generator thins uniformly when it
        // can see this coming, so meeting it anyway means the density slider
        // and the terrain conspired past the estimate - worth a line, because
        // the visible symptom is a field that ends early on its north side.
        LOG_WARNING("Grass population truncated at ", blades.size(),
                    " blades; lower Grass Density or Grass Distance");
    }

    // WOWEE_GRASS_DUMP=1: write the first generated population to a CSV so
    // the field's actual shape around the player can be analysed offline. The
    // cull reports a stable 2-3x more grass kept looking one way than the
    // other, which is a claim about where blades are, and this answers it.
    static const bool dumpPopulation = rendering::envFlagEnabled("WOWEE_GRASS_DUMP");
    if (dumpPopulation) {
        static bool dumped = false;
        if (!dumped && !blades.empty()) {
            dumped = true;
            std::ofstream out("grass_population.csv");
            out << "# player," << center.x << "," << center.y << "," << center.z << "\n";
            for (const auto& b : blades) {
                out << b.x << "," << b.y << "," << b.z << "," << b.height << "\n";
            }
            LOG_INFO("Grass population dumped: ", blades.size(), " blades");
        }
    }

    // The builder already caps its result. Keep API truncation distinct from
    // a transfer failure by passing the exact admitted population size.
    const size_t uploadCount = std::min<size_t>(blades.size(), GrassRenderer::kMaxBlades);
    if (!grassRenderer_->setPopulation(blades.data(), uploadCount)) return;
    grassUploadPending_ = false;
    // The build's centre, not where the player stands now: they may have
    // walked most of a rebuild step while the window generated, and measuring
    // future movement from here rather than from them is what keeps the
    // stale-window margin honest.
    grassWindowCenter_ = grassBuildCenter_;
    grassWindowValid_ = true;
    ++grassRebuilds_;
    grassLastCount_ = uploadCount;

    const double totalMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    if (!blades.empty()) {
        float minZ = blades[0].z, maxZ = blades[0].z;
        float minH = blades[0].height, maxH = blades[0].height;
        for (const auto& b : blades) {
            minZ = std::min(minZ, b.z); maxZ = std::max(maxZ, b.z);
            minH = std::min(minH, b.height); maxH = std::max(maxH, b.height);
        }
        LOG_INFO("Grass extent: player=(", center.x, ",", center.y, ",", center.z,
                 ") bladeZ=[", minZ, ",", maxZ, "] height=[", minH, ",", maxH,
                 "] first=(", blades[0].x, ",", blades[0].y, ",", blades[0].z, ")");
    }
    if (blades.empty()) {
        LOG_INFO("Grass population empty: ", sampled, " samples, ", noChunk,
                 " with no chunk under them");
    }
    LOG_INFO("Grass population rebuilt: ", blades.size(), " blades, final slice ",
             static_cast<int>(totalMs), "ms (generate ", static_cast<int>(generateMs),
             "ms, density ", params.densityScale, ", distance ", grassDistance_, ")",
             complete ? "" : " - hit the blade cap");
}

void Renderer::renderWorld(game::World* world, game::GameHandler* gameHandler) {
    ZoneScopedN("Renderer::renderWorld");
    (void)world;

    // Guard against null command buffer (e.g. after VK_ERROR_DEVICE_LOST)
    if (currentCmd == VK_NULL_HANDLE) return;

    // GPU crash diagnostic: skip ALL world rendering to isolate crash source
    static const bool skipAll = (std::getenv("WOWEE_SKIP_ALL_RENDER") != nullptr);
    if (skipAll) return;

    minimapOverlayPending_ = true;
    minimapOverlayGameHandler_ = gameHandler;

    auto renderStart = std::chrono::steady_clock::now();
    lastTerrainRenderMs = 0.0;
    lastWMORenderMs = 0.0;
    lastM2RenderMs = 0.0;

    // Cache ghost state for use in overlay and FXAA passes this frame.
    ghostMode_ = (gameHandler && gameHandler->isPlayerGhost());

    uint32_t frameIdx = vkCtx->getCurrentFrame();
    VkDescriptorSet perFrameSet = perFrameDescSets[frameIdx];
    const glm::mat4& view = camera ? camera->getViewMatrix() : glm::mat4(1.0f);
    const glm::mat4& projection = camera ? camera->getProjectionMatrix() : glm::mat4(1.0f);

    // GPU crash diagnostic: skip individual renderers to isolate which one faults
    static const bool skipWMO = (std::getenv("WOWEE_SKIP_WMO") != nullptr);
    static const bool skipChars = (std::getenv("WOWEE_SKIP_CHARS") != nullptr);
    static const bool skipM2 = (std::getenv("WOWEE_SKIP_M2") != nullptr);
    static const bool skipTerrain = (std::getenv("WOWEE_SKIP_TERRAIN") != nullptr);
    static const bool skipSky = (std::getenv("WOWEE_SKIP_SKY") != nullptr);

    // Get time of day for sky-related rendering
    auto* skybox = skySystem ? skySystem->getSkybox() : nullptr;
    float timeOfDay = lightingManager
        ? lightingManager->getVisualTimeOfDayHours()
        : (skybox ? skybox->getTimeOfDay() : 12.0f);
    const bool useOriginalSkybox =
        skyboxMatchesLighting_ && skyboxModelRenderer_ && skyboxModelInstanceId_ != 0;

    // ── Multithreaded secondary command buffer recording ──
    // Terrain, WMO, and M2 record on worker threads while main thread handles
    // sky, characters, water, and effects.  prepareRender() on main thread first
    // to handle thread-unsafe GPU allocations (descriptor pools, bone SSBOs).
#ifdef WOWEE_PS4
    if(camera) {
        const glm::vec3 eye=camera->getPosition();
        const glm::vec3 travel(currentFrameData.lightDir);
        const glm::vec3 sun=glm::dot(travel,travel)>.0001f ? -glm::normalize(travel) : glm::vec3(0,0,1);
        worldSun.update(eye,sun,lastDeltaTime_,[&] {
            if (sun.z<=0.f) return false;
            // Static mesh triangles for buildings, actual height field for cliffs.
            if(wmoRenderer && !skipWMO && wmoRenderer->raycastBoundingBoxes(eye,sun,128.f)<127.98f)
                return true;
            if(terrainManager && terrainEnabled && !skipTerrain) {
                bool above=false;
                for(float t=.35f;t<=160.f;t+=std::clamp(t*.09f,.65f,4.f)) {
                    const auto point=eye+t*sun;
                    const auto z=terrainManager->getHeightAt(point.x,point.y);
                    if(!z || terrainManager->isHoleAt(point.x,point.y))continue;
                    if(point.z>*z+.04f)above=true;
                    else if(above && point.z<*z-.08f)return true;
                }
            }
            return false;
        });
    }
#endif
    if (parallelRecordingEnabled_) {
        // --- Pre-compute state + GPU allocations on main thread (not thread-safe) ---
        if (m2Renderer && cameraController) {
            // Use isInsideInteriorWMO (flag 0x2000) - not isInsideWMO which includes
            // outdoor WMO groups like archways/bridges that should receive shadows.
            m2Renderer->setInsideInterior(cameraController->isInsideInteriorWMO());
        }
        auto prepStart = std::chrono::steady_clock::now();
        if (wmoRenderer) wmoRenderer->prepareRender();
        auto prepWmoEnd = std::chrono::steady_clock::now();
        if (m2Renderer && camera) m2Renderer->prepareRender(frameIdx, *camera);
        if (useOriginalSkybox && camera)
            skyboxModelRenderer_->prepareRender(frameIdx, *camera);
        auto prepM2End = std::chrono::steady_clock::now();
        if (characterRenderer) characterRenderer->prepareRender(frameIdx);
        auto prepEnd = std::chrono::steady_clock::now();
        const double prepWmoMs  = std::chrono::duration<double, std::milli>(prepWmoEnd - prepStart).count();
        const double prepM2Ms   = std::chrono::duration<double, std::milli>(prepM2End - prepWmoEnd).count();
        const double prepCharMs = std::chrono::duration<double, std::milli>(prepEnd - prepM2End).count();

        // --- Dispatch worker threads (terrain + WMO + M2) ---
        std::future<double> terrainFuture, wmoFuture, charFuture, m2Future, postFuture;
        // the main pass defers the WMO and M2 blended passes (set before the workers start,
        // cleared after they are joined; reflection and other passes keep the inline order).
        if (wmoRenderer) wmoRenderer->setDeferBlendedPass(true);
        if (m2Renderer) m2Renderer->setDeferBlendedPass(true);
        if (characterRenderer) characterRenderer->setDeferBlendedPass(true); // 4.1504

        if (terrainRenderer && camera && terrainEnabled && !skipTerrain) {
            terrainFuture = core::ThreadPool::frameWorkers().submit([&]() -> double {
                auto t0 = std::chrono::steady_clock::now();
                VkCommandBuffer cmd = beginSecondary(SEC_TERRAIN);
                setSecondaryViewportScissor(cmd);
                terrainRenderer->render(cmd, perFrameSet, *camera);
                // Grass rides in the terrain secondary: it sits on the ground,
                // and this buffer is executed after the sky and before WMO,
                // which is exactly the order grass wants. Recording it here
                // touches only this worker's command buffer.
                if (grassRenderer_) {
                    grassRenderer_->render(cmd, frameIdx, perFrameSet);
                }
                vkEndCommandBuffer(cmd);
                return std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - t0).count();
            });
        }

        if (wmoRenderer && camera && !skipWMO) {
            wmoFuture = core::ThreadPool::frameWorkers().submit([&]() -> double {
                auto t0 = std::chrono::steady_clock::now();
                VkCommandBuffer cmd = beginSecondary(SEC_WMO);
                setSecondaryViewportScissor(cmd);
                wmoRenderer->render(cmd, perFrameSet, *camera, &characterPosition);
                vkEndCommandBuffer(cmd);
                // the blended pass of the same culled draw lists, executed after all opaque geometry.
                VkCommandBuffer blendCmd = beginSecondary(SEC_WMO_BLEND);
                setSecondaryViewportScissor(blendCmd);
                wmoRenderer->renderBlendedPass(blendCmd, perFrameSet);
                vkEndCommandBuffer(blendCmd);
                return std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - t0).count();
            });
        }

        if (m2Renderer && camera && !skipM2) {
            m2Future = core::ThreadPool::frameWorkers().submit([&]() -> double {
                auto t0 = std::chrono::steady_clock::now();
                VkCommandBuffer cmd = beginSecondary(SEC_M2);
                setSecondaryViewportScissor(cmd);
                m2Renderer->render(cmd, perFrameSet, *camera);
                vkEndCommandBuffer(cmd);
                // pass 2, the glow cards, smoke, particles and ribbons: executed after all opaque geometry.
                VkCommandBuffer blendCmd = beginSecondary(SEC_M2_BLEND);
                setSecondaryViewportScissor(blendCmd);
                m2Renderer->renderBlendedPass(blendCmd, perFrameSet);
                m2Renderer->renderSmokeParticles(blendCmd, perFrameSet);
                m2Renderer->renderM2Particles(blendCmd, perFrameSet);
                m2Renderer->renderM2Ribbons(blendCmd, perFrameSet);
                vkEndCommandBuffer(blendCmd);
                return std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - t0).count();
            });
        }

        // --- Main thread: record sky (SEC_SKY) ---
        {
            VkCommandBuffer cmd = beginSecondary(SEC_SKY);
            setSecondaryViewportScissor(cmd);
            if (skySystem && camera && !skipSky) {
                const rendering::SkyParams skyParams = rendering::skyParamsFromLighting(
                    timeOfDay,
                    gameHandler ? gameHandler->getGameTime() : -1.0f,
                    resolvedWeatherIntensity_,
                    lightingManager ? &lightingManager->getLightingParams() : nullptr,
                    useOriginalSkybox, lightingManager ? lightingManager->getActiveSkyboxFlags() : 0,
                    gameHandler ? gameHandler->getCurrentMapId() : 0xffffffffu);
                skySystem->render(cmd, perFrameSet, *camera, skyParams);
                if (useOriginalSkybox) {
                    skyboxModelRenderer_->render(cmd, perFrameSet, *camera);
                }
                skySystem->renderAtmosphere(cmd, perFrameSet, *camera, skyParams);
            }
            vkEndCommandBuffer(cmd);
        }

        // --- Main thread: record selection circle before overlay state is used by post ---
        {
            VkCommandBuffer cmd = beginSecondary(SEC_SELECTION);
            setSecondaryViewportScissor(cmd);
            if (overlaySystem_) {
                overlaySystem_->renderSelectionCircle(view, projection, cmd,
                    terrainManager ? OverlaySystem::HeightQuery2D([&](float x, float y) { return terrainManager->getHeightAt(x, y); }) : OverlaySystem::HeightQuery2D{},
                    wmoRenderer ? OverlaySystem::HeightQuery3D([&](float x, float y, float z) { return wmoRenderer->getFloorHeight(x, y, z); }) : OverlaySystem::HeightQuery3D{},
                    m2Renderer ? OverlaySystem::HeightQuery3D([&](float x, float y, float z) { return m2Renderer->getFloorHeight(x, y, z); }) : OverlaySystem::HeightQuery3D{});
            }
            vkEndCommandBuffer(cmd);
        }

        // Character recording is independent after prepareRender() and no
        // longer shares the selection-circle overlay command buffer.
        charFuture = core::ThreadPool::frameWorkers().submit([&]() -> double {
            auto t0 = std::chrono::steady_clock::now();
            VkCommandBuffer cmd = beginSecondary(SEC_CHARS);
            setSecondaryViewportScissor(cmd);
            if (characterRenderer && camera && !skipChars) {
                characterRenderer->render(cmd, perFrameSet, *camera);
            }
            vkEndCommandBuffer(cmd);
            // the same instances' blended batches, executed in the frame-wide transparent pass.
            VkCommandBuffer blendCmd = beginSecondary(SEC_CHAR_BLEND);
            setSecondaryViewportScissor(blendCmd);
            if (characterRenderer && camera && !skipChars) {
                characterRenderer->renderBlendedPass(blendCmd, perFrameSet, *camera);
            }
            vkEndCommandBuffer(blendCmd);
            return std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - t0).count();
        });

        // Post-world systems are disjoint from terrain/WMO/M2/characters. Start
        // this after selection recording so OverlaySystem is never used from
        // two threads at once.
        postFuture = core::ThreadPool::frameWorkers().submit([&]() -> double {
            auto t0 = std::chrono::steady_clock::now();
            VkCommandBuffer cmd = beginSecondary(SEC_POST);
            setSecondaryViewportScissor(cmd);
            if (waterRenderer && camera && !waterDrawsInContinuePass()) {
                waterRenderer->setRenderExtent(activeRenderExtent_);
                waterRenderer->render(cmd, perFrameSet, *camera, globalTime, false, frameIdx);
            }
            if (weather && camera) weather->render(cmd, perFrameSet);
            if (lightning && camera && lightning->isEnabled()) lightning->render(cmd, perFrameSet);
            if (channelBeams && camera) channelBeams->render(cmd, perFrameSet); // P19
            if (swimEffects && camera && !swimEffectsDrawWithWater_) {
                swimEffects->render(cmd, perFrameSet);
            }
            if (mountDust && camera) mountDust->render(cmd, perFrameSet);
            if (chargeEffect && camera) chargeEffect->render(cmd, perFrameSet);
            if (footprintRenderer && camera) footprintRenderer->render(cmd, perFrameSet, *camera);
            if (questMarkerRenderer && camera) questMarkerRenderer->render(cmd, perFrameSet, *camera);

            renderUnderwaterOverlay(cmd);
            renderPostSceneOverlays(cmd, gameHandler);
            vkEndCommandBuffer(cmd);
            return std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - t0).count();
        });

        // --- Wait for workers ---
        // Guard with try-catch: future::get() re-throws any exception from the
        // async task. Without this, a single bad_alloc in a render worker would
        // propagate as an unhandled exception and terminate the process.
        try { if (terrainFuture.valid()) lastTerrainRenderMs = terrainFuture.get(); }
        catch (const std::exception& e) { LOG_ERROR("Terrain render worker: ", e.what()); }
        try { if (wmoFuture.valid()) lastWMORenderMs = wmoFuture.get(); }
        catch (const std::exception& e) { LOG_ERROR("WMO render worker: ", e.what()); }
        try { if (m2Future.valid()) lastM2RenderMs = m2Future.get(); }
        catch (const std::exception& e) { LOG_ERROR("M2 render worker: ", e.what()); }
        // B39: these two were discarded, which left the two most expensive
        // per-instance loops in the frame - the character batch loop and the
        // post-world systems - invisible in every breakdown. A slow frame
        // reported terrain, WMO and M2 and then a gap.
        try { if (charFuture.valid()) lastCharacterRenderMs = charFuture.get(); }
        catch (const std::exception& e) { LOG_ERROR("Character render worker: ", e.what()); }
        try { if (postFuture.valid()) lastPostRenderMs = postFuture.get(); }
        catch (const std::exception& e) { LOG_ERROR("Post render worker: ", e.what()); }
        if (wmoRenderer) wmoRenderer->setDeferBlendedPass(false); // 4.1500
        if (m2Renderer) m2Renderer->setDeferBlendedPass(false);
        if (characterRenderer) characterRenderer->setDeferBlendedPass(false); // 4.1504
        lastPrepareMs = prepWmoMs + prepM2Ms + prepCharMs;

        // prepareRender() does the GPU allocations that are not thread-safe, so it runs
        // on the main thread and is not covered by the worker timings. Name the culprit
        // when a frame runs long instead of leaving renderWorld as one opaque number.
        const double prepTotalMs = prepWmoMs + prepM2Ms + prepCharMs;
        const double worstWorkerMs = std::max({lastTerrainRenderMs, lastWMORenderMs,
                                               lastM2RenderMs, lastCharacterRenderMs,
                                               lastPostRenderMs});
        // Periodic means expose steady-state preparation costs even when no
        // individual stage crosses the slow-frame warning threshold. Worker
        // durations overlap: these are CPU wall scopes, never additive GPU time.
        static uint32_t cpuWindowFrames = 0;
        static double cpuWindowMs[8] = {};
        const double cpuScopes[8] = {prepWmoMs, prepM2Ms, prepCharMs,
            lastTerrainRenderMs, lastWMORenderMs, lastM2RenderMs,
            lastCharacterRenderMs, lastPostRenderMs};
        for (unsigned i = 0; i < 8; ++i) cpuWindowMs[i] += cpuScopes[i];
        if (++cpuWindowFrames == 300) {
            LOG_INFO("[WORLD_CPU] frames=", cpuWindowFrames,
                     " prepWmoMs=", cpuWindowMs[0] / cpuWindowFrames,
                     " prepM2Ms=", cpuWindowMs[1] / cpuWindowFrames,
                     " prepCharMs=", cpuWindowMs[2] / cpuWindowFrames,
                     " terrainWorkerMs=", cpuWindowMs[3] / cpuWindowFrames,
                     " wmoWorkerMs=", cpuWindowMs[4] / cpuWindowFrames,
                     " m2WorkerMs=", cpuWindowMs[5] / cpuWindowFrames,
                     " charWorkerMs=", cpuWindowMs[6] / cpuWindowFrames,
                     " postWorkerMs=", cpuWindowMs[7] / cpuWindowFrames,
                     "; overlapping CPU wall scopes, not GPU timings");
            for (double& value : cpuWindowMs) value = 0.0;
            cpuWindowFrames = 0;
        }
        if (prepTotalMs + worstWorkerMs > 40.0) {
            LOG_WARNING("SLOW renderWorld breakdown: prepare=", prepTotalMs,
                        "ms (wmo=", prepWmoMs, " m2=", prepM2Ms, " char=", prepCharMs,
                        ") workers: terrain=", lastTerrainRenderMs,
                        " wmo=", lastWMORenderMs, " m2=", lastM2RenderMs,
                        " chars=", lastCharacterRenderMs, " post=", lastPostRenderMs,
                        // Terrain is usually the critical path here, and its cost
                        // is one descriptor bind plus one draw per surviving
                        // chunk - so the counts say whether a slow frame is draw
                        // volume or something else entirely.
                        " | terrain chunks drawn=",
                        terrainRenderer ? terrainRenderer->getRenderedChunkCount() : 0,
                        " culled=",
                        terrainRenderer ? terrainRenderer->getCulledChunkCount() : 0,
                        " resident=",
                        terrainRenderer ? terrainRenderer->getChunkCount() : 0);
        }

        // --- Execute all secondary buffers in correct draw order ---
        VkCommandBuffer validCmds[NUM_SECONDARIES];
        uint32_t numCmds = 0;
        validCmds[numCmds++] = secondaryCmds_[SEC_SKY][frameIdx];
        if (terrainRenderer && camera && terrainEnabled && !skipTerrain)
            validCmds[numCmds++] = secondaryCmds_[SEC_TERRAIN][frameIdx];
        if (wmoRenderer && camera && !skipWMO)
            validCmds[numCmds++] = secondaryCmds_[SEC_WMO][frameIdx];
        validCmds[numCmds++] = secondaryCmds_[SEC_SELECTION][frameIdx];
        validCmds[numCmds++] = secondaryCmds_[SEC_CHARS][frameIdx];
        if (m2Renderer && camera && !skipM2)
            validCmds[numCmds++] = secondaryCmds_[SEC_M2][frameIdx];
        // the blended passes after every renderer's opaque geometry (sky, terrain, WMO,
        // characters, M2), before water and the post-world effects. Each renderer sorts its own
        // blended draws back to front; WMO and M2 blended draws are not interleaved with each other.
        if (wmoRenderer && camera && !skipWMO)
            validCmds[numCmds++] = secondaryCmds_[SEC_WMO_BLEND][frameIdx];
        // always recorded (empty when no character draws), like SEC_CHARS.
        validCmds[numCmds++] = secondaryCmds_[SEC_CHAR_BLEND][frameIdx];
        if (m2Renderer && camera && !skipM2)
            validCmds[numCmds++] = secondaryCmds_[SEC_M2_BLEND][frameIdx];
        validCmds[numCmds++] = secondaryCmds_[SEC_POST][frameIdx];

        vkCmdExecuteCommands(currentCmd, numCmds, validCmds);

    } else {
        // ── Fallback: single-threaded inline recording (original path) ──

        if (skySystem && camera && !skipSky) {
            const rendering::SkyParams skyParams = rendering::skyParamsFromLighting(
                timeOfDay,
                gameHandler ? gameHandler->getGameTime() : -1.0f,
                resolvedWeatherIntensity_,
                lightingManager ? &lightingManager->getLightingParams() : nullptr,
                useOriginalSkybox, lightingManager ? lightingManager->getActiveSkyboxFlags() : 0,
                    gameHandler ? gameHandler->getCurrentMapId() : 0xffffffffu);
            skySystem->render(currentCmd, perFrameSet, *camera, skyParams);
            if (useOriginalSkybox) {
                skyboxModelRenderer_->prepareRender(frameIdx, *camera);
                skyboxModelRenderer_->render(currentCmd, perFrameSet, *camera);
            }
            skySystem->renderAtmosphere(currentCmd, perFrameSet, *camera, skyParams);
        }

#ifdef WOWEE_PS4
        struct RetireVisibility { ~RetireVisibility(){ worldVisibility.end(); } } retireVisibility;
        worldVisibility.projectionScale=std::abs(projection[1][1]);
        double maskMs=0;
        if (wmoRenderer && camera && !skipWMO) {
            const auto start=std::chrono::steady_clock::now();
            wmoRenderer->prepareRender();
            wmoRenderer->prepareVisibility(*camera,&characterPosition,true);
            maskMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        }
#endif
        if (terrainRenderer && camera && terrainEnabled && !skipTerrain) {
            auto terrainStart = std::chrono::steady_clock::now();
            terrainRenderer->render(currentCmd, perFrameSet, *camera);
            if (vkCtx) vkCtx->gpuMark(currentCmd, "terrain");
            lastTerrainRenderMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - terrainStart).count();
        }

        // After terrain, before the world's models: grass sits on the ground and
        // is occluded by everything standing on it.
        if (grassRenderer_ && vkCtx) {
            grassRenderer_->render(currentCmd, vkCtx->getCurrentFrame(), perFrameSet);
            if (vkCtx) vkCtx->gpuMark(currentCmd, "grass");
        }

        if (wmoRenderer && camera && !skipWMO) {
#ifndef WOWEE_PS4
            wmoRenderer->prepareRender();
#endif
            auto wmoStart = std::chrono::steady_clock::now();
            wmoRenderer->setDeferBlendedPass(true); // 4.1500 blended pass after all opaque geometry (below)
            wmoRenderer->render(currentCmd, perFrameSet, *camera, &characterPosition);
            wmoRenderer->setDeferBlendedPass(false);
            if (vkCtx) vkCtx->gpuMark(currentCmd, "wmo");
            lastWMORenderMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - wmoStart).count();
        }

        if (overlaySystem_) {
            overlaySystem_->renderSelectionCircle(view, projection, currentCmd,
                terrainManager ? OverlaySystem::HeightQuery2D([&](float x, float y) { return terrainManager->getHeightAt(x, y); }) : OverlaySystem::HeightQuery2D{},
                wmoRenderer ? OverlaySystem::HeightQuery3D([&](float x, float y, float z) { return wmoRenderer->getFloorHeight(x, y, z); }) : OverlaySystem::HeightQuery3D{},
                m2Renderer ? OverlaySystem::HeightQuery3D([&](float x, float y, float z) { return m2Renderer->getFloorHeight(x, y, z); }) : OverlaySystem::HeightQuery3D{});
        }

        if (characterRenderer && camera && !skipChars) {
            characterRenderer->prepareRender(frameIdx);
            characterRenderer->setDeferBlendedPass(true); // 4.1504 blended batches in the transparent pass below
            characterRenderer->render(currentCmd, perFrameSet, *camera);
            if (vkCtx) vkCtx->gpuMark(currentCmd, "characters");
        }

        if (m2Renderer && camera && !skipM2) {
            if (cameraController) {
                // Use isInsideInteriorWMO (flag 0x2000) for correct indoor detection
                m2Renderer->setInsideInterior(cameraController->isInsideInteriorWMO());
            }
            m2Renderer->prepareRender(frameIdx, *camera);
            auto m2Start = std::chrono::steady_clock::now();
            m2Renderer->setDeferBlendedPass(true); // 4.1500 blended pass below, after all opaque geometry
            m2Renderer->render(currentCmd, perFrameSet, *camera);
            m2Renderer->setDeferBlendedPass(false);
            if (vkCtx) vkCtx->gpuMark(currentCmd, "m2");
            lastM2RenderMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - m2Start).count();
        }

#ifdef WOWEE_PS4
        lastWMORenderMs+=maskMs;
        if (worldVisibility.owner) {
            static unsigned samples=0;
            if ((samples++%120)==0)
                LOG_INFO("[WORLD_VISIBILITY] prepareMs=",maskMs," blockersTested=",worldVisibility.tested,
                    " coveredCells=",worldVisibility.cells," skippedRanges=",worldVisibility.rejectedRanges,
                    " skippedChunks=",worldVisibility.rejectedChunks);
        }
#endif
        // frame-wide transparent pass: every renderer's opaque geometry is down, now the
        // WMO alpha-blended batches and the M2 transparent pass with its glow, smoke, particles and
        // ribbons (the same order as the parallel path's SEC_WMO_BLEND, SEC_M2_BLEND).
        if (wmoRenderer && camera && !skipWMO) {
            wmoRenderer->renderBlendedPass(currentCmd, perFrameSet);
            if (vkCtx) vkCtx->gpuMark(currentCmd, "wmo blended");
        }
        // the characters' blended batches (the parallel path's SEC_CHAR_BLEND).
        if (characterRenderer && camera && !skipChars) {
            characterRenderer->renderBlendedPass(currentCmd, perFrameSet, *camera);
            characterRenderer->setDeferBlendedPass(false);
            if (vkCtx) vkCtx->gpuMark(currentCmd, "characters blended");
        }
        if (m2Renderer && camera && !skipM2) {
            auto m2BlendStart = std::chrono::steady_clock::now();
            m2Renderer->renderBlendedPass(currentCmd, perFrameSet);
            m2Renderer->renderSmokeParticles(currentCmd, perFrameSet);
            m2Renderer->renderM2Particles(currentCmd, perFrameSet);
            m2Renderer->renderM2Ribbons(currentCmd, perFrameSet);
            if (vkCtx) vkCtx->gpuMark(currentCmd, "m2 blended");
            lastM2RenderMs += std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - m2BlendStart).count();
        }

        if (waterRenderer && camera && !waterDrawsInContinuePass()) {
            waterRenderer->setRenderExtent(activeRenderExtent_);
            waterRenderer->render(currentCmd, perFrameSet, *camera, globalTime, false, frameIdx);
            if (vkCtx) vkCtx->gpuMark(currentCmd, "water");
        }
        if (weather && camera) weather->render(currentCmd, perFrameSet);
        if (lightning && camera && lightning->isEnabled()) lightning->render(currentCmd, perFrameSet);
        if (channelBeams && camera) channelBeams->render(currentCmd, perFrameSet); // P19
        if (swimEffects && camera && !swimEffectsDrawWithWater_) {
            swimEffects->render(currentCmd, perFrameSet);
        }
        if (mountDust && camera) mountDust->render(currentCmd, perFrameSet);
        if (chargeEffect && camera) chargeEffect->render(currentCmd, perFrameSet);
        if (footprintRenderer && camera) footprintRenderer->render(currentCmd, perFrameSet, *camera);
        if (questMarkerRenderer && camera) questMarkerRenderer->render(currentCmd, perFrameSet, *camera);
    }

    // World overlays - in the fallback path these run inline;
    // in the parallel path they were already recorded into SEC_POST above.
    if (!parallelRecordingEnabled_) {
        renderUnderwaterOverlay(currentCmd);
        renderPostSceneOverlays(currentCmd, gameHandler);
    }

    // Water is drawn last, in a continuation of the scene pass, so that the
    // refraction copy taken just before it holds the scene WITHOUT water. Taking
    // that copy from the finished frame instead fed the water its own output:
    // a moving object left one sharp copy per frame (a train of ghosts) and the
    // brightness applied to the water compounded through the loop and pumped.
    if (waterDrawsInContinuePass() && camera) {
        vkCmdEndRenderPass(currentCmd);

        VkImage sceneColor = VK_NULL_HANDLE;
        VkImage sceneDepth = VK_NULL_HANDLE;
        VkExtent2D sceneExtent = vkCtx->getSwapchainExtent();
        bool depthIsMsaa = vkCtx->isDepthCopySourceMsaa();
        if (postProcessPipeline_ && postProcessPipeline_->getSceneFramebuffer() != VK_NULL_HANDLE) {
            sceneColor = postProcessPipeline_->getSceneColorImage();
            sceneDepth = postProcessPipeline_->getSceneDepthImage();
            sceneExtent = postProcessPipeline_->getSceneRenderExtent();
            depthIsMsaa = postProcessPipeline_->sceneDepthIsMsaa();
        } else if (currentImageIndex < vkCtx->getSwapchainImages().size()) {
            sceneColor = vkCtx->getSwapchainImages()[currentImageIndex];
            sceneDepth = vkCtx->getDepthCopySourceImage();
        }

        if (sceneColor != VK_NULL_HANDLE && waterRenderer->isRefractionEnabled()) {
            waterRenderer->captureSceneHistory(currentCmd, sceneColor, sceneDepth,
                                               sceneExtent, depthIsMsaa,
                                               vkCtx->getCurrentFrame());
        }

        // Without MSAA the water continues into the scene's own framebuffer. With
        // MSAA it draws single-sampled into the resolved image instead, which is
        // both cheaper and what lets it leave the multisampled pass at all.
        const bool msaaOn = vkCtx->getMsaaSamples() > VK_SAMPLE_COUNT_1_BIT;
        VkRenderPassBeginInfo contRp{};
        contRp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        VkExtent2D waterExtent = activeRenderExtent_;
        if (msaaOn) {
            contRp.renderPass = waterRenderer->getWater1xRenderPass();
            contRp.framebuffer = waterRenderer->getWater1xFramebuffer(currentImageIndex);
            waterExtent = vkCtx->getSwapchainExtent();
        } else {
            contRp.renderPass = vkCtx->getSceneContinueRenderPass();
            contRp.framebuffer = activeFramebuffer_;
        }
        contRp.renderArea.extent = waterExtent;
        vkCmdBeginRenderPass(currentCmd, &contRp, VK_SUBPASS_CONTENTS_INLINE);

        VkViewport vp{};
        vp.width = static_cast<float>(waterExtent.width);
        vp.height = static_cast<float>(waterExtent.height);
        vp.maxDepth = 1.0f;
        vkCmdSetViewport(currentCmd, 0, 1, &vp);
        VkRect2D sc{};
        sc.extent = waterExtent;
        vkCmdSetScissor(currentCmd, 0, 1, &sc);

        waterRenderer->setRenderExtent(waterExtent);
        waterRenderer->render(currentCmd, perFrameSet, *camera, globalTime, msaaOn, frameIdx);

        // Spray belongs on top of the surface it is thrown off. Recorded in the
        // scene pass it went under the water instead, which the sheet then hid -
        // barely at the shore where alpha sits near its floor, completely in the
        // deeper water you swim in.
        if (swimEffects && camera && swimEffectsDrawWithWater_) {
            swimEffects->render(currentCmd, perFrameSet);
        }

        // The minimap is deferred until the final HUD pass in endFrame().
    }

    auto renderEnd = std::chrono::steady_clock::now();
    lastRenderMs = std::chrono::duration<double, std::milli>(renderEnd - renderStart).count();
}

// Water can leave the scene pass only when there is a continuation pass to draw
// it in, which excludes MSAA. Everything else in the frame is unaffected.
void Renderer::syncSwimEffectsTargetPass() {
    if (!vkCtx) return;

    // Default: they stay in the scene pass, matching its MSAA sample count.
    VkRenderPass pass = vkCtx->getImGuiRenderPass();
    VkSampleCountFlagBits samples = vkCtx->getMsaaSamples();
    swimEffectsDrawWithWater_ = false;

    if (waterDrawsInContinuePass()) {
        // Both continuation passes are single-sampled: with MSAA the water draws
        // into the resolved image, and without it there is nothing to resolve.
        if (vkCtx->getMsaaSamples() > VK_SAMPLE_COUNT_1_BIT) {
            pass = waterRenderer->getWater1xRenderPass();
        } else {
            pass = vkCtx->getSceneContinueRenderPass();
        }
        if (pass != VK_NULL_HANDLE) {
            samples = VK_SAMPLE_COUNT_1_BIT;
            swimEffectsDrawWithWater_ = true;
        } else {
            pass = vkCtx->getImGuiRenderPass();
        }
    }

    if (swimEffects) swimEffects->setTargetPass(pass, samples);

}

void Renderer::renderUnderwaterOverlay(VkCommandBuffer cmd) {
    // One implementation, called from both recording paths.
    //
    // There were two. The parallel path had this one - a waterline that
    // sweeps across the view as the eye crosses the surface - and the
    // fallback path had an older one that waited until the eye was 1.5
    // units under before tinting anything at all. Whichever path the
    // client happened to be recording with decided which of the two the
    // player got, and on the fallback path crossing the surface showed a
    // bare line with no water either side of it.
if (overlaySystem_ && waterRenderer && camera) {
        glm::vec3 camPos = camera->getPosition();
        // The default vertical reach of this query is 15 units, meant to
        // stop water on a cliff above being mistaken for water the camera
        // is in. For the underwater tint that cap is the wrong end of the
        // problem: past 15 units down the query found nothing, the
        // overlay stopped, and the scene snapped bright at a fixed depth.
        // Deep ocean is far deeper than that, so reach much further here.
        constexpr float kUnderwaterReach = 400.0f;
        auto waterSample = waterRenderer->getNearestWaterSampleAt(
            camPos.x, camPos.y, camPos.z, kUnderwaterReach);
        if (waterSample && cameraIndoors_ && !waterSample->fromWmo())
            waterSample.reset();
        const std::optional<float> waterH = waterSample
            ? std::optional<float>(waterSample->height) : std::nullopt;
        // How far the eye is under the surface. The tint used to wait
        // until 1.5 units down and then apply to the whole screen at
        // once, so crossing the surface was a step: no tint, no tint,
        // fully tinted. Start it at the surface and let a waterline
        // sweep up the view over the crossing instead.
        // How wide the crossing really is: the half-height of the near plane in
        // world units, because that is exactly the slab of world the near plane
        // spans and therefore the only depth range over which part of it can be
        // above the surface while the rest is under. It was a flat 0.55, which
        // is a number rather than a measurement - too wide here, and wrong the
        // moment the field of view or the near plane changes.
        const float fovY = glm::radians(camera->getFovDegrees());
        const float kCrossingBand =
            std::max(0.05f, camera->getNearPlane() * std::tan(fovY * 0.5f));
        const float eyeDepth = waterH ? (*waterH - camPos.z) : -1.0f;

        // Says what it decided, so a screenshot of this can be read rather than
        // guessed at. Throttled: it is one line every few seconds, and only
        // while the eye is anywhere near the surface.
        {
            static double lastLog = 0.0;
            if (waterH && std::abs(eyeDepth) < 3.0f && (globalTime - lastLog) > 2.0) {
                lastLog = globalTime;
                LOG_INFO("underwater: camZ=", camPos.z, " waterZ=", *waterH,
                         " eyeDepth=", eyeDepth, " band=", kCrossingBand,
                         " wmoWater=", (waterSample && waterSample->fromWmo()) ? 1 : 0,
                         " drawing=", (eyeDepth > 0.0f) ? 1 : 0);
            }
        }
        // From a near plane's half-height above the surface, not from the
        // surface itself.
        //
        // Above the water the near plane still cuts the surface, and the water
        // in front of that cut is not drawn at all - which is the hard band of
        // bare lake bed along the bottom of the view when standing in a lake
        // looking across it. Those pixels are looking through water and should
        // be shaded as such.
        //
        // This is only safe because the split is geometric now. It was tried
        // once against the old horizon line and had to be pulled: that test
        // could not tell a dry pixel from a wet one, so standing beside a lake
        // tinted the lower half of the view. The per-pixel test can - a pixel
        // whose ray enters the world above the surface comes out untouched -
        // so the band above the surface costs nothing where there is no water.
        if (waterH && eyeDepth > -kCrossingBand
                   && waterSample && !waterSample->fromWmo()) {
            const uint16_t lt = waterSample->liquidType;
            const bool canal = (lt == 5 || lt == 13 || lt == 17);
            // Until the eye passes the surface the view is darkened by
            // looking through the water plane itself, which is strong -
            // its alpha runs up towards 0.9 with depth. Once the eye is
            // under, that plane is behind the camera and contributes
            // nothing, so this overlay is all that is left. Starting it
            // near zero made submerging brighten the scene sharply, which
            // is backwards. Begin at a strength comparable to what the
            // surface was contributing and deepen from there.
            const float depth = std::max(eyeDepth, 0.0f);
            constexpr float kSurfaceHandoff = 0.38f;  // matches the plane's own darkening
            const float depthFog = 1.0f - std::exp(-depth * (canal ? 0.25f : 0.12f));
            float fogStrength = kSurfaceHandoff + depthFog * (0.75f - kSurfaceHandoff);
            fogStrength = glm::clamp(fogStrength, kSurfaceHandoff, 0.75f);
            glm::vec4 tint = canal
                ? glm::vec4(0.01f, 0.04f, 0.10f, fogStrength)
                : glm::vec4(0.03f, 0.09f, 0.18f, fogStrength);

            // The seam is worked out per pixel from the surface height, so
            // there is no screen-space line to place here. Once the eye is
            // well under, the near plane is entirely below the water and there
            // is no seam left to draw - say so, and the whole view tints.
            const bool crossing = eyeDepth < kCrossingBand;
            overlaySystem_->renderWaterline(
                tint,
                glm::inverse(camera->getViewProjectionMatrix()),
                *waterH,
                // Softness and ripple in world units now: how thick the seam is
                // in yards of water, which does not change with where the
                // camera is looking.
                0.030f,   // meniscus half-thickness
                0.004f,   // ripple on the surface height
                globalTime, crossing, cmd);
        }
    }
}

void Renderer::renderPostSceneOverlays(VkCommandBuffer cmd,
                                       game::GameHandler* /*gameHandler*/) {
    // Ghost mode desaturation: cold blue-grey overlay when dead/ghost
    if (ghostMode_ && overlaySystem_) {
        overlaySystem_->renderOverlay(glm::vec4(0.30f, 0.35f, 0.42f, 0.45f), cmd);
    }

    // Brightness overlay, applied before the minimap so it doesn't affect UI.
    if (overlaySystem_) {
        float br = postProcessPipeline_ ? postProcessPipeline_->getBrightness() : 1.0f;
        if (br < 0.99f) {
            // Black overlay at alpha (1-br) darkens as scene*br (a true multiply).
            overlaySystem_->renderOverlay(glm::vec4(0.0f, 0.0f, 0.0f, 1.0f - br), cmd);
        } else if (br > 1.01f) {
            // Multiply scene by br instead of lerping to white (washout). The
            // water refraction shader divides br back out of its captured
            // scene sample so this doesn't compound through the history.
            overlaySystem_->renderBrightnessScale(br, cmd);
        }
    }

    // HUD map drawing is deferred until after post-processing in endFrame().
}

/// The minimap disc, over whatever has been drawn so far.
void Renderer::renderMinimapOverlay(VkCommandBuffer cmd,
                                    game::GameHandler* gameHandler) {
    // A cinematic owns the picture; do not leave the native minimap floating
    // over the authored flight. This does not change the user's minimap setting.
    if (cameraController && cameraController->isScriptedView()) return;
    if (minimap && minimap->isEnabled() && camera && window) {
        glm::vec3 minimapCenter = camera->getPosition();
        if (cameraController && cameraController->isThirdPerson())
            minimapCenter = characterPosition;
        float minimapPlayerOrientation = 0.0f;
        bool hasMinimapPlayerOrientation = false;
        if (cameraController) {
            // Render-space character yaw faces north at 180 degrees; the
            // minimap shader arrow faces north at 0. Match the mirrored
            // minimap texture by flipping the visual arrow vertically.
            minimapPlayerOrientation = glm::radians(characterYaw);
            hasMinimapPlayerOrientation = true;
        } else if (gameHandler) {
            // movementInfo.orientation is canonical yaw: north is 0, east is +pi/2.
            // Match the mirrored minimap texture by flipping the visual
            // arrow vertically.
            minimapPlayerOrientation = glm::pi<float>() - gameHandler->getMovementInfo().orientation;
            hasMinimapPlayerOrientation = true;
        }
        const VkExtent2D minimapExtent = vkCtx->getSwapchainExtent();
        minimap->render(cmd, *camera, minimapCenter,
                        window->getWidth(), window->getHeight(),
                        minimapExtent,
                        minimapPlayerOrientation, hasMinimapPlayerOrientation);
    }
}

bool Renderer::waterDrawsInContinuePass() const {
    if (!waterRenderer || !vkCtx) return false;
    if (vkCtx->getMsaaSamples() > VK_SAMPLE_COUNT_1_BIT) {
        // The 1x water pass targets the swapchain directly, so it cannot serve a
        // frame whose scene went to an off-screen post-processing target.
        const bool offscreenScene =
            postProcessPipeline_ && postProcessPipeline_->getSceneFramebuffer() != VK_NULL_HANDLE;
        return !offscreenScene && waterRenderer->hasWater1xPass();
    }
    return vkCtx->getSceneContinueRenderPass() != VK_NULL_HANDLE;
}

// initPostProcess(), resizePostProcess(), shutdownPostProcess() removed -
// post-process pipeline is now handled by Vulkan (Phase 6 cleanup).

void Renderer::setActiveMapName(const std::string& name) {
    if (terrainManager) terrainManager->setMapName(name);
    if (minimap) minimap->setMapName(name);
    if (worldMap) worldMap->setMapName(name);
    if (wmoRenderer) wmoRenderer->setMapName(name);
    // The map's WDL far terrain (World\\Maps\\<map>\\<map>.wdl); maps without one
    // (most instances) simply have none.
    if (terrainRenderer) {
        pipeline::WDLTerrain wdl;
        if (cachedAssetManager && !name.empty()) {
            const auto bytes = cachedAssetManager->readFileOptional("World\\Maps\\" + name + "\\" + name + ".wdl");
            if (!bytes.empty()) wdl = pipeline::WDLLoader::load(bytes);
        }
        terrainRenderer->setDistantTerrain(wdl);
    }
}

bool Renderer::initializeRenderers(pipeline::AssetManager* assetManager, const std::string& mapName) {
    if (!assetManager) {
        LOG_ERROR("Asset manager is null");
        return false;
    }

    LOG_INFO("Initializing renderers for map: ", mapName);

    // Scan for custom zones on first initialization
    if (customZones_.empty()) {
        customZones_ = pipeline::CustomZoneDiscovery::scan({"custom_zones", "output"});
        if (!customZones_.empty()) {
            LOG_INFO("=== Custom Zones Available ===");
            for (const auto& z : customZones_) {
                LOG_INFO("  ", z.name, " (", z.directory, ")",
                         z.hasCreatures ? " [NPCs]" : "",
                         z.hasQuests ? " [Quests]" : "");
            }
            LOG_INFO("==============================");
        }
    }

    // Create terrain renderer if not already created
    if (!terrainRenderer) {
        terrainRenderer = std::make_unique<TerrainRenderer>();
        if (!terrainRenderer->initialize(vkCtx, perFrameSetLayout, assetManager)) {
            LOG_ERROR("Failed to initialize terrain renderer");
            terrainRenderer.reset();
            return false;
        }
        if (shadowRenderPass != VK_NULL_HANDLE) {
            terrainRenderer->initializeShadow(shadowRenderPass);
        }
    } else if (!terrainRenderer->hasShadowPipeline() && shadowRenderPass != VK_NULL_HANDLE) {
        terrainRenderer->initializeShadow(shadowRenderPass);
    }

    // Create water renderer if not already created
    if (!waterRenderer) {
        waterRenderer = std::make_unique<WaterRenderer>();
        if (!waterRenderer->initialize(vkCtx, perFrameSetLayout)) {
            LOG_ERROR("Failed to initialize water renderer");
            waterRenderer.reset();
        }
    }

    // Create minimap if not already created
    if (!minimap) {
        minimap = std::make_unique<Minimap>();
        if (!minimap->initialize(vkCtx, perFrameSetLayout)) {
            LOG_ERROR("Failed to initialize minimap");
            minimap.reset();
        }
    }

    // Create world map if not already created
    if (!worldMap) {
        worldMap = std::make_unique<WorldMap>();
        if (!worldMap->initialize(vkCtx, assetManager)) {
            LOG_ERROR("Failed to initialize world map");
            worldMap.reset();
        }
    }

    // Create M2, WMO, and Character renderers
    if (!m2Renderer) {
        m2Renderer = std::make_unique<M2Renderer>();
        if (!m2Renderer->initialize(vkCtx, perFrameSetLayout, assetManager))
            LOG_ERROR("M2Renderer initialization failed");
        if (swimEffects) {
            swimEffects->setM2Renderer(m2Renderer.get());
        }
        // Initialize SpellVisualSystem once M2Renderer is available (§4.4)
        if (!spellVisualSystem_) {
            spellVisualSystem_ = std::make_unique<SpellVisualSystem>();
            spellVisualSystem_->initialize(m2Renderer.get(), this);
        }
    }

    // The original client's skies are camera-centered M2 models selected
    // through LightParams and LightSkybox, on every map that names one - not
    // Outland alone, which is where this was built and where it stayed. The
    // lookup was opened to all maps and this was not, so it went on doing
    // nothing anywhere else: without the renderer there is nothing to draw
    // into.
    //
    // It keeps its own no-depth renderer so the sky draws behind terrain and
    // never enters world collision.
    if (!skyboxModelRenderer_) {
        skyboxModelRenderer_ = std::make_unique<M2Renderer>();
        skyboxModelRenderer_->setSkyMode(true);
        if (!skyboxModelRenderer_->initialize(vkCtx, perFrameSetLayout, assetManager)) {
            LOG_WARNING("Sky M2 renderer initialization failed");
            skyboxModelRenderer_.reset();
        }
    }

    // HiZ occlusion culling disabled - the pyramid build + blocking fence was
    // the main frame-rate bottleneck.  GPU frustum culling alone provides good
    // draw-call reduction without the per-frame GPU stall.  HiZ can be re-
    // enabled once the pyramid build is moved to an async compute queue.
    if (!wmoRenderer) {
        wmoRenderer = std::make_unique<WMORenderer>();
        if (!wmoRenderer->initialize(vkCtx, perFrameSetLayout, assetManager))
            LOG_ERROR("WMORenderer initialization failed");
        if (shadowRenderPass != VK_NULL_HANDLE) {
            if (!wmoRenderer->initializeShadow(shadowRenderPass))
                LOG_WARNING("WMO shadow pipeline initialization failed");
        }
    }

    // Renderer components can be recreated during map transitions. Restore the
    // configured view distance instead of falling back to their defaults.
    setViewDistance(viewDistance_);
    setSharpStars(sharpStars_);

    // Initialize shadow pipelines for M2 if not yet done
    if (m2Renderer && shadowRenderPass != VK_NULL_HANDLE && !m2Renderer->hasShadowPipeline()) {
        if (!m2Renderer->initializeShadow(shadowRenderPass))
            LOG_WARNING("M2 shadow pipeline initialization failed");
    }
    if (!characterRenderer) {
        characterRenderer = std::make_unique<CharacterRenderer>();
        if (!characterRenderer->initialize(vkCtx, perFrameSetLayout, assetManager))
            LOG_ERROR("CharacterRenderer initialization failed");
        if (shadowRenderPass != VK_NULL_HANDLE) {
            if (!characterRenderer->initializeShadow(shadowRenderPass))
                LOG_WARNING("Character shadow pipeline initialization failed");
        }
    }

    // Initialize AnimationController (§4.2)
    if (!animationController_) {
        animationController_ = std::make_unique<AnimationController>();
        animationController_->initialize(this);
    }

    // Create and initialize terrain manager
    if (!terrainManager) {
        terrainManager = std::make_unique<TerrainManager>();
        if (!terrainManager->initialize(assetManager, terrainRenderer.get())) {
            LOG_ERROR("Failed to initialize terrain manager");
            terrainManager.reset();
            return false;
        }
        // Set water renderer for terrain streaming
        if (waterRenderer) {
            terrainManager->setWaterRenderer(waterRenderer.get());
        }
        // Set M2 renderer for doodad loading during streaming
        if (m2Renderer) {
            terrainManager->setM2Renderer(m2Renderer.get());
        }
        // Set WMO renderer for building loading during streaming
        if (wmoRenderer) {
            terrainManager->setWMORenderer(wmoRenderer.get());
        }
        // A WMO's child M2 doodads - a ship's sails, its paddlewheel - are moved
        // and destroyed through this pointer. It was never set, so every one of
        // those paths was behind a null check that never passed: the doodads
        // were created at the origin, never given their parent's transform, and
        // so drawn at the middle of the map rather than on the ship. Static
        // world doodads were unaffected, because terrain streaming places those
        // at their world position itself and never goes through the parent.
        if (wmoRenderer && m2Renderer) {
            wmoRenderer->setM2Renderer(m2Renderer.get());
        }
        // Set ambient sound manager for environmental audio emitters
        if (audioCoordinator_->getAmbientSoundManager()) {
            terrainManager->setAmbientSoundManager(audioCoordinator_->getAmbientSoundManager());
        }
        // Pass asset manager to character renderer for texture loading
        if (characterRenderer) {
            characterRenderer->setAssetManager(assetManager);
        }
        // Wire asset manager to minimap for tile texture loading
        if (minimap) {
            minimap->setAssetManager(assetManager);
            // Parse the archive lookup during world initialization, before an
            // intro frame first composites the minimap. Console logs measured
            // this lazy parse at roughly 0.4–0.5 seconds inside beginFrame.
            minimap->ensureTRSParsed();
        }
        // Wire terrain manager, WMO renderer, and water renderer to camera controller
        if (cameraController) {
            cameraController->setTerrainManager(terrainManager.get());
            if (wmoRenderer) {
                cameraController->setWMORenderer(wmoRenderer.get());
            }
            if (m2Renderer) {
                cameraController->setM2Renderer(m2Renderer.get());
            }
            if (waterRenderer) {
                cameraController->setWaterRenderer(waterRenderer.get());
            }
        }
    }

    // Set map name on sub-renderers
    setActiveMapName(mapName);

    // Initialize audio managers
    if (audioCoordinator_->getMusicManager() && assetManager && !cachedAssetManager) {
        audio::AudioEngine::instance().setAssetManager(assetManager);
        audioCoordinator_->getMusicManager()->initialize(assetManager);
        if (audioCoordinator_->getFootstepManager()) {
            audioCoordinator_->getFootstepManager()->initialize(assetManager);
        }
        if (audioCoordinator_->getActivitySoundManager()) {
            audioCoordinator_->getActivitySoundManager()->initialize(assetManager);
        }
        if (audioCoordinator_->getMountSoundManager()) {
            audioCoordinator_->getMountSoundManager()->initialize(assetManager);
        }
        if (audioCoordinator_->getNpcVoiceManager()) {
            audioCoordinator_->getNpcVoiceManager()->initialize(assetManager);
        }
        if (audioCoordinator_->getPlayerVoiceManager()) {
            audioCoordinator_->getPlayerVoiceManager()->initialize(assetManager);
        }
        if (!deferredWorldInitEnabled_) {
            if (audioCoordinator_->getAmbientSoundManager()) {
                audioCoordinator_->getAmbientSoundManager()->initialize(assetManager);
            }
            if (audioCoordinator_->getUiSoundManager()) {
                audioCoordinator_->getUiSoundManager()->initialize(assetManager);
            }
            if (audioCoordinator_->getCombatSoundManager()) {
                audioCoordinator_->getCombatSoundManager()->initialize(assetManager);
            }
            if (audioCoordinator_->getSpellSoundManager()) {
                audioCoordinator_->getSpellSoundManager()->initialize(assetManager);
            }
            if (audioCoordinator_->getMovementSoundManager()) {
                audioCoordinator_->getMovementSoundManager()->initialize(assetManager);
            }
            if (questMarkerRenderer) {
                if (!questMarkerRenderer->initialize(vkCtx, perFrameSetLayout, assetManager))
                    LOG_WARNING("Quest marker renderer initialization failed (non-fatal)");
            }
            if (footprintRenderer) {
                if (!footprintRenderer->initialize(this, vkCtx, perFrameSetLayout, assetManager))
                    LOG_WARNING("Footprint renderer initialization failed (non-fatal)");
            }

            if (core::envFlagEnabled("WOWEE_PREWARM_ZONE_MUSIC", false)) {
                if (zoneManager) {
                    for (const auto& musicPath : zoneManager->getAllMusicPaths()) {
                        audioCoordinator_->getMusicManager()->preloadMusic(musicPath);
                    }
                }
                static const std::vector<std::string> tavernTracks = {
                    "Sound\\Music\\ZoneMusic\\TavernAlliance\\TavernAlliance01.mp3",
                    "Sound\\Music\\ZoneMusic\\TavernAlliance\\TavernAlliance02.mp3",
                    "Sound\\Music\\ZoneMusic\\TavernHuman\\RA_HumanTavern1A.mp3",
                    "Sound\\Music\\ZoneMusic\\TavernHuman\\RA_HumanTavern2A.mp3",
                };
                for (const auto& musicPath : tavernTracks) {
                    audioCoordinator_->getMusicManager()->preloadMusic(musicPath);
                }
            }
        } else {
            deferredWorldInitPending_ = true;
            deferredWorldInitStage_ = 0;
            deferredWorldInitCooldown_ = 0.25f;
        }

        cachedAssetManager = assetManager;

        // Enrich zone music from DBC if not already done (e.g. asset manager was null at init).
        if (zoneManager && assetManager) {
            zoneManager->enrichFromDBC(assetManager);
        }
    }

    // Snap camera to ground
    if (cameraController) {
        cameraController->reset();
    }

    return true;
}

bool Renderer::loadTestTerrain(pipeline::AssetManager* assetManager, const std::string& adtPath) {
    if (!assetManager) {
        LOG_ERROR("Asset manager is null");
        return false;
    }

    LOG_INFO("Loading test terrain: ", adtPath);

    // Extract map name from ADT path for renderer initialization
    std::string mapName;
    {
        size_t lastSep = adtPath.find_last_of("\\/");
        if (lastSep != std::string::npos) {
            std::string filename = adtPath.substr(lastSep + 1);
            size_t firstUnderscore = filename.find('_');
            mapName = filename.substr(0, firstUnderscore != std::string::npos ? firstUnderscore : filename.size());
        }
    }

    // Initialize all sub-renderers
    if (!initializeRenderers(assetManager, mapName)) {
        return false;
    }

    // Parse tile coordinates from ADT path
    // Format: World\Maps\{MapName}\{MapName}_{X}_{Y}.adt
    int tileX = 32, tileY = 49;  // defaults
    {
        size_t lastSep = adtPath.find_last_of("\\/");
        if (lastSep != std::string::npos) {
            std::string filename = adtPath.substr(lastSep + 1);
            size_t firstUnderscore = filename.find('_');
            if (firstUnderscore != std::string::npos) {
                size_t secondUnderscore = filename.find('_', firstUnderscore + 1);
                if (secondUnderscore != std::string::npos) {
                    size_t dot = filename.find('.', secondUnderscore);
                    if (dot != std::string::npos) {
                        try {
                            tileX = std::stoi(filename.substr(firstUnderscore + 1, secondUnderscore - firstUnderscore - 1));
                            tileY = std::stoi(filename.substr(secondUnderscore + 1, dot - secondUnderscore - 1));
                        } catch (...) {
                            LOG_WARNING("Failed to parse tile coords from: ", filename);
                        }
                    }
                }
            }
        }
    }

    LOG_INFO("Enqueuing initial tile [", tileX, ",", tileY, "] via terrain manager");

    // Enqueue the initial tile for async loading (avoids long sync stalls)
    if (!terrainManager->enqueueTile(tileX, tileY)) {
        LOG_ERROR("Failed to enqueue initial tile [", tileX, ",", tileY, "]");
        return false;
    }

    terrainLoaded = true;

    LOG_INFO("Test terrain loaded successfully!");
    LOG_INFO("  Chunks: ", terrainRenderer->getChunkCount());
    LOG_INFO("  Triangles: ", terrainRenderer->getTriangleCount());

    return true;
}

void Renderer::setWireframeMode(bool enabled) {
    if (terrainRenderer) {
        terrainRenderer->setWireframe(enabled);
    }
}

// One line naming how far each of the three actually drew this frame.
//
// "Distant objects float with no terrain" is a disagreement between two
// distances, and every attempt to settle it by reading the code picked the
// wrong one of the three places that compute it. This prints the answer:
// if terrain stops short of the doodads the fault is in loading the tiles,
// and if the doodads run past the setting the fault is in the cull. It is at
// warning because the default log is warnings only, and it prints on a change
// of half a tile rather than every frame.
void Renderer::logViewDistanceDiag() {
    static const bool enabled = std::getenv("WOWEE_VIEW_DIAG") != nullptr;
    if (!enabled) return;

    const float terrainFurthest = terrainRenderer
        ? terrainRenderer->getFurthestDrawnDistance() : 0.0f;
    const float m2Furthest = m2Renderer
        ? m2Renderer->getFurthestDrawnDistance() : 0.0f;

    if (std::abs(terrainFurthest - diagTerrainFurthest_) < 266.0f &&
        std::abs(m2Furthest - diagM2Furthest_) < 266.0f) {
        return;
    }
    diagTerrainFurthest_ = terrainFurthest;
    diagM2Furthest_ = m2Furthest;

    LOG_WARNING("view distance ", static_cast<int>(viewDistance_),
                ": terrain drew to ", static_cast<int>(terrainFurthest),
                ", doodads to ", static_cast<int>(m2Furthest),
                ", tiles loaded to ", getTerrainLoadRadius(),
                " (", static_cast<int>(getTerrainLoadRadius() *
                                       core::coords::TILE_SIZE), ")");
}

void Renderer::setSharpStars(bool enabled) {
    sharpStars_ = enabled;
    // Two halves of one switch: the sky model stops drawing its star layer and
    // the client's own point stars take its place. Setting either alone gives a
    // sky with no stars or a sky with two sets of them.
    if (m2Renderer) m2Renderer->setSuppressBakedStars(sharpStars_);
    if (skySystem) skySystem->setProceduralStarsEnabled(sharpStars_);
}

void Renderer::setViewDistance(float distance) {
#ifdef WOWEE_PS4
    // Old saved desktop settings must not expand the console working set.
    viewDistance_ = std::isfinite(distance)
        ? glm::clamp(distance, ps4budget::kMinViewDistance, ps4budget::kMaxViewDistance)
        : ps4budget::kDefaultViewDistance;
#else
    viewDistance_ = glm::clamp(distance, 400.0f, 2400.0f);
#endif

    if (terrainRenderer) terrainRenderer->setViewDistance(viewDistance_);
    if (wmoRenderer) wmoRenderer->setViewDistance(viewDistance_);
    if (m2Renderer) m2Renderer->setViewDistance(viewDistance_);
    if (terrainManager) {
        terrainManager->setLoadRadius(getTerrainLoadRadius());
        terrainManager->setUnloadRadius(getTerrainUnloadRadius());
    }
}

int Renderer::getTerrainLoadRadius() const {
#ifdef WOWEE_PS4
    return ps4budget::kLoadRadius;
#else
    constexpr float kAdtTileSize = core::coords::TILE_SIZE;
    return glm::clamp(static_cast<int>(std::ceil(viewDistance_ / kAdtTileSize)) + 1, 2, 6);
#endif
}
void Renderer::renderHUD() {
    if (currentCmd == VK_NULL_HANDLE) return;
    if (performanceHUD && camera) {
        performanceHUD->render(this, camera.get());
    }
}

// ──────────────────────────────────────────────────────
// Shadow mapping helpers
// ──────────────────────────────────────────────────────

// initShadowMap() and compileShadowShader() removed - shadow resources now created
// in createPerFrameResources() as part of the Vulkan shadow infrastructure.

glm::mat4 Renderer::computeLightSpaceMatrix() {
    const float kShadowLightDistance = shadowDistance_ * 3.0f;
    constexpr float kShadowNearPlane = 1.0f;
    const float kShadowFarPlane = shadowDistance_ * 6.5f;

    // Both the scene UBO and the shadow camera use rays FROM the key light.
    // Negating the vector here and flipping it by Z again disagreed with the
    // lit shaders at night and at grazing angles.
    const glm::vec3 sunDir = outdoorKeyLightTravelDirection(lightingManager
        ? lightingManager->getLightingParams().directionalDir
        : glm::vec3(0.3f, -0.7f, -0.6f));

    // LightingManager already smooths the directional light every frame. Keep
    // that continuous direction for the shadow projection as well. Quantizing
    // it into 0.5-degree steps made the entire 600-yard shadow footprint rotate
    // in a single frame, producing a wide light-switch flicker whenever the
    // threshold was crossed. Translation remains stabilized by texel snapping.

    // The projection used to be a fixed square of shadowDistance half-extent
    // centred on the player - 480 yards across on desktop, of which the half
    // behind the camera never showed a shadow to anybody. Fitting it to the
    // part of the view frustum that is within range instead cuts the world
    // span roughly in half in each axis, so the same map holds about four
    // times the texels per square yard on what the player is actually looking
    // at. See shadow_fit.hpp for why it is a sphere and not a box.
    //
    // The camera rather than the player is what the frustum belongs to; the
    // player is still what decides whether there is a world to shadow at all.
    if (!shadowCenterInitialized) {
        if (glm::dot(characterPosition, characterPosition) < 1.0f) {
            return glm::mat4(0.0f);
        }
        shadowCenterInitialized = true;
    }

    const glm::vec3 camPos = camera ? camera->getPosition() : characterPosition;
    const glm::vec3 camFwd = camera ? camera->getForward() : glm::vec3(0.0f, 1.0f, 0.0f);
    const float fovY = glm::radians(camera ? camera->getFovDegrees() : 45.0f);
    const float aspect = camera ? camera->getAspectRatio() : (16.0f / 9.0f);
    const float camNear = camera ? camera->getNearPlane() : 1.0f;
    const ShadowFrustumFit fit =
#ifdef WOWEE_PS4
        fitRadialShadow(camPos, camFwd, fovY, aspect, camNear, shadowDistance_);
#else
        fitShadowFrustum(camPos, camFwd, fovY, aspect, camNear, shadowDistance_);
#endif

    glm::vec3 center = fit.center;
    float halfExtent = fit.radius;

    // Snap the frustum to the texel grid so the projection is stable while
    // moving. The light's right/up axes are constant per frame regardless of
    // where the centre is, so they can be built first and the centre snapped
    // along them before the view matrix exists.
    float texelWorld = (4.0f * halfExtent) / static_cast<float>(SHADOW_MAP_SIZE);

    // Stable light-space axes (independent of center position)
    glm::vec3 up(0.0f, 0.0f, 1.0f);
    if (std::abs(glm::dot(sunDir, up)) > 0.99f) {
        up = glm::vec3(0.0f, 1.0f, 0.0f);
    }
    glm::vec3 lightRight = glm::normalize(glm::cross(sunDir, up));
    glm::vec3 lightUp = glm::normalize(glm::cross(lightRight, sunDir));

    // Snap the centre along the light's right and up axes so it lands on the
    // texel grid. Without it the projection slides by a fraction of a texel
    // every frame the player moves and every shadow edge in the world crawls
    // with it. See snapShadowCenter.
    center = snapShadowCenter(center, lightRight, lightUp, sunDir, texelWorld);
    shadowCenter = center;
    shadowHalfExtent_ = halfExtent;

    // Keep the far footprint for terrain occlusion and shafts. A separate
    // focused region spends the same quality-level resolution on nearby feet,
    // foliage and building edges instead of spreading it over hundreds of yards.
    const ShadowFrustumFit nearFit = fitShadowFrustum(
        camPos, camFwd, fovY, aspect, camNear, std::min(kNearShadowDistance, shadowDistance_));
    nearShadowHalfExtent_ = nearFit.radius;
    nearShadowCenter_ = snapShadowCenter(nearFit.center, lightRight, lightUp, sunDir,
        2.0f * nearFit.radius / static_cast<float>(SHADOW_MAP_SIZE));
    // Preserve upstream occluders: near receiver footprint, full far light depth.
    glm::mat4 nearView = glm::lookAt(nearShadowCenter_ - sunDir * kShadowLightDistance,
                                    nearShadowCenter_, up);
    glm::mat4 nearProj = glm::ortho(-nearFit.radius, nearFit.radius, -nearFit.radius,
                                   nearFit.radius, kShadowNearPlane, kShadowFarPlane);
    nearProj[1][1] *= -1.0f;
    nearLightSpaceMatrix_ = nearProj * nearView;

    glm::mat4 lightView = glm::lookAt(center - sunDir * kShadowLightDistance, center, up);
    glm::mat4 lightProj = glm::ortho(-halfExtent, halfExtent, -halfExtent, halfExtent,
                                     kShadowNearPlane, kShadowFarPlane);
    lightProj[1][1] *= -1.0f; // Vulkan Y-flip for shadow pass

    return lightProj * lightView;
}

void Renderer::setupWater1xPass() {
    if (!waterRenderer || !vkCtx) return;
    if (vkCtx->getMsaaSamples() == VK_SAMPLE_COUNT_1_BIT) {
        refreshSwimEffectsPass();  // scene continuation pass covers the water here
        return;
    }
    VkImageView depthView = vkCtx->getDepthResolveImageView();
    if (!depthView) {
        // Without a resolved depth buffer the single-sampled water has nothing
        // to depth test against, so it has to stay in the multisampled pass.
        LOG_WARNING("No depth resolve image available - water stays in the MSAA scene pass");
        refreshSwimEffectsPass();
        return;
    }

    waterRenderer->createWater1xPass(vkCtx->getSwapchainFormat(), vkCtx->getDepthFormat());
    waterRenderer->createWater1xFramebuffers(
        vkCtx->getSwapchainImageViews(), depthView, vkCtx->getSwapchainExtent());

    // The spray follows the water into its pass, and this is the first point at
    // which that pass exists - the swim effects were built long before it, back
    // when the only choice was the scene pass.
    refreshSwimEffectsPass();
}

// Rebuild the spray's pipelines if the pass it should draw into has changed.
// Only ever called with no frames in flight; recreatePipelines() destroys the
// old pipelines outright rather than deferring them.
void Renderer::refreshSwimEffectsPass() {
    if (!swimEffects || !vkCtx) return;
    const bool wasWithWater = swimEffectsDrawWithWater_;
    syncSwimEffectsTargetPass();
    if (swimEffectsDrawWithWater_ != wasWithWater) {
        vkDeviceWaitIdle(vkCtx->getDevice());
        swimEffects->recreatePipelines();
    }
}

// ========================= Multithreaded Secondary Command Buffers =========================

bool Renderer::createSecondaryCommandResources() {
    if (!vkCtx) return false;
    VkDevice device = vkCtx->getDevice();
    uint32_t queueFamily = vkCtx->getGraphicsQueueFamily();

    VkCommandPoolCreateInfo poolCI{};
    poolCI.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolCI.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolCI.queueFamilyIndex = queueFamily;

    // Create worker command pools (one per worker thread)
    for (uint32_t w = 0; w < NUM_WORKERS; ++w) {
        if (vkCreateCommandPool(device, &poolCI, nullptr, &workerCmdPools_[w]) != VK_SUCCESS) {
            LOG_ERROR("Failed to create worker command pool ", w);
            return false;
        }
    }

    // Create main-thread secondary command pool
    if (vkCreateCommandPool(device, &poolCI, nullptr, &mainSecondaryCmdPool_) != VK_SUCCESS) {
        LOG_ERROR("Failed to create main secondary command pool");
        return false;
    }

    // Allocate secondary command buffers
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_SECONDARY;
    allocInfo.commandBufferCount = 1;

    // Each concurrently recorded worker secondary owns a dedicated command pool.
    const uint32_t workerSecondaries[] = { SEC_TERRAIN, SEC_WMO, SEC_CHARS, SEC_M2, SEC_POST };
    for (uint32_t w = 0; w < NUM_WORKERS; ++w) {
        allocInfo.commandPool = workerCmdPools_[w];
        for (uint32_t f = 0; f < MAX_FRAMES; ++f) {
            if (vkAllocateCommandBuffers(device, &allocInfo, &secondaryCmds_[workerSecondaries[w]][f]) != VK_SUCCESS) {
                LOG_ERROR("Failed to allocate worker secondary buffer w=", w, " f=", f);
                return false;
            }
        }
    }

    // the blended-pass secondaries come from the pool of the worker that records them
    // right after its opaque secondary (WMO: worker 1, M2: worker 3).
    const std::pair<uint32_t, uint32_t> blendSecondaries[] = { {SEC_WMO_BLEND, 1u}, {SEC_CHAR_BLEND, 2u}, {SEC_M2_BLEND, 3u} }; // 4.1504 characters: worker 2
    for (const auto& [idx, worker] : blendSecondaries) {
        allocInfo.commandPool = workerCmdPools_[worker];
        for (uint32_t f = 0; f < MAX_FRAMES; ++f) {
            if (vkAllocateCommandBuffers(device, &allocInfo, &secondaryCmds_[idx][f]) != VK_SUCCESS) {
                LOG_ERROR("Failed to allocate blend secondary buffer idx=", idx, " f=", f);
                return false;
            }
        }
    }

    const uint32_t mainSecondaries[] = { SEC_SKY, SEC_SELECTION, SEC_IMGUI };
    for (uint32_t idx : mainSecondaries) {
        allocInfo.commandPool = mainSecondaryCmdPool_;
        for (uint32_t f = 0; f < MAX_FRAMES; ++f) {
            if (vkAllocateCommandBuffers(device, &allocInfo, &secondaryCmds_[idx][f]) != VK_SUCCESS) {
                LOG_ERROR("Failed to allocate main secondary buffer idx=", idx, " f=", f);
                return false;
            }
        }
    }

    parallelRecordingEnabled_ = true;
    LOG_INFO("Multithreaded rendering: ", NUM_WORKERS, " worker threads, ",
             NUM_SECONDARIES, " secondary buffers [ENABLED]");
    return true;
}

void Renderer::destroySecondaryCommandResources() {
    if (!vkCtx) return;
    VkDevice device = vkCtx->getDevice();
    vkDeviceWaitIdle(device);

    // Secondary buffers are freed when their pool is destroyed
    for (auto& workerCmdPool : workerCmdPools_) {
        if (workerCmdPool) {
            vkDestroyCommandPool(device, workerCmdPool, nullptr);
            workerCmdPool = VK_NULL_HANDLE;
        }
    }
    if (mainSecondaryCmdPool_) {
        vkDestroyCommandPool(device, mainSecondaryCmdPool_, nullptr);
        mainSecondaryCmdPool_ = VK_NULL_HANDLE;
    }

    for (auto& arr : secondaryCmds_)
        for (auto& cmd : arr)
            cmd = VK_NULL_HANDLE;

    parallelRecordingEnabled_ = false;
}

VkCommandBuffer Renderer::beginSecondary(uint32_t secondaryIndex) {
    uint32_t frame = vkCtx->getCurrentFrame();
    VkCommandBuffer cmd = secondaryCmds_[secondaryIndex][frame];

    VkCommandBufferInheritanceInfo inheritInfo{};
    inheritInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO;
    inheritInfo.renderPass = activeRenderPass_;
    inheritInfo.subpass = 0;
    inheritInfo.framebuffer = activeFramebuffer_;

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT
                    | VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT;
    beginInfo.pInheritanceInfo = &inheritInfo;

    VkResult result = vkBeginCommandBuffer(cmd, &beginInfo);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkBeginCommandBuffer failed for secondary ", secondaryIndex,
                  " frame ", frame, " result=", static_cast<int>(result));
    }
    return cmd;
}

void Renderer::setSecondaryViewportScissor(VkCommandBuffer cmd) {
    VkViewport vp{};
    vp.width = static_cast<float>(activeRenderExtent_.width);
    vp.height = static_cast<float>(activeRenderExtent_.height);
    vp.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &vp);

    VkRect2D sc{};
    sc.extent = activeRenderExtent_;
    vkCmdSetScissor(cmd, 0, 1, &sc);
}

void Renderer::renderReflectionPass() {
    if (!waterRenderer || !camera || !waterRenderer->hasReflectionPass() || !waterRenderer->hasSurfaces()) return;
    if (currentCmd == VK_NULL_HANDLE || !reflPerFrameUBOMapped) return;

    // B39: planar water reflections are the most expensive optional pass in
    // the frame, and the cost is not in the water at all - the block below
    // re-runs sky, terrain and WMO from the mirrored camera, so every visible
    // chunk and building is culled and submitted a second time, on the main
    // thread, before the multithreaded main pass even starts. In any outdoor
    // zone with a lake, river or coastline that is close to a second terrain
    // and WMO pass per frame.
    //
    // On PS4 that is not affordable at the frame times this build is aiming
    // for, so the pass is off unless asked for. `extWaterReflections` is an
    // ordinary graphics option and takes effect on the next frame: it costs
    // work rather than resources, so nothing has to be reallocated to change
    // it. Desktop keeps reflections on, where the second pass was never the
    // limiting cost.
#if defined(WOWEE_PS4)
    constexpr const char* kDefaultReflections = "0";
#else
    constexpr const char* kDefaultReflections = "1";
#endif
    if (addons::storedCVarValue("extWaterReflections", kDefaultReflections) == "0") {
        return;
    }

    // Select the current frame's pre-bound reflection descriptor set
    // (each frame's set was bound to its own shadow depth view at init).
    uint32_t frame = vkCtx->getCurrentFrame();
    VkDescriptorSet reflDescSet = reflPerFrameDescSet[frame];

    // Reflection pass uses 1x MSAA. Scene pipelines must be render-pass-compatible,
    // which requires matching sample counts. Only render scene into reflection when MSAA is off.
    bool canRenderScene = (vkCtx->getMsaaSamples() == VK_SAMPLE_COUNT_1_BIT);

    // Find dominant water height near camera
    const glm::vec3 camPos = camera->getPosition();
    auto waterH = waterRenderer->getDominantWaterHeight(camPos);
    if (!waterH) return;

    float waterHeight = *waterH;

    // Skip reflection if camera is underwater (Z is up)
    if (camPos.z < waterHeight + 0.5f) return;

    // Compute reflected view and oblique projection
    glm::mat4 reflView = WaterRenderer::computeReflectedView(*camera, waterHeight);
    glm::mat4 reflProj = WaterRenderer::computeObliqueProjection(
        camera->getProjectionMatrix(), reflView, waterHeight);

    // Update water renderer's reflection UBO with the reflected viewProj
    waterRenderer->updateReflectionUBO(reflProj * reflView);

    // Fill the reflection per-frame UBO (same as normal but with reflected matrices)
    GPUPerFrameData reflData = currentFrameData;
    reflData.view = reflView;
    reflData.projection = reflProj;
    // Reflected camera position (Z is up)
    glm::vec3 reflPos = camPos;
    reflPos.z = 2.0f * waterHeight - reflPos.z;
    reflData.viewPos = glm::vec4(reflPos, 1.0f);
    std::memcpy(reflPerFrameUBOMapped, &reflData, sizeof(GPUPerFrameData));

    // Begin reflection render pass (clears to black; scene rendered if pipeline-compatible)
    if (!waterRenderer->beginReflectionPass(currentCmd)) return;

    if (canRenderScene) {
        // Render scene into reflection texture (sky + terrain + WMO only for perf)
        if (skySystem) {
            auto* reflSkybox = skySystem->getSkybox();
            const auto* reflectionGameHandler = core::Application::getInstance().getGameHandler();
            // The same builder the two scene paths use, rather than a third
            // hand-written copy of it - which is what sky_params_from_lighting.hpp
            // was written to stop, and this was the copy it missed.
            //
            // Two fields were wrong in it, both about the sun. It set sunColor
            // from the DIFFUSE band, which is the colour of the light landing on
            // the ground, not the colour of the disc: LightParams carries a sun
            // colour of its own in channel 9, and the lighting manager already
            // samples it into sunColor. And it left cloudColor at the struct's
            // default grey instead of the zone's own cloud band, so a reflected
            // sunset had white clouds over an orange sky. Water reflected a sun
            // and a sky that the sky above it was not drawing.
            //
            // Reflections share the frame's resolved forecast with the main sky.
            // The visual hour already comes from the lighting manager.
            const rendering::SkyParams skyParams = rendering::skyParamsFromLighting(
                lightingManager ? lightingManager->getVisualTimeOfDayHours()
                                : (reflSkybox ? reflSkybox->getTimeOfDay() : 12.0f),
                -1.0f,
                resolvedWeatherIntensity_,
                lightingManager ? &lightingManager->getLightingParams() : nullptr,
                skyboxMatchesLighting_ && skyboxModelRenderer_ && skyboxModelInstanceId_ != 0,
                lightingManager ? lightingManager->getActiveSkyboxFlags() : 0,
                reflectionGameHandler ? reflectionGameHandler->getCurrentMapId() : 0xffffffffu);
            skySystem->render(currentCmd, reflDescSet, *camera, skyParams);
            skySystem->renderAtmosphere(currentCmd, reflDescSet, *camera, skyParams);
        }
        if (terrainRenderer && terrainEnabled) {
            terrainRenderer->render(currentCmd, reflDescSet, *camera);
        }
        if (wmoRenderer) {
            wmoRenderer->render(currentCmd, reflDescSet, *camera);
        }
    }

    waterRenderer->endReflectionPass(currentCmd);
}

void Renderer::renderShadowPass() {
    ZoneScopedN("Renderer::renderShadowPass");
    static const bool skipShadows = (std::getenv("WOWEE_SKIP_SHADOWS") != nullptr);
    if (skipShadows) return;
    if (shadowDepthImage[0] == VK_NULL_HANDLE) return;
    if (currentCmd == VK_NULL_HANDLE) return;
    // Shadows off still runs the pass, and the pass still clears the map and
    // leaves it in the layout its readers expect - it simply draws nothing
    // into it. Returning here instead left the image untransitioned while it
    // stayed bound for sampling, which is the shape of fault that takes the
    // device down rather than drawing something wrong.
    // What casts, from extShadowQuality. Level 0 draws nothing into the map,
    // level 1 the ground only, level 2 and up everything that stands on it.
    // The pass still runs at level 0 for the reason above: it is what leaves
    // the image in the layout its readers expect.
    const bool drawCasters = shadowsEnabled && shadowLevelDrawsCasters(shadowQuality_);
    const bool drawObjectCasters = drawCasters && shadowLevelDrawsObjects(shadowQuality_);
    static int reportedShadowQuality = -1;
    if (reportedShadowQuality != shadowQuality_) {
        reportedShadowQuality = shadowQuality_;
        LOG_INFO("[SHADOW_SCOPE] quality=", shadowQuality_, " mapSide=", SHADOW_MAP_SIZE,
                 " terrain=", drawCasters, " objects=", drawObjectCasters,
                 "; quality 0 clears only, 1 terrain only, 2+ includes NPCs/trees/buildings; saved setting preserved");
    }

    // Shadows render every frame - throttling causes visible flicker on player/NPCs

    // lightSpaceMatrix was already computed at frame start (before updatePerFrameUBO).
    // Zero matrix means character position isn't set yet - skip shadow pass entirely.
    if (lightSpaceMatrix == glm::mat4(0.0f)) return;
    uint32_t frame = vkCtx->getCurrentFrame();

    // Barrier 1: transition this frame's shadow map into writable depth layout.
    VkImageMemoryBarrier2 b1{};
    b1.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    b1.dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    b1.oldLayout = shadowDepthLayout_[frame];
    b1.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    b1.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b1.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b1.srcAccessMask = (shadowDepthLayout_[frame] == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        ? VK_ACCESS_SHADER_READ_BIT
        : 0;
    b1.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                       VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    b1.image = shadowDepthImage[frame];
    b1.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT, .baseMipLevel = 0, .levelCount = 1, .baseArrayLayer = 0, .layerCount = 1};
    VkPipelineStageFlags srcStage = (shadowDepthLayout_[frame] == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT
        : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    b1.srcStageMask = srcStage;
    VkDependencyInfo b1Dep{.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    b1Dep.dependencyFlags = 0;
    b1Dep.imageMemoryBarrierCount = 1;
    b1Dep.pImageMemoryBarriers = &b1;
    cmdPipelineBarrier2(currentCmd, b1Dep);

    // Begin shadow render pass
    VkRenderPassBeginInfo rpInfo{};
    rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rpInfo.renderPass = shadowRenderPass;
    rpInfo.framebuffer = shadowFramebuffer[frame];
    rpInfo.renderArea = {.offset = {.x = 0, .y = 0}, .extent = {.width = SHADOW_MAP_SIZE * 2, .height = SHADOW_MAP_SIZE}};
    VkClearValue clear{};
    clear.depthStencil = {.depth = 1.0f, .stencil = 0};
    rpInfo.clearValueCount = 1;
    rpInfo.pClearValues = &clear;
    vkCmdBeginRenderPass(currentCmd, &rpInfo, VK_SUBPASS_CONTENTS_INLINE);

    // Casters use the finite light-space volume, including upstream geometry
    // that can shadow this receiver footprint. Keep the legacy radius argument
    // for the renderer interfaces; it is not a caster visibility bound.
    const float shadowCullRadius =
        (shadowHalfExtent_ > 1.0f ? shadowHalfExtent_ : shadowDistance_) * 1.35f;
    // With shadows off the pass still begins and ends, so the map is cleared
    // and left where its readers expect it; only the casters are skipped.
    // Fine-grained CPU shadow timing is diagnostic-only. Sampling every sub-pass
    // every frame added multiple steady_clock calls to a serial prefix of the
    // frame even though the values were printed only once per 300 frames.
    static uint32_t shadowTimingFrames = 0;
    const bool profileShadowTiming = (++shadowTimingFrames % 300u) == 1u;
    double terrainShadowMs = 0.0, wmoShadowMs = 0.0, m2ShadowMs = 0.0, characterShadowMs = 0.0;
    auto stamp = profileShadowTiming ? std::chrono::steady_clock::now()
                                     : std::chrono::steady_clock::time_point{};
    const auto markShadowStage = [&](double& bucket) {
        if (!profileShadowTiming) return;
        const auto now = std::chrono::steady_clock::now();
        bucket += std::chrono::duration<double, std::milli>(now - stamp).count();
        stamp = now;
    };
    if (drawCasters && drawObjectCasters && m2Renderer) {
        m2Renderer->beginShadowFrame();
        markShadowStage(m2ShadowMs);
    }
    // Both actual camera clip volumes can sample the atlas. The reflected
    // oblique projection must be included even when no reflected surface
    // lies in the main camera's receiver hull.
    const bool haveReceiverHull = camera && camera->getFarPlane() > camera->getNearPlane();
    // The camera clip transform is identical for both cascades. Building it in
    // the loop paid two projection/view matrix multiplies on every shadowed
    // frame before any caster was considered.
    const glm::mat4 cameraClip = haveReceiverHull
        ? camera->getProjectionMatrix() * camera->getViewMatrix()
        : glm::mat4(1.0f);
    glm::mat4 reflectionClip(1.0f);
    bool haveReflectionReceivers = false;
#ifdef WOWEE_PS4
    constexpr const char* shadowReflectionDefault = "0";
#else
    constexpr const char* shadowReflectionDefault = "1";
#endif
    if (haveReceiverHull && waterRenderer && waterRenderer->hasReflectionPass() &&
        waterRenderer->hasSurfaces() && reflPerFrameUBOMapped &&
        vkCtx->getMsaaSamples() == VK_SAMPLE_COUNT_1_BIT &&
        addons::storedCVarValue("extWaterReflections", shadowReflectionDefault) != "0") {
        const auto waterHeight = waterRenderer->getDominantWaterHeight(camera->getPosition());
        if (waterHeight && camera->getPosition().z >= *waterHeight + 0.5f) {
            const auto reflectionView = WaterRenderer::computeReflectedView(*camera,*waterHeight);
            reflectionClip = WaterRenderer::computeObliqueProjection(
                camera->getProjectionMatrix(),reflectionView,*waterHeight) * reflectionView;
            haveReflectionReceivers = true;
        }
    }
    for (uint32_t cascade = 0; cascade < 2; ++cascade) {
    const auto region = shadowAtlasRegion(SHADOW_MAP_SIZE, cascade);
    const uint32_t side = region.side;
    const int32_t origin = static_cast<int32_t>(region.x);
    VkViewport vp{.x = static_cast<float>(origin), .y = 0,
        .width = static_cast<float>(side), .height = static_cast<float>(side),
        .minDepth = 0.0f, .maxDepth = 1.0f};
    vkCmdSetViewport(currentCmd, 0, 1, &vp);
    VkRect2D sc{.offset = {.x = origin, .y = 0}, .extent = {.width = side, .height = side}};
    vkCmdSetScissor(currentCmd, 0, 1, &sc);
    const glm::mat4& cascadeMatrix = cascade == 0 ? nearLightSpaceMatrix_ : lightSpaceMatrix;
    const glm::vec3& cascadeCenter = cascade == 0 ? nearShadowCenter_ : shadowCenter;
    const float cascadeRadius = cascade == 0 ? nearShadowHalfExtent_ * 1.35f : shadowCullRadius;
    ShadowReceiverHull receiverHull, reflectionReceiverHull;
    // Clip receiver volumes to the cascade before extruding along the light.
    // Upstream/offscreen blockers remain eligible; shadow range is unchanged.
    const float cascadeExtent = cascade == 0 ? nearShadowHalfExtent_ : shadowHalfExtent_;
    const float receiverSupport = 4.0f * cascadeExtent / static_cast<float>(side);
    if (haveReceiverHull) {
        receiverHull.buildClipped(cameraClip, cascadeMatrix, receiverSupport);
        if (haveReflectionReceivers) {
            reflectionReceiverHull.buildClipped(reflectionClip,cascadeMatrix,receiverSupport);
            receiverHull.includeAdditional(&reflectionReceiverHull);
        }
    }
    const auto* receiver = haveReceiverHull ? &receiverHull : nullptr;
    if (drawCasters) {
    if (terrainRenderer) {
        terrainRenderer->renderShadow(currentCmd, cascadeMatrix, cascadeCenter, cascadeRadius, cascade, receiver);
            markShadowStage(terrainShadowMs);
    }
    // Buildings, doodads, creatures, NPCs and every player character use the
    // light's own volume, so off-camera occluders remain eligible as well.
    if (drawObjectCasters) {
        if (wmoRenderer) {
            wmoRenderer->renderShadow(currentCmd, cascadeMatrix, cascadeCenter, cascadeRadius, cascade, receiver);
            markShadowStage(wmoShadowMs);
        }
        if (m2Renderer) {
            // The far atlas region is 512x512 while the near region is 1024.
            // Omit far doodads whose conservative projected diameter cannot
            // cover one far texel; the focused near map still retains every
            // intersecting caster. 2.06 used SHADOW_MAP_SIZE here, which was
            // half a far texel and left thousands of sub-pixel casters alive.
            const float minCasterDiameter = cascade == 0 ? 0.0f
                : 4.0f * shadowHalfExtent_ / static_cast<float>(SHADOW_MAP_SIZE);
            m2Renderer->renderShadow(currentCmd, cascadeMatrix, globalTime,
                cascadeCenter, cascadeRadius, cascade, minCasterDiameter,
                receiver);
            markShadowStage(m2ShadowMs);
        }
        if (characterRenderer) {
            const float minCharacterDiameter = cascade == 0 ? 0.0f
                : 4.0f * shadowHalfExtent_ / static_cast<float>(SHADOW_MAP_SIZE);
            characterRenderer->renderShadow(currentCmd, cascadeMatrix, cascadeCenter,
                cascadeRadius, cascade, minCharacterDiameter, receiver);
            markShadowStage(characterShadowMs);
        }
    }
    }  // drawCasters
    }  // atlas regions; disjoint viewport/scissor, one clear and transition
    if (drawCasters && drawObjectCasters && m2Renderer) m2Renderer->endShadowFrame();

    if (profileShadowTiming)
        LOG_INFO("[SHADOW_PERF] terrainMs=",terrainShadowMs," wmoMs=",wmoShadowMs,
                 " m2Ms=",m2ShadowMs," charactersMs=",characterShadowMs,
                 " quality=",shadowQuality_," objectCasters=",drawObjectCasters,
                 " mapSide=",SHADOW_MAP_SIZE," receiverRadius=",shadowHalfExtent_,
                 " nearRadius=",nearShadowHalfExtent_, " atlasWidth=",SHADOW_MAP_SIZE*2,
                 " receiverClip=",haveReceiverHull," reflectionReceivers=",haveReflectionReceivers,
                 " nearWorldTexel=",2.0f*nearShadowHalfExtent_/SHADOW_MAP_SIZE,
                 " farWorldTexel=",4.0f*shadowHalfExtent_/SHADOW_MAP_SIZE);

    vkCmdEndRenderPass(currentCmd);

    // Barrier 2: DEPTH_STENCIL_ATTACHMENT_OPTIMAL → SHADER_READ_ONLY_OPTIMAL
    VkImageMemoryBarrier2 b2{};
    b2.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    b2.srcStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    b2.dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    b2.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    b2.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b2.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b2.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b2.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    b2.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    b2.image = shadowDepthImage[frame];
    b2.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT, .baseMipLevel = 0, .levelCount = 1, .baseArrayLayer = 0, .layerCount = 1};
    VkDependencyInfo b2Dep{.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    b2Dep.dependencyFlags = 0;
    b2Dep.imageMemoryBarrierCount = 1;
    b2Dep.pImageMemoryBarriers = &b2;
    cmdPipelineBarrier2(currentCmd, b2Dep);
    shadowDepthLayout_[frame] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
#ifdef WOWEE_PS4
    shadowDepthRecorded_ = true;
    shadowDepthExpectedPlayer_[frame] = glm::vec2(
        (nearLightSpaceMatrix_ * glm::vec4(characterPosition, 1.0f)).z,
        (lightSpaceMatrix * glm::vec4(characterPosition, 1.0f)).z);
    shadowDepthReceiptQuality_[frame] = shadowQuality_;
    shadowDepthReceiptCasters_[frame] = drawCasters;
#endif
    if (vkCtx) vkCtx->gpuMark(currentCmd, "shadows");
}

// Build the per-frame render graph for off-screen pre-passes.
// Declares passes as graph nodes with input/output dependencies.
// compile() performs topological sort; execute() runs them with auto barriers.
void Renderer::buildFrameGraph(game::GameHandler* gameHandler) {
    (void)gameHandler;
    if (!renderGraph_) return;

    // The pre-pass topology is static for the lifetime of a Renderer. Rebuilding
    // it every frame used to recreate strings, vectors, std::function targets,
    // an unordered_map, adjacency lists and Kahn's queue merely to recover the
    // exact same five-node order. Keep the compiled graph and let callbacks read
    // current frame state at execution time. Dynamic state remains a pass toggle.
    if (renderGraph_->getPasses().empty()) {
        auto shadowDepth = renderGraph_->findResource("shadow_depth");
        auto reflTex = renderGraph_->findResource("reflection_texture");

        // Minimap composites (no dependencies - standalone off-screen render target)
        renderGraph_->addPass("minimap_composite", {}, {},
            [this](VkCommandBuffer cmd) {
                if (minimap && minimap->isEnabled() && camera) {
                    glm::vec3 minimapCenter = camera->getPosition();
                    if (cameraController && cameraController->isThirdPerson())
                        minimapCenter = characterPosition;
                    minimap->compositePass(cmd, minimapCenter);
                }
            });

        // World map composite (standalone)
        renderGraph_->addPass("worldmap_composite", {}, {},
            [this](VkCommandBuffer cmd) {
                if (worldMap) worldMap->compositePass(cmd);
            });

        // Character preview composites (standalone)
        renderGraph_->addPass("preview_composite", {}, {},
            [this](VkCommandBuffer cmd) {
                uint32_t frame = vkCtx->getCurrentFrame();
                for (auto* preview : activePreviews_) {
                    if (preview && preview->isModelLoaded())
                        preview->compositePass(cmd, frame);
                }
            });

        // Shadow pre-pass → outputs shadow_depth
        renderGraph_->addPass("shadow_pass", {}, {shadowDepth},
            [this](VkCommandBuffer) {
                // Not gated on shadowsEnabled: renderShadowPass is what clears the
                // map and leaves it in the layout its readers expect, and it
                // already skips the casters on its own when shadows are off.
                if (shadowDepthImage[0] != VK_NULL_HANDLE) {
                    const auto t0 = std::chrono::steady_clock::now();
                    renderShadowPass();
                    lastShadowPassMs = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - t0).count();
                } else {
                    lastShadowPassMs = 0.0;
                }
            });

        // Reflection pre-pass → outputs reflection_texture (reads scene, so after shadow)
        renderGraph_->addPass("reflection_pass", {shadowDepth}, {reflTex},
            [this](VkCommandBuffer) {
                const auto t0 = std::chrono::steady_clock::now();
                renderReflectionPass();
                lastReflectionPassMs = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - t0).count();
            });

        renderGraph_->compile();
    }

    // Left enabled even with shadows off, as long as the image exists. A
    // disabled pass skips the transition performed inside renderShadowPass too.
    renderGraph_->setPassEnabled("shadow_pass", shadowDepthImage[0] != VK_NULL_HANDLE);
}

} // namespace rendering
} // namespace wowee
