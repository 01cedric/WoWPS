#include "game/arena_opponents.hpp"

#include <algorithm>

namespace wowee {
namespace game {

namespace {
std::string unitOf(int slot) { return "arena" + std::to_string(slot); }
} // namespace

void ArenaOpponents::refresh(const std::vector<uint64_t>& visible, const Notify& notify) {
    for (int i = 0; i < kSlots; ++i) {
        auto& s = slots_[static_cast<size_t>(i)];
        if (!s.guid) continue;
        const bool now = std::find(visible.begin(), visible.end(), s.guid) != visible.end();
        if (now != s.visible) {
            s.visible = now;
            if (notify) notify(unitOf(i + 1), now ? "seen" : "unseen");
        }
    }
    for (uint64_t guid : visible) {
        if (!guid || slotOf(guid)) continue;
        for (int i = 0; i < kSlots; ++i) {
            auto& s = slots_[static_cast<size_t>(i)];
            if (s.guid) continue;
            s.guid = guid;
            s.visible = true;
            if (notify) notify(unitOf(i + 1), "seen");
            break;
        }
    }
}

void ArenaOpponents::destroyed(uint64_t guid, const Notify& notify) {
    const int slot = slotOf(guid);
    if (!slot) return;
    slots_[static_cast<size_t>(slot - 1)].visible = false;
    if (notify) notify(unitOf(slot), "destroyed");
}

void ArenaOpponents::clear(const Notify& notify) {
    for (int i = 0; i < kSlots; ++i) {
        auto& s = slots_[static_cast<size_t>(i)];
        if (!s.guid) continue;
        s = {};
        if (notify) notify(unitOf(i + 1), "cleared");
    }
}

int ArenaOpponents::count() const {
    return static_cast<int>(std::count_if(slots_.begin(), slots_.end(), [](const Slot& s) { return s.guid != 0; }));
}

uint64_t ArenaOpponents::guidFor(int slot) const {
    if (slot < 1 || slot > kSlots) return 0;
    const auto& s = slots_[static_cast<size_t>(slot - 1)];
    return s.visible ? s.guid : 0;
}

int ArenaOpponents::slotOf(uint64_t guid) const {
    if (!guid) return 0;
    for (int i = 0; i < kSlots; ++i)
        if (slots_[static_cast<size_t>(i)].guid == guid) return i + 1;
    return 0;
}

} // namespace game
} // namespace wowee
