#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_network_vitals_offsets_fixture.hpp"
#include "local_group_rewards_fixture.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
namespace net=wowee::net;
static sockaddr_in loopback(uint16_t port){sockaddr_in a{};initAddress(a);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);return a;}
static std::vector<std::vector<uint8_t>> drain(socket_t socket){
    std::vector<std::vector<uint8_t>> packets;
    for(;;){std::array<uint8_t,MaxPacket+1> buffer{};
        const auto n=::recvfrom(socket,reinterpret_cast<char*>(buffer.data()),buffer.size(),net::datagramFlags(),nullptr,nullptr);
        if(n<0){assert(net::isWouldBlock(net::lastError()));break;}
        assert(size_t(n)<=MaxPacket);packets.emplace_back(buffer.begin(),buffer.begin()+n);
    }return packets;
}
static void deliver(LocalRealm::Impl& guest,const std::vector<uint8_t>& bytes){
    Reader r(bytes.data(),bytes.size());assert(r.u32()==WireMagic&&r.u8()==WireByte);
    const auto type=Message(r.u8());assert(r.u16()==bytes.size());
    const auto seq=r.u32();const auto token=r.u64();guest.handleClient(type,r,guest.host,token,seq);
}
int main(){
static_assert(SaveVersion>=103&&Version==lan::GameplayVersion&&/* LAN276 */ PublicPlayerBytes==715&&PlayersPerPage==3); // 4.1747 at least that save format (the version moves on)
    const auto* scratch=std::getenv("WOWPS_TEST_CASE_TMPDIR");assert(scratch&&*scratch);
    auto temp=std::string(scratch)+"/wowps-rune-projection-XXXXXX";
    const auto* directory=mkdtemp(temp.data());assert(directory);
    LocalRealm hostRealm,guestRealm;auto& h=*hostRealm.impl_;auto& g=*guestRealm.impl_;
    h.state=LocalRealmState::Hosting;g.state=LocalRealmState::Connected;h.realmId=g.realmId=123;h.directory=g.directory=directory;
    h.playerLimit=g.playerLimit=LocalRealm::MaxPlayers;
    h.self=rewardPlayer(1);g.self=rewardPlayer(2);
    for(auto* p:{&h.self,&g.self}){p->classId=6;p->level=80;p->resourceType=LocalResourceType::RunicPower;p->mana=15;}
    h.self.runeTypes[0]=LocalRuneType::Death;g.self.runeTypes[2]=LocalRuneType::Death;
    g.self.runeCooldownMs={9000,8000,0,6000,5000,4000};
    h.gameplay.useContent(rewardContent());g.gameplay.useContent(rewardContent());h.gameplay.tick(0,{});g.gameplay.tick(0,{});
    h.saved={{{1,11},h.self},{{2,22},g.self}};
    assert(h.openSocket(0)&&g.openSocket(0));g.host=loopback(h.port);g.session=987;
    LocalRealm::Impl::Peer peer;peer.guid=2;peer.identity={2,22};peer.address=loopback(g.port);peer.session=g.session;peer.loading=false;h.peers.push_back(peer);
    h.refreshPlayers();g.players=h.players;
    auto receive=[&]{for(const auto& packet:drain(g.socket))deliver(g,packet);};
    h.history(h.peers[0]);receive();
    g.self.runeTypes=kLocalBaseRuneTypes;g.self.runeCooldownMs.fill(0);h.progress(h.peers[0]);receive();
    assert(g.self.runeTypes==h.saved[1].player.runeTypes&&g.self.runeCooldownMs==h.saved[1].player.runeCooldownMs);
    // Older owner progress arrives AFTER a newer public snapshot.
    h.progress(h.peers[0]);const auto delayed=drain(g.socket);assert(!delayed.empty());
    h.saved[1].player.runeTypes[2]=LocalRuneType::Unholy;h.saved[1].player.runeTypes[4]=LocalRuneType::Death;
    h.saved[1].player.runeCooldownMs={1000,2000,3000,4000,0,6000};h.refreshPlayers();
    for(const auto& page:h.snapshotPages())h.send(Message::Snapshot,g.session,page,h.peers[0].address);
    receive();const auto currentTypes=g.self.runeTypes;const auto currentTimers=g.self.runeCooldownMs;
    assert(currentTypes==h.saved[1].player.runeTypes&&currentTimers==h.saved[1].player.runeCooldownMs);
    for(const auto& packet:delayed)deliver(g,packet);
    assert(g.self.runeTypes==currentTypes&&g.self.runeCooldownMs==currentTimers);
    // Conversely, NEWER owner progress must supersede older public vitals.
    h.saved[1].player.runeTypes.fill(LocalRuneType::Death);h.saved[1].player.runeCooldownMs.fill(1500);
    h.progress(h.peers[0]);receive();
    assert(g.self.runeTypes==h.saved[1].player.runeTypes&&g.self.runeCooldownMs==h.saved[1].player.runeCooldownMs);
    // Measure the real public writer/page deck, not just a budget constant.
    LocalRealmPlayer worst=g.self;worst.name="SixteenLettersAa";
    auto full=worst;
    full.petTalentSpells.assign(kLocalMaxPetTalentSpells,1234);
    full.petBookSpells.assign(kLocalMaxPetBookSpells,2345);
    full.petCooldowns.assign(kLocalMaxPetCooldowns,{2345,1000});
    Writer row;writePlayer(row,full);writeNetworkVitals(row,full);writeAppearance(row,full);
    assert(row.bytes.size()==PublicPlayerBytes&&HeaderSize+9+2*PublicPlayerBytes>MaxPacket);
    {
        auto original=h.players;
        h.players.assign(3,full);
        for(size_t i=0;i<h.players.size();++i)h.players[i].guid=i+1;
        const auto packed=h.snapshotPages();assert(packed.size()==3);
        std::vector<LocalRealmPlayer> assembled;
        for(size_t i=packed.size();i-->0;){
            const auto& page=packed[i].bytes;
            assert(HeaderSize+page.size()==744&&page[5]==3&&page[8]==1);
            Reader reader(page.data(),page.size());
            assert(g.readPlayerPage(reader,uint32_t(500+i),assembled)==(i==0));
        }
        assert(assembled.size()==3&&assembled[1].petCooldowns==full.petCooldowns&&
               assembled[1].petBookSpells==full.petBookSpells&&assembled[1].petTalentSpells==full.petTalentSpells);
        h.players=std::move(original);
    }
    Writer network;writeNetworkVitals(network,worst);auto incoming=worst;incoming.runeTypes=kLocalBaseRuneTypes;
    Reader good(network.bytes.data(),network.bytes.size());readNetworkVitals(good,incoming);
    assert(good.done()&&incoming.runeTypes==worst.runeTypes&&incoming.runeCooldownMs==worst.runeCooldownMs);
    // The production codec is big-endian: corrupt the HIGH byte of each u16.
    const auto offsets=localNetworkVitalsTestOffsets(worst,network.bytes);
    auto reserved=network.bytes;reserved[offsets.runeTypes]|=0x80;
    Reader bad(reserved.data(),reserved.size());readNetworkVitals(bad,incoming);assert(!bad.valid);
    for(const auto offset:offsets.runeTimers){
        auto invalidTimer=network.bytes;invalidTimer[offset]=0xff;
        Reader badTimer(invalidTimer.data(),invalidTimer.size());readNetworkVitals(badTimer,incoming);assert(!badTimer.valid);
    }
    // Also pin the new phase field and previously stale stand/death negatives.
    for(const auto offset:{offsets.stand,offsets.ghost,offsets.corpseValid,offsets.combat}){
        auto malformed=network.bytes;malformed[offset]=2;
        Reader rejected(malformed.data(),malformed.size());readNetworkVitals(rejected,incoming);assert(!rejected.valid);
    }
    auto noPhase=network.bytes;std::fill_n(noPhase.begin()+offsets.phase,4,0);
    Reader rejectedPhase(noPhase.data(),noPhase.size());readNetworkVitals(rejectedPhase,incoming);assert(!rejectedPhase.valid);
    // More than one page, every row survives actual UDP assembly.
    for(uint64_t id=3;id<=LocalRealm::MaxPlayers;++id){auto player=rewardPlayer(id);player.name="SixteenLettersAa";h.saved.push_back({{id,id+20},player});
        LocalRealm::Impl::Peer extra;extra.guid=id;extra.identity={id,id+20};extra.loading=false;h.peers.push_back(extra);}
    h.refreshPlayers();const auto pages=h.snapshotPages();assert(pages.size()==(LocalRealm::MaxPlayers+2)/3&&pages.size()<=MaxPlayerPages);
    for(const auto& page:pages){assert(HeaderSize+page.bytes.size()<=MaxPacket);h.send(Message::Snapshot,g.session,page,h.peers[0].address);}
    receive();assert(g.players.size()==h.players.size());
    // Save54 bytes deliberately contain recharge, but NO session type/grace.
    assert(h.saveRealm());LocalRealm::Impl loaded;loaded.gameplay.useContent(rewardContent());
    assert(loaded.parseSave(h.directory+"/realm.wprs"));
    assert(loaded.findSaved(2)->player.runeCooldownMs==h.saved[1].player.runeCooldownMs);
    assert(loaded.findSaved(2)->player.runeTypes==kLocalBaseRuneTypes&&loaded.findSaved(2)->player.runeGraceMs==LocalRuneGrace{});
    // A direct reusable codec destination must not retain a previous session.
    Writer save;writeProgress(save,worst);auto reused=worst;Reader saveRead(save.bytes.data(),save.bytes.size());
    assert(readProgress(saveRead,reused)&&saveRead.done()&&reused.runeTypes==kLocalBaseRuneTypes&&reused.runeCooldownMs==worst.runeCooldownMs);
    auto withoutSession=worst;withoutSession.runeTypes=kLocalBaseRuneTypes;withoutSession.runeGraceMs.fill(2500);
    Writer sameSave;writeProgress(sameSave,withoutSession);assert(sameSave.bytes==save.bytes);
    LocalRealmPlayer human;human.runeTypes[0]=LocalRuneType::Death;Writer wrongClass;writeRuneTypes(wrongClass,human);
    Reader wrong(wrongClass.bytes.data(),wrongClass.bytes.size());assert(!readRuneTypes(wrong,human));
    // The additional peers exercise page assembly, not a shutdown broadcast:
    // they deliberately have no UDP endpoint. Keep only the real guest here.
    h.peers.resize(1);
    hostRealm.stop();guestRealm.stop();std::filesystem::remove_all(directory);
    std::cout<<"PASS rune LAN276: actual UDP types/timers, stale/new progress ordering, full pet MTU, malformed wire refusal, multi-page assembly and session-free save/reload\n";
}
