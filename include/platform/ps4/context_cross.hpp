#pragma once
namespace wowee::platform::ps4 {
// The world overlay publishes focus after layout. Keep ownership through release,
// including the frame when opening a panel changes the mapper's active layer.
struct ContextCross {
    bool nearby = false, focused = false, claimed = false, interact = false;
    void sample(bool down, bool pressed, bool world) {
        interact = false;
        if (!down) claimed = false;
        if (world && pressed && down) {
            claimed = nearby || focused;
            interact = nearby && !focused;
        }
    }
};
inline ContextCross contextCross;
}
