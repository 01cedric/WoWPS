// 4.970 liquids with a LiquidType.dbc SpellId (Unit::ProcessTerrainStatusUpdate): Lake Wintergrasp Water's
// 36444 (PERIODIC_DAMAGE_PERCENT 10 % a second), CoA / Chamber Magma's 57634 (1200 fire every 2 s, Player::
// HandleDrowning's own magma damage standing aside), Naxxramas Slime's 28801 (500 nature every 2 s).
#include "game/local_gameplay.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main() {
    assert(localLiquidAuraSlot(81) == 4 && localLiquidAuraSlot(121) == 5 && localLiquidAuraSlot(141) == 6 &&
           localLiquidAuraSlot(21) == 1 && !localLiquidAuraSlot(1) && !localLiquidAuraSlot(3));
    auto content = std::make_shared<LocalWorldContent>();
    LocalGameplay game; game.useContent(content);
    LocalRealmPlayer p; p.guid = 1; p.name = "Swimmer"; p.level = 80; p.x = p.y = p.z = 0;
    p.maxHealth = p.health = 100000; p.gameplayInitialized = true;
    std::vector<LocalRealmPlayer*> players{&p};
    const auto in = [&](uint32_t liquid, uint8_t extra = 0) {
        p.movementState = uint8_t(kLocalMovementInLiquid | extra | (localLiquidAuraSlot(liquid) << kLocalMovementLiquidAuraShift));
    };
    in(81);                                                 // Lake Wintergrasp
    for (int i = 0; i < 10; ++i) game.tick(.1f, players);   // one second
    assert(p.liquidAuraSpell == 36444 && p.health == 90000);
    for (int i = 0; i < 10; ++i) game.tick(.1f, players);
    std::cout << "health after 2 s " << p.health << "\n"; assert(p.health <= 81000 && p.health >= 80000); // out-of-combat regeneration may add a little
    in(121, kLocalMovementInLava);                          // CoA Black Magma: its spell, not the mirror-timer lava
    p.health = 100000;
    for (int i = 0; i < 20; ++i) game.tick(.1f, players);
    assert(p.liquidAuraSpell == 57634 && p.health < 100000 && p.health >= 100000 - 1200 && p.fireMs == -1);
    p.movementState = kLocalMovementInLiquid; game.tick(.1f, players);  // out of the liquid: the aura goes
    assert(!p.liquidAuraSpell);
    p.movementState = uint8_t(7u << kLocalMovementLiquidAuraShift); game.tick(.1f, players); // no such slot
    assert(!p.liquidAuraSpell);
    std::cout << "PASS liquid auras: Wintergrasp water 10 % a second, magma spell instead of the lava timer, cleared on leaving\n";
}
