#pragma once
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/game_versions.hpp"
#include "ui/game_select_input.hpp"
#include "rendering/imgui_texture.hpp"

namespace wowee::rendering { class VkContext; }

namespace wowee::ui {

/// Game-selection screen: one tile per game version. Logos are
/// fetched live over HTTP into memory only (never written to disk).
class GameSelectScreen {
public:
    /// Reads URLs from `configPath` ("version=url")
    /// and starts the async fetch worker.
    GameSelectScreen(rendering::VkContext& ctx, const std::string& configPath);
#ifdef WOWEE_PS4
    static bool choose(rendering::VkContext& ctx);
#endif
    ~GameSelectScreen();  // = releaseAll()

    /// Draws one frame (ImGui frame must be open). True once a version was
    /// chosen; the choice is stored via core::setChosenGameVersion.
    bool render();

    /// Stops+joins the fetch thread (closing sockets), drops pending buffers,
    /// destroys all cover textures. The caller must have idled the GPU first.
    void releaseAll();

private:
    struct Cover {
        std::string url;
        std::vector<uint8_t> rgba;   // decoded, pending upload (fetch thread -> main)
        int w = 0, h = 0;
        bool ready = false;          // set under mutex_ by worker
        rendering::ImGuiTexture tex;
    };
    void workerMain();
    void pollUploads();
    void drawCase(size_t i, int step, float offset, bool focused);

    rendering::VkContext& ctx_;
    std::array<Cover, core::kGameVersionCount> covers_;
    std::mutex mutex_;
    std::thread worker_;
    std::atomic<bool> abort_{false}, workerDone_{false};
    bool logosReady_ = false;
    float waiting_ = 0.f, opening_ = 0.f;
    rendering::ImGuiTexture emblem_, backdrop_;
    bool wotlkReady_ = false, dataFound_ = false;
    bool popupOpen_ = false;
    bool canStart(size_t index) const;
    bool released_ = false;

    GameSelectInput pad_;
    int focus_ = 0;
    float zoom_ = 1.0f, offset_ = 0.0f;
};

}  // namespace wowee::ui
