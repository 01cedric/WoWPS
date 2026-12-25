#include "game/local_cooldowns.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;

// Executed in the owner runtime runner. Uses actual production
// item recovery helpers, not an alternative model of their expected result.
int main() {
    LocalRealmPlayer player;LocalSpellDefinition a,b;
    a.id=60020;b.id=60021;a.spellFamily=b.spellFamily=3;
    LocalItemUseSpell useA{},useB{};
    useA.item=70020;useA.spell=a.id;useB.item=70021;useB.spell=b.id;
    useA.category=useB.category=45;
    useA.cooldownMs=5000;useA.categoryCooldownMs=1000;
    useB.cooldownMs=1000;useB.categoryCooldownMs=2000;
    assert(startLocalItemSpellCooldown(player,useA,a,LocalGameplay::MaxCooldowns));
    assert(localItemSpellCooldownRemaining(player,useA,a)==5000);
    assert(localItemSpellCooldownRemaining(player,useB,b)==1000);
    // The category has elapsed, so B is now legally available while A still
    // has four seconds of its own recovery.
    player.cooldowns.front().remainingMs=4000;
    player.categoryCooldowns.front().remainingMs=0;
    assert(localItemSpellCooldownRemaining(player,useB,b)==0);
    assert(startLocalItemSpellCooldown(player,useB,b,LocalGameplay::MaxCooldowns));
    // Player::AddSpellAndCategoryCooldowns writes category recovery to the
    // other family/category spells, while the actual cast spell gets recTime.
    assert(localItemSpellCooldownRemaining(player,useA,a)==2000);
    assert(localItemSpellCooldownRemaining(player,useB,b)==1000);
    auto otherFamily=b;otherFamily.id=60022;otherFamily.spellFamily=4;
    assert(localItemSpellCooldownRemaining(player,useB,otherFamily)==0);
    // A new finite category application replaces every field of the earlier
    // timer, including the infinity marker; it must not remain locked forever.
    player.cooldowns.front().infinite=true;
    player.categoryCooldowns.front().remainingMs=0;
    assert(startLocalItemSpellCooldown(player,useB,b,LocalGameplay::MaxCooldowns));
    assert(!player.cooldowns.front().infinite);
    assert(localItemSpellCooldownRemaining(player,useA,a)==2000);
    auto zeroCategoryRecovery=useB;zeroCategoryRecovery.categoryCooldownMs=0;
    auto categoryMember=b;categoryMember.id=60022;
    assert(localItemSpellCooldownRemaining(player,zeroCategoryRecovery,categoryMember)==2000);
    LocalRealmPlayer full;
    for(unsigned i=0;i<LocalGameplay::MaxCooldowns;++i)full.cooldowns.push_back({61000+i,0,0,0,0,true});
    assert(!startLocalItemSpellCooldown(full,useB,b,LocalGameplay::MaxCooldowns));
    assert(full.categoryCooldowns.empty()&&full.cooldowns.front().spellId==61000&&full.cooldowns.front().infinite);
    full.cooldowns.clear();
    for(unsigned i=0;i<kLocalMaxCategoryCooldowns;++i)full.categoryCooldowns.push_back({100+i|kLocalItemCategoryCooldownFlag,3,0,61000+i,0,0,true});
    assert(!startLocalItemSpellCooldown(full,useB,b,LocalGameplay::MaxCooldowns));
    assert(full.cooldowns.empty()&&full.categoryCooldowns.front().infinite);
    {
        LocalWorldContent content;LocalSpellDefinition shared,mana;
        shared.id=2023;mana.id=437;shared.spellFamily=mana.spellFamily=13;content.spells={mana,shared};
        const auto* alternate=localItemUseSpell(35287);const auto* ordinary=localItemUseSpell(3827);
        const auto* trigger=localItemUseSpell(2455);assert(alternate&&ordinary&&trigger);
        LocalRealmPlayer overlapping;
        assert(startLocalItemSpellCooldown(overlapping,*alternate,shared,LocalGameplay::MaxCooldowns,&content));
        assert(localItemSpellCooldownRemaining(overlapping,*alternate,shared)==120000);
        assert(startLocalItemSpellCooldown(overlapping,*trigger,mana,LocalGameplay::MaxCooldowns,&content));
        assert(localItemSpellCooldownRemaining(overlapping,*ordinary,shared)==60000);
        assert(localItemSpellCooldownRemaining(overlapping,*alternate,shared)==60000);
    }
    std::cout<<"PASS production item category cooldown overwrite ordering and origin-spell duration; helper regression, not host/save/LAN evidence\n";
    return 0;
}
