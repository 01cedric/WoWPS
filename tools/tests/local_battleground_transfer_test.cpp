#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include "local_bg_spirit_templates_fixture.hpp"
#include <iostream>
using namespace wowee::game;

// Actual host lifecycle, not a director-only teleport facade. Sites are authored
// software fixtures; this does not prove original-map loading or physical PS4 play.
int main(int argc,char** argv) {
    std::cout.setf(std::ios::unitbuf);
    LocalRealm realm; auto& h=*realm.impl_;
    const auto finish=[&](int code,const char* text) {
        h.state=LocalRealmState::Stopped; // no disk realm / no destructor autosave
        std::cout<<text<<'\n'; return code;
    };
    if(argc!=2)return finish(2,"FAIL isolated realm directory argument missing");
    h.directory=argv[1];std::filesystem::create_directory(h.directory);
    auto content=rewardContent();
    LocalSpellDefinition prep;prep.id=44521;prep.clientSpell=true;prep.triggeredOnly=true;
    prep.buffSelfOnly=true;prep.indefiniteDuration=true;prep.effectMask=1;
    prep.sourceEffect[0]=6;prep.effectAura[0]=215;
    content->spells.push_back(prep);
    LocalNpcDefinition service; service.id=88; service.name="Battlemaster fixture";
    service.npcFlags=kLocalNpcFlagBattlemaster;content->npcs.push_back(service);
    addAuthoredBgSpiritTemplates(*content);
    addAuthoredWsgObjectives(*content);
    h.gameplay.useContent(content);
    if(!h.gameplay.content().npc(88) || h.gameplay.content().npc(88)->npcFlags!=kLocalNpcFlagBattlemaster)
        return finish(2,"FAIL sorted actual battlemaster fixture lookup");
    LocalBgProfile profile;profile.id=2;profile.map=489;profile.minTeam=5;profile.maxTeam=10;
    profile.preparationMs=120000;profile.brackets={{80,80}};
    profile.start={{{489,1,2,3,0},{489,4,5,6,0}}};
    if(!realm.setAreaTriggers(authoredWsgCaptureVolumes()))return finish(2,"FAIL authored WSG objective volumes");
    if(!realm.setClientMaps({{0,0,0,0,"World fixture"},{489,3,20,0,"Warsong fixture"},{33,1,5,0,"Dungeon fixture"}}) ||
        !realm.setBattlegroundContent({profile},{{88,2}}))return finish(2,"FAIL transfer fixture content admission");
    std::string error;
    if(!h.gameplay.setGraveyards(buildPinnedLocalGraveyards(),error))return finish(2,"FAIL actual pinned graves");
    // A BG must share the gameplay's instance-id namespace without becoming
    // a permanent dungeon binding or overwriting this legitimate existing id.
    LocalInstanceState dungeon;dungeon.id=1;dungeon.mapId=33;dungeon.groupId=1;
    if(!h.gameplay.restoreInstances({dungeon},error))return finish(2,"FAIL existing instance fixture");
    h.state=LocalRealmState::Hosting;h.realmId=123;h.playerLimit=100;
    h.self=rewardPlayer(1);h.self.race=1;h.self.level=80;
    h.saved.push_back({{1,21},h.self});
    for(uint64_t guid=2;guid<=10;++guid) {
        auto player=rewardPlayer(guid);player.level=80;player.race=guid<=5?1:2;
        LocalRealm::Impl::Peer peer;peer.guid=guid;peer.identity={guid,guid+20};
        peer.session=guid+1000;peer.loading=false;
        h.peers.push_back(peer);h.saved.push_back({peer.identity,player});
    }
    auto npc=rewardNpc(8800);npc.entry=88;npc.hostile=false;npc.battlemaster=true;npc.lootOwner=0;
    h.gameplay.setRemoteNpcs({npc});
    h.self.health=7;
    for(auto& record:h.saved)if(record.player.guid!=h.self.guid)record.player.health=11;
    if(!realm.joinBattleground(8800,2))return finish(2,"FAIL actual host queue");
    LocalRealmCommand join{LocalAction::BattlegroundJoin};join.id=2;join.serviceNpcGuid=8800;
    for(auto& record:h.saved)if(record.player.guid!=h.self.guid && !h.runCommand(record.player,join,error))return finish(2,"FAIL actual peer queue command");
    if(h.battlegroundDirector.matches().size()!=1 || h.battlegroundDirector.matches().front().players.size()!=10)
        return finish(2,"FAIL ten-human fixture match");
    const auto match=h.battlegroundDirector.matches().front().id;
    if(!realm.answerBattleground(match,true))return finish(2,"FAIL actual host invitation acceptance");
    LocalRealmCommand accept{LocalAction::BattlegroundAnswer,match,1};
    for(auto& record:h.saved)if(record.player.guid!=h.self.guid && !h.runCommand(record.player,accept,error))return finish(2,"FAIL actual peer invitation acceptance");
    if(h.self.mapId!=489 || !h.self.instanceId)
        return finish(3,"BASELINE BUG accepted real host battleground never enters a reserved world instance");
    const auto world=h.self.instanceId;
    if(world==1 || h.gameplay.instances().size()!=1 || h.gameplay.instances().front().id!=1)
        return finish(2,"FAIL PvP instance collides with or pollutes dungeon bindings");
    for(const auto& record:h.saved)if(record.player.guid!=h.self.guid && (record.player.mapId!=489 || record.player.instanceId!=world))
        return finish(2,"FAIL participants do not enter the same reserved world instance");
    std::cout<<"PASS real host acceptance transfers ten humans to one distinct reserved world instance\n";
    if(h.self.health!=7)return finish(2,"FAIL BG entry incorrectly used Arena health reset");
    for(const auto& record:h.saved)if(record.player.guid!=h.self.guid&&record.player.health!=11)
        return finish(2,"FAIL BG peer entry incorrectly used Arena health reset");
    std::cout<<"PASS actual injured BG owners keep health on entry; Arena-only reset not applied before preparation clock\n";
    for(uint64_t guid=1;guid<=10;++guid) {
        const auto* player=h.battlegroundPlayer(guid);
        if(player->statAuras.size()!=1||player->statAuras.front().spellId!=44521||
           player->statAuras.front().remainingMs!=kLocalIndefiniteStatAuraMs)
            return finish(2,"FAIL ten-owner canonical BG preparation application");
    }
    std::cout<<"PASS actual ten-owner server-only authored BG44521 preparation entry\n";
    realm.setWorldLoading(true);h.syncBattlegrounds();
    if(!h.battlegroundDirector.match(h.self.guid))
        return finish(4,"FAIL actual world loading cancels an accepted battleground participant");
    if(h.battlegroundDirector.match(h.self.guid)->phase!=LocalBgPhase::Preparing)
        return finish(2,"FAIL unloaded world activated the battleground");
    // Actual match-owned preparation clock: strict >5000ms, no healing on
    // every reconcile and no rune-cooldown reset. Authored power inputs.
    h.self.health=7;h.self.mana=3;h.self.runeCooldownMs[0]=4000;
    auto& prepPeer=h.findSaved(2)->player;prepPeer.health=11;prepPeer.mana=4;
    auto& wrongWorld=h.findSaved(3)->player;wrongWorld.mapId=0;wrongWorld.health=5;wrongWorld.mana=2;
    h.now=5.0;h.syncBattlegrounds();
    if(h.self.health!=7||h.self.mana!=3)return finish(2,"FAIL preparation reset at exactly5000ms");
    h.now=5.001;h.syncBattlegrounds();
    if(h.self.health!=h.self.maxHealth||h.self.mana!=h.self.maxMana||h.self.runeCooldownMs[0]!=4000)
        return finish(2,"FAIL actual preparation >5000ms health/power reset or rune preservation");
    if(prepPeer.health!=prepPeer.maxHealth||prepPeer.mana!=prepPeer.maxMana||wrongWorld.health!=5||wrongWorld.mana!=2)
        return finish(2,"FAIL shared preparation peer reset or actual map scope");
    wrongWorld.mapId=489;
    h.self.health=8;h.self.mana=2;h.syncBattlegrounds();
    if(h.self.health!=8||h.self.mana!=2)return finish(2,"FAIL preparation repeat reconcile healed");
    h.now=10.001;h.syncBattlegrounds();
    if(h.self.health!=8||h.self.mana!=2)return finish(2,"FAIL second preparation reset at exactly5000ms");
    h.now=10.002;h.syncBattlegrounds();
    if(h.self.health!=h.self.maxHealth||h.self.mana!=h.self.maxMana)return finish(2,"FAIL second preparation reset absent");
    std::cout<<"PASS actual preparation strict5000ms match clock, repeat-noheal and rune preservation\n";
    h.self.runeCooldownMs[0]=0; // Authored preservation input, not a warrior save rune.
    h.self.money+=55;h.findSaved(2)->player.money+=77;
    if(!realm.save()) {std::cout<<h.error<<'\n';return finish(2,"FAIL actual PvP save projection");}
    if(h.self.mapId!=489 || h.self.instanceId!=world)return finish(2,"FAIL save mutated the live world");
    LocalRealm reload;reload.impl_->gameplay.useContent(content);
    if(!reload.setClientMaps(h.gameplay.clientMaps()) || !reload.impl_->parseSave(h.directory+"/realm.wprs")) {
        std::cout<<reload.impl_->error<<'\n';return finish(2,"FAIL actual disk reload of PvP save projection");
    }
    if(reload.impl_->saved.size()!=10 || reload.impl_->findSaved(1)->player.money!=55 || reload.impl_->findSaved(2)->player.money!=77)
        return finish(2,"FAIL current progress lost in PvP save projection");
    for(const auto& record:reload.impl_->saved)if(record.player.mapId!=0 || record.player.instanceId)
        return finish(2,"FAIL disk reload retained transient PvP world identity");
    for(const auto& record:reload.impl_->saved)if(!record.player.statAuras.empty())
        return finish(2,"FAIL disk reload retained BG preparation aura");
    if(h.self.statAuras.size()!=1||h.self.statAuras.front().spellId!=44521)
        return finish(2,"FAIL save stripped live BG preparation aura");
    std::cout<<"PASS actual Save63 disk/reload projects safe exits and current progress without moving live participants\n";
    std::vector<uint8_t> before,after;
    if(!readFile(h.directory+"/realm.wprs",before,MaxSaveSize))return finish(2,"FAIL read initial saved checkpoint");
    const auto directory=h.directory;h.directory+="/missing/unwritable";
    if(realm.save())return finish(2,"FAIL invalid save destination accepted");
    h.directory=directory;
    if(!readFile(h.directory+"/realm.wprs",after,MaxSaveSize) || before!=after || h.self.instanceId!=world)
        return finish(2,"FAIL failed save changed durable checkpoint or live entry");
    realm.setWorldLoading(false);
    if(realm.confirmWorldEntry(0,world,h.self.positionRevision) || realm.confirmWorldEntry(489,world+1,h.self.positionRevision) ||
       realm.confirmWorldEntry(489,world,h.self.positionRevision+1))return finish(2,"FAIL forged or stale world confirmation accepted");
    if(h.battlegroundDirector.match(1)->players.front().entered)return finish(2,"FAIL loading bit alone acknowledged host entry");
    realm.setWorldLoading(true);
    if(!realm.failBattlegroundEntry())return finish(2,"FAIL actual failed-load command rollback");
    if(h.self.mapId || h.self.instanceId || h.self.money!=55 || h.findSaved(2)->player.money!=77 ||
       !h.battlegroundTransfers.empty() || !h.gameplay.pvpInstances().empty())
        return finish(2,"FAIL failed load leaked world/context or rewound progress");
    for(const auto& record:h.saved)if(record.player.mapId || record.player.instanceId)return finish(2,"FAIL partial participant rollback");
    if(!h.self.statAuras.empty())return finish(2,"FAIL host preparation survived load cancellation");
    for(const auto& record:h.saved)if(!record.player.statAuras.empty())
        return finish(2,"FAIL peer preparation survived load cancellation");
    std::cout<<"PASS actual load failure returns all transferred participants, releases world and retains current progress\n";
    realm.setWorldLoading(false);for(auto& peer:h.peers)peer.loading=false;h.syncBattlegrounds();
    const auto* next=h.battlegroundDirector.match(1);
    if(!next || next->phase!=LocalBgPhase::Invited)return finish(2,"FAIL accepted group requeue after load failure");
    const auto nextMatch=next->id;
    if(!realm.answerBattleground(nextMatch,true))return finish(2,"FAIL retry host acceptance");
    accept.target=nextMatch;
    for(auto& record:h.saved)if(record.player.guid!=h.self.guid && !h.runCommand(record.player,accept,error))return finish(2,"FAIL retry peer acceptance");
    const auto nextWorld=h.self.instanceId;
    if(nextWorld<=world)return finish(2,"FAIL released world identity reused");
    realm.setWorldLoading(false);
    if(!realm.confirmWorldEntry(489,nextWorld,h.self.positionRevision))return finish(2,"FAIL canonical loaded host confirmation");
    const auto start=h.battlegroundDirector.match(1)->startAt;h.now=double(start)/1000;h.syncBattlegrounds();
    if(h.battlegroundDirector.match(1)->phase!=LocalBgPhase::Preparing)return finish(2,"FAIL unconfirmed guests activated match");
    for(const auto& peer:h.peers) {
        const auto& player=h.findSaved(peer.guid)->player;
        if(!h.acknowledgeBattlegroundEntry(player.guid,player.mapId,player.instanceId,player.positionRevision))
            return finish(2,"FAIL canonical host-owned peer confirmation");
    }
    h.self.health=9;h.self.mana=1;
    h.syncBattlegrounds();
    if(h.battlegroundDirector.match(1)->phase!=LocalBgPhase::Active)return finish(2,"FAIL fully entered prepared world did not activate");
    for(uint64_t guid=1;guid<=10;++guid)if(!h.battlegroundPlayer(guid)->statAuras.empty())
        return finish(2,"FAIL BG preparation survived match start");
    std::cout<<"PASS actual BG preparation durable-save exclusion, unchanged live save owner, all-owner loading cancellation and start removal\n";
    if(h.self.health!=h.self.maxHealth||h.self.mana!=h.self.maxMana)return finish(2,"FAIL actual match start health/power reset absent");
    h.self.health=6;h.self.mana=2;h.syncBattlegrounds();
    if(h.self.health!=6||h.self.mana!=2)return finish(2,"FAIL active match repeat reconcile healed");
    std::cout<<"PASS actual match start one-shot health/power reset without active repeat healing\n";
    if(!h.battlegroundDirector.finish(nextMatch,0,h.battlegroundNow()))return finish(2,"FAIL authority finish fixture");
    h.syncBattlegrounds();h.self.dead=true;h.self.health=0;localCaptureCorpse(h.self);
    const auto removeAt=h.battlegroundDirector.match(1)->removeAt;h.now=double(removeAt)/1000+.001;h.syncBattlegrounds();
    if(h.self.mapId || h.self.instanceId || h.self.dead || h.self.ghost || h.self.corpseValid || h.self.health!=h.self.maxHealth ||
       h.self.money!=55 || !h.battlegroundTransfers.empty() || !h.gameplay.pvpInstances().empty())
        return finish(2,"FAIL finished match exit/dead-player restoration or cleanup");
    return finish(0,"PASS real host confirmed entry/activation and finished-match safe return; authored software only, not original-map/hardware play");
}
