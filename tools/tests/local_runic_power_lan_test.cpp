#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include "game/local_aura_presentation.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
namespace net=wowee::net;
static sockaddr_in loopback(uint16_t port){
    sockaddr_in a{};initAddress(a);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);return a;
}
static std::vector<std::vector<uint8_t>> drain(socket_t socket){
    std::vector<std::vector<uint8_t>> packets;
    for(;;){std::array<uint8_t,MaxPacket+1> buffer{};
        const auto n=::recvfrom(socket,reinterpret_cast<char*>(buffer.data()),buffer.size(),net::datagramFlags(),nullptr,nullptr);
        if(n<0){assert(net::isWouldBlock(net::lastError()));break;}
        assert(size_t(n)<=MaxPacket);packets.emplace_back(buffer.begin(),buffer.begin()+n);
    }
    return packets;
}
static void deliver(LocalRealm::Impl& guest,const std::vector<uint8_t>& bytes){
    Reader r(bytes.data(),bytes.size());assert(r.u32()==WireMagic&&r.u8()==WireByte);
    const auto type=Message(r.u8());assert(r.u16()==bytes.size());
    const auto seq=r.u32();const auto token=r.u64();guest.handleClient(type,r,guest.host,token,seq);
}
int main(){
    std::cout.setf(std::ios::unitbuf);
    char temp[]="/tmp/wowps-runic-lan-XXXXXX";const auto* directory=mkdtemp(temp);assert(directory);
    LocalRealm hostRealm,guestRealm;auto& h=*hostRealm.impl_;auto& g=*guestRealm.impl_;
    h.state=LocalRealmState::Hosting;g.state=LocalRealmState::Connected;
    h.realmId=g.realmId=123;h.directory=directory;
    h.self=rewardPlayer(1);g.self=rewardPlayer(2);
    for(auto* p:{&h.self,&g.self}){p->classId=6;p->level=80;p->resourceType=LocalResourceType::RunicPower;p->mana=15;}
    h.self.runicPowerTenths=3;g.self.runicPowerTenths=7;
    auto content=rewardContent();LocalSpellDefinition rune;rune.id=900100;
    rune.spellFamily=15;rune.spellFamilyFlags[0]=1;rune.buffSelfOnly=true;
    rune.durationMs=20000;rune.resourceType=6;rune.runeConversions[0]={LocalRuneType::Blood,1,true};
    rune.runeConversions[1]={LocalRuneType::Unholy,1,true};content->spells.push_back(rune);
    LocalSpellDefinition ordinary;ordinary.id=900200;ordinary.durationMs=20000;
    ordinary.buffSelfOnly=true;ordinary.buffArmor=20;ordinary.resourceType=6;
    ordinary.spellFamily=15;ordinary.spellFamilyFlags[0]=2;
    content->spells.push_back(ordinary);
    LocalSpellDefinition permanent;permanent.id=900300;permanent.indefiniteDuration=true;
    permanent.buffStats[0]=1;permanent.resourceType=6;permanent.allowableClasses=32;
    permanent.linkedAuraSpell=900301;content->spells.push_back(permanent);
    LocalSpellDefinition linked;linked.id=900301;linked.indefiniteDuration=true;
    linked.buffDodgePct=18;linked.allowableClasses=32;linked.linkedAuraChild=linked.triggeredOnly=true;
    content->spells.push_back(linked);
    LocalSpellDefinition talent;talent.id=900500;talent.passive=true;talent.spellFamily=15;
    talent.talentId=42;talent.talentRank=1;talent.allowableClasses=32;
    talent.passiveCastModifiers[0]={1,true,true,false,100,{2,0,0}};content->spells.push_back(talent);
    for(auto* p:{&h.self,&g.self}) {
        p->knownSpells.push_back(rune.id);p->runeCooldownMs[0]=4321;
        LocalStatAura a;a.spellId=rune.id;a.remainingMs=30000;a.mapId=p->mapId;
        a.instanceId=p->instanceId;a.casterGuid=p->guid;a.hasRuneAuraSnapshot=true;
        a.runeAuraCounts={3,1,0};a.applicationDurationMs=40000;p->statAuras={a};
    }
    h.gameplay.useContent(content);g.gameplay.useContent(content);
    h.gameplay.tick(0,{});g.gameplay.tick(0,{});
    for(auto* p:{&h.self,&g.self}) {
        p->knownSpells.push_back(ordinary.id);p->talents={{42,1}};p->globalCooldownMs=0;
        std::string reason;assert(h.gameplay.execute(*p,{LocalAction::CastSpell,p->guid,ordinary.id},{&h.self,&g.self},reason));
        assert(p->statAuras.size()==2&&!p->statAuras[1].hasRuneAuraSnapshot&&p->statAuras[1].applicationDurationMs==40000);
        p->statAuras[1].remainingMs=30000;p->talents.clear();
        p->knownSpells.push_back(permanent.id);p->globalCooldownMs=0;p->cooldowns.clear();
        assert(h.gameplay.execute(*p,{LocalAction::CastSpell,p->guid,permanent.id},{&h.self,&g.self},reason));
        assert(p->statAuras.size()==4);
        for(size_t i=2;i<4;++i)assert(p->statAuras[i].remainingMs==kLocalIndefiniteStatAuraMs&&!p->statAuras[i].applicationDurationMs);
    }
    h.saved={{{1,11},h.self},{{2,22},g.self}};
    assert(h.openSocket(0)&&g.openSocket(0));g.host=loopback(h.port);g.session=987;
    LocalRealm::Impl::Peer peer;peer.guid=2;peer.identity={2,22};peer.address=loopback(g.port);
    peer.session=g.session;peer.loading=false;h.peers.push_back(peer);
    h.refreshPlayers();g.players=h.players;
    auto receive=[&]{for(const auto& packet:drain(g.socket))deliver(g,packet);};
    h.history(h.peers[0]);receive();
    g.self.runicPowerTenths=0;g.self.statAuras.clear();h.progress(h.peers[0]);receive();
    assert(g.self.mana==15&&g.self.runicPowerTenths==7);
    assert(g.self.statAuras.size()==4&&g.self.statAuras[0].hasRuneAuraSnapshot);
    assert((g.self.statAuras[0].runeAuraCounts==std::array<uint8_t,3>{3,1,0}));
    assert(g.self.statAuras[0].remainingMs==30000&&g.self.statAuras[0].applicationDurationMs==40000);
    const auto guestView=localOwnerAuraAt(g.self,*content,0);
    assert(guestView.remainingMs==30000&&guestView.durationMs==40000&&guestView.casterGuid==g.self.guid);
    assert(localOwnerAuraAt(g.self,*content,1).durationMs==40000&&g.self.statAuras[1].remainingMs==30000);
    for(size_t i=2;i<4;++i){const auto view=localOwnerAuraAt(g.self,*content,i);
        assert(g.self.statAuras[i].remainingMs==kLocalIndefiniteStatAuraMs&&!view.durationMs&&!view.remainingMs&&view.casterGuid==g.self.guid);}
    // A newer public-vitals snapshot wins over delayed owner progress.
    h.saved[1].player.runicPowerTenths=2;h.progress(h.peers[0]);
    const auto delayed=drain(g.socket);assert(!delayed.empty());
    h.saved[1].player.runicPowerTenths=9;h.refreshPlayers();
    for(const auto& page:h.snapshotPages())h.send(Message::Snapshot,g.session,page,h.peers[0].address);
    receive();assert(g.self.runicPowerTenths==9);
    for(const auto& packet:delayed)deliver(g,packet);
    assert(g.self.runicPowerTenths==9);
    // Production disk serialization + parser/initializePlayer, not just bytes.
    assert(h.saveRealm());
    LocalRealm::Impl loaded;loaded.gameplay.useContent(content);
    assert(loaded.parseSave(h.directory+"/realm.wprs"));
    assert(loaded.findSaved(1)->player.runicPowerTenths==3);
    assert(loaded.findSaved(2)->player.mana==15&&loaded.findSaved(2)->player.runicPowerTenths==9);
    for(const auto guid:{1u,2u}) {
        auto& player=loaded.findSaved(guid)->player;
        assert(player.statAuras.size()==4&&player.statAuras[0].hasRuneAuraSnapshot);
        assert((player.statAuras[0].runeAuraCounts==std::array<uint8_t,3>{3,1,0}));
        assert(player.statAuras[0].remainingMs==30000&&player.statAuras[0].applicationDurationMs==40000);
        // parseSave is structural loading only, not authority login. The
        // production startAuthority loop invokes this initializer afterward.
        assert((player.runeTypes==kLocalBaseRuneTypes&&player.statAuras[0].runeEffectTokens==std::array<uint64_t,3>{}));
        loaded.gameplay.initializePlayer(player,false);
        assert(player.statAuras.size()==4&&player.statAuras[0].remainingMs==30000&&
               player.statAuras[0].applicationDurationMs==40000);
        assert((player.statAuras[0].runeAuraCounts==std::array<uint8_t,3>{3,1,0}));
        assert(player.runeCooldownMs[0]==4321&&player.runeTypes[0]==LocalRuneType::Blood&&
               player.runeTypes[1]==LocalRuneType::Death&&player.runeTypes[2]==LocalRuneType::Death);
        assert(player.statAuras[0].runeEffectTokens[0]&&player.statAuras[0].runeEffectTokens[1]);
        const auto view=localOwnerAuraAt(player,*content,0);
        assert(view.remainingMs==30000&&view.durationMs==40000&&view.casterGuid==player.guid);
        assert(!player.statAuras[1].hasRuneAuraSnapshot&&player.statAuras[1].applicationDurationMs==40000);
        const auto normalView=localOwnerAuraAt(player,*content,1);
        assert(normalView.durationMs==40000&&normalView.remainingMs==30000&&normalView.casterGuid==player.guid);
        for(size_t i=2;i<4;++i){const auto indefiniteView=localOwnerAuraAt(player,*content,i);
            assert(player.statAuras[i].remainingMs==kLocalIndefiniteStatAuraMs&&!player.statAuras[i].applicationDurationMs);
            assert(!indefiniteView.durationMs&&!indefiniteView.remainingMs&&indefiniteView.casterGuid==player.guid);}
        assert(localTimedBuffTotals(player,*content).dodgePct==18);
    }
    std::vector<uint8_t> before,after;
    assert(readFile(h.directory+"/realm.wprs",before,MaxSaveSize));
    h.self.runicPowerTenths=10;assert(!h.saveRealm());
    assert(readFile(h.directory+"/realm.wprs",after,MaxSaveSize)&&after==before);
    h.self.runicPowerTenths=3;
    h.self.statAuras[1].applicationDurationMs=7200001;assert(!h.saveRealm()); // 4.229 item buffs last up to 2 h
    assert(readFile(h.directory+"/realm.wprs",after,MaxSaveSize)&&after==before);
    h.self.statAuras[1].applicationDurationMs=40000;hostRealm.stop();guestRealm.stop();
    std::filesystem::remove_all(directory);
    std::cout<<"PASS mixed rune/normal/permanent-linked LAN128/Save56 integration: actual normal modified and permanent linked casts, real UDP/disk/both-owner authority login retain40s maximum/30s remaining and indefinite pair/dodge18; Rune counts/tokens/cooldowns, delayed public vitals and invalid-save original file preserved\n";
}
