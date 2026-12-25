#pragma once
#include "core/game_versions.hpp"

namespace wowee::ui {
// The stick must return through the inner dead zone to repeat a tap.
// A sustained direction repeats more slowly than the display refresh.
struct GameSelectInput {
    int held = 0;
    float remaining = 0.f;
    int step(float x, bool left, bool right, float dt) {
        const int dir = left || right ? int(right) - int(left)
            : x >= .55f ? 1 : x <= -.55f ? -1
            : (held && x * held > .32f ? held : 0);
        if (dir != held) {
            held = dir;
            remaining = .40f;
            return dir;
        }
        if (!dir || (remaining -= dt) > 0.f) return 0;
        remaining = .15f;
        return dir;
    }
    static int advance(int index, int dir) {
        constexpr int n = int(core::kGameVersionCount);
        return (index + n + dir) % n;
    }
};
}
