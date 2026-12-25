#pragma once

// The arena enemy frames (Blizzard_ArenaUI: ArenaEnemyFrame1..5, the arena1..arena5 unit
// tokens, GetNumArenaOpponents and ARENA_OPPONENT_UPDATE(unit, "seen" | "unseen" | "destroyed" |
// "cleared")).
//
// AzerothCore sends no opponent list in 3.3.5: the client gives the hostile players it sees in an
// arena the next free arenaN slot and keeps the slot for the match. When AzerothCore removes an
// arena unit from view it sends SMSG_ARENA_UNIT_DESTROYED (Object::DestroyForPlayer, guid) before
// SMSG_DESTROY_OBJECT; a unit leaving view otherwise is "unseen". Leaving the arena clears all.

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace wowee {
namespace game {

class ArenaOpponents {
public:
    static constexpr int kSlots = 5;
    using Notify = std::function<void(const std::string& unit, const char* reason)>;

    /// The hostile players visible this frame; assigns slots and reports seen / unseen.
    void refresh(const std::vector<uint64_t>& visibleHostilePlayers, const Notify& notify);
    /// SMSG_ARENA_UNIT_DESTROYED.
    void destroyed(uint64_t guid, const Notify& notify);
    /// Leaving the arena: every slot freed, "cleared" for each that was used.
    void clear(const Notify& notify);

    /// GetNumArenaOpponents: slots handed out this match.
    [[nodiscard]] int count() const;
    /// The GUID behind arenaN (1-based); 0 when empty or unseen.
    [[nodiscard]] uint64_t guidFor(int slot) const;
    /// The arenaN slot of a GUID; 0 when none.
    [[nodiscard]] int slotOf(uint64_t guid) const;

private:
    struct Slot { uint64_t guid = 0; bool visible = false; };
    std::array<Slot, kSlots> slots_{};
};

} // namespace game
} // namespace wowee
