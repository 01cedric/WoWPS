#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include "local_bg_spirit_templates_fixture.hpp"
#include "game/local_human_resilience_items.hpp"
#include <iostream>
using namespace wowee::game;
// Actual host entry and Active match, not a human-shaped creature proxy. All
// sites/content are authored fixtures; hardware/original-map proof is separate.
int main() {
    std::cout.setf(std::ios::unitbuf);
    LocalRealm realm;auto& host=*realm.impl_;
    const auto done=[&](int code,const char* message){host.state=LocalRealmState::Stopped;std::cout<<message<<'\n';return code;};
    auto content=rewardContent();LocalNpcDefinition service;service.id=88;service.name="Battlemaster fixture";
    LocalItemDefinition armor;armor.id=12415;armor.name="Authored source-backed resilience chest";armor.inventoryType=5;
    content->items.push_back(armor);
    LocalItemDefinition scaling;scaling.id=42943;scaling.name="Authored source-backed scaling two-hander";
    scaling.inventoryType=17;content->items.push_back(scaling);
    service.npcFlags=kLocalNpcFlagBattlemaster;content->npcs.push_back(service);
    addAuthoredBgSpiritTemplates(*content);addAuthoredWsgObjectives(*content);host.gameplay.useContent(content);
    assert(host.gameplay.content().npc(88)&&host.gameplay.content().npc(88)->npcFlags==kLocalNpcFlagBattlemaster);
    assert(host.gameplay.setGraveyards(buildPinnedLocalGraveyards(),host.error));
    std::vector<LocalHumanRatingRatio> ratios;
    for(unsigned clazz=1;clazz<=11;++clazz)if(clazz!=10)for(unsigned level=1;level<=80;++level)
        ratios.push_back({uint8_t(clazz),uint8_t(level),{.25f,.5f,.75f}});
    const auto noRatiosHash=host.networkContentFingerprint();
    assert(realm.setHumanRatingRatios(ratios)&&host.networkContentFingerprint()!=noRatiosHash);
    LocalRealm retained;retained.impl_->retainConfiguration(host);
    assert(retained.impl_->networkContentFingerprint()==host.networkContentFingerprint());
    auto different=ratios;different.back().criticalTaken[0]=.5f;
    assert(retained.setHumanRatingRatios(different)&&retained.impl_->networkContentFingerprint()!=host.networkContentFingerprint());
    auto owned=rewardPlayer(50);owned.level=80;owned.equipment[4]=12415;
    assert(host.gameplay.humanResilienceBonus(owned)==0.f); // Phantom equipment grants no rating.
    owned.inventory.push_back({12415,1});assert(host.gameplay.humanResilienceBonus(owned)==4.f);
    assert(host.gameplay.humanResilienceBonus(owned,1)==8.f&&host.gameplay.humanResilienceBonus(owned,2)==12.f);
    owned.inventory[0].instance.maxDurability=100;
    assert(host.gameplay.humanResilienceBonus(owned)==0.f);
    owned.inventory[0].instance.curDurability=100;
    assert(host.gameplay.humanResilienceBonus(owned)==4.f);
    // 4.1738 enchantment 1 is Rockbiter (a weapon imbue the realm now knows, local_weapon_imbue_generated.inc) and
    // carries no resilience, so the chest keeps its 4; only an enchantment the realm cannot read leaves it unknown.
    owned.inventory[0].instance.permanentEnchantId=1;assert(host.gameplay.humanResilienceBonus(owned)==4.f);
    owned.inventory[0].instance.permanentEnchantId=0xFFFFFFu;assert(!host.gameplay.humanResilienceBonus(owned));
    owned.inventory[0].instance={};owned.equipment[4]=0;owned.equipment[15]=12415;
    assert(host.gameplay.humanResilienceBonus(owned)==0.f); // Invalid slot never grants rating.
    LocalGameplay missing;missing.useContent(content);owned.equipment[15]=0;owned.equipment[4]=12415;
    assert(!missing.humanResilienceBonus(owned)); // Missing original ratios do not invent a percentage.
    auto scaled=rewardPlayer(51);scaled.level=80;scaled.equipment[15]=42943;
    assert(host.gameplay.humanResilienceBonus(scaled)==0.f); // No owned copy yet.
    scaled.inventory.push_back({42943,1});assert(!host.gameplay.humanResilienceBonus(scaled));
    scaled.inventory[0].instance.maxDurability=100;
    assert(host.gameplay.humanResilienceBonus(scaled)==0.f); // Broken scaling gear contributes nothing.
    scaled.inventory[0].instance.curDurability=100;assert(!host.gameplay.humanResilienceBonus(scaled));
    LocalBgProfile profile;profile.id=2;profile.map=489;profile.minTeam=5;profile.maxTeam=10;
    profile.preparationMs=1000;profile.brackets={{80,80}};profile.start={{{489,0,0,0,0},{489,1,0,0,0}}};
    assert(realm.setClientMaps({{0,0,0,0,"World fixture"},{489,3,20,0,"BG fixture"}}));
    assert(realm.setAreaTriggers(authoredWsgCaptureVolumes()));
    assert(realm.setBattlegroundContent({profile},{{88,2}}));
    host.state=LocalRealmState::Hosting;host.realmId=123;host.playerLimit=100;
    host.self=rewardPlayer(1);host.self.level=80;host.self.race=1;host.saved.push_back({{1,21},host.self});
    for(uint64_t guid=2;guid<=10;++guid) {
        auto player=rewardPlayer(guid);player.level=80;player.race=guid<=5?1:2;
        LocalRealm::Impl::Peer peer;peer.guid=guid;peer.identity={guid,guid+20};peer.session=guid+1000;
        peer.loading=false;host.peers.push_back(peer);host.saved.push_back({peer.identity,player});
    }
    auto npc=rewardNpc(8800);npc.entry=88;npc.hostile=false;npc.battlemaster=true;npc.lootOwner=0;
    host.gameplay.setRemoteNpcs({npc});std::string error;
    assert(realm.joinBattleground(8800,2));
    LocalRealmCommand join{LocalAction::BattlegroundJoin};join.id=2;join.serviceNpcGuid=8800;
    for(auto& row:host.saved)if(row.player.guid!=1)assert(host.runCommand(row.player,join,error));
    assert(host.battlegroundDirector.matches().size()==1);const auto match=host.battlegroundDirector.matches().front().id;
    assert(realm.answerBattleground(match,true));LocalRealmCommand accept{LocalAction::BattlegroundAnswer,match,1};
    for(auto& row:host.saved)if(row.player.guid!=1)assert(host.runCommand(row.player,accept,error));
    auto players=host.activePlayers();
    auto& enemy=host.findSaved(6)->player;
    assert(!host.gameplay.setHumanRatingRatios({},error)&&host.gameplay.humanRatingRatios()==ratios);
    assert(!host.gameplay.execute(host.self,{LocalAction::Attack,enemy.guid},players,error));
    assert(!host.self.attackTarget&&!host.gameplay.combatActive(host.self));
    realm.setWorldLoading(false);assert(realm.confirmWorldEntry(489,host.self.instanceId,host.self.positionRevision));
    for(auto& peer:host.peers) {
        auto& player=host.findSaved(peer.guid)->player;peer.loading=false;
        assert(host.acknowledgeBattlegroundEntry(player.guid,player.mapId,player.instanceId,player.positionRevision));
    }
    host.now=double(host.battlegroundDirector.match(1)->startAt)/1000;host.syncBattlegrounds();
    assert(host.battlegroundDirector.match(1)->phase==LocalBgPhase::Active);
    assert(host.self.mapId==enemy.mapId&&host.self.instanceId==enemy.instanceId);
    players=host.activePlayers(); // No duplicate saved mirror of live self.
    const auto phase=enemy.phaseMask;enemy.phaseMask=host.self.phaseMask<<1;
    assert(!host.gameplay.execute(host.self,{LocalAction::Attack,enemy.guid},players,error));enemy.phaseMask=phase;
    enemy.equipment[4]=12415;enemy.inventory.push_back({12415,1});
    enemy.equipment[15]=42943;enemy.inventory.push_back({42943,1});
    assert(!host.gameplay.execute(host.self,{LocalAction::Attack,enemy.guid},players,error));
    enemy.equipment[15]=0;enemy.inventory.pop_back();
    enemy.inventory.back().instance.permanentEnchantId=0xFFFFFFu; // 4.1738 an enchantment the realm cannot read (1 is the known Rockbiter imbue)
    assert(!host.gameplay.execute(host.self,{LocalAction::Attack,enemy.guid},players,error));
    enemy.inventory.back().instance.permanentEnchantId=0;
    if(!host.gameplay.execute(host.self,{LocalAction::Attack,enemy.guid},players,error))
        return done(3,"BASELINE BUG actual Active BG human attacker cannot attack an opposing human owner");
    const auto before=enemy.health;
    for(unsigned step=0;step<120&&enemy.health==before;++step) {
        for(auto* player:players)player->regenerationTickMs=0;
        host.gameplay.tick(.25f,players);
    }
    assert(enemy.health<before);assert(host.self.attackTarget==enemy.guid);
    const auto events=host.gameplay.combatEvents();
    const auto hit=std::find_if(events.rbegin(),events.rend(),[&](const auto& event){
        return event.kind==LocalCombatEventKind::PlayerMelee&&event.target==enemy.guid&&event.effective;
    });
    assert(hit!=events.rend());
    assert(hit->effective==std::min(before,localHumanResilienceDamage(hit->attempted-hit->blocked,4.f,hit->outcome==LocalMeleeOutcome::Critical)));
    const auto* scoreRows=host.gameplay.pvpScores(host.battlegroundDirector.matches().front().id);assert(scoreRows);
    const auto score=std::find_if(scoreRows->begin(),scoreRows->end(),[&](const auto& row){return row.guid==host.self.guid;});
    assert(score!=scoreRows->end()&&score->damageDone==uint64_t(before-enemy.health)&&!score->killingBlows&&!score->healingDone);
    assert(host.self.authorityInCombat&&enemy.authorityInCombat);
    host.refreshPlayers();assert(realm.combatActive(host.self)&&host.players.front().authorityInCombat);
    assert(host.gameplay.combatActive(host.self)&&host.gameplay.combatActive(enemy));
    const auto actors=host.battlegroundActors();
    assert(std::find_if(actors.begin(),actors.end(),[](const auto& actor){return actor.guid==6;})->inCombat);
    const auto target=host.self.attackTarget;
    assert(!host.gameplay.execute(host.self,{LocalAction::Attack,2},players,error)&&host.self.attackTarget==target);
    auto outsider=rewardPlayer(99);outsider.mapId=489;outsider.instanceId=enemy.instanceId;
    players.push_back(&outsider);
    assert(!host.gameplay.execute(host.self,{LocalAction::Attack,99},players,error)&&host.self.attackTarget==target);
    assert(host.gameplay.execute(host.self,{LocalAction::StopAttack},players,error));
    assert(host.gameplay.combatActive(host.self)&&host.gameplay.combatActive(enemy));
    for(unsigned step=0;step<21;++step)host.gameplay.tick(.25f,players);
    assert(!host.gameplay.combatActive(host.self)&&!host.gameplay.combatActive(enemy));
    assert(!host.self.authorityInCombat&&!enemy.authorityInCombat);
    assert(host.gameplay.execute(host.self,{LocalAction::Attack,enemy.guid},players,error));
    assert(host.gameplay.setPvpMatchActive(match,false));const auto inactiveHealth=enemy.health;
    host.gameplay.tick(.25f,players);
    assert(enemy.health==inactiveHealth&&!host.self.attackTarget&&!host.gameplay.combatActive(enemy));
    assert(!host.gameplay.execute(host.self,{LocalAction::Attack,enemy.guid},players,error));
    assert(!host.gameplay.setPvpMatchActive(99999,true));
    host.syncBattlegrounds();
    assert(host.gameplay.execute(host.self,{LocalAction::Attack,enemy.guid},players,error));
    enemy.health=1;const auto killerXp=host.self.xp,killerMoney=host.self.money;
    for(unsigned step=0;step<120&&!enemy.dead;++step) {
        for(auto* player:players)player->regenerationTickMs=0;
        host.gameplay.tick(.25f,players);
    }
    assert(enemy.dead&&!enemy.health&&enemy.corpseValid&&!enemy.attackTarget);
    assert(host.self.xp==killerXp&&host.self.money==killerMoney); // Humans are not NPC quest/loot credit.
    host.gameplay.tick(.25f,players);assert(!host.self.attackTarget);
    assert(!host.gameplay.execute(host.self,{LocalAction::Attack,enemy.guid},players,error));
    return done(0,"PASS actual Active host human melee, owned baseitem resilience with authored ratios, damage/event reduction, fixed configuration and LAN fingerprint, phase/modifier refusal, corpse and authority combat flags; not full item modifiers/PvP spells/objectives/original DBC/hardware acceptance");
}
