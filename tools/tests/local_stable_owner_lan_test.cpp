#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include "game/local_stable_owner_snapshot.hpp"
#include <iostream>
using namespace wowee::game;
static sockaddr_in loopback(uint16_t port) {
    sockaddr_in a{};initAddress(a);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);return a;
}
struct StableLanFixture {
    LocalRealm host;LocalRealm::Impl& h=*host.impl_;
    std::shared_ptr<LocalWorldContent> content;
    std::vector<std::unique_ptr<LocalRealm>> guests;
    explicit StableLanFixture(const std::string& directory) {
        content=rewardContent();content->spells.clear();
        LocalNpcDefinition service;service.id=88;service.name="Stable fixture";
        service.npcFlags=kLocalNpcFlagStableMaster;content->npcs.push_back(service);
        LocalSpellDefinition spell;spell.id=40000;spell.clientSpell=true;spell.damage=10;
        spell.resourceType=255;spell.range=30;content->spells.push_back(spell);
        configure(host);h.directory=directory;std::filesystem::create_directories(directory);
        h.state=LocalRealmState::Hosting;h.realmId=123;h.playerLimit=100;h.identity={1,21};
        for(uint64_t id=1;id<=3;++id) {
            auto p=rewardPlayer(id);p.classId=8;p.race=1;p.level=80;
            p.health=p.maxHealth=1000;p.mana=p.maxMana=10000;p.knownSpells={40000};
            h.saved.push_back({{id,id+20},p});
        }
        h.self=h.saved.front().player;assert(h.openSocket(0));
        auto npc=rewardNpc(8800);npc.entry=88;npc.hostile=false;h.gameplay.setRemoteNpcs({npc});
    }
    ~StableLanFixture(){h.state=LocalRealmState::Stopped;}
    void configure(LocalRealm& realm) {
        realm.impl_->gameplay.useContent(content);
        assert(realm.setClientMaps({{0,0,0,0,"Authored world"}}));
    }
    std::unique_ptr<LocalRealm> connecting(uint64_t id,uint64_t nonce) {
        auto realm=std::make_unique<LocalRealm>();configure(*realm);auto& g=*realm->impl_;
        g.self=h.findSaved(id)->player;g.identity={id,id+20};g.requestedRace=1;g.requestedClass=8;
        g.selectedGuid=id;g.joinNonce=nonce;g.expectedRealmId=123;g.state=LocalRealmState::Connecting;
        assert(g.openSocket(0));g.host=loopback(h.port);return realm;
    }
    void position(LocalRealm::Impl& g) {
        g.worldLoading=false;Writer w;writePosition(w,g.self);w.u32(g.self.positionRevision);w.u32(g.self.instanceId);
        w.u8(0);w.u8(0);w.u32(0);w.f32(0);w.f32(0);w.f32(0);
        g.send(Message::Position,g.session,w,g.host);h.receive();
    }
};
int main(int argc,char** argv) {
    assert(argc==2);std::cout.setf(std::ios::unitbuf);static_assert(Version==lan::GameplayVersion&&/* 4.1669 no longer pinned */ SaveVersion>=103); // 4.1747 at least that save format (the version moves on)
    StableLanFixture f(std::string(argv[1])+"/stable");auto& h=f.h;
    assert(!h.self.positionRevision);for(const auto& saved:h.saved)assert(!saved.player.positionRevision);
    auto npc=h.gameplay.npcs().front();npc.npcFlagsOverridden=true;
    npc.npcFlagsOverride=kLocalNpcFlagStableMaster;h.gameplay.setRemoteNpcs({npc});
    h.stableSlotPrices.prices={100u,0u,200u,300u};h.nextStablePetNumber=1000;
    auto pet=[](uint32_t number,const std::string& name){LocalStablePetInfo p;
        p.petNumber=number;p.creatureId=30;p.level=80;p.type=LocalStablePetType::Hunter;
        p.name=name;p.health=100;return p;};
    h.findSaved(1)->petStable.currentPet=pet(10,"HostOnly");
    auto& stable=h.findSaved(2)->petStable;stable.maxStabledPets=3;
    stable.currentPet=pet(20,std::string(65535,'A'));
    for(unsigned i=0;i<4;++i)stable.stabledPets[i]=pet(21+i,std::string(65535,char('B'+i)));
    stable.unslottedPets={pet(25,"NeverPublicUnslotted")};
    h.findSaved(3)->petStable.currentPet=pet(30,"OtherOwnerOnly");
    for(uint64_t id:{2u,3u}) {
        auto guest=f.connecting(id,1000+id);
        guest->update(0);h.receive();guest->impl_->receive();
        assert(guest->state()==LocalRealmState::Connected);f.position(*guest->impl_);
        f.guests.push_back(std::move(guest));
    }
    auto& client=*f.guests[0];auto& g=*client.impl_;auto& other=*f.guests[1]->impl_;
    auto& peer=h.peers[0];auto& otherPeer=h.peers[1];
    auto query=[&](uint64_t master){h.now+=.2;g.now=h.now;assert(client.requestStableOwner(master));h.receive();};
    query(npc.guid);assert(peer.stable.query.owner==2&&peer.stable.view.pets.size()==5&&
        peer.stable.bytes.size()==kLocalStableOwnerMaxBytes&&peer.stable.view.nextSlotPrice==300);
    assert(otherPeer.stable.bytes.empty()&&other.localStableOwner.pets.empty());
    const auto destination=loopback(g.port);auto frame=h.stableChunk(peer.stable,0);
    assert(frame.bytes.size()+HeaderSize<=MaxPacket);
    auto reject=[&](Writer body,uint64_t token){const auto before=client.stableOwnerRevision();
        h.send(Message::StableState,token,body,destination);g.receive();assert(client.stableOwnerRevision()==before);};
    reject(frame,g.session+1); // Wrong session, actual trusted host socket.
    ++g.self.positionRevision;reject(frame,g.session);--g.self.positionRevision;
    auto foreign=frame;foreign.bytes[7]=3;reject(foreign,g.session);
    auto oldRequest=frame;oldRequest.bytes[11]=0;reject(oldRequest,g.session);
    auto malformed=frame;malformed.bytes[20]=255;reject(malformed,g.session);
    malformed=frame;malformed.bytes[24]=malformed.bytes[25]=255;reject(malformed,g.session);
    malformed=frame;malformed.bytes.push_back(0);reject(malformed,g.session);
    other.send(Message::StableState,g.session,frame,destination);g.receive();
    assert(g.stableIncoming.empty()); // Correct token from a different source socket is refused.
    const auto count=(peer.stable.bytes.size()+StableChunkBytes-1)/StableChunkBytes;
    assert(count==274);
    // Out of order, duplicate, and one dropped first chunk: no partial UI commit.
    for(size_t part=count;part-->1;) {
        auto body=h.stableChunk(peer.stable,part);assert(body.bytes.size()+HeaderSize<=MaxPacket);
        h.send(Message::StableState,g.session,body,destination);g.receive();
        if(part==count-1){h.send(Message::StableState,g.session,body,destination);g.receive();}
    }
    assert(client.stableOwnerSnapshot().pets.empty()&&g.stableIncoming.size()==kLocalStableOwnerMaxBytes);
    h.send(Message::StableState,g.session,frame,destination);g.receive();h.receive();
    assert(client.stableOwnerSnapshot()==peer.stable.view&&peer.stable.acknowledged==peer.stable.view.revision);
    const auto committed=client.stableOwnerSnapshot();const auto uiRevision=client.stableOwnerRevision();
    h.send(Message::StableState,g.session,frame,destination);g.receive();h.receive();
    assert(client.stableOwnerRevision()==uiRevision&&peer.stable.acknowledged==committed.revision);
    // ACK loss: host resumes its bounded sender; duplicate completion re-ACKs.
    peer.stable.acknowledged=0;h.now+=.06;h.pumpStableOwners();g.receive();h.receive();
    assert(peer.stable.cursor<=4&&peer.stable.acknowledged==committed.revision);
    // Duplicate query never rewinds transmission or changes revision.
    const auto beforeCursor=peer.stable.cursor,beforeRevision=peer.stable.view.revision;
    g.sendStableQuery();h.receive();assert(peer.stable.cursor==beforeCursor&&peer.stable.view.revision==beforeRevision);
    // Actual owner3 subscription contains no owner2 rows or prices/slot count.
    h.now+=.2;other.now=h.now;assert(f.guests[1]->requestStableOwner(npc.guid));h.receive();
    h.now+=.06;h.pumpStableOwners();other.receive();h.receive();
    assert(other.localStableOwner.owner==3&&other.localStableOwner.pets.size()==1&&
        other.localStableOwner.pets.front().name=="OtherOwnerOnly"&&other.localStableOwner.purchasedSlots==0);
    // Actual slot mutation is reflected in a new revision without changing request.
    stable.maxStabledPets=4;h.now+=.6;h.pumpStableOwners();
    for(unsigned tick=0;tick<80&&client.stableOwnerSnapshot().purchasedSlots!=4;++tick) {
        g.receive();other.receive();h.receive();h.now+=.06;h.pumpStableOwners();
    }
    g.receive();h.receive();assert(client.stableOwnerSnapshot().purchasedSlots==4&&!client.stableOwnerSnapshot().nextSlotPrice);
    // Out-of-range revocation is immediate and returning cannot auto-reopen.
    auto* owner=h.findSaved(2);owner->player.x=1000;h.now+=.06;h.pumpStableOwners();g.receive();h.receive();
    assert(!client.stableOwnerSnapshot().master&&client.stableOwnerSnapshot().pets.empty()&&peer.stable.query.master==0);
    owner->player.x=0;h.now+=.6;h.pumpStableOwners();g.receive();assert(!client.stableOwnerSnapshot().master);
    query(npc.guid);assert(peer.stable.query.master==npc.guid);
    client.setWorldLoading(true);assert(client.stableOwnerSnapshot()==LocalStableOwnerView{}&&g.stableIncoming.empty());
    h.now+=.06;h.pumpStableOwners();g.receive();assert(client.stableOwnerSnapshot()==LocalStableOwnerView{});
    client.setWorldLoading(false);query(0);h.now+=.06;h.pumpStableOwners();g.receive();h.receive();
    assert(!client.stableOwnerSnapshot().master&&client.stableOwnerSnapshot().pets.empty());
    // Old protocol datagram is refused before changing the subscription.
    Writer body;body.u32(peer.stable.query.requestId+1);body.u64(npc.guid);body.u32(0);body.u32(0);body.u32(g.self.positionRevision);
    Writer old;old.u32(WireMagic);old.u8(156);old.u8(uint8_t(Message::StableQuery));old.u16(uint16_t(HeaderSize+body.bytes.size()));
    old.u32(++g.sequence);old.u64(g.session);old.bytes.insert(old.bytes.end(),body.bytes.begin(),body.bytes.end());
    const auto oldId=peer.stable.query.requestId;
    assert(::sendto(g.socket,reinterpret_cast<const char*>(old.bytes.data()),int(old.bytes.size()),0,
        reinterpret_cast<const sockaddr*>(&g.host),sizeof(g.host))==int(old.bytes.size()));h.receive();
    assert(peer.stable.query.requestId==oldId);
    client.stop();assert(client.stableOwnerSnapshot()==LocalStableOwnerView{}&&
        g.stableQuery==LocalStableOwnerView{}&&g.stableIncoming.empty()&&g.stablePartsReceived.empty());
    assert(f.host.requestStableOwner(npc.guid)&&f.host.stableOwnerSnapshot().master==npc.guid);
    f.host.stop();assert(f.host.stableOwnerSnapshot()==LocalStableOwnerView{}&&h.stableQuery==LocalStableOwnerView{});
    std::cout<<"PASS actual LAN157 stable owner query/snapshot/ACK: real HELLO/session/UDP, private owners, 274 MTU-safe out-of-order/lost/duplicate chunks and lossless maximum, bounded send/re-ACK, changed slot revision, malformed/foreign/session/request/protocol/loading refusal, close/range revocation no automatic reopen, actual host/client Stop clears private views/query/reassembly; authored content, no installed UI/original data/PS4 hardware\n";
    h.state=LocalRealmState::Stopped;
}
