#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include <cassert>
#include <iostream>
#include "local_party_instances_fixture.hpp"
using namespace wowee::game;
namespace net=wowee::net;
static sockaddr_in loopback(uint16_t port){sockaddr_in a{};initAddress(a);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);return a;}
static std::vector<std::vector<uint8_t>> drain(socket_t socket){
    std::vector<std::vector<uint8_t>> packets;
    for(;;){std::array<uint8_t,MaxPacket+1> buffer{};const auto n=::recvfrom(socket,reinterpret_cast<char*>(buffer.data()),buffer.size(),net::datagramFlags(),nullptr,nullptr);
        if(n<0){assert(net::isWouldBlock(net::lastError()));break;}assert(size_t(n)<=MaxPacket);packets.emplace_back(buffer.begin(),buffer.begin()+n);}
    return packets;
}
static void deliver(LocalRealm::Impl& guest,const std::vector<uint8_t>& bytes,uint64_t wrongToken=0){
    Reader r(bytes.data(),bytes.size());assert(r.u32()==WireMagic && r.u8()==WireByte);const auto type=Message(r.u8());assert(r.u16()==bytes.size());
    const auto seq=r.u32();const auto token=r.u64();guest.handleClient(type,r,guest.host,wrongToken?wrongToken:token,seq);
}
static void sunkenTempleDiskSave(const std::string& directory) {
    auto content=rewardContent();
    for(uint32_t phase=0;phase<6;++phase) {
        LocalGameObject statue;statue.id=kLocalInstanceObjectIdBit|(100u+phase);
        statue.entry=148830u+phase;statue.mapId=109;statue.instanceObject=true;
        statue.kind=LocalGameObjectKind::Button;statue.x=-500.f+5.f*phase;statue.y=90;statue.z=-148.74f;
        statue.playerUsable=phase==0;
        content->gameObjects.push_back(statue);
    }
    for(const auto entry:{148937u,148838u}) {
        LocalObjectTemplate object;object.entry=entry;object.displayId=212;
        object.type=entry==148937u?kLocalObjectTypeGeneric:kLocalObjectTypeQuestGiver;
        content->objectTemplates.emplace(entry,object);
    }
    LocalMapDefinition map;map.id=109;map.instanceType=1;std::string error;
    LocalRealm::Impl source;source.state=LocalRealmState::Hosting;source.realmId=123;
    source.directory=directory+"/sunken-temple";std::filesystem::create_directory(source.directory);
    source.self=rewardPlayer(100);source.saved={{{100,110},source.self}};
    source.gameplay.useContent(content);assert(source.gameplay.setClientMaps({map},error));
#if defined(WOWPS_TEST_STATUE_TRANSACTION)
    assert(source.gameplay.restoreInstances({{109,109,109,0,{},0,{},{{11,6}}}},error));
    source.self.mapId=source.self.instanceId=109;
    source.self.x=-500;source.self.y=90;source.self.z=-148.74f;
    source.gameplay.tick(.25f,{&source.self});
    const auto statueId=kLocalInstanceObjectIdBit|100u;
    const auto prior=source.gameplay.instanceObjectState(109,statueId);
    const auto validDirectory=source.directory;source.directory+="/missing/save";
    std::string result;
    assert(!source.runCommand(source.self,{LocalAction::UseGameObject,localGameObjectGuid(statueId),statueId,prior.revision},result));
    assert(result.find("not saved")!=std::string::npos);
    source.directory=validDirectory;source.gameplay.tick(0.f,{&source.self});
    assert(source.gameplay.instanceData(109,10)==0&&source.gameplay.transientObjects().empty());
    const auto rolledBack=source.gameplay.instanceObjectState(109,statueId);
    assert(rolledBack.flags==prior.flags&&rolledBack.activated==prior.activated&&rolledBack.revision==prior.revision);
    assert(source.runCommand(source.self,{LocalAction::UseGameObject,localGameObjectGuid(statueId),statueId,rolledBack.revision},result));
    source.gameplay.tick(0.f,{&source.self});
    assert(source.gameplay.instanceData(109,10)==1&&source.gameplay.transientObjects().size()==1);
    assert(source.saveRealm(false));
    LocalRealm::Impl committed;committed.gameplay.useContent(content);
    assert(committed.gameplay.setClientMaps({map},error));
    assert(committed.parseSave(source.directory+"/realm.wprs"));
    assert(committed.gameplay.restoreInstances(committed.restoredInstances,error));
    assert(committed.gameplay.instanceData(109,10)==1);
    std::cout<<"PASS actual Realm GO transaction: failed save restores statue flags/events, successful retry advances once and persists phase 1\n";
#endif
    for(const uint32_t phase:{3u,6u}) {
        assert(source.gameplay.restoreInstances({{109,109,109,0,{},0,{},{},0,{{10,phase},{11,6}}}},error));
        assert(source.saveRealm(false));
        LocalRealm::Impl loaded;loaded.gameplay.useContent(content);
        assert(loaded.gameplay.setClientMaps({map},error));
        assert(loaded.parseSave(source.directory+"/realm.wprs"));
        assert(loaded.gameplay.restoreInstances(loaded.restoredInstances,error));
        assert(loaded.gameplay.instanceData(109,10)==phase);
        assert(loaded.gameplay.instanceData(109,11)==6);
        auto visitor=rewardPlayer(100);visitor.mapId=visitor.instanceId=109;
        visitor.x=-500;visitor.y=90;visitor.z=-148.74f;
        loaded.gameplay.tick(0.f,{&visitor});
        const auto objects=loaded.gameplay.transientObjects();
        assert(std::count_if(objects.begin(),objects.end(),[](const auto& o){return o.entry==148937&&o.instanceId==109;})==phase);
        assert(std::count_if(objects.begin(),objects.end(),[](const auto& o){return o.entry==148838&&o.instanceId==109;})==(phase==6?1:0));
        for(uint32_t completed=0;completed<phase;++completed)
            assert(loaded.gameplay.instanceObjectState(109,kLocalInstanceObjectIdBit|(100u+completed)).flags==kLocalGoFlagNotSelectable);
        loaded.gameplay.tick(.25f,{&visitor});
        assert(loaded.gameplay.transientObjects().size()==objects.size());
    }
    std::cout<<"PASS actual realm.wprs disk roundtrip: Sunken Temple phases 3/6, defender counter, restored lights/idol/flags without duplicates\n";
}
static void objectQuestSaveRollback(const std::string& directory) {
#if defined(WOWPS_TEST_STATUE_TRANSACTION)
    auto content=rewardContent();
    LocalGameObject object;object.id=kLocalInstanceObjectIdBit|900u;
    object.entry=1746;object.mapId=109;object.instanceObject=true;
    object.kind=LocalGameObjectKind::QuestGiver;object.playerUsable=true;
    object.questStarts={7};
    content->gameObjects.push_back(object);
    auto button=object;button.id=kLocalInstanceObjectIdBit|901u;
    button.entry=1747;button.kind=LocalGameObjectKind::Button;
    content->gameObjects.push_back(button);
    LocalQuestDefinition quest;quest.id=7;quest.title="Object save rollback";
    quest.giverObject=1746;content->quests.push_back(quest);
    LocalMapDefinition map;map.id=109;map.instanceType=1;std::string error,result;
    LocalRealm authority;auto& realm=*authority.impl_;realm.state=LocalRealmState::Hosting;realm.realmId=123;
    realm.directory=directory+"/object-quest";std::filesystem::create_directory(realm.directory);
    realm.self=rewardPlayer(100);realm.self.mapId=realm.self.instanceId=109;
    realm.saved={{{100,110},realm.self}};realm.gameplay.useContent(content);
    assert(realm.gameplay.setClientMaps({map},error));
    assert(realm.gameplay.restoreInstances({{109,109,109,0,{},0,{},{}}},error));
    const auto prior=realm.gameplay.instanceObjectState(109,button.id);
    const auto validDirectory=realm.directory;realm.directory+="/missing/save";
    assert(!realm.runCommand(realm.self,{LocalAction::AcceptQuest,localGameObjectGuid(object.id),7},result));
    assert(result.find("not saved")!=std::string::npos);
    assert(std::none_of(realm.self.quests.begin(),realm.self.quests.end(),[](const auto& q){return q.id==7;}));
    const auto restored=realm.gameplay.instanceObjectState(109,button.id);
    assert(restored.flags==prior.flags&&restored.revision==prior.revision);
    realm.directory=validDirectory;
    assert(realm.runCommand(realm.self,{LocalAction::AcceptQuest,localGameObjectGuid(object.id),7},result));
    assert(realm.gameplay.instanceObjectState(109,button.id).flags&kLocalGoFlagNotSelectable);
    assert(std::count_if(realm.self.quests.begin(),realm.self.quests.end(),[](const auto& q){return q.id==7;})==1);
    LocalRealm::Impl loaded;loaded.gameplay.useContent(content);
    assert(loaded.parseSave(realm.directory+"/realm.wprs"));
    assert(loaded.saved.size()==1);
    assert(std::count_if(loaded.saved.front().player.quests.begin(),loaded.saved.front().player.quests.end(),[](const auto& q){return q.id==7;})==1);
    std::cout<<"PASS actual object quest save failure: player and callback flags rollback, retry commits once, quest disk reload\n";
    auto states=realm.gameplay.instanceObjectStates();
    states.push_back({109,object.id,2,object.initialOpen,false,kLocalGoFlagNotSelectable,0});
    assert(realm.gameplay.restoreInstanceObjectStates(states,error));
    LocalRealmNpc partner;
    assert(!authority.dialogueTarget(localGameObjectGuid(object.id),partner));
    assert(!realm.runCommand(realm.self,{LocalAction::Interact,localGameObjectGuid(object.id)},result));
    assert(realm.saveRealm(false));
    LocalRealm::Impl locked;locked.gameplay.useContent(content);
    assert(locked.gameplay.setClientMaps({map},error));
    assert(locked.parseSave(realm.directory+"/realm.wprs"));
    assert(locked.gameplay.restoreInstances(locked.restoredInstances,error));
    assert(locked.gameplay.restoreInstanceObjectStates(locked.restoredInstanceObjects,error));
    assert(locked.gameplay.instanceObjectState(109,object.id).flags==kLocalGoFlagNotSelectable);
    LocalRealm visitor;auto& guest=*visitor.impl_;guest.state=LocalRealmState::Connected;guest.realmId=123;
    guest.self=rewardPlayer(200);guest.self.mapId=guest.self.instanceId=109;
    guest.gameplay.useContent(content);assert(guest.gameplay.setClientMaps({map},error));
    realm.saved.push_back({{200,210},guest.self});
    assert(realm.openSocket(0)&&guest.openSocket(0));guest.host=loopback(realm.port);guest.session=987;
    LocalRealm::Impl::Peer peer;peer.guid=200;peer.identity={200,210};peer.session=987;peer.loading=false;peer.address=loopback(guest.port);
    realm.instanceObjectDeck(peer,1);for(const auto& packet:drain(guest.socket))deliver(guest,packet);
    assert(guest.instanceObjectsReady);
    assert(visitor.instanceObjectState(object.id)->flags==kLocalGoFlagNotSelectable);
    assert(!visitor.dialogueTarget(localGameObjectGuid(object.id),partner));
    states.back().flags=0;states.back().revision=3;
    assert(realm.gameplay.restoreInstanceObjectStates(states,error));
    realm.instanceObjectDeck(peer,2);for(const auto& packet:drain(guest.socket))deliver(guest,packet);
    assert(visitor.instanceObjectState(object.id)->flags==0);
    assert(visitor.dialogueTarget(localGameObjectGuid(object.id),partner));
    const auto availableQuests=visitor.questsFor(partner);
    assert(std::any_of(availableQuests.begin(),availableQuests.end(),[](const auto& q){return q.id==7;}));
    std::cout<<"PASS instance questgiver flags: disk reload and actual UDP lock/unlock dialog gating\n";
#endif
}
#include "local_object_group_rollback_fixture.hpp"
int main(int argc,char** argv){
    assert(argc==2);char temp[]="/tmp/wowps-party-instances-lan-XXXXXX";const auto* directory=mkdtemp(temp);assert(directory);
    LocalRealm hostRealm,guestRealm;auto& h=*hostRealm.impl_;auto& g=*guestRealm.impl_;
    h.state=LocalRealmState::Hosting;g.state=LocalRealmState::Connected;h.realmId=g.realmId=123;h.directory=directory;
    h.self=rewardPlayer(1);g.self=rewardPlayer(2);auto bystander=rewardPlayer(3);
    entrance(h.self);entrance(g.self);entrance(bystander);instanceContent(h.gameplay,argv[1]);instanceContent(g.gameplay,argv[1]);
    h.saved={{{1,11},h.self},{{2,22},g.self},{{3,33},bystander}};
    assert(h.openSocket(0) && g.openSocket(0));g.host=loopback(h.port);g.session=987;
    LocalRealm::Impl::Peer peer;peer.guid=2;peer.identity={2,22};peer.address=loopback(g.port);peer.session=g.session;peer.loading=false;h.peers.push_back(peer);
    auto unrelated=peer;unrelated.guid=3;unrelated.identity={3,33};unrelated.session=888;h.peers.push_back(unrelated);
    h.refreshPlayers();g.players=h.players;
    auto receiveGuest=[&]{for(const auto& p:drain(g.socket))deliver(g,p);};
    auto guestCommand=[&](LocalRealmCommand cmd){assert(guestRealm.command(cmd));guestRealm.update(.21f);h.receive();receiveGuest();assert(g.pendingCommands.empty());};
    assert(hostRealm.partyCommand(LocalPartyAction::Invite,2));h.sendParty(h.peers[0]);receiveGuest();
    guestCommand({LocalAction::PartyAccept,0,g.localParty.inviteId});h.history(h.peers[0]);receiveGuest();
    assert(h.localParty.members.size()==2 && g.localParty.members.size()==2);
    auto& member=h.saved[1].player;auto& outsider=h.saved[2].player;const auto savedDirectory=h.directory;
    // Real UDP decks carry effective flags, not the guest's template defaults.
    LocalTransientObjectView summon;summon.guid=localTransientObjectGuid(77);
    summon.entry=148838;summon.flags=kLocalGoFlagNotSelectable|0x20u;
    auto foreignSummon=summon;foreignSummon.guid=localTransientObjectGuid(78);foreignSummon.instanceId=77;
    h.gameplay.setRemoteTransientObjects({summon,foreignSummon});
    h.transientObjectDeck(h.peers[0],++h.transientTick);receiveGuest();
    assert(g.gameplay.transientObjects().size()==1);
    assert(g.gameplay.transientObjectFlags(summon.guid)==summon.flags);
    assert(!g.gameplay.transientObjectFlags(foreignSummon.guid));
    LocalRealmNpc summonedPartner;
    assert(!guestRealm.dialogueTarget(summon.guid,summonedPartner));
    summon.flags=0x20u;h.gameplay.setRemoteTransientObjects({summon});
    h.transientObjectDeck(h.peers[0],++h.transientTick);receiveGuest();
    assert(g.gameplay.transientObjectFlags(summon.guid)==0x20u);
    assert(guestRealm.dialogueTarget(summon.guid,summonedPartner));
    assert(summonedPartner.guid==summon.guid&&summonedPartner.entry==summon.entry);
    const auto summonedQuests=guestRealm.questsFor(summonedPartner);
    assert(std::any_of(summonedQuests.begin(),summonedQuests.end(),[](const auto& q){return q.id==700000;}));
    const auto nearbySummoned=guestRealm.nearbyTransientQuestgiver();
    assert(nearbySummoned&&nearbySummoned->guid==summon.guid);
    const auto freshDeckTime=g.transientLastReceived;g.transientLastReceived=g.now-6;
    assert(!guestRealm.dialogueTarget(summon.guid,summonedPartner));
    assert(guestRealm.questsFor(*nearbySummoned).empty());
    g.transientLastReceived=freshDeckTime;
    g.self.dead=true;assert(!guestRealm.nearbyTransientQuestgiver());g.self.dead=false;
    g.self.flight.active=true;assert(!guestRealm.nearbyTransientQuestgiver());g.self.flight.active=false;
    g.self.vehicleGuid=123;assert(!guestRealm.nearbyTransientQuestgiver());g.self.vehicleGuid=0;
    const auto oldX=g.self.x;g.self.x=100;
    assert(!guestRealm.nearbyTransientQuestgiver());g.self.x=oldX;
    auto wrongPartner=summonedPartner;wrongPartner.entry=148839;
    assert(guestRealm.questsFor(wrongPartner).empty());
    h.gameplay.setRemoteTransientObjects({});
    h.transientObjectDeck(h.peers[0],++h.transientTick);receiveGuest();
    assert(g.gameplay.transientObjects().empty()&&!g.gameplay.transientObjectFlags(summon.guid));
    assert(!guestRealm.dialogueTarget(summon.guid,summonedPartner));
    assert(guestRealm.questsFor(summonedPartner).empty());
    assert(guestRealm.questsFor(wrongPartner).empty());
    assert(!guestRealm.nearbyTransientQuestgiver());
    std::cout<<"PASS actual UDP summon flags: owner deck, flag change, foreign-instance exclusion, empty deck removal\n";
    // Seed a conversation snapshot; transport and authority use the real UDP
    // command/result/progress path. Menu creation is covered by the GO suite.
    member.gossip.npcGuid=0xf130000000000009ULL;member.gossip.revision=41;
    member.gossip.textId=kLocalGossipDefaultText;g.self.gossip=member.gossip;
    outsider.gossip.npcGuid=0xf13000000000000aULL;outsider.gossip.revision=42;
    const auto outsiderPage=outsider.gossip;
    guestCommand({LocalAction::GossipClose,member.gossip.npcGuid,40,0});
    assert(!h.peers[0].lastCommandSuccess&&member.gossip.open());
    guestCommand({LocalAction::GossipClose,outsider.gossip.npcGuid,42,0});
    assert(!h.peers[0].lastCommandSuccess&&member.gossip.open()&&outsider.gossip.open());
    assert(guestRealm.closeGossip());guestRealm.update(.21f);h.receive();receiveGuest();
    assert(g.pendingCommands.empty()&&h.peers[0].lastCommandSuccess);
    assert(!member.gossip.open()&&!g.self.gossip.open());
    assert(outsider.gossip.npcGuid==outsiderPage.npcGuid&&outsider.gossip.revision==outsiderPage.revision);
    assert(!guestRealm.closeGossip());
    std::cout<<"PASS actual UDP gossip close: stale revision and other owner refused, current page closed in host/guest snapshots, bystander untouched\n";
    outsider.gossip={};
    const auto beforeHost=h.self;
    h.directory+="/missing/host-entry";assert(!hostRealm.enterPortal(45));
    assert(h.self.instanceId==0 && h.self.x==beforeHost.x && !h.self.hasInstanceReturn && h.self.positionRevision==beforeHost.positionRevision);
    assert(h.gameplay.instances().empty() && h.saved[0].player.instanceId==0);h.directory=savedDirectory;
    // Guest first allocation rolls back both character and binding before a retry.
    h.directory+="/missing/guest-entry";guestCommand({LocalAction::EnterPortal,0,45});
    assert(member.instanceId==0 && !member.hasInstanceReturn && g.self.instanceId==0 && h.gameplay.instances().empty());
    assert(g.actionStatus.find("not saved")!=std::string::npos);h.directory=savedDirectory;
    guestCommand({LocalAction::EnterPortal,0,45});const auto instance=member.instanceId;
    assert(instance && g.self.instanceId==instance && g.self.mapId==189 && g.self.x==member.x && h.gameplay.instances().size()==1);
    // Replayed successful command cannot allocate again, move again or replace the return point.
    const auto revision=member.positionRevision;
    Writer replay;replay.u32(h.peers[0].lastCommand);replay.u8(uint8_t(LocalAction::EnterPortal));replay.u64(0);replay.u32(45);
    replay.u32(0);replay.u32(0);replay.u32(0);replay.u64(0);g.send(Message::Command,g.session,replay,g.host);h.receive();receiveGuest();
    assert(member.instanceId==instance && member.positionRevision==revision && h.gameplay.instances().size()==1);
    assert(hostRealm.enterPortal(45,true));assert(h.self.instanceId==instance);h.sendParty(h.peers[0]);receiveGuest();
    assert(g.localParty.members[0].instanceId==instance && g.localParty.members[1].instanceId==instance);
    std::string result;assert(h.runCommand(outsider,{LocalAction::EnterPortal,0,45},result));assert(outsider.instanceId!=instance);
    // Wire position reports cannot select another instance, even at the same map/coordinates.
    Writer spoof;writePosition(spoof,member);spoof.u32(member.positionRevision);spoof.u32(outsider.instanceId);spoof.u8(0);spoof.u8(0);spoof.u32(0);spoof.f32(0);spoof.f32(0);spoof.f32(0);
    g.send(Message::Position,g.session,spoof,g.host);h.receive();assert(member.instanceId==instance);
    // NPCs, kill credit and corpse money remain confined to the assigned instance.
    auto npc=rewardNpc(0xf13000000000000aULL|(uint64_t(instance)<<32));npc.mapId=189;npc.instanceId=instance;
    npc.x=npc.homeX=h.self.x;npc.y=npc.homeY=h.self.y;npc.z=npc.homeZ=h.self.z;
    // 4.1014 KillRewarder: the XP is Acore::XP::Gain at the highest not-gray member (level 1 at a level-1 victim,
    // BaseGain ((1*5+45)*20/10+1)/2 = 50), not the template's fixed value; each of the two level-1 members gets
    // xp_in_group_rate(2) 1.0 x 1/2 of it. The outsider, in no party, gets nothing.
    rewardKill(h.gameplay,h.self,h.activePlayers(),npc);assert(h.self.xp==25 && member.xp==25 && outsider.xp==0);
    h.world(h.peers[0],++h.worldTick);receiveGuest();assert(g.gameplay.npcs().size()==1 && g.gameplay.npcs()[0].instanceId==instance);
    assert(hostRealm.command({LocalAction::Loot,npc.guid,0}));assert(h.self.money==3 && member.money==3 && outsider.money==0); // AC HandleLootMoneyOpcode: 7/2, remainder dropped
    // Atomic save12 contains both positions, both wallets and the durable owner key.
    LocalRealm::Impl loaded;instanceContent(loaded.gameplay,argv[1]);assert(loaded.parseSave(h.directory+"/realm.wprs"));
    // Startup applies the parsed directory before validating saved characters.
    assert(loaded.gameplay.restoreInstances(loaded.restoredInstances,result));
    assert(loaded.partyDirector.parties().empty() && loaded.gameplay.instances().size()==2);
    auto* savedGuest=loaded.findSaved(2);assert(savedGuest && savedGuest->player.instanceId==instance && savedGuest->player.hasInstanceReturn && savedGuest->player.money==3);
    assert(loaded.gameplay.instances()[0].groupId>>63);
    assert(loaded.gameplay.execute(savedGuest->player,{LocalAction::LeaveInstance},{&savedGuest->player},result));
    assert(!savedGuest->player.instanceId && savedGuest->player.mapId==0 && savedGuest->player.orientation==.5f);
    h.directory+="/missing/guest-exit";guestCommand({LocalAction::LeaveInstance});
    assert(member.instanceId==instance && member.hasInstanceReturn && g.self.instanceId==instance && h.gameplay.instances().size()==2);
    h.directory=savedDirectory;guestCommand({LocalAction::LeaveInstance});assert(member.instanceId==0 && g.self.instanceId==0 && !member.hasInstanceReturn && member.orientation==.5f);
    // Failed host exit also retains its saved return and binding; success commits them.
    h.directory+="/missing/host-exit";assert(!hostRealm.command({LocalAction::LeaveInstance}));assert(h.self.instanceId==instance && h.self.hasInstanceReturn);
    h.directory=savedDirectory;assert(hostRealm.command({LocalAction::LeaveInstance}));assert(!h.self.instanceId && !h.self.hasInstanceReturn);
    // Guest disconnect dissolves this pair before the host's next re-entry.
    h.peers.erase(h.peers.begin());h.syncParty(true);assert(h.localParty.members.empty());
    h.self.portalCooldown=0;assert(hostRealm.enterPortal(45));assert(h.self.instanceId==outsider.instanceId && h.self.instanceId!=instance);
    hostRealm.stop();guestRealm.stop();sunkenTempleDiskSave(directory);objectQuestSaveRollback(directory);objectGroupSaveRollback(directory);std::filesystem::remove_all(directory);
    std::cout<<"PASS party instances LAN/save: real UDP invite/entry/retry/replay/exit; host and guest entry/exit save rollback; positions and roster replication; foreign instance position refusal; outsider NPC/reward/copper isolation; save12 owner/position/return reload; disconnect membership pruning\n";
}
