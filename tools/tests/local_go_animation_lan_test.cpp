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
namespace net=wowee::net;
static sockaddr_in loopback(uint16_t port) {
    sockaddr_in a{};initAddress(a);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);return a;
}
static std::vector<std::vector<uint8_t>> drain(socket_t socket) {
    std::vector<std::vector<uint8_t>> out;
    for(;;) {
        std::array<uint8_t,MaxPacket+1> bytes{};
        const auto n=::recvfrom(socket,reinterpret_cast<char*>(bytes.data()),bytes.size(),net::datagramFlags(),nullptr,nullptr);
        if(n<0){assert(net::isWouldBlock(net::lastError()));break;}
        assert(size_t(n)<=MaxPacket);out.emplace_back(bytes.begin(),bytes.begin()+n);
    }
    return out;
}
static void resendDatagram(LocalRealm::Impl& sender,const LocalRealm::Impl& receiver,
                           const std::vector<uint8_t>& packet) {
    const auto address=loopback(receiver.port);
    const auto sent=::sendto(sender.socket,reinterpret_cast<const char*>(packet.data()),int(packet.size()),
        net::datagramFlags(),reinterpret_cast<const sockaddr*>(&address),sizeof(address));
    assert(sent==int(packet.size()));
}
static void deliverGuest(LocalRealm::Impl& guest,const std::vector<uint8_t>& packet,uint64_t overrideToken=0) {
    Reader r(packet.data(),packet.size());assert(r.u32()==WireMagic&&r.u8()==WireByte);
    const auto type=Message(r.u8());assert(r.u16()==packet.size());const auto seq=r.u32();const auto token=r.u64();
    guest.handleClient(type,r,guest.host,overrideToken?overrideToken:token,seq);
}
static void deliverHost(LocalRealm::Impl& host,const LocalRealm::Impl& guest,const std::vector<uint8_t>& packet) {
    Reader r(packet.data(),packet.size());assert(r.u32()==WireMagic&&r.u8()==WireByte);
    const auto type=Message(r.u8());assert(r.u16()==packet.size());const auto seq=r.u32();const auto token=r.u64();
    host.handleHost(type,r,loopback(guest.port),token,seq);
}
int main() {
    static_assert(Version==lan::GameplayVersion&&/* 4.1669 no longer pinned */ SaveVersion>=103); // 4.1747 at least that save format (the version moves on)
    const auto* scratch=std::getenv("WOWPS_TEST_CASE_TMPDIR");assert(scratch&&*scratch);
    auto pattern=std::string(scratch)+"/wowps-go-animation-lan-XXXXXX";
    auto* testDirectory=mkdtemp(pattern.data());assert(testDirectory);
    LocalRealm hostRealm,guestRealm;auto& h=*hostRealm.impl_;auto& g=*guestRealm.impl_;
    h.directory=g.directory=testDirectory;
    h.state=LocalRealmState::Hosting;g.state=LocalRealmState::Connected;
    h.self=rewardPlayer(1);g.self=rewardPlayer(2);
    h.self.mapId=g.self.mapId=1;h.self.instanceId=g.self.instanceId=7;
    h.realmId=g.realmId=123;g.session=987;h.playerLimit=g.playerLimit=LocalRealm::MaxPlayers;
    auto content=rewardContent();LocalGameObject object;
    object.id=kLocalInstanceObjectIdBit|900;object.entry=199900;object.mapId=1;object.instanceObject=true;
    object.displayId=123;object.kind=LocalGameObjectKind::Goober;content->gameObjects.push_back(object);
    LocalObjectTemplate t;t.entry=199900;t.displayId=123;content->objectTemplates[t.entry]=t;
    h.gameplay.useContent(content);g.gameplay.useContent(content);
    h.saved={{{1,11},h.self},{{2,22},g.self}};
    assert(h.openSocket(0)&&g.openSocket(0));g.host=loopback(h.port);
    LocalRealm::Impl::Peer peer;peer.guid=2;peer.identity={2,22};peer.address=loopback(g.port);
    peer.session=g.session;peer.loading=false;h.peers.push_back(peer);
    const auto context=localGoAnimationContext(g.self);
    const LocalGameObjectAnimation staticCue{1,7,object.id,9};
    h.gameplay.tick(.25f,{&h.self,&h.saved[1].player}); // actual SmartAI producer, not a fabricated wire event
    h.pumpGameObjectAnimations();auto packets=drain(g.socket);assert(!packets.empty());
    auto local=hostRealm.takeGameObjectAnimations();assert(local.size()==1&&local[0].objectId==object.id);
    // Exercise the real socket/header/version/address dispatch, not only its handler.
    for(const auto& packet:packets)resendDatagram(h,g,packet);
    g.receive();
    auto cues=guestRealm.takeGameObjectAnimations();assert(cues.size()==1&&cues[0].objectId==object.id&&cues[0].animationId==9);
    auto ack=drain(h.socket);assert(!ack.empty()); // deliberately lose the first ACK
    {
        Writer wrong;wrong.u32(1);wrong.u32(context.map);wrong.u32(context.instance+1);
        wrong.u32(context.revision);wrong.u32(context.phase);Reader r(wrong.bytes.data(),wrong.bytes.size());
        h.handleHost(Message::GameObjectAnimationAck,r,loopback(g.port),g.session,0);
        assert(h.peers[0].goAnimations.size()==1);
    }
    h.now+=kLocalGoAnimationRetry;h.pumpGameObjectAnimations();
    packets=drain(g.socket);assert(!packets.empty());for(const auto& packet:packets)deliverGuest(g,packet);
    assert(guestRealm.takeGameObjectAnimations().empty());
    h.receive();
    assert(!h.peers[0].goAnimations.size());
    // Full transient GUID survives UDP and waits for an assembled object deck.
    const auto summon=localTransientObjectGuid(8);
    const LocalGameObjectAnimation transientCue{1,7,summon,0};
    LocalTransientObjectView view;view.guid=summon;view.entry=199900;view.mapId=1;view.instanceId=7;
    h.gameplay.setRemoteTransientObjects({view});
    assert(h.peers[0].goAnimations.enqueue(context,transientCue,h.now));
    h.pumpGameObjectAnimations();packets=drain(g.socket);
    for(const auto& packet:packets) {
        if(packet[5]==uint8_t(Message::GameObjectAnimation))deliverGuest(g,packet);
    }
    assert(guestRealm.takeGameObjectAnimations().empty());
    h.transientObjectDeck(h.peers[0],++h.transientTick);
    for(const auto& packet:drain(g.socket))deliverGuest(g,packet);
    cues=guestRealm.takeGameObjectAnimations();assert(cues.size()==1&&cues[0].objectId==summon&&cues[0].animationId==0);
    for(const auto& packet:drain(h.socket))deliverHost(h,g,packet);
    // A stale packet must neither replay nor survive travel back to that map.
    const auto old=packets;g.self.positionRevision++;
    for(const auto& packet:old)deliverGuest(g,packet);
    assert(guestRealm.takeGameObjectAnimations().empty());g.self.positionRevision--;
    for(const auto& packet:old)deliverGuest(g,packet);
    assert(guestRealm.takeGameObjectAnimations().empty());
    // Session/token rejection still happens before event parsing.
    for(const auto& packet:old)deliverGuest(g,packet,12345);
    assert(guestRealm.takeGameObjectAnimations().empty());
    // Wrong instance/phase/loading cannot enqueue a visible presentation.
    for(auto mismatch:{1u,2u,3u,4u}) {
        auto wrong=context;if(mismatch==1)wrong.instance++;if(mismatch==2)wrong.phase=2;
        if(mismatch==3)wrong.revision++;if(mismatch==4)wrong.map++;
        Writer w;w.u32(100+mismatch);w.u32(wrong.map);w.u32(wrong.instance);w.u32(wrong.revision);w.u32(wrong.phase);
        w.u64(summon);w.u32(5);w.u32(5000);Reader r(w.bytes.data(),w.bytes.size());g.receiveGameObjectAnimation(r);
        assert(guestRealm.takeGameObjectAnimations().empty());
    }
    guestRealm.setWorldLoading(true);
    for(const auto& packet:old)deliverGuest(g,packet);
    assert(guestRealm.takeGameObjectAnimations().empty());guestRealm.setWorldLoading(false);
    for(const uint32_t ttl:{0u,5001u}) {
        Writer w;w.u32(999);w.u32(context.map);w.u32(context.instance);w.u32(context.revision);w.u32(context.phase);
        w.u64(summon);w.u32(4);w.u32(ttl);Reader r(w.bytes.data(),w.bytes.size());g.receiveGameObjectAnimation(r);
        assert(guestRealm.takeGameObjectAnimations().empty());
    }
    // A new unseen full GUID expires if its deck never arrives.
    auto missing=view;missing.guid=localTransientObjectGuid(99);h.gameplay.setRemoteTransientObjects({missing});
    assert(h.peers[0].goAnimations.enqueue(context,{1,7,missing.guid,4},h.now));
    h.pumpGameObjectAnimations();for(const auto& packet:drain(g.socket))
        if(packet[5]==uint8_t(Message::GameObjectAnimation))deliverGuest(g,packet);
    assert(g.goAnimationInbox.size()==1);g.now+=kLocalGoAnimationLifetime;
    assert(guestRealm.takeGameObjectAnimations().empty()&&!g.goAnimationInbox.size());
    h.now+=kLocalGoAnimationLifetime;h.pumpGameObjectAnimations();assert(!h.peers[0].goAnimations.size());
    // Static world objects still use the authored ID, with phase admission.
    auto worldContent=rewardContent();auto world=object;world.id=901;world.instanceObject=false;
    world.requiredPhaseMask=2;worldContent->gameObjects.push_back(world);
    h.gameplay.useContent(worldContent);g.gameplay.useContent(worldContent);
    h.self.instanceId=g.self.instanceId=h.saved[1].player.instanceId=0;
    h.self.phaseMask=g.self.phaseMask=h.saved[1].player.phaseMask=2;
    const auto worldContext=localGoAnimationContext(g.self);
    const LocalGameObjectAnimation worldCue{1,0,world.id,12};
    assert(h.peers[0].goAnimations.enqueue(worldContext,worldCue,h.now));h.pumpGameObjectAnimations();
    const auto worldPackets=drain(g.socket);for(const auto& packet:worldPackets)deliverGuest(g,packet);
    cues=guestRealm.takeGameObjectAnimations();assert(cues.size()==1&&cues[0].objectId==world.id);
    for(const auto& packet:drain(h.socket))deliverHost(h,g,packet);
    assert(h.peers[0].goAnimations.enqueue(worldContext,worldCue,h.now));h.now+=4.75;
    h.pumpGameObjectAnimations();for(const auto& packet:drain(g.socket))deliverGuest(g,packet);
    cues=guestRealm.takeGameObjectAnimations();assert(cues.size()==1&&cues[0].remainingMs<=251&&cues[0].remainingMs>=250);
    for(const auto& packet:drain(h.socket))deliverHost(h,g,packet);
    assert(h.peers[0].goAnimations.enqueue(worldContext,worldCue,h.now));
    h.saved[1].player.phaseMask=1;h.pumpGameObjectAnimations();assert(!h.peers[0].goAnimations.size());
    assert(drain(g.socket).empty());
    assert(h.peers[0].goAnimations.enqueue(localGoAnimationContext(h.saved[1].player),worldCue,h.now));
    h.pumpGameObjectAnimations();assert(!h.peers[0].goAnimations.size()&&drain(g.socket).empty());
    // A replacement authenticated session has fresh delivery IDs, but cannot
    // inherit packets from the old token even in precisely the same scope.
    LocalRealm rejoinedRealm;auto& renewed=*rejoinedRealm.impl_;renewed.directory=testDirectory;
    renewed.state=LocalRealmState::Connected;renewed.self=g.self;renewed.session=3456;
    renewed.realmId=h.realmId;renewed.gameplay.useContent(worldContent);
    assert(renewed.openSocket(0));renewed.host=loopback(h.port);
    for(const auto& packet:worldPackets)deliverGuest(renewed,packet);
    assert(rejoinedRealm.takeGameObjectAnimations().empty()&&renewed.goAnimationInbox.received()==0);
    auto newPeer=peer;newPeer.session=renewed.session;newPeer.address=loopback(renewed.port);
    h.saved[1].player=renewed.self;h.peers.clear();h.peers.push_back(newPeer);
    assert(h.peers[0].goAnimations.enqueue(localGoAnimationContext(renewed.self),worldCue,h.now));
    h.pumpGameObjectAnimations();renewed.receive();
    cues=rejoinedRealm.takeGameObjectAnimations();assert(cues.size()==1&&renewed.goAnimationInbox.received()==1);
    h.receive();
    assert(!h.peers[0].goAnimations.size());h.pumpGameObjectAnimations();
    assert(drain(renewed.socket).empty()&&rejoinedRealm.takeGameObjectAnimations().empty());
    std::cout<<"PASS GO animation real UDP: static/full GUID, lost ACK retry, deck ordering, replay, scope, session and loading\n";
}
