#include "game/local_gameplay.hpp"
#include "local_group_rewards_fixture.hpp"
#include <iostream>
using namespace wowee::game;
// Authored software fixtures, not original Map/Spell DBC or hardware evidence.
int main() {
    std::cout.setf(std::ios::unitbuf);
    auto content=rewardContent();
    LocalSpellDefinition heal;heal.id=2;heal.name="Team raid heal";
    heal.heal=heal.healMax=30;heal.range=40;heal.healRaidTarget=true;heal.sourceCantCrit=true;
    content->spells.push_back(heal);
    auto party=heal;party.id=3;party.name="Subgroup area heal";
    party.healRaidTarget=false;party.areaKind=3;party.areaRadius=30;
    content->spells.push_back(party);
    LocalSpellDefinition raid;raid.id=4;raid.name="Raid armor buff";raid.range=40;
    raid.buffArmor=10;raid.durationMs=10000;raid.buffSelfOnly=true;raid.areaKind=4;raid.areaRadius=30;
    content->spells.push_back(raid);
    auto chain=heal;chain.id=5;chain.name="Team chain heal";
    chain.chainTargets=3;chain.chainRadius=10;chain.chainMultiplierPermille=500;
    content->spells.push_back(chain);
    LocalSpellDefinition hot;hot.id=6;hot.name="Team periodic heal";
    hot.periodicHeal=hot.periodicHealMax=10;hot.range=40;hot.durationMs=3000;hot.periodicIntervalMs=1000;
    content->spells.push_back(hot);
    LocalGameplay game;game.useContent(content);std::string error;
    assert(game.setClientMaps({{0,0,0,0,"World fixture"},{489,3,20,0,"BG fixture"}},error));
    std::vector<LocalPvpMember> members;std::array<LocalRealmPlayer,12> owners;
    std::vector<LocalRealmPlayer*> players;
    for(size_t i=0;i<owners.size();++i) {
        owners[i]=rewardPlayer(i+1);owners[i].race=1;
        members.push_back({i+1,uint8_t(i<6?0:1)});players.push_back(&owners[i]);
    }
    auto& caster=owners[0];caster.knownSpells={1,2,3,4,5,6};uint32_t world=0;
    assert(game.reservePvpInstance(1,489,false,members,world,error));
    for(auto* player:players)assert(game.transferToPvp(*player,1,{489,world,0,0,0,0},error));
    assert(game.setPvpMatchActive(1,true));
    const auto ready=[&]{caster.globalCooldownMs=0;caster.cooldowns.clear();caster.categoryCooldowns.clear();};
    const auto wound=[&]{for(auto* player:players)player->health=1;ready();};
    const auto second=[&]{for(unsigned frame=0;frame<4;++frame) {
        for(auto* player:players)player->regenerationTickMs=0;
        game.tick(.25f,players); // Actual simulation caps a frame at 250ms.
    }};
    wound();assert(game.execute(caster,{LocalAction::CastSpell,owners[5].guid,2},players,error));
    assert(owners[5].health>1); // Raid ally in subgroup two, no ordinary party.
    wound();assert(game.execute(caster,{LocalAction::CastSpell,caster.guid,3},players,error));
    for(size_t i=0;i<5;++i)assert(owners[i].health>1);
    for(size_t i=5;i<owners.size();++i)assert(owners[i].health==1);
    ready();assert(game.execute(caster,{LocalAction::CastSpell,caster.guid,4},players,error));
    for(size_t i=0;i<owners.size();++i) {
        const bool applied=std::any_of(owners[i].statAuras.begin(),owners[i].statAuras.end(),
            [](const auto& aura){return aura.spellId==4;});
        assert(applied==(i<6));
    }
    wound();assert(game.execute(caster,{LocalAction::CastSpell,caster.guid,5},players,error));
    assert(caster.health>1);
    size_t healed=0;for(size_t i=0;i<6;++i)healed+=owners[i].health>1;
    assert(healed==3);for(size_t i=6;i<owners.size();++i)assert(owners[i].health==1);
    wound();assert(!game.execute(caster,{LocalAction::CastSpell,owners[6].guid,6},players,error));
    assert(!caster.globalCooldownMs&&owners[6].health==1);
    assert(game.execute(caster,{LocalAction::CastSpell,owners[5].guid,6},players,error));
    second();assert(owners[5].health>1&&owners[6].health==1);
    // Revalidate live ownership at periodic execution, not just initial cast.
    const auto before=owners[5].health;owners[5].guid=99;
    second();assert(owners[5].health==before);
    owners[5].guid=6;
    second();assert(owners[5].health==before);
    const auto events=game.combatEvents();assert(!events.empty()&&events.back().sequence==events.size());
    uint64_t effectiveHealing=0;for(const auto& event:events)if(event.source==caster.guid&&
        (event.kind==LocalCombatEventKind::DirectHeal||event.kind==LocalCombatEventKind::PeriodicHeal||event.kind==LocalCombatEventKind::ProcHeal))effectiveHealing+=event.effective;
    const auto* scores=game.pvpScores(1);assert(scores&&scores->size()==owners.size());
    const auto casterScore=std::find_if(scores->begin(),scores->end(),[&](const auto& row){return row.guid==caster.guid;});
    assert(casterScore!=scores->end()&&effectiveHealing&&casterScore->healingDone==effectiveHealing);
    for(const auto& row:*scores)assert(!row.damageDone&&!row.deaths&&!row.killingBlows&&(row.guid==caster.guid||!row.healingDone));
    std::cout<<"PASS actual PvP positive producers: cross-subgroup raid heal, five-person party heal, assigned-team raid buff and chain targets, enemy HoT denial and periodic ownership revalidation\n";
    // No human damage/objective/winner/reward/original-data/hardware claim.
}
