#pragma once
#include <cstddef>

namespace wowee::platform::ps4 {
// Main thread only. A new process must see an Options release before another
// press can close the launcher, even if the controller is still held at boot.
enum class SessionAction { None, Launcher, Exit };
struct SessionControl {
    SessionAction action = SessionAction::None;
    bool armed = false;

    // Only the title screen can leave the client. Require a fresh release
    // there so a held menu key cannot carry through logout or a load.
    bool pollTitle(bool connected, bool down, bool atTitle) noexcept {
        return poll(connected && atTitle, down, false);
    }

    bool poll(bool connected, bool down, bool launcher) noexcept {
        if (!connected) { armed = false; return false; }
        if (!down) { armed = true; return false; }
        if (!armed || action != SessionAction::None) return false;
        armed = false;
        action = launcher ? SessionAction::Exit : SessionAction::Launcher;
        return true;
    }
};
inline SessionControl session;

void enableWorldArenas() noexcept;
std::size_t directArenaBytes() noexcept;
std::size_t directArenaFallbacks() noexcept;
} // namespace wowee::platform::ps4
