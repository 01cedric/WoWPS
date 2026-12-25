#include "game/local_gameplay.hpp"
#include "local_group_rewards_fixture.hpp"
#include <iostream>
using namespace wowee::game;
// Execute the actual positive-spell producer against real player owners. All
// map/site/spell records here are authored software fixtures, not original data.
int main() {
    std::cout.setf(std::ios::unitbuf);
    auto content=rewardContent();
    LocalSpellDefinition heal;heal.id=2;heal.name="Assigned-team heal";
    heal.heal=heal.healMax=30;heal.range=40;heal.sourceCantCrit=true;
    content->spells.push_back(heal);
    auto raidHeal=heal;raidHeal.id=3;raidHeal.name="Assigned-team raid heal";raidHeal.healRaidTarget=true;
    content->spells.push_back(raidHeal);
    LocalSpellDefinition buff;buff.id=4;buff.name="Assigned-team buff";
    buff.buffArmor=10;buff.durationMs=10000;buff.range=40;buff.buffSelfOnly=false;content->spells.push_back(buff);
    LocalSpellDefinition raise;raise.id=5;raise.name="Assigned-team resurrection";
    raise.resurrectHealth=50;raise.range=40;content->spells.push_back(raise);
    LocalGameplay game;game.useContent(content);std::string error;
    assert(game.setClientMaps({{0,0,0,0,"World fixture"},{559,4,10,0,"Arena fixture"}},error));
    uint32_t world=0;
    assert(game.reservePvpInstance(1,559,true,{{1,0},{2,0},{3,1},{4,1}},world,error));
    auto caster=rewardPlayer(1),ally=rewardPlayer(2),enemy=rewardPlayer(3),opponent=rewardPlayer(4);
    caster.knownSpells={1,2,3,4,5};
    // Same original race on both sides: race is not the assigned arena team.
    caster.race=ally.race=enemy.race=opponent.race=1;
    std::vector<LocalRealmPlayer*> players{&caster,&ally,&enemy,&opponent};
    for(auto* player:players)assert(game.transferToPvp(*player,1,{559,world,0,0,0,0},error));
    const auto ready=[&]{caster.globalCooldownMs=0;caster.cooldowns.clear();caster.categoryCooldowns.clear();};
    enemy.health=1;const auto oldMana=caster.mana;
    if(game.execute(caster,{LocalAction::CastSpell,enemy.guid,2},players,error)) {
        std::cout<<"BASELINE BUG actual player heal assists an opposing assigned arena team\n";return 3;
    }
    assert(enemy.health==1&&caster.mana==oldMana&&!caster.globalCooldownMs&&caster.cooldowns.empty());
    ready();ally.health=1;
    assert(game.execute(caster,{LocalAction::CastSpell,ally.guid,2},players,error)&&ally.health>1);
    ready();ally.health=1;
    assert(game.execute(caster,{LocalAction::CastSpell,ally.guid,3},players,error)&&ally.health>1);
    // No ordinary party is fabricated merely to let a BG-team raid spell pass.
    ready();const auto enemyAuras=enemy.statAuras.size();
    assert(!game.execute(caster,{LocalAction::CastSpell,enemy.guid,4},players,error));
    assert(enemy.statAuras.size()==enemyAuras&&!caster.globalCooldownMs);
    ready();const bool buffApplied=game.execute(caster,{LocalAction::CastSpell,ally.guid,4},players,error);
    if(!buffApplied)std::cout<<"DIAGNOSTIC actual ally buff refusal: "<<error<<'\n';
    assert(buffApplied);
    assert(std::any_of(ally.statAuras.begin(),ally.statAuras.end(),[](const auto& aura){return aura.spellId==4;}));
    ready();enemy.dead=true;enemy.health=0;localCaptureCorpse(enemy);
    assert(!game.execute(caster,{LocalAction::CastSpell,enemy.guid,5},players,error));
    assert(!enemy.resurrectGuid);
    ready();ally.dead=true;ally.health=0;localCaptureCorpse(ally);
    assert(game.execute(caster,{LocalAction::CastSpell,ally.guid,5},players,error));
    assert(ally.resurrectGuid==caster.guid&&ally.resurrectHealth>0);
    ready();auto intruder=rewardPlayer(99);intruder.mapId=559;intruder.instanceId=world;intruder.health=1;
    players.push_back(&intruder);
    assert(!game.execute(caster,{LocalAction::CastSpell,intruder.guid,2},players,error)&&intruder.health==1);
    std::cout<<"PASS actual heal/buff/resurrection and raid-target producer admission uses assigned PvP teams, not race or ordinary-party substitutions\n";
    // This fixture does not establish human damage, arena winner evaluation,
    // control/periodic/pet rules, world-PvP flags, original data or hardware play.
    return 0;
}
