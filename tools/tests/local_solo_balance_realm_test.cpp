// Solo-Balance's gate (game/local_solo_balance.hpp): the realm hands its options to the gameplay only while it runs
// single-player. A LAN host - with a guest or still alone - and a LAN guest always run AzerothCore's rules: the
// gameplay gets the default value, a creature next to the host's pet keeps its template health, `.danger` is refused
// and MaxPrimaryTradeSkill stays 2.
#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
static LocalRealmPet soloPet(uint64_t owner){
    LocalRealmPet p;p.guid=kLocalPetGuidPrefix|owner;p.ownerGuid=owner;p.kind=LocalPetKind::Controlled;p.entry=416;p.summonSpellId=688;
    p.level=10;p.health=p.maxHealth=100;p.react=LocalPetReact::Passive;p.command=LocalPetCommand::Stay;p.x=-2;return p;
}
static LocalRealmNpc creature(){auto n=rewardNpc(10);n.lootOwner=0;n.level=10;n.health=n.maxHealth=1000;n.x=n.homeX=5;return n;}
int main(){
    auto content=rewardContent();content->quests.clear();content->npcs[0].health=1000;content->npcs[0].level=10;
    LocalSoloBalance options;options.enabled=options.companionScaling=options.dangerousOverworld=options.professionRates=options.manyProfessions=options.reducedXp=true;
    options.player=77; // ignored: the realm fills in its own character
    const auto start=[&](LocalRealm& realm,LocalRealmState state,bool guest){
        auto& h=*realm.impl_;h.gameplay.useContent(content);h.state=state;h.self=rewardPlayer(1);h.self.level=10;h.self.quests.clear();
        h.saved={{{1,11},h.self}};
        if(guest){h.saved.push_back({{2,22},rewardPlayer(2)});LocalRealm::Impl::Peer peer;peer.guid=2;peer.identity={2,22};peer.loading=false;h.peers.push_back(peer);}
        h.gameplay.setRemoteNpcs({creature()});h.gameplay.setRemotePets({soloPet(1)});
        realm.setSoloBalance(options);
        for(int i=0;i<4;++i)h.tickAuthoritySimulation(.25f);
    };
    // Single-player: the options run, for this console's character.
    {LocalRealm realm;start(realm,LocalRealmState::SinglePlayer,false);auto& h=*realm.impl_;
     const auto live=realm.effectiveSoloBalance();assert(live.active()&&live.player==1&&live.companionScaling&&live.dangerousOverworld);
     assert(h.gameplay.soloBalance()==live&&realm.soloBalance().player==0);
     assert(h.gameplay.npcs()[0].soloScaled&&h.gameplay.npcs()[0].maxHealth==1150);
     assert(realm.maxPrimaryProfessions()==11&&h.gameplay.skillGainStep()==5&&h.gameplay.experienceRate()==0.82f);
     // `.danger` flips the overworld option and is no chat line.
     assert(realm.sendChat(LocalChatChannel::Say,".danger")&&!realm.soloBalance().dangerousOverworld&&!h.gameplay.soloBalance().dangerousOverworld);
     assert(realm.sendChat(LocalChatChannel::Say,".danger")&&realm.soloBalance().dangerousOverworld&&h.gameplay.soloBalance().dangerousOverworld);
     // The master switch off: everything back, the creature at its template health.
     auto off=options;off.enabled=false;realm.setSoloBalance(off);h.tickAuthoritySimulation(.25f);
     assert(h.gameplay.soloBalance()==LocalSoloBalance{}&&!h.gameplay.npcs()[0].soloScaled&&h.gameplay.npcs()[0].maxHealth==1000&&realm.maxPrimaryProfessions()==2);}
    // A LAN host with a guest, a LAN host still alone, and a LAN guest: AzerothCore's rules whatever is set.
    for(const auto& [state,guest]:{std::pair{LocalRealmState::Hosting,true},std::pair{LocalRealmState::Hosting,false},std::pair{LocalRealmState::Connected,false}}) {
        LocalRealm realm;start(realm,state,guest);auto& h=*realm.impl_;
        assert(realm.soloBalance().enabled&&!realm.effectiveSoloBalance().active()&&realm.effectiveSoloBalance()==LocalSoloBalance{});
        assert(h.gameplay.soloBalance()==LocalSoloBalance{});
        if(state==LocalRealmState::Hosting)assert(!h.gameplay.npcs()[0].soloScaled&&h.gameplay.npcs()[0].maxHealth==1000);
        assert(realm.maxPrimaryProfessions()==2&&h.gameplay.skillGainStep()==1&&h.gameplay.experienceRate()==1.f);
        const auto before=realm.soloBalance();assert(!realm.sendChat(LocalChatChannel::Say,".danger")&&realm.soloBalance()==before);
    }
    // A single-player realm that once ran it and then hosts: switched off at the next tick, the health percentage kept.
    {LocalRealm realm;start(realm,LocalRealmState::SinglePlayer,false);auto& h=*realm.impl_;
     {auto list=h.gameplay.npcs();list[0].health=575;h.gameplay.setRemoteNpcs(list);}
     h.state=LocalRealmState::Hosting;h.tickAuthoritySimulation(.25f);
     assert(h.gameplay.soloBalance()==LocalSoloBalance{}&&!h.gameplay.npcs()[0].soloScaled&&h.gameplay.npcs()[0].maxHealth==1000&&h.gameplay.npcs()[0].health==500);}
    // Dungeons and raids: a single-player realm scales its character's instance (Deadmines, 5 players: 32 % health),
    // a LAN host - alone or with a guest - and a LAN guest never do.
    for(const auto& [state,guest]:{std::pair{LocalRealmState::SinglePlayer,false},std::pair{LocalRealmState::Hosting,true},std::pair{LocalRealmState::Hosting,false},
                                   std::pair{LocalRealmState::Connected,false}}) {
        LocalRealm realm;auto& h=*realm.impl_;h.gameplay.useContent(content);h.state=state;h.self=rewardPlayer(1);h.self.level=10;h.self.quests.clear();
        h.self.mapId=36;h.self.instanceId=4;h.saved={{{1,11},h.self}};
        if(guest){h.saved.push_back({{2,22},rewardPlayer(2)});LocalRealm::Impl::Peer peer;peer.guid=2;peer.identity={2,22};peer.loading=false;h.peers.push_back(peer);}
        std::string error;assert(h.gameplay.setClientMaps({{36,1,10,0,"Deadmines"}},error));
        auto boss=creature();boss.mapId=36;boss.instanceId=4;boss.health=500;h.gameplay.setRemoteNpcs({boss});
        LocalSoloBalance dungeons;dungeons.enabled=dungeons.instanceScaling=true;realm.setSoloBalance(dungeons);
        for(int i=0;i<4;++i)h.tickAuthoritySimulation(.25f);
        assert(realm.soloBalance().instanceScaling);
        if(state==LocalRealmState::Connected){assert(h.gameplay.soloBalance()==LocalSoloBalance{});continue;}
        assert(!h.gameplay.npcs().empty());const auto& n=h.gameplay.npcs()[0];
        if(state==LocalRealmState::SinglePlayer){assert(realm.effectiveSoloBalance().instances()&&n.soloScaled&&n.soloInstance&&n.maxHealth==320&&n.health==160);
            auto off=dungeons;off.instanceScaling=false;realm.setSoloBalance(off);h.tickAuthoritySimulation(.25f);
            assert(!h.gameplay.npcs()[0].soloScaled&&h.gameplay.npcs()[0].maxHealth==1000&&h.gameplay.npcs()[0].health==500);}
        else assert(h.gameplay.soloBalance()==LocalSoloBalance{}&&!n.soloScaled&&n.maxHealth==1000&&n.health==500);
    }
    std::cout<<"PASS solo balance realm gate: single-player runs the options (and .danger) and scales its dungeon, a LAN host with or without guests and a LAN guest keep AzerothCore's rules\n";
}
