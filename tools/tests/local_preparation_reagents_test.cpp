#include "game/local_preparation_reagents.hpp"
#include "game/local_school_power_cost.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main() {
    LocalWorldContent content;LocalSpellDefinition prep;prep.id=1;prep.clientSpell=true;
    prep.effectMask=1;prep.sourceEffect[0]=6;prep.effectAura[0]=215;
    content.spells={prep};LocalSpellDefinition cast;cast.sourceNoReagentCostWithAura=true;
    LocalRealmPlayer player;player.mapId=559;player.instanceId=7;
    player.statAuras={{1,kLocalIndefiniteStatAuraMs,559,7,42}};
    const auto allowed=[&]{return localCanPreparationNoReagentCast(player,content,cast);};
    assert(allowed());cast.sourceNoReagentCostWithAura=false;assert(!allowed());cast.sourceNoReagentCostWithAura=true;
    player.statAuras[0].remainingMs=0;assert(!allowed());player.statAuras[0].remainingMs=1000;assert(allowed());
    player.mapId=1;assert(!allowed());player.mapId=559;player.instanceId=8;assert(!allowed());player.instanceId=7;
    content.spells[0].unsupportedReason="Unimplemented source effect";assert(!allowed());content.spells[0].unsupportedReason.clear();
    content.spells[0].clientSpell=false;assert(!allowed());content.spells[0].clientSpell=true;
    content.spells[0].effectMask=0;assert(!allowed());content.spells[0].effectMask=1;
    content.spells[0].sourceEffect[0]=2;assert(!allowed());content.spells[0].sourceEffect[0]=6;
    content.spells[0].effectAura[0]=214;assert(!allowed());content.spells[0].effectAura[0]=215;
    auto second=player.statAuras[0];second.casterGuid=43;player.statAuras.push_back(second);
    player.statAuras[0].remainingMs=0;assert(allowed());player.statAuras[1].remainingMs=0;assert(!allowed());
    player.statAuras[1].spellId=2;player.statAuras[1].remainingMs=1000;assert(!allowed());
    std::cout<<"PASS preparation reagent predicate: attribute AND accepted live aura215, world scope, multiple holders and removal; authored definitions only\n";
    prep.id=32727;prep.effectAura[0]=72;prep.preparationPowerCostPct[2]=-100;prep.preparationPowerCostFlat[2]=10;
    content.spells={prep};player.statAuras={{32727,1000,559,7,42}};cast.schoolMask=4;
    const auto costs=[&]{return localPreparationSchoolPowerCosts(player,content,cast);};
    assert(costs()==std::make_pair(int64_t(10),int64_t(-100)));
    cast.schoolMask=4|16;assert(costs().second==-100);cast.schoolMask=16;assert(costs().second==0);cast.schoolMask=4;
    player.statAuras.push_back(player.statAuras[0]);assert(costs()==std::make_pair(int64_t(20),int64_t(-200)));
    player.statAuras[0].remainingMs=0;assert(costs().second==-100);
    player.instanceId=8;assert(costs().second==0);player.instanceId=7;
    content.spells[0].unsupportedReason="unsupported";assert(costs().second==0);content.spells[0].unsupportedReason.clear();
    content.spells[0].effectAura[0]=215;assert(costs().second==0);
    std::cout<<"PASS preparation school cost holders: first school, flat and percent separate, additive holders, expiry/world/refusal guards; actual resource debit not covered\n";
}
