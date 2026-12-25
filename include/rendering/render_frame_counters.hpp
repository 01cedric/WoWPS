#pragma once

// package 1: per-frame CPU-side cost counters, so a later run on the target
// hardware can put numbers next to the frame times (the plan: "measurable costs recorded,
// 30+ FPS only after measurement").
//
// Every vkCmdDraw*, vkCmdBindPipeline, vkCmdBindDescriptorSets and vkCmdDispatch in
// src/rendering goes through the counted* wrappers below, and VkContext counts the upload
// batches it submits and their staging bytes. Renderer::endFrame() closes each frame
// with endFrame(), which keeps the closed frame's totals
// readable (performance HUD, the periodic [WORLD_PERF] log line) while the next frame counts.
//
// Recording runs on several worker threads at once, so the live counters are relaxed
// atomics: an increment is one uncontended-in-the-common-case atomic add, and the
// snapshot at endFrame() happens after the workers are joined. These are counts of
// recorded commands, not GPU timings; they say nothing about FPS by themselves.

#include <atomic>
#include <cstdint>

#include <vulkan/vulkan.h>

namespace wowee::rendering {

struct RenderFrameCounters {
    uint64_t draws = 0;            // vkCmdDraw / vkCmdDrawIndexed
    uint64_t indirectDraws = 0;    // vkCmdDrawIndexedIndirect / vkCmdDrawIndirect calls
    uint64_t instances = 0;        // instances requested by the direct draws
    uint64_t pipelineBinds = 0;
    uint64_t descriptorBinds = 0;  // vkCmdBindDescriptorSets calls
    uint64_t dispatches = 0;
    uint64_t uploadBatches = 0;    // upload command buffers submitted
    uint64_t uploadBytes = 0;      // their staging bytes
    uint64_t frames = 0;           // frames closed so far
};

class RenderFrameCounterSink {
public:
    static RenderFrameCounterSink& instance() {
        static RenderFrameCounterSink sink;
        return sink;
    }
    void draw(uint32_t instanceCount) {
        draws_.fetch_add(1, std::memory_order_relaxed);
        instances_.fetch_add(instanceCount, std::memory_order_relaxed);
    }
    void indirectDraw() { indirectDraws_.fetch_add(1, std::memory_order_relaxed); }
    void pipelineBind() { pipelineBinds_.fetch_add(1, std::memory_order_relaxed); }
    void descriptorBind() { descriptorBinds_.fetch_add(1, std::memory_order_relaxed); }
    void dispatch() { dispatches_.fetch_add(1, std::memory_order_relaxed); }
    void uploadBatch(uint64_t bytes) {
        uploadBatches_.fetch_add(1, std::memory_order_relaxed);
        uploadBytes_.fetch_add(bytes, std::memory_order_relaxed);
    }

    // Close the frame: its totals become lastFrame() and the live counters start over.
    void endFrame() {
        RenderFrameCounters c;
        c.draws = draws_.exchange(0, std::memory_order_relaxed);
        c.indirectDraws = indirectDraws_.exchange(0, std::memory_order_relaxed);
        c.instances = instances_.exchange(0, std::memory_order_relaxed);
        c.pipelineBinds = pipelineBinds_.exchange(0, std::memory_order_relaxed);
        c.descriptorBinds = descriptorBinds_.exchange(0, std::memory_order_relaxed);
        c.dispatches = dispatches_.exchange(0, std::memory_order_relaxed);
        c.uploadBatches = uploadBatches_.exchange(0, std::memory_order_relaxed);
        c.uploadBytes = uploadBytes_.exchange(0, std::memory_order_relaxed);
        c.frames = ++frames_;
        lastFrame_ = c;
    }
    const RenderFrameCounters& lastFrame() const { return lastFrame_; }
    void resetForTest() {
        endFrame();
        frames_ = 0;
        lastFrame_ = RenderFrameCounters{};
    }

private:
    std::atomic<uint64_t> draws_{0}, indirectDraws_{0}, instances_{0}, pipelineBinds_{0},
        descriptorBinds_{0}, dispatches_{0}, uploadBatches_{0}, uploadBytes_{0};
    uint64_t frames_ = 0;
    RenderFrameCounters lastFrame_{};
};

inline void countedCmdDraw(VkCommandBuffer cmd, uint32_t vertexCount, uint32_t instanceCount,
                           uint32_t firstVertex, uint32_t firstInstance) {
    RenderFrameCounterSink::instance().draw(instanceCount);
    vkCmdDraw(cmd, vertexCount, instanceCount, firstVertex, firstInstance);
}
inline void countedCmdDrawIndexed(VkCommandBuffer cmd, uint32_t indexCount, uint32_t instanceCount,
                                  uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance) {
    RenderFrameCounterSink::instance().draw(instanceCount);
    vkCmdDrawIndexed(cmd, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
}
inline void countedCmdDrawIndexedIndirect(VkCommandBuffer cmd, VkBuffer buffer, VkDeviceSize offset,
                                          uint32_t drawCount, uint32_t stride) {
    RenderFrameCounterSink::instance().indirectDraw();
    vkCmdDrawIndexedIndirect(cmd, buffer, offset, drawCount, stride);
}
inline void countedCmdBindPipeline(VkCommandBuffer cmd, VkPipelineBindPoint bindPoint, VkPipeline pipeline) {
    RenderFrameCounterSink::instance().pipelineBind();
    vkCmdBindPipeline(cmd, bindPoint, pipeline);
}
inline void countedCmdBindDescriptorSets(VkCommandBuffer cmd, VkPipelineBindPoint bindPoint,
                                         VkPipelineLayout layout, uint32_t firstSet, uint32_t setCount,
                                         const VkDescriptorSet* sets, uint32_t dynamicOffsetCount,
                                         const uint32_t* dynamicOffsets) {
    RenderFrameCounterSink::instance().descriptorBind();
    vkCmdBindDescriptorSets(cmd, bindPoint, layout, firstSet, setCount, sets, dynamicOffsetCount, dynamicOffsets);
}
inline void countedCmdDispatch(VkCommandBuffer cmd, uint32_t x, uint32_t y, uint32_t z) {
    RenderFrameCounterSink::instance().dispatch();
    vkCmdDispatch(cmd, x, y, z);
}

} // namespace wowee::rendering
