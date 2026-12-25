// 4.1895 Blizzard_BattlefieldMinimap (BattlefieldMinimap's flag icons) over game::BattlefieldFlags,
// against AzerothCore HandleBattlegroundPlayerPositionsOpcode's carrier order (Alliance flag's
// picker first, then the Horde flag's).
#include "game/battlefield_flags.hpp"
#include "synthetic_dbc.hpp"

using testdbc::check;
using wowee::game::BattlefieldFlags;

int main() {
    auto team = [](uint64_t guid) { return guid == 1 ? 1 : guid == 2 ? 0 : -1; };   // 1 Horde, 2 Alliance
    auto both = BattlefieldFlags::resolve({{1, 10, 20}, {2, 30, 40}}, team);
    check(both.size() == 2 && both[0].token == "AllianceFlag" && both[1].token == "HordeFlag" && both[1].x == 30,
          "two carriers: the packet order names the flags");
    auto horde = BattlefieldFlags::resolve({{1, 5, 6}}, team);
    check(horde.size() == 1 && horde[0].token == "AllianceFlag", "a lone Horde carrier has the Alliance flag");
    auto ally = BattlefieldFlags::resolve({{2, 5, 6}}, team);
    check(ally.size() == 1 && ally[0].token == "HordeFlag", "a lone Alliance carrier has the Horde flag");
    check(BattlefieldFlags::resolve({{9, 5, 6}}, team).empty(), "a carrier out of view cannot be told: no icon");
    check(BattlefieldFlags::resolve({}, team).empty(), "no carriers: nothing");
    check(BattlefieldFlags::teamOfRace(10) == 1 && BattlefieldFlags::teamOfRace(11) == 0 && BattlefieldFlags::teamOfRace(9) == -1,
          "races to teams (blood elf Horde, draenei Alliance, goblin none)");
    return testdbc::finish();
}
