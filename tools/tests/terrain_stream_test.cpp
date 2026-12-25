// Terrain tile streaming (src/rendering/terrain_manager.cpp), compiled from the
// game source: streamTiles, retainStreamTile, processPendingUnloads,
// processReadyTiles and softReset run against a simulated clock and a
// stand-in TerrainManager with the same members. Built twice: desktop rings
// (load 6 / unload 9) and the PS4 working set (3x3 square, view-distance gate).
#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <queue>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <glm/glm.hpp>
#include "rendering/ps4_world_budget.hpp"
#include "rendering/gpu_heap_budget.hpp"

#define ZoneScopedN(x) ((void)0)
#define LOG_INFO(...) ((void)0)
#define LOG_DEBUG(...) ((void)0)
// Keep the production time comparisons, but advance time only by the
// simulated work. Scheduling pauses on a busy host must not count as GPU work.
static std::chrono::steady_clock::time_point simulatedNow{};
static int g_warnings = 0;
#define LOG_WARNING(...) (++g_warnings)

namespace wowee::rendering {
struct TileCoord {
    int x; int y;
    bool operator==(const TileCoord& o) const { return x == o.x && y == o.y; }
    bool operator<(const TileCoord& o) const { return x != o.x ? x < o.x : y < o.y; }
    struct Hash { size_t operator()(const TileCoord& c) const { return std::hash<int>()(c.x) ^ (std::hash<int>()(c.y) << 1); } };
};
struct TerrainTile {
    TileCoord coord{};
    bool objectsIncomplete = false;
    std::chrono::steady_clock::time_point nextObjectRetry{};
};
struct PendingTile { TileCoord coord{}; bool objectsOnly = false; };
enum class FinalizationPhase { TERRAIN, M2_MODELS, M2_INSTANCES, WMO_MODELS, WMO_INSTANCES, WMO_DOODADS, WATER, AMBIENT, DONE };
struct FinalizingTile { std::shared_ptr<PendingTile> pending; FinalizationPhase phase = FinalizationPhase::TERRAIN; int steps = 0; };
struct VkContext {
    int polls = 0, begins = 0, ends = 0;
    GpuHeapPressure pressure = GpuHeapPressure::None;
    GpuHeapPressure gpuHeapPressure() const { return pressure; }
    void pollUploadBatches() { ++polls; } void beginUploadBatch() { ++begins; } void endUploadBatch() { ++ends; }
};
struct Renderer { VkContext ctx; int clears = 0; VkContext* getVkContext() { return &ctx; } void clear() { ++clears; } };
struct AmbientSounds { std::vector<uint64_t> removed; void removeEmitters(uint64_t k) { removed.push_back(k); } };
struct AssetManager { std::set<std::string> missing; bool fileExists(const std::string& p) const { return !missing.count(p); } };
enum class StreamLoadStage { UploadSubmit };
struct StreamLoadDiagnostic { StreamLoadDiagnostic(const char*, int, float, int) {} };
struct StreamLoadStageScope { StreamLoadStageScope(void*, StreamLoadStage) {} };

struct TerrainManager {
    // --- members the cut-out functions use (same names and types) ---
    AssetManager* assetManager = nullptr;
    std::unordered_map<TileCoord, std::unique_ptr<TerrainTile>, TileCoord::Hash> loadedTiles;
    std::unordered_map<TileCoord, bool, TileCoord::Hash> failedTiles;
    TileCoord currentTile = {.x = -1, .y = -1};
    TileCoord lastStreamTile = {.x = -1, .y = -1};
#ifdef WOWEE_PS4
    int loadRadius = ps4budget::kLoadRadius;
    int unloadRadius = ps4budget::kUnloadRadius;
#else
    int loadRadius = 6;
    int unloadRadius = 9;
#endif
    glm::vec3 streamPosition_{0.f};
    float streamViewDistance_ = 533.f;
    bool taxiStreamingMode_ = false;
    mutable std::mutex queueMutex;
    std::unordered_set<TileCoord, TileCoord::Hash> objectRepairRequests_;
    std::condition_variable queueCV;
    std::deque<TileCoord> loadQueue;
    std::queue<std::shared_ptr<PendingTile>> readyQueue;
    std::unordered_map<TileCoord, bool, TileCoord::Hash> pendingTiles;
    std::deque<FinalizingTile> finalizingTiles_;
    std::deque<TileCoord> pendingUnloadQueue_;
    std::unordered_set<TileCoord, TileCoord::Hash> pendingUnloadSet_;
    uint64_t finalizeOverrunCount_ = 0;
    float finalizeOverrunWorstMs_ = 0;
    std::atomic<bool> stationaryPreload_{false};
    std::atomic<bool> gpuHeapSevere_{false};
    Renderer* terrainRenderer = nullptr;
    Renderer* waterRenderer = nullptr;
    AmbientSounds* ambientSoundManager = nullptr;
    void* activeStreamLoadTiming = nullptr;
    std::set<uint32_t> placedDoodadIds, placedWmoIds;
    std::map<uint32_t, int> sharedWmos_, sharedDoodads_;
    std::mutex uploadedM2IdsMutex_; std::set<uint32_t> uploadedM2Ids_;
    std::mutex preparedWmoUniqueIdsMutex_; std::set<uint32_t> preparedWmoUniqueIds_;
    std::mutex tileCacheMutex_; std::map<TileCoord, int> tileCache_; std::deque<TileCoord> tileCacheLru_;
    std::map<uint64_t, int> collisionTiles_;
    int workerCount = 2;
    std::string mapName = "Azeroth";
    // --- stand-ins for the parts that touch files, threads and the GPU ---
    std::vector<TileCoord> unloaded;
    float unloadCostMs = 0.f, stepCostMs = 0.f;
    int stepsPerTile = 3, workerStops = 0, workerStarts = 0;
    [[nodiscard]] uint64_t tileKey(int x, int y) const { return (static_cast<uint64_t>(x) << 32) | static_cast<uint32_t>(y); }
    std::string getADTPath(const TileCoord& c) const {
        return "World\\Maps\\" + mapName + "\\" + mapName + "_" + std::to_string(c.x) + "_" + std::to_string(c.y) + ".adt";
    }
    static void spin(float ms) {
        simulatedNow += std::chrono::microseconds(int(ms * 1000));
    }
    void unloadTile(int x, int y) {
        spin(unloadCostMs);
        loadedTiles.erase({x, y}); pendingTiles.erase({x, y});
        if (!finalizingTiles_.empty() && finalizingTiles_.front().pending->coord == TileCoord{x, y}) finalizingTiles_.pop_front();
        unloaded.push_back({x, y});
    }
    bool advanceFinalization(FinalizingTile& ft) {
        spin(stepCostMs);
        if (++ft.steps < stepsPerTile) return false;
        auto t = std::make_unique<TerrainTile>(); t->coord = ft.pending->coord;
        loadedTiles[ft.pending->coord] = std::move(t); pendingTiles.erase(ft.pending->coord);
        return true;
    }
    void stopWorkers() { ++workerStops; }
    bool startWorkers() { ++workerStarts; return true; }

    void streamTiles();
    bool retainStreamTile(const TileCoord& coord) const;
    void processPendingUnloads();
    void processReadyTiles();
    void softReset();
};
#include "terrain_stream_source.inc"
} // namespace wowee::rendering

using namespace wowee::rendering;
static bool queued(const TerrainManager& t, TileCoord c) {
    return std::find(t.loadQueue.begin(), t.loadQueue.end(), c) != t.loadQueue.end();
}
static void loadAll(TerrainManager& t) {
    for (auto c : t.loadQueue) { auto p = std::make_unique<TerrainTile>(); p->coord = c; t.loadedTiles[c] = std::move(p); }
    t.loadQueue.clear(); t.pendingTiles.clear();
}
static glm::vec3 tileCentre(int x, int y) {
    constexpr float size = 1600.0f / 3.0f;
    return {(32 - y) * size - size / 2, (32 - x) * size - size / 2, 0.f};
}

int main() {
    AssetManager assets; assets.missing.insert("World\\Maps\\Azeroth\\Azeroth_33_31.adt");
    Renderer terrain, water; AmbientSounds sounds;
    TerrainManager t; t.assetManager = &assets; t.terrainRenderer = &terrain; t.waterRenderer = &water; t.ambientSoundManager = &sounds;

    // ---- ring: what gets queued around the player, nearest first ----
    t.currentTile = {32, 32}; t.streamPosition_ = tileCentre(32, 32);
    t.streamTiles();
    assert(!t.loadQueue.empty());
    assert((t.loadQueue.front() == TileCoord{32, 32}));          // own tile first
    int prev = -1;
    for (auto c : t.loadQueue) {                                   // distance never decreases
        const int d = (c.x - 32) * (c.x - 32) + (c.y - 32) * (c.y - 32);
        assert(d >= prev); prev = d;
    }
    assert(!queued(t, {33, 31}) && t.failedTiles.count({33, 31}));  // missing ADT remembered, not queued
    const size_t firstQueue = t.loadQueue.size();
#ifdef WOWEE_PS4
    assert(firstQueue == 8);                                        // 3x3 working set minus the missing ADT
    for (auto c : t.loadQueue) assert(std::abs(c.x - 32) <= 1 && std::abs(c.y - 32) <= 1);
#else
    for (auto c : t.loadQueue) assert((c.x - 32) * (c.x - 32) + (c.y - 32) * (c.y - 32) <= 36);
    assert(queued(t, {38, 32}) && !queued(t, {37, 37}));            // circle, not square
    assert(firstQueue == 112);                                      // 113 tiles in r=6 minus the missing ADT
#endif
    t.streamTiles();                                                // a second pass queues nothing twice
    assert(t.loadQueue.size() == firstQueue);

    // ---- unload ring with hysteresis ----
    loadAll(t);
    const size_t resident = t.loadedTiles.size();
    t.currentTile = {33, 32}; t.streamPosition_ = tileCentre(33, 32);
    t.streamTiles();
#ifdef WOWEE_PS4
    // One tile step: only the trailing column leaves the 3x3 working set.
    for (auto c : t.pendingUnloadQueue_) assert(c.x == 31);
    for (auto& [c, tile] : t.loadedTiles) if (c.x >= 32) assert(t.retainStreamTile(c));
#else
    assert(t.pendingUnloadQueue_.empty());                          // one step: everything still retained
#endif
#ifdef WOWEE_PS4
    t.currentTile = {35, 32}; t.streamPosition_ = tileCentre(35, 32);
#else
    t.currentTile = {37, 32};
#endif
    loadAll(t);
    t.streamTiles();
    assert(!t.pendingUnloadQueue_.empty());
    for (auto c : t.pendingUnloadQueue_) assert(!t.retainStreamTile(c));
    const size_t queuedUnloads = t.pendingUnloadQueue_.size();
    t.streamTiles();                                                // repeated passes do not duplicate
    assert(t.pendingUnloadQueue_.size() == queuedUnloads && t.pendingUnloadSet_.size() == queuedUnloads);

    // A tile that came back into range before its turn is skipped, not unloaded.
    const TileCoord back = t.pendingUnloadQueue_.front();
    const TileCoord saved = t.currentTile; const glm::vec3 savedPos = t.streamPosition_;
    t.currentTile = back; t.streamPosition_ = tileCentre(back.x, back.y);
    t.processPendingUnloads();
    assert(t.loadedTiles.count(back) && t.pendingUnloadQueue_.empty());
    t.currentTile = saved; t.streamPosition_ = savedPos;
    t.streamTiles();
    assert(!t.pendingUnloadQueue_.empty());

    // Unload is time-budgeted: with 3 ms per tile only a few go per frame.
    t.unloadCostMs = 3.0f; t.unloaded.clear();
    t.processPendingUnloads();
#ifdef WOWEE_PS4
    const size_t maxPerFrame = 2;                                   // 4 ms budget
#else
    const size_t maxPerFrame = 3;                                   // 8 ms budget
#endif
    assert(!t.unloaded.empty() && t.unloaded.size() <= maxPerFrame);
    while (!t.pendingUnloadQueue_.empty()) t.processPendingUnloads();
    for (auto& [c, tile] : t.loadedTiles) assert(t.retainStreamTile(c));
    assert(t.loadedTiles.size() < resident + firstQueue);
    t.unloadCostMs = 0;

    // ---- finalize budget: steps stop once the frame budget is used ----
    for (int i = 0; i < 4; ++i) {
        auto p = std::make_shared<PendingTile>(); p->coord = {t.currentTile.x, t.currentTile.y};
        t.loadedTiles.erase(p->coord); t.readyQueue.push(p);
    }
    t.stepCostMs = 3.0f; t.stepsPerTile = 3;
    t.processReadyTiles();
    assert(t.readyQueue.empty() && t.finalizingTiles_.size() >= 3);  // at most one tile done in one frame
    assert(terrain.ctx.polls == 1 && terrain.ctx.begins == 1 && terrain.ctx.ends == 1);
    assert(t.finalizeOverrunCount_ == 0);
    t.stepCostMs = 12.0f;                                           // one step longer than either budget
    t.processReadyTiles();
    assert(t.finalizeOverrunCount_ == 1 && t.finalizeOverrunWorstMs_ >= 12.0f && g_warnings == 1);
    t.stepCostMs = 0;
    // The frame's GPU heap pressure reaches the workers through gpuHeapSevere_.
    terrain.ctx.pressure = GpuHeapPressure::High; t.processReadyTiles(); assert(!t.gpuHeapSevere_);
    terrain.ctx.pressure = GpuHeapPressure::Severe; t.processReadyTiles(); assert(t.gpuHeapSevere_);
    terrain.ctx.pressure = GpuHeapPressure::None;
    do t.processReadyTiles(); while (!t.finalizingTiles_.empty());
    assert(!t.gpuHeapSevere_);
    assert(t.loadedTiles.count(t.currentTile));

    // ---- world change: everything from the old map goes ----
    t.collisionTiles_[t.tileKey(1, 2)] = 1; t.tileCache_[{1, 2}] = 1; t.tileCacheLru_.push_back({1, 2});
    t.placedWmoIds.insert(7); t.uploadedM2Ids_.insert(9); t.pendingUnloadQueue_.push_back({1, 1}); t.pendingUnloadSet_.insert({1, 1});
    t.loadQueue.push_back({2, 2}); t.readyQueue.push(std::make_shared<PendingTile>());
    const size_t residentBefore = t.loadedTiles.size();
    t.softReset();
    assert(t.loadedTiles.empty() && t.failedTiles.empty() && t.collisionTiles_.empty());
    assert(t.tileCache_.empty() && t.tileCacheLru_.empty() && t.loadQueue.empty() && t.readyQueue.empty());
    assert(t.pendingUnloadQueue_.empty() && t.pendingUnloadSet_.empty() && t.pendingTiles.empty());
    assert(t.placedWmoIds.empty() && t.uploadedM2Ids_.empty() && t.finalizingTiles_.empty());
    assert((t.currentTile == TileCoord{-1, -1}) && (t.lastStreamTile == TileCoord{-1, -1}));
    assert(terrain.clears == 1 && water.clears == 1 && sounds.removed.size() == residentBefore);
    assert(t.workerStops == 1 && t.workerStarts == 1);              // workers joined before, restarted after
#ifdef WOWEE_PS4
    std::puts("terrain streaming (PS4 working set): OK");
#else
    std::puts("terrain streaming (desktop rings): OK");
#endif
    return 0;
}
