// The selection circle (src/rendering/overlay_system.cpp): visibility, the
// floor it sits on, the floor-query cache and the pushed transform and colour.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <optional>
#include <algorithm>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

using VkCommandBuffer = int*; using VkPipeline = int*; using VkPipelineLayout = int*; using VkBuffer = int*;
using VkDeviceSize = unsigned long long; using VmaAllocation = int*;
enum { VK_PIPELINE_BIND_POINT_GRAPHICS, VK_INDEX_TYPE_UINT16, VK_SHADER_STAGE_VERTEX_BIT = 1, VK_SHADER_STAGE_FRAGMENT_BIT = 16 };
#define VK_NULL_HANDLE nullptr
static int g_draws = 0, g_indexCount = 0;
static float g_mvp[16], g_color[4];
static void countedCmdBindPipeline(VkCommandBuffer, int, VkPipeline) {}
static void vkCmdBindVertexBuffers(VkCommandBuffer, int, int, VkBuffer*, VkDeviceSize*) {}
static void vkCmdBindIndexBuffer(VkCommandBuffer, VkBuffer, int, int) {}
static void vkCmdPushConstants(VkCommandBuffer, VkPipelineLayout, int, unsigned off, unsigned size, const void* p) {
    if (off == 0 && size == 64) std::memcpy(g_mvp, p, 64);
    if (off == 64 && size == 16) std::memcpy(g_color, p, 16);
}
static void countedCmdDrawIndexed(VkCommandBuffer, unsigned n, int, int, int, int) { ++g_draws; g_indexCount = int(n); }

struct OverlaySystem {
    using HeightQuery2D = std::function<std::optional<float>(float, float)>;
    using HeightQuery3D = std::function<std::optional<float>(float, float, float)>;
    void setSelectionCircle(const glm::vec3& pos, float radius, const glm::vec3& color);
    void clearSelectionCircle();
    void renderSelectionCircle(const glm::mat4& view, const glm::mat4& projection, VkCommandBuffer cmd,
                               const HeightQuery2D& terrainHeight, const HeightQuery3D& wmoHeight, const HeightQuery3D& m2Height);
    void initSelectionCircle() { static int pipe; selCirclePipeline_ = &pipe; selCircleVertCount_ = 48 * 3; }
    VkPipeline selCirclePipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout selCirclePipelineLayout_ = VK_NULL_HANDLE;
    VkBuffer selCircleVertBuf_ = VK_NULL_HANDLE, selCircleIdxBuf_ = VK_NULL_HANDLE;
    int selCircleVertCount_ = 0;
    glm::vec3 selCirclePos_{0.0f};
    glm::vec3 selCircleColor_{1.0f, 0.0f, 0.0f};
    float selCircleRadius_ = 1.5f;
    bool selCircleVisible_ = false;
    glm::vec3 selCircleFloorCachePos_{0.0f};
    float selCircleFloorCacheZ_ = 0.0f;
    int selCircleFloorCacheAge_ = -1;
};

#include "selection_circle_source.inc"

int main() {
    static int cmdObj; VkCommandBuffer cmd = &cmdObj;
    OverlaySystem o;
    const glm::mat4 I(1.0f);
    int terrainQueries = 0;
    auto terrain = [&](float, float) -> std::optional<float> { ++terrainQueries; return 10.4f; };
    auto wmo = [&](float, float, float) -> std::optional<float> { return 13.0f; };   // a roof 3 yd up: ignored
    auto m2 = [&](float, float, float) -> std::optional<float> { return 10.6f; };    // a rug under the feet

    // Hidden until set; cleared again hides it.
    o.renderSelectionCircle(I, I, cmd, terrain, wmo, m2);
    assert(g_draws == 0);
    o.setSelectionCircle({1.0f, 2.0f, 10.5f}, 2.0f, {0.2f, 0.8f, 1.0f});
    o.renderSelectionCircle(I, I, cmd, terrain, wmo, m2);
    assert(g_draws == 1 && g_indexCount == 144);
    // Floor: the highest sample within [z-1.25, z+0.85]; the roof at +2.5 is out of range.
    const float z = g_mvp[14];
    assert(std::fabs(z - (10.6f + 0.17f)) < 1e-4f);
    assert(std::fabs(g_mvp[0] - 2.0f) < 1e-6f && std::fabs(g_mvp[12] - 1.0f) < 1e-6f);  // radius scale, x
    assert(g_color[0] == 0.2f && g_color[1] == 0.8f && g_color[2] == 1.0f && g_color[3] == 1.0f);
    // Standing still: the floor is cached for 30 frames, then refreshed.
    for (int i = 0; i < 30; ++i) o.renderSelectionCircle(I, I, cmd, terrain, wmo, m2);
    assert(terrainQueries == 1);
    o.renderSelectionCircle(I, I, cmd, terrain, wmo, m2);
    assert(terrainQueries == 2);
    // Moving re-queries at once.
    o.setSelectionCircle({1.5f, 2.0f, 10.5f}, 2.0f, {0.2f, 0.8f, 1.0f});
    o.renderSelectionCircle(I, I, cmd, terrain, wmo, m2);
    assert(terrainQueries == 3);
    // No floor found: the circle stays at the target's own height.
    OverlaySystem air;
    air.setSelectionCircle({0.0f, 0.0f, 50.0f}, 1.0f, {1.0f, 0.0f, 0.0f});
    air.renderSelectionCircle(I, I, cmd, nullptr, nullptr, nullptr);
    assert(std::fabs(g_mvp[14] - 50.17f) < 1e-4f);
    o.clearSelectionCircle();
    const int before = g_draws;
    o.renderSelectionCircle(I, I, cmd, terrain, wmo, m2);
    assert(g_draws == before);
    std::printf("PASS selection circle: hidden until set, sits 0.17 above the highest floor in range (roofs ignored), floor cached 30 frames, re-queried on move, radius and colour pushed\n");
    return 0;
}
