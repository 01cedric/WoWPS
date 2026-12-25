// 4.1895 Blizzard_ArenaUI (ArenaEnemyFrame1..5) over game::ArenaOpponents: arenaN slots for the
// hostile players seen in a match, ARENA_OPPONENT_UPDATE seen / unseen / destroyed (AzerothCore
// Object::DestroyForPlayer's SMSG_ARENA_UNIT_DESTROYED) / cleared, GetNumArenaOpponents.
#include "game/arena_opponents.hpp"
#include "synthetic_dbc.hpp"

using testdbc::check;
using wowee::game::ArenaOpponents;

int main() {
    ArenaOpponents a;
    std::vector<std::string> events;
    auto notify = [&](const std::string& unit, const char* reason) { events.push_back(unit + ":" + reason); };
    a.refresh({0x10, 0x20}, notify);
    check(a.count() == 2 && a.guidFor(1) == 0x10 && a.guidFor(2) == 0x20, "two enemies take arena1 and arena2");
    check(events == std::vector<std::string>{"arena1:seen", "arena2:seen"}, "each reported seen");
    events.clear();
    a.refresh({0x20}, notify);
    check(a.guidFor(1) == 0 && a.slotOf(0x10) == 1, "out of view: arena1 empty but kept for the match");
    check(events == std::vector<std::string>{"arena1:unseen"}, "reported unseen");
    events.clear();
    a.refresh({0x30, 0x20, 0x10}, notify);
    check(a.slotOf(0x10) == 1 && a.slotOf(0x30) == 3, "a returning enemy keeps its slot; a new one takes the next");
    check(events == std::vector<std::string>{"arena1:seen", "arena3:seen"}, "seen again, and the newcomer seen");
    events.clear();
    a.destroyed(0x20, notify);
    check(events == std::vector<std::string>{"arena2:destroyed"} && a.guidFor(2) == 0, "SMSG_ARENA_UNIT_DESTROYED -> destroyed");
    a.destroyed(0x99, notify);
    check(events.size() == 1, "an unknown GUID changes nothing");
    a.refresh({0x10, 0x30, 0x40, 0x50, 0x60, 0x70}, notify);
    check(a.count() == 5 && a.slotOf(0x70) == 0, "five slots at most");
    check(a.count() == 5, "GetNumArenaOpponents counts the slots handed out");
    events.clear();
    a.clear(notify);
    check(a.count() == 0 && events.size() == 5 && events.front() == "arena1:cleared", "leaving the arena clears every slot");
    check(a.guidFor(0) == 0 && a.guidFor(6) == 0, "out-of-range tokens resolve to nothing");
    return testdbc::finish();
}
