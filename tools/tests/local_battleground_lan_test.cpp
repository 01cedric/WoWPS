#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include "local_bg_spirit_templates_fixture.hpp"
#include "local_wsg_metadata_fixture.hpp"
#include "game/local_npc_spirit_flags.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
namespace net=wowee::net;
static sockaddr_in loopback(uint16_t port){sockaddr_in a{};initAddress(a);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);return a;}
static std::vector<std::vector<uint8_t>> drain(socket_t socket){
    std::vector<std::vector<uint8_t>> packets;
    for(;;){std::array<uint8_t,MaxPacket+1> bytes{};
        const auto n=::recvfrom(socket,reinterpret_cast<char*>(bytes.data()),bytes.size(),net::datagramFlags(),nullptr,nullptr);
        if(n<0){assert(net::isWouldBlock(net::lastError()));break;}
        assert(size_t(n)<=MaxPacket);packets.emplace_back(bytes.begin(),bytes.begin()+n);
    }return packets;
}
static LocalBgProfile profile(){
    LocalBgProfile p;p.id=2;p.map=489;p.minTeam=5;p.maxTeam=10;p.preparationMs=120000;
    p.brackets={{10,19},{20,29},{30,39},{40,49},{50,59},{60,69},{70,79},{80,80}};
    p.start={{{489,1,2,3,0},{489,2,2,3,0}}};return p; // Authored software fixture, not original sites.
}
static void deliver(LocalRealm::Impl& guest,const std::vector<uint8_t>& bytes,uint64_t token=0){
    Reader r(bytes.data(),bytes.size());assert(r.u32()==WireMagic&&r.u8()==WireByte);
    const auto type=Message(r.u8());assert(r.u16()==bytes.size());const auto seq=r.u32();const auto actual=r.u64();
    guest.handleClient(type,r,guest.host,token?token:actual,seq);
}
int main(){
    std::cout.setf(std::ios::unitbuf);static_assert(Version==lan::GameplayVersion&&/* 4.1669 no longer pinned */ SaveVersion>=103&&MaxPacket==1400); // 4.1747 at least that save format (the version moves on)
    LocalRealm host;auto& h=*host.impl_;
    auto content=rewardContent();LocalNpcDefinition service;service.id=88;service.name="Battlemaster";service.npcFlags=kLocalNpcFlagBattlemaster;
    content->npcs.push_back(service);
    addAuthoredBgSpiritTemplates(*content);
    LocalSpellDefinition humanSpell;humanSpell.id=2;humanSpell.name="Authored instant PvP magic";
    humanSpell.damage=5;humanSpell.clientSpell=true;humanSpell.sourceDamageClass=1;humanSpell.schoolMask=4;
    humanSpell.sourceAlwaysHit=true;humanSpell.sourceCantCrit=true;humanSpell.range=30;
    content->spells.push_back(humanSpell);
    auto humanControl=humanSpell;humanControl.id=3;humanControl.damage=0;
    humanControl.controlProfile=1;humanControl.mechanic=12;humanControl.durationMs=6000;
    content->spells.push_back(humanControl);
    auto humanDot=humanSpell;humanDot.id=4;humanDot.damage=0;humanDot.schoolMask=2;
    humanDot.periodicDamage=humanDot.periodicDamageMax=5;humanDot.periodicEffectSlot=0;
    humanDot.periodicIntervalMs=1000;humanDot.durationMs=2000;
    content->spells.push_back(humanDot);addAuthoredWsgObjectives(*content);
    auto stealth=humanSpell;stealth.id=5;stealth.damage=0;stealth.mechanic=12;
    stealth.stealthAmount=10;stealth.durationMs=10000;stealth.buffSelfOnly=true;
    stealth.resourceType=255;stealth.effectMask=1;content->spells.push_back(stealth);
    auto objectiveMetadata=authoredWsgMetadata();
    for(size_t index=0;index<2;++index)
        objectiveMetadata[index].auraInterruptFlags=objectiveMetadata[index].definition.auraInterruptFlags=0x00120000u;
    for(const auto& row:objectiveMetadata) {
        std::erase_if(content->spells,[&](const auto& d){return d.id==row.definition.id;});
        content->spells.push_back(row.definition);
    }
    std::sort(content->spells.begin(),content->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    h.gameplay.useContent(content);assert(host.setWsgSpellMetadata(objectiveMetadata));
    assert(h.gameplay.setGraveyards(buildPinnedLocalGraveyards(),h.error));
    assert(!host.setBattlegroundContent({profile()},{{88,2}}));
    assert(host.setClientMaps({{0,0,0,0,"World fixture"},{489,3,20,0,"Warsong fixture"}}));
    assert(host.setAreaTriggers(authoredWsgCaptureVolumes()));
    const std::vector<LocalGameObjectDisplayBounds> authoredBounds={
        {202,{0,0,0},{0,0,0}},{200,{-1,-1,-1},{1,1,1}}};
    assert(host.setGameObjectDisplayBounds(authoredBounds));
    const auto boundsFingerprint=h.networkContentFingerprint();
    auto reorderedBounds=authoredBounds;std::reverse(reorderedBounds.begin(),reorderedBounds.end());
    assert(host.setGameObjectDisplayBounds(reorderedBounds));
    assert(h.networkContentFingerprint()==boundsFingerprint);
    assert(!host.setGameObjectDisplayBounds({authoredBounds[0],authoredBounds[0]}));
    assert(h.networkContentFingerprint()==boundsFingerprint);
    auto differentBounds=authoredBounds;differentBounds[0].maximum[0]=1;
    assert(host.setGameObjectDisplayBounds(differentBounds));
    assert(h.networkContentFingerprint()!=boundsFingerprint);
    assert(host.setGameObjectDisplayBounds(authoredBounds));
    assert(h.networkContentFingerprint()==boundsFingerprint);
    assert(!host.setBattlegroundContent({profile()},{{88,2},{88,2}}));
    assert(h.battlegroundDirector.profiles().empty());
    assert(host.setBattlegroundContent({profile()},{{88,2}}));
    const auto configuredFingerprint=h.networkContentFingerprint();
    h.state=LocalRealmState::Hosting;h.realmId=123;h.playerLimit=100;h.self=rewardPlayer(1);h.self.race=1;h.self.level=80;
    assert(!host.setBattlegroundContent({profile()},{{88,2}}));
    LocalRealm retained;retained.impl_->retainConfiguration(h);
    assert(retained.impl_->gameplay.gameObjectDisplayBounds().size()==2);
    assert(retained.impl_->networkContentFingerprint()==configuredFingerprint);
    assert(!host.setGameObjectDisplayBounds({}));
    assert(h.networkContentFingerprint()==configuredFingerprint);
    assert(retained.impl_->battlegroundDirector.profiles().size()==1&&retained.impl_->battlemasters.size()==1);
    LocalRealmNpc npc=rewardNpc(8800);npc.entry=88;npc.name="Battlemaster";npc.hostile=false;npc.lootOwner=0;
    h.gameplay.setRemoteNpcs({npc});assert(h.openSocket(0));
    std::vector<std::unique_ptr<LocalRealm>> guests;
    for(uint64_t id=2;id<=10;++id){
        auto guest=std::make_unique<LocalRealm>();auto& g=*guest->impl_;
        g.gameplay.useContent(content);
        assert(guest->setWsgSpellMetadata(objectiveMetadata));
        assert(guest->setClientMaps(h.gameplay.clientMaps()));
        assert(guest->setGameObjectDisplayBounds(h.gameplay.gameObjectDisplayBounds()));
        assert(guest->setBattlegroundContent(h.battlegroundDirector.profiles(),h.battlemasters));
        assert(g.networkContentFingerprint()==h.networkContentFingerprint());
        g.state=LocalRealmState::Connected;g.realmId=123;g.playerLimit=100;g.self=rewardPlayer(id);g.self.level=80;g.self.race=id<=5?1:2;
        g.self.knownSpells.push_back(2);
        g.self.knownSpells.push_back(3);
        g.self.knownSpells.push_back(4);
        g.self.knownSpells.push_back(5);
        assert(g.openSocket(0));g.host=loopback(h.port);g.session=1000+id;
        LocalRealm::Impl::Peer peer;peer.guid=id;peer.identity={id,id+20};peer.address=loopback(g.port);peer.session=g.session;peer.loading=false;
        h.peers.push_back(peer);h.saved.push_back({peer.identity,g.self});guests.push_back(std::move(guest));
    }
    h.botPlayers.push_back(rewardPlayer(999));h.botPlayers.back().level=80;
    h.saved.push_back({{777,778},rewardPlayer(777)}); // Offline save, never an opponent.
    assert(h.battlegroundActors().size()==10);
    assert(!host.joinBattleground(8800,999));assert(!host.joinBattleground(9999,2));
    auto originalNpc=npc;npc.x=100;h.gameplay.setRemoteNpcs({npc});assert(!host.joinBattleground(8800,2));
    h.gameplay.setRemoteNpcs({originalNpc});assert(host.joinBattleground(8800,2));
    assert(host.battlegroundView().slots.size()==1&&host.battlegroundView().slots[0].phase==1);
    for(size_t i=0;i<guests.size();++i){auto& guest=guests[i];assert(guest->joinBattleground(8800,2));guest->update(0);h.receive();guest->impl_->receive();
        if(i==1){
            const auto foreign=std::find_if(h.battlegroundDirector.queues().begin(),h.battlegroundDirector.queues().end(),[](const auto& q){return q.leader==3;});
            assert(foreign!=h.battlegroundDirector.queues().end());const auto ticket=foreign->ticket;
            assert(guests[0]->leaveBattlegroundQueue(ticket));guests[0]->update(0);h.receive();guests[0]->impl_->receive();
            assert(!h.peers[0].lastCommandSuccess&&h.battlegroundDirector.queues().size()==3);
            // Actual retransmission must acknowledge the same denial, not
            // rerun against a different future queue with the same UI index.
            Writer replay;replay.u32(h.peers[0].lastCommand);replay.u8(uint8_t(LocalAction::BattlegroundQueueLeave));
            replay.u64(ticket);replay.u32(0);replay.u32(0);replay.u32(0);replay.u32(0);replay.u64(0);
            guests[0]->impl_->send(Message::Command,guests[0]->impl_->session,replay,guests[0]->impl_->host);
            h.receive();guests[0]->impl_->receive();assert(h.battlegroundDirector.queues().size()==3);
        }
    }
    assert(h.battlegroundDirector.matches().size()==1&&h.battlegroundDirector.matches()[0].players.size()==10);
    for(auto& peer:h.peers)h.sendBattleground(peer);
    for(auto& guest:guests){guest->impl_->receive();assert(guest->battlegroundView().owner==guest->localPlayer()->guid);
        assert(guest->battlegroundView().slots.size()==1&&guest->battlegroundView().slots[0].phase==2);assert(guest->battlegroundView().players.size()==10);}
    auto& g=*guests.front()->impl_;const auto match=g.localBattleground.slots[0].match;
    const auto revision=g.localBattleground.revision;
    h.sendBattleground(h.peers.front());auto stale=drain(g.socket);assert(stale.size()==2);stale.resize(1); // 4.927 the outdoor PvP state follows the owner view
    assert(guests.front()->answerBattleground(match,true));guests.front()->update(0);h.receive();g.receive();
    assert(g.localBattleground.revision>revision);
    const auto newerRevision=g.localBattleground.revision;
    for(const auto& bytes:stale)deliver(g,bytes);assert(g.localBattleground.revision==newerRevision);
    Writer oldRevision;oldRevision.u32(h.battlegroundTick+5);
    auto olderView=localBgOwnerView(h.battlegroundDirector,2,h.battlegroundNow());olderView.revision=revision;
    assert(writeLocalBgOwnerView(oldRevision,olderView));h.send(Message::BattlegroundState,g.session,oldRevision,h.peers.front().address);
    g.receive();assert(g.localBattleground.revision==newerRevision);
    // Wrong token and foreign-owner snapshots must never replace the owner view,
    // including when their independent packet sequence looks newer.
    h.sendBattleground(h.peers.front());auto valid=drain(g.socket);assert(valid.size()==2);valid.resize(1); // 4.927
    const auto seq=g.battlegroundSequence;deliver(g,valid[0],g.session+1);assert(g.battlegroundSequence==seq);
    Writer foreign;foreign.u32(h.battlegroundTick+10);auto foreignView=localBgOwnerView(h.battlegroundDirector,3,h.battlegroundNow());
    assert(writeLocalBgOwnerView(foreign,foreignView));h.send(Message::BattlegroundState,g.session,foreign,h.peers.front().address);
    g.receive();assert(g.localBattleground.owner==2&&g.battlegroundSequence==seq);
    auto& other=*guests[1]->impl_;const auto otherTicket=other.localBattleground.slots[0].ticket;
    LocalRealmCommand bad{LocalAction::BattlegroundQueueLeave,otherTicket};std::string result;
    assert(!h.runCommand(h.saved.front().player,bad,result));
    bad={LocalAction::BattlegroundJoin,3,2};bad.serviceNpcGuid=8800;
    assert(!h.runCommand(h.saved.front().player,bad,result)); // Cannot smuggle another owner in target.
    assert(host.answerBattleground(match,true));
    for(size_t i=1;i<guests.size();++i){assert(guests[i]->answerBattleground(match,true));guests[i]->update(0);h.receive();}
    assert(h.battlegroundDirector.matches()[0].phase==LocalBgPhase::Preparing);
    const auto world=h.self.instanceId;assert(world&&h.self.mapId==489);
    // The real welcome/periodic sender carries History beside Progress; the
    // owner commits its progress only after that history is complete.
    for(auto& peer:h.peers){h.sendBattleground(peer);h.progress(peer);h.history(peer);}
    for(auto& guest:guests){guest->impl_->receive();
        assert(guest->localPlayer()->mapId==489&&guest->localPlayer()->instanceId==world);
        assert(guest->battlegroundView().slots[0].instanceId==world);}
    const auto start=h.battlegroundDirector.matches()[0].startAt;
    h.now=double(start)/1000.0;h.syncBattlegrounds();
    assert(h.battlegroundDirector.matches()[0].phase==LocalBgPhase::Preparing); // No fabricated host entry.
    const auto entered=[&](uint64_t guid){const auto* m=h.battlegroundDirector.match(guid);assert(m);
        const auto p=std::find_if(m->players.begin(),m->players.end(),[&](const auto& row){return row.guid==guid;});
        assert(p!=m->players.end());return p->entered;};
    const auto position=[&](LocalRealm::Impl& guest,uint32_t map,uint32_t instance,uint32_t revision,uint64_t token,bool loading){
        auto reported=guest.self;reported.mapId=map;Writer packet;writePosition(packet,reported);
        packet.u32(revision);packet.u32(instance);packet.u8(loading);packet.u8(0);packet.u32(0);
        packet.f32(0);packet.f32(0);packet.f32(0);
        guest.send(Message::Position,token,packet,guest.host);h.receive();};
    const auto rev=g.self.positionRevision;
    position(g,489,world,rev,g.session+1,false);assert(!entered(2));
    position(g,0,world,rev,g.session,false);assert(!entered(2));
    position(g,489,world+1,rev,g.session,false);assert(!entered(2));
    position(g,489,world,rev+1,g.session,false);assert(!entered(2));
    position(g,489,world,rev,g.session,true);assert(!entered(2));
    host.setWorldLoading(false);assert(host.confirmWorldEntry(489,world,h.self.positionRevision));
    for(auto& guest:guests){auto& peer=*guest->impl_;position(peer,489,world,peer.self.positionRevision,peer.session,false);assert(entered(peer.self.guid));}
    h.syncBattlegrounds();assert(h.battlegroundDirector.matches()[0].phase==LocalBgPhase::Active);
    std::cout<<"PASS actual10-human UDP join/accept/status, bot/offline exclusion, map/service admission and token/owner/revision guards\n";
    for(auto& guest:guests)guest->impl_->receive();
    h.refreshPlayers();
    for(const auto& page:h.snapshotPages())h.send(Message::Snapshot,g.session,page,h.peers.front().address);
    const auto delayedCombat=drain(g.socket);assert(!delayedCombat.empty());
    h.gameplay.seedGameObjectRandom(1234);
    auto& victim=h.findSaved(6)->player;victim.health=victim.maxHealth=1000;
    const auto victimHealth=victim.health;
    assert(guests.front()->attack(6));guests.front()->update(0);h.receive();g.receive();
    assert(h.peers.front().lastCommandSuccess&&h.findSaved(2)->player.attackTarget==6);
    auto live=h.activePlayers();
    for(unsigned step=0;step<120&&victim.health==victimHealth;++step) {
        for(auto* player:live)player->regenerationTickMs=0;
        h.gameplay.tick(.25f,live);
    }
    if(!(victim.health<victimHealth&&h.findSaved(2)->player.authorityInCombat&&victim.authorityInCombat)){
        std::cout<<"DIAGNOSTIC UDP first melee: before="<<victimHealth<<" health="<<victim.health<<" dead="<<victim.dead
                 <<" sourceCombat="<<h.findSaved(2)->player.authorityInCombat<<" targetCombat="<<victim.authorityInCombat<<'\n';
        for(const auto& event:h.gameplay.combatEvents())std::cout<<"DIAGNOSTIC event source="<<event.source<<" target="<<event.target
            <<" kind="<<int(event.kind)<<" outcome="<<int(event.outcome)<<" attempted="<<event.attempted<<" effective="<<event.effective<<'\n';
    }
    assert(victim.health<victimHealth&&h.findSaved(2)->player.authorityInCombat&&victim.authorityInCombat);
    const auto beforeSpell=victim.health;
    assert(guests.front()->castSpell(2,6));guests.front()->update(0);h.receive();g.receive();
    assert(h.peers.front().lastCommandSuccess&&victim.health<beforeSpell);
    const auto spellEvents=h.gameplay.combatEvents();
    assert(std::any_of(spellEvents.begin(),spellEvents.end(),[](const auto& event){
        return event.source==2&&event.target==6&&event.spell==2&&event.kind==LocalCombatEventKind::SpellDamage&&event.effective;
    }));
    assert(guests.front()->castSpell(3,6));guests.front()->update(0);h.receive();g.receive();
    assert(h.peers.front().lastCommandSuccess&&localPlayerControl(victim)==1);
    assert(victim.harmfulAuras.size()==1&&victim.harmfulAuras.front().casterGuid==2&&victim.harmfulAuras.front().remainingMs==6000);
    h.refreshPlayers();const auto combatPages=h.snapshotPages();
    for(auto& peer:h.peers){
        for(const auto& page:combatPages)h.send(Message::Snapshot,peer.session,page,peer.address);
        h.sendPlayerAuras(peer);
        h.sendPlayerAuras(peer);
    }
    for(auto& guest:guests)guest->impl_->receive();
    assert(g.self.authorityInCombat&&guests.front()->combatActive(g.self));
    const auto remoteVictim=std::find_if(g.players.begin(),g.players.end(),[](const auto& player){return player.guid==6;});
    assert(remoteVictim!=g.players.end()&&remoteVictim->authorityInCombat&&remoteVictim->health==victim.health);
    assert(localPlayerControl(*remoteVictim)==1&&remoteVictim->harmfulAuras.size()==1&&
           remoteVictim->harmfulAuras.front().casterGuid==2&&remoteVictim->harmfulAuras.front().remainingMs==6000);
    assert(remoteVictim->publicAuraIconsReady&&remoteVictim->publicAuraIcons.size()==1&&
           remoteVictim->publicAuraIcons.front().spellId==3&&remoteVictim->publicAuraIcons.front().casterGuid==2&&
           (remoteVictim->publicAuraIcons.front().flags&0x80)); // Actual host sender, not a fabricated UI cache.
    auto& controlledGuest=*guests[4];auto& controlledState=*controlledGuest.impl_;
    const auto controlledMana=victim.mana;
    assert(controlledGuest.castSpell(2,2));controlledGuest.update(0);h.receive();controlledState.receive();
    assert(!h.peers[4].lastCommandSuccess&&victim.mana==controlledMana);
    const auto heldX=victim.x,heldY=victim.y,heldZ=victim.z;
    const auto heldRevision=victim.positionRevision;
    assert(!controlledGuest.setLocalPosition(victim.mapId,heldX+10,heldY,heldZ,victim.orientation));
    // Bypass guest UI/API denial with a real authenticated Position datagram.
    auto forgedMove=controlledState.self;forgedMove.x=heldX+10;
    Writer move;writePosition(move,forgedMove);move.u32(heldRevision);move.u32(victim.instanceId);
    move.u8(0);move.u8(forgedMove.movementState);move.u32(0);move.f32(0);move.f32(0);move.f32(0);
    controlledState.send(Message::Position,controlledState.session,move,controlledState.host);h.receive();controlledState.receive();
    assert(victim.x==heldX&&victim.y==heldY&&victim.z==heldZ&&victim.positionRevision!=heldRevision);
    assert(controlledState.self.x==heldX&&controlledState.self.positionRevision==victim.positionRevision);
    assert(localPlayerControl(controlledState.self)==1);
    for(const auto& bytes:delayedCombat)deliver(g,bytes);
    assert(g.self.authorityInCombat); // Old public pages cannot rewind the admitted combat state.
    h.progress(h.peers.front());g.receive();assert(g.self.authorityInCombat);
    Writer network;writeNetworkVitals(network,victim);
    // LAN158+ fields follow the combat byte; find it by toggling the flag.
    const auto combatByte=[&]{auto calm=victim;calm.authorityInCombat=false;Writer w;writeNetworkVitals(w,calm);
        size_t i=0;while(i<w.bytes.size()&&w.bytes[i]==network.bytes[i])++i;assert(i<w.bytes.size()&&network.bytes[i]==1);return i;}();
    auto malformed=network.bytes;malformed[combatByte]=2;
    auto decoded=victim;Reader badCombat(malformed.data(),malformed.size());readNetworkVitals(badCombat,decoded);assert(!badCombat.valid);
    Reader truncated(network.bytes.data(),network.bytes.size()-1);readNetworkVitals(truncated,decoded);assert(!truncated.valid);
    auto dead=victim;dead.health=0;dead.dead=true;dead.authorityInCombat=true;
    Writer corpse;writeNetworkVitals(corpse,dead);assert(corpse.bytes[combatByte]==0);
    corpse.bytes[combatByte]=1;Reader impossible(corpse.bytes.data(),corpse.bytes.size());readNetworkVitals(impossible,decoded);assert(!impossible.valid);
    const auto admittedSequence=g.incomingSequence;
    auto malformedPages=h.snapshotPages();assert(!malformedPages.empty());
    malformedPages.front().bytes[9+PlayerWireBytes+combatByte]=2;
    for(const auto& page:malformedPages)h.send(Message::Snapshot,g.session,page,h.peers.front().address);
    g.receive();assert(g.incomingSequence==admittedSequence&&g.self.authorityInCombat);
    // Owner Position has no combat field; client-side edits cannot clear host state.
    g.self.authorityInCombat=false;
    position(g,489,world,g.self.positionRevision,g.session,false);
    assert(h.gameplay.combatActive(h.findSaved(2)->player)&&h.findSaved(2)->player.authorityInCombat);
    g.self.authorityInCombat=true;
    Writer savedCombat,savedNoCombat;writeProgress(savedCombat,g.self);
    auto noCombat=g.self;noCombat.authorityInCombat=false;writeProgress(savedNoCombat,noCombat);
    assert(savedCombat.bytes==savedNoCombat.bytes); // Save56 has no new session field.
    assert(guests.front()->stopAttack());guests.front()->update(0);h.receive();g.receive();
    assert(!h.findSaved(2)->player.attackTarget&&h.gameplay.combatActive(h.findSaved(2)->player));
    for(unsigned step=0;step<21;++step)h.gameplay.tick(.25f,live);
    h.refreshPlayers();const auto expiredPages=h.snapshotPages();
    for(auto& peer:h.peers){
        for(const auto& page:expiredPages)h.send(Message::Snapshot,peer.session,page,peer.address);
        h.sendPlayerAuras(peer);h.sendPlayerAuras(peer);
    }
    for(auto& guest:guests)guest->impl_->receive();
    assert(!g.self.authorityInCombat&&!guests.front()->combatActive(g.self));
    // Fresh appearance pages cannot erase the independently admitted aura.
    auto remote=std::find_if(g.players.begin(),g.players.end(),[](const auto& p){return p.guid==6;});
    assert(remote!=g.players.end()&&localPlayerControl(*remote)==1);
    const auto auraPacket=[&](const LocalRealmPlayer& p){Writer w;h.writePublicAuraIdentity(w,p);writeCharacterAuraViews(w,p);return w;};
    h.refreshPlayers();auto current=victim;
    // The corrected owner revision also requires an admitted public roster update.
    const auto currentPages=h.snapshotPages();
    for(const auto& page:currentPages)h.send(Message::Snapshot,g.session,page,h.peers.front().address);
    g.receive();
    const auto aura=auraPacket(current);h.send(Message::PlayerAuras,g.session,aura,h.peers.front().address);
    auto auraDatagrams=drain(g.socket);assert(auraDatagrams.size()==1);deliver(g,auraDatagrams.front());
    const auto acceptedAuraSequence=g.publicCharacterAuras.at(6).sequence;
    deliver(g,auraDatagrams.front());deliver(g,auraDatagrams.front(),g.session+1);
    assert(g.publicCharacterAuras.at(6).sequence==acceptedAuraSequence);
    auto malformedAura=aura;malformedAura.bytes.pop_back();
    h.send(Message::PlayerAuras,g.session,malformedAura,h.peers.front().address);g.receive();
    assert(g.publicCharacterAuras.at(6).sequence==acceptedAuraSequence);
    auto wrongWorld=current;++wrongWorld.instanceId;
    h.send(Message::PlayerAuras,g.session,auraPacket(wrongWorld),h.peers.front().address);g.receive();
    auto wrongPhase=current;wrongPhase.phaseMask=2;
    h.send(Message::PlayerAuras,g.session,auraPacket(wrongPhase),h.peers.front().address);g.receive();
    auto unknown=current;unknown.guid=98765;
    h.send(Message::PlayerAuras,g.session,auraPacket(unknown),h.peers.front().address);g.receive();
    assert(g.publicCharacterAuras.at(6).sequence==acceptedAuraSequence&&g.publicCharacterAuras.size()<=g.players.size());
    auto duplicate=current;duplicate.harmfulAuras.push_back(duplicate.harmfulAuras.front());
    h.send(Message::PlayerAuras,g.session,auraPacket(duplicate),h.peers.front().address);g.receive();
    assert(g.publicCharacterAuras.at(6).sequence==acceptedAuraSequence);
    // LAN275 adds 10 bytes per harmful row. Both bounded decks occupy 830 bytes including the actual wire header;
    // ownership-only knockback/charge/lockouts are absent from public messages.
    auto capped=current;capped.healingAuras.clear();capped.harmfulAuras.clear();
    for(unsigned i=0;i<8;++i){LocalHealingAuraView a;a.spellId=500+i;a.casterGuid=2;a.remainingMs=a.durationMs=6000;a.stacks=1;
        capped.healingAuras.push_back(a);a.controlKind=1;capped.harmfulAuras.push_back(a);}
    auto cap=auraPacket(capped);assert(HeaderSize+cap.bytes.size()==830&&HeaderSize+cap.bytes.size()<MaxPacket);
    h.send(Message::PlayerAuras,g.session,cap,h.peers.front().address);g.receive();
    remote=std::find_if(g.players.begin(),g.players.end(),[](const auto& p){return p.guid==6;});
    assert(remote->healingAuras.size()==8&&remote->harmfulAuras.size()==8&&remote->knockbackSequence==0&&remote->chargeSequence==0);
    auto empty=current;empty.healingAuras.clear();empty.harmfulAuras.clear();
    h.send(Message::PlayerAuras,g.session,auraPacket(empty),h.peers.front().address);g.receive();
    deliver(g,auraDatagrams.front());assert(remote->harmfulAuras.empty()&&remote->healingAuras.empty());
    // Newer owner progress beats a delayed public self packet.
    Writer selfAura=auraPacket(h.findSaved(2)->player);
    h.send(Message::PlayerAuras,g.session,selfAura,h.peers.front().address);auto oldSelf=drain(g.socket);assert(oldSelf.size()==1);
    h.progress(h.peers.front());g.receive();const auto ownerSequence=g.progressSequence;
    deliver(g,oldSelf.front());assert(g.progressSequence==ownerSequence&&g.self.harmfulAuras.empty());
    const auto iconPacket=[&](const LocalRealmPlayer& p,const std::vector<LocalOwnerAuraView>& rows){
        Writer w;h.writePublicAuraIdentity(w,p);w.u8(uint8_t(rows.size()));
        for(const auto& a:rows){w.u32(a.spellId);w.u32(a.remainingMs);w.u32(a.durationMs);w.u64(a.casterGuid);w.u8(a.stacks);w.u8(a.flags);}return w;};
    std::vector<LocalOwnerAuraView> iconRows;
    for(unsigned i=0;i<50;++i)iconRows.push_back({700+i,3000,6000,2,uint8_t(i%4),uint8_t(i%2?0x8f:0x1f)});
    auto icons=iconPacket(current,iconRows);assert(HeaderSize+icons.bytes.size()==1145&&HeaderSize+icons.bytes.size()<MaxPacket);
    Writer ownerBefore;writeProgress(ownerBefore,g.self);
    h.send(Message::PlayerAuraIcons,g.session,icons,h.peers.front().address);auto iconDatagrams=drain(g.socket);assert(iconDatagrams.size()==1);
    deliver(g,iconDatagrams.front());assert(remote->publicAuraIconsReady&&remote->publicAuraIcons==iconRows);
    const auto iconSequence=g.publicCharacterAuras.at(6).iconsSequence;
    const auto refuseIcons=[&](Writer packet){h.send(Message::PlayerAuraIcons,g.session,packet,h.peers.front().address);g.receive();
        assert(g.publicCharacterAuras.at(6).iconsSequence==iconSequence&&remote->publicAuraIcons==iconRows);};
    deliver(g,iconDatagrams.front());deliver(g,iconDatagrams.front(),g.session+1);
    auto truncatedIcons=icons;truncatedIcons.bytes.pop_back();refuseIcons(truncatedIcons);
    auto overflowIcons=icons;overflowIcons.bytes[24]=51;refuseIcons(overflowIcons);
    auto badFlags=iconRows;badFlags.front().flags=0xff;refuseIcons(iconPacket(current,badFlags));
    badFlags=iconRows;badFlags.front().flags|=0x40;refuseIcons(iconPacket(current,badFlags));
    auto invalidDuration=iconRows;invalidDuration.front().flags|=0x20;
    invalidDuration.front().remainingMs=invalidDuration.front().durationMs=0;
    refuseIcons(iconPacket(current,invalidDuration));
    auto badCaster=iconRows;badCaster.front().casterGuid=0;refuseIcons(iconPacket(current,badCaster));
    auto badTime=iconRows;badTime.front().remainingMs=6001;refuseIcons(iconPacket(current,badTime));
    refuseIcons(iconPacket(wrongWorld,iconRows));refuseIcons(iconPacket(wrongPhase,iconRows));refuseIcons(iconPacket(unknown,iconRows));
    h.send(Message::PlayerAuraIcons,g.session,iconPacket(h.findSaved(2)->player,iconRows),h.peers.front().address);g.receive();
    Writer ownerAfter;writeProgress(ownerAfter,g.self);assert(ownerBefore.bytes==ownerAfter.bytes&&g.self.publicAuraIcons.empty());
    // Independent control/icon ordering: a newer control packet cannot rewind icons.
    h.send(Message::PlayerAuras,g.session,auraPacket(empty),h.peers.front().address);g.receive();
    assert(remote->publicAuraIcons==iconRows&&remote->harmfulAuras.empty());
    h.send(Message::PlayerAuraIcons,g.session,iconPacket(current,{}),h.peers.front().address);g.receive();
    deliver(g,iconDatagrams.front());assert(remote->publicAuraIcons.empty());
    // An actual complete roster removal and readmission create a new sequence floor,
    // even when map/instance/revision are identical. Old packets cannot resurrect rows.
    h.players.erase(std::remove_if(h.players.begin(),h.players.end(),[](const auto& p){return p.guid==6;}),h.players.end());
    for(const auto& page:h.snapshotPages())h.send(Message::Snapshot,g.session,page,h.peers.front().address);
    g.receive();assert(!g.publicCharacterAuras.count(6));deliver(g,auraDatagrams.front());deliver(g,iconDatagrams.front());
    assert(!g.publicCharacterAuras.count(6));
    h.refreshPlayers();for(const auto& page:h.snapshotPages())h.send(Message::Snapshot,g.session,page,h.peers.front().address);g.receive();
    remote=std::find_if(g.players.begin(),g.players.end(),[](const auto& p){return p.guid==6;});assert(remote!=g.players.end());
    deliver(g,auraDatagrams.front());deliver(g,iconDatagrams.front());
    assert(remote->harmfulAuras.empty()&&remote->publicAuraIcons.empty());
    h.send(Message::PlayerAuras,g.session,auraPacket(current),h.peers.front().address);
    h.send(Message::PlayerAuraIcons,g.session,icons,h.peers.front().address);g.receive();
    assert(remote->harmfulAuras==current.harmfulAuras&&remote->publicAuraIcons==iconRows);
    // Commit the actual public phase, not a fabricated default; previous phase rows clear.
    victim.phaseMask=2;h.refreshPlayers();
    for(const auto& page:h.snapshotPages())h.send(Message::Snapshot,g.session,page,h.peers.front().address);g.receive();
    remote=std::find_if(g.players.begin(),g.players.end(),[](const auto& p){return p.guid==6;});assert(remote->phaseMask==2);
    h.send(Message::PlayerAuras,g.session,auraPacket(current),h.peers.front().address);
    h.send(Message::PlayerAuraIcons,g.session,icons,h.peers.front().address);g.receive();
    assert(remote->harmfulAuras.empty()&&remote->publicAuraIcons.empty());
    h.send(Message::PlayerAuras,g.session,auraPacket(victim),h.peers.front().address);
    h.send(Message::PlayerAuraIcons,g.session,iconPacket(victim,iconRows),h.peers.front().address);g.receive();
    assert(remote->harmfulAuras==victim.harmfulAuras&&remote->publicAuraIcons==iconRows);
    // Real receive refuses a 1401-byte datagram before dispatch, even with a valid prefix.
    Writer jumbo;jumbo.u32(WireMagic);jumbo.u8(WireByte);jumbo.u8(uint8_t(Message::PlayerAuraIcons));jumbo.u16(MaxPacket+1);
    jumbo.u32(h.sequence+1);jumbo.u64(g.session);jumbo.bytes.insert(jumbo.bytes.end(),icons.bytes.begin(),icons.bytes.end());jumbo.bytes.resize(MaxPacket+1);
    const auto admittedIcons=g.publicCharacterAuras.at(6).iconsSequence;
    assert(::sendto(h.socket,reinterpret_cast<const char*>(jumbo.bytes.data()),jumbo.bytes.size(),0,
                    reinterpret_cast<const sockaddr*>(&h.peers.front().address),sizeof(sockaddr_in))==int(jumbo.bytes.size()));
    g.receive();assert(g.publicCharacterAuras.at(6).iconsSequence==admittedIcons&&remote->publicAuraIcons==iconRows);
    victim.phaseMask=1;h.refreshPlayers();
    for(const auto& page:h.snapshotPages())h.send(Message::Snapshot,g.session,page,h.peers.front().address);g.receive();
    const auto beforeDot=victim.health;
    assert(guests.front()->castSpell(4,6));guests.front()->update(0);h.receive();g.receive();
    assert(h.peers.front().lastCommandSuccess&&victim.health==beforeDot);
    for(unsigned i=0;i<4;++i){for(auto* p:live)p->regenerationTickMs=0;h.gameplay.tick(.25f,live);}
    assert(victim.health==beforeDot-5);
    h.refreshPlayers();for(const auto& page:h.snapshotPages())h.send(Message::Snapshot,g.session,page,h.peers.front().address);
    h.sendPlayerAuras(h.peers.front());h.sendPlayerAuras(h.peers.front());h.progress(h.peers.front());g.receive();
    remote=std::find_if(g.players.begin(),g.players.end(),[](const auto& p){return p.guid==6;});
    assert(remote->health==victim.health&&std::any_of(remote->harmfulAuras.begin(),remote->harmfulAuras.end(),[](const auto& a){return a.spellId==4&&a.casterGuid==2&&a.remainingMs==1000;}));
    assert(remote->publicAuraIconsReady&&std::any_of(remote->publicAuraIcons.begin(),remote->publicAuraIcons.end(),[](const auto& a){return a.spellId==4&&a.casterGuid==2&&a.remainingMs==1000;}));
    assert(std::any_of(g.self.meleeViews.begin(),g.self.meleeViews.end(),[](const auto& v){return v.spell==4&&v.amount==5&&v.source==2&&v.target==6;}));
    std::cout<<"PASS actual authenticated UDP human DoT command, real tick/health, remote aura/control/icon projection and owner damage feedback\n";
    victim.dead=true;victim.health=0;h.refreshPlayers();
    for(const auto& page:h.snapshotPages())h.send(Message::Snapshot,g.session,page,h.peers.front().address);g.receive();
    remote=std::find_if(g.players.begin(),g.players.end(),[](const auto& p){return p.guid==6;});
    assert(remote->dead&&remote->harmfulAuras.empty()&&remote->publicAuraIcons.empty());
    const auto emptySequence=g.publicCharacterAuras.at(6).sequence;
    h.send(Message::PlayerAuras,g.session,aura,h.peers.front().address);g.receive();
    assert(g.publicCharacterAuras.at(6).sequence==emptySequence&&remote->harmfulAuras.empty());
    g.projectPublicAuras(*remote);assert(remote->publicAuraIcons.empty());
    auto deadOwner=g.self;deadOwner.dead=true;deadOwner.health=0;deadOwner.harmfulAuras=current.harmfulAuras;
    g.projectPublicAuras(deadOwner);assert(deadOwner.harmfulAuras.empty()&&deadOwner.healingAuras.empty());
    std::cout<<"PASS LAN142 remote UI icons: actual producer, independent ordering, bounded50/1145 bytes, malformed/phase/session/owner refusal, real oversized UDP refusal, roster readmission floor and death clear; Save56 unchanged\n";
    std::cout<<"PASS LAN135 public aura projection: actual UDP control/owner correction, stale/session/world/unknown/truncated/duplicate/dead refusal, empty clear, late appearance preservation and 830-byte full deck\n";
    std::cout<<"PASS actual UDP human attack/damage and host combat projection, stale/progress ordering, malformed/truncated/dead wire refusal, owner-input isolation, timeout and unchanged Save56\n";
    // Actual death/release producer plus genuine UDP spirit request/reply.
    // Existing combat/UI aura regressions above are complete before this life.
    {
    victim.dead=false;victim.ghost=false;victim.corpseValid=false;victim.health=1;victim.phaseMask=1;
    auto& killer=h.findSaved(2)->player;killer.globalCooldownMs=0;killer.cooldowns.clear();killer.categoryCooldowns.clear();
    assert(h.gameplay.execute(killer,{LocalAction::CastSpell,victim.guid,2},h.activePlayers(),result));
    assert(victim.dead&&!victim.health);
    for(unsigned i=0;i<12;++i)h.gameplay.tick(.25f,h.activePlayers());
    // 4.1669 since 4.989 the spirit is not freed by itself (Player::Update: never in an instanceable map); the player
    // releases it (CMSG_REPOP_REQUEST -> LocalAction::Respawn), which here takes the battleground graveyard path.
    assert(!victim.ghost&&h.gameplay.execute(victim,{LocalAction::Respawn},h.activePlayers(),result));
    assert(victim.ghost&&victim.instanceId==world&&victim.corpseInstanceId==world);
    auto& spiritGuest=*guests[4]->impl_;assert(spiritGuest.self.guid==victim.guid);
    auto spiritPeer=std::find_if(h.peers.begin(),h.peers.end(),[&](const auto& p){return p.guid==victim.guid;});
    assert(spiritPeer!=h.peers.end());
    const auto publishSpirit=[&] {
        h.refreshPlayers();for(const auto& page:h.snapshotPages())h.send(Message::Snapshot,spiritPeer->session,page,spiritPeer->address);
        h.progress(*spiritPeer);h.sendBattleground(*spiritPeer);spiritGuest.receive();
    };
    publishSpirit();assert(spiritGuest.self.dead&&spiritGuest.self.ghost&&spiritGuest.self.positionRevision==victim.positionRevision);
    const auto& worlds=h.gameplay.pvpInstances();
    const auto worldState=std::find_if(worlds.begin(),worlds.end(),[&](const auto& value){return value.match==match;});
    assert(worldState!=worlds.end());
    const auto member=std::find_if(worldState->members.begin(),worldState->members.end(),[&](const auto& p){return p.guid==victim.guid;});
    assert(member!=worldState->members.end());
    const auto guides=h.bgSpiritSubscriptions.size();
    const auto actualGuide=std::find_if(h.gameplay.npcs().begin(),h.gameplay.npcs().end(),[&](const auto& n){
        return n.entry==13116u+member->team&&n.instanceId==world;
    });assert(actualGuide!=h.gameplay.npcs().end());const auto guideGuid=actualGuide->guid;
    // The actual host NPC sender and authenticated guest page assembly, not a
    // hand-filled client NPC cache. Dead ghosts receive both canonical guides.
    const auto originalGuide=*actualGuide;
    const auto remoteGuide=[&]() -> const LocalRealmNpc* {
        const auto& actors=spiritGuest.gameplay.npcs();
        auto it=std::find_if(actors.begin(),actors.end(),[&](const auto& n){return n.guid==guideGuid;});
        return it==actors.end()?nullptr:&*it;
    };
    h.worldTick=std::max(h.worldTick,spiritGuest.worldSequence);
    const auto priorNpcTick=spiritGuest.worldSequence;
    h.world(*spiritPeer,++h.worldTick);auto npcPackets=drain(spiritGuest.socket);assert(!npcPackets.empty());
    for(const auto& packet:npcPackets) {
        assert(packet.size()<=MaxPacket&&packet[5]==uint8_t(Message::Npcs));
        deliver(spiritGuest,packet,spiritGuest.session+1);
    }
    assert(spiritGuest.worldSequence==priorNpcTick);
    for(const auto& packet:npcPackets)deliver(spiritGuest,packet);
    auto receivedGuide=remoteGuide();assert(receivedGuide&&receivedGuide->npcSpiritServicesKnown&&
        localBgSpiritChannelActive(*receivedGuide)&&receivedGuide->bgSpiritChannel&&
        receivedGuide->npcSpiritGuide&&!receivedGuide->npcSpiritHealer&&receivedGuide->entry==originalGuide.entry&&
        receivedGuide->instanceId==world&&receivedGuide->displayId==originalGuide.displayId&&
        localNpcSpiritFlags(*receivedGuide,content->npc(originalGuide.entry))==0x8000u);
    auto& mutableGuide=*std::find_if(const_cast<std::vector<LocalRealmNpc>&>(h.gameplay.npcs()).begin(),
        const_cast<std::vector<LocalRealmNpc>&>(h.gameplay.npcs()).end(),[&](const auto& n){return n.guid==guideGuid;});
    mutableGuide.npcFlagsOverridden=true;mutableGuide.npcFlagsOverride=0;
    mutableGuide.npcSpiritGuide=false;mutableGuide.npcSpiritHealer=false;
    assert(!h.gameplay.battlegroundResurrectionStatus(victim,guideGuid));
    h.world(*spiritPeer,++h.worldTick);spiritGuest.receive();receivedGuide=remoteGuide();
    assert(receivedGuide&&receivedGuide->npcSpiritServicesKnown&&
        !receivedGuide->bgSpiritChannel&&!localBgSpiritChannelActive(*receivedGuide)&&
        !localNpcSpiritFlags(*receivedGuide,content->npc(originalGuide.entry))); // Template still says guide.
    const auto removedNpcTick=spiritGuest.worldSequence;
    for(const auto& packet:npcPackets)deliver(spiritGuest,packet);
    assert(spiritGuest.worldSequence==removedNpcTick&&!remoteGuide()->npcSpiritGuide);
    mutableGuide=originalGuide;h.world(*spiritPeer,++h.worldTick);spiritGuest.receive();
    assert(remoteGuide()&&remoteGuide()->npcSpiritGuide&&localBgSpiritChannelActive(*remoteGuide())&&h.gameplay.battlegroundResurrectionStatus(victim,guideGuid));
    std::cout<<"PASS LAN138 actual host NPC UDP to ghost: guide/model/world, wrong-session refusal, authoritative service removal against stale template, old-page replay refusal and fresh readmission; override injection is a boundary fixture, not a SmartAI execution claim\n";
    h.receive();assert(guests[4]->queryBattlegroundSpiritHealer(guideGuid));
    assert(spiritGuest.bgSpiritRequestPending);
    auto droppedQuery=drain(h.socket);assert(droppedQuery.size()==1); // Actual UDP packet loss.
    spiritGuest.now+=.51;spiritGuest.retryBgSpiritRequest();h.receive();spiritGuest.receive();
    assert(!spiritGuest.bgSpiritRequestPending);
    auto spirit=guests[4]->battlegroundSpiritView();
    assert(spirit.match==match&&spirit.guide==guideGuid&&!spirit.queued&&spirit.owner==victim.guid&&
        spirit.positionRevision==victim.positionRevision&&h.bgSpiritSubscriptions.size()==guides+1);
    const auto scoresBeforeRevive=*h.gameplay.pvpScores(match);
    Writer encoded;assert(writeLocalBgSpiritView(encoded,spirit)&&encoded.bytes.size()==kLocalBgSpiritViewBytes);
    LocalBgSpiritView parsed;Reader good(encoded.bytes.data(),encoded.bytes.size());
    assert(readLocalBgSpiritView(good,parsed)&&parsed==spirit);
    for(size_t cut=0;cut<encoded.bytes.size();++cut) {
        Reader shortPacket(encoded.bytes.data(),cut);auto unchanged=spirit;
        assert(!readLocalBgSpiritView(shortPacket,unchanged)&&unchanged==spirit);
    }
    LocalBgSpiritRequest request{match,guideGuid,spirit.directorRevision,489,world,victim.positionRevision,true,spirit.requestId};
    Writer requestBytes;assert(writeLocalBgSpiritRequest(requestBytes,request)&&requestBytes.bytes.size()==kLocalBgSpiritRequestBytes);
    for(size_t cut=0;cut<requestBytes.bytes.size();++cut) {
        Reader shortPacket(requestBytes.bytes.data(),cut);auto unchanged=request;
        assert(!readLocalBgSpiritRequest(shortPacket,unchanged)&&unchanged==request);
    }
    auto corrupt=requestBytes.bytes;corrupt[36]=2;Reader malformed(corrupt.data(),corrupt.size());
    auto unchanged=request;assert(!readLocalBgSpiritRequest(malformed,unchanged)&&unchanged==request);
    auto staleRequest=request;--staleRequest.positionRevision;
    Writer staleSpirit;assert(writeLocalBgSpiritRequest(staleSpirit,staleRequest));
    spiritGuest.send(Message::BgSpiritRequest,spiritGuest.session,staleSpirit,spiritGuest.host);h.receive();
    assert(!h.gameplay.battlegroundResurrectionStatus(victim,guideGuid)->queued);
    spiritGuest.send(Message::BgSpiritRequest,spiritGuest.session+1,requestBytes,spiritGuest.host);h.receive();
    assert(!h.gameplay.battlegroundResurrectionStatus(victim,guideGuid)->queued);
    const auto received=spiritGuest.bgSpiritSequence;
    auto foreignSpirit=spirit;foreignSpirit.owner=3;
    Writer falseOwner;falseOwner.u32(h.bgSpiritTick+100);assert(writeLocalBgSpiritView(falseOwner,foreignSpirit));
    h.send(Message::BgSpiritState,spiritGuest.session,falseOwner,spiritPeer->address);spiritGuest.receive();
    assert(spiritGuest.bgSpiritSequence==received&&guests[4]->battlegroundSpiritView()==spirit);
    Writer wrongSession;wrongSession.u32(h.bgSpiritTick+101);assert(writeLocalBgSpiritView(wrongSession,spirit));
    h.send(Message::BgSpiritState,spiritGuest.session+1,wrongSession,spiritPeer->address);spiritGuest.receive();
    assert(spiritGuest.bgSpiritSequence==received);
    assert(guests[4]->queueBattlegroundSpiritHeal(guideGuid));h.receive();
    auto droppedReply=drain(spiritGuest.socket);assert(droppedReply.size()==1);
    assert(spiritGuest.bgSpiritRequestPending&&h.gameplay.battlegroundResurrectionStatus(victim,guideGuid)->queued);
    spiritGuest.now+=.51;spiritGuest.retryBgSpiritRequest();h.receive();spiritGuest.receive();
    assert(!spiritGuest.bgSpiritRequestPending);
    assert(guests[4]->battlegroundSpiritView().queued&&h.gameplay.battlegroundResurrectionStatus(victim,guideGuid)->queued);
    const auto queued=guests[4]->battlegroundSpiritView();
    Writer replaySpirit;replaySpirit.u32(received);assert(writeLocalBgSpiritView(replaySpirit,spirit));
    h.send(Message::BgSpiritState,spiritGuest.session,replaySpirit,spiritPeer->address);spiritGuest.receive();
    assert(guests[4]->battlegroundSpiritView()==queued);
    // Loading cancels the accepted ticket; the exact old datagram cannot
    // recreate it after loading ends, even in the same death/world context.
    auto queuedRequest=spiritGuest.localBgSpiritQuery;
    Writer queuedBody;assert(writeLocalBgSpiritRequest(queuedBody,queuedRequest));
    Writer oldQueuePacket;oldQueuePacket.u32(WireMagic);oldQueuePacket.u8(WireByte);
    oldQueuePacket.u8(uint8_t(Message::BgSpiritRequest));oldQueuePacket.u16(HeaderSize+queuedBody.bytes.size());
    oldQueuePacket.u32(spiritGuest.sequence);oldQueuePacket.u64(spiritGuest.session);
    oldQueuePacket.bytes.insert(oldQueuePacket.bytes.end(),queuedBody.bytes.begin(),queuedBody.bytes.end());
    const auto requestSequence=spiritPeer->bgSpiritRequestSequence;
    spiritPeer->loading=true;h.gameplay.tick(.25f,h.activePlayers());h.sendBattleground(*spiritPeer);
    const auto terminalPackets=drain(spiritGuest.socket);bool droppedClear=false;
    for(const auto& packet:terminalPackets) {
        if(packet[5]==uint8_t(Message::BgSpiritState)){droppedClear=true;continue;}
        deliver(spiritGuest,packet);
    }
    assert(droppedClear&&guests[4]->battlegroundSpiritView().queued);
    const auto admittedSpiritTick=spiritGuest.bgSpiritSequence;
    spiritGuest.now+=5.01;assert(!guests[4]->battlegroundSpiritView().match&&victim.dead);
    assert(spiritGuest.bgSpiritSequence==admittedSpiritTick); // Timeout never consumes an authenticated sequence.
    std::cout<<"PASS actual UDP terminal spirit clear deliberately lost: bounded stale-view expiry, no local revival and no authenticated sequence consumption\n";
    assert(!guests[4]->battlegroundSpiritView().match);
    spiritPeer->loading=false;
    const auto resend=::sendto(spiritGuest.socket,reinterpret_cast<const char*>(oldQueuePacket.bytes.data()),
        oldQueuePacket.bytes.size(),0,reinterpret_cast<const sockaddr*>(&spiritGuest.host),sizeof(spiritGuest.host));
    assert(resend==int(oldQueuePacket.bytes.size()));h.receive();
    assert(spiritPeer->bgSpiritRequestSequence==requestSequence&&
        !h.gameplay.battlegroundResurrectionStatus(victim,guideGuid)->queued);
    assert(guests[4]->queryBattlegroundSpiritHealer(guideGuid));assert(spiritGuest.bgSpiritRequestPending);
    LocalBgSpiritView delayedClear;delayedClear.owner=victim.guid;delayedClear.directorRevision=queued.directorRevision;
    delayedClear.requestId=queued.requestId;
    Writer delayed;delayed.u32(h.bgSpiritTick+100);assert(writeLocalBgSpiritView(delayed,delayedClear));
    h.send(Message::BgSpiritState,spiritGuest.session,delayed,spiritPeer->address);spiritGuest.receive();
    assert(spiritGuest.bgSpiritRequestPending); // Old response cannot acknowledge a new request.
    h.receive();spiritGuest.receive();assert(!spiritGuest.bgSpiritRequestPending&&
        guests[4]->battlegroundSpiritView().match&&!guests[4]->battlegroundSpiritView().queued);
    assert(guests[4]->queueBattlegroundSpiritHeal(guideGuid));h.receive();spiritGuest.receive();
    assert(guests[4]->battlegroundSpiritView().queued);
    for(unsigned i=0;i<125&&victim.dead;++i)h.gameplay.tick(.25f,h.activePlayers());
    assert(!victim.dead&&!victim.ghost&&victim.health==victim.maxHealth&&victim.instanceId==world);
    assert(*h.gameplay.pvpScores(match)==scoresBeforeRevive);publishSpirit();
    assert(!guests[4]->battlegroundSpiritView().match&&!h.bgSpiritSubscriptions.count(victim.guid));
    assert(!guests[4]->queueBattlegroundSpiritHeal(guideGuid));
    // An old queue datagram cannot register an alive/new-life participant.
    spiritGuest.send(Message::BgSpiritRequest,spiritGuest.session,requestBytes,spiritGuest.host);h.receive();
    assert(!h.bgSpiritSubscriptions.count(victim.guid));
    std::cout<<"PASS actual BG kill/release and authenticated UDP spirit query/explicit queue/wave/clear; bounded41/53-byte transactional codecs, every truncation, invalid opcode, stale position/life, token/owner/replay refusal, dropped query/reply retry with stable request ID, loading ticket cancellation/old request replay refusal, delayed old clear isolation and unchanged counters/Save56\n";
    }
    // Dedicated status uses four extra tick bytes beyond the tested932-byte
    {
        // Actual guest action and host world/score senders. Authoritative
        // positions are test inputs, not collision/Original-trigger acceptance.
        auto* attacker=h.findSaved(2);assert(attacker);
        const auto attackerPeerIt=std::find_if(h.peers.begin(),h.peers.end(),[](const auto& p){return p.guid==2;});
        auto* attackerPeer=attackerPeerIt==h.peers.end()?nullptr:&*attackerPeerIt;
        assert(attackerPeer&&!attackerPeer->loading&&!attacker->player.dead);
        auto& carrier=attacker->player;auto& client=*guests.front();auto& receiver=*client.impl_;
        const auto* objective=h.gameplay.battlegroundObjectives(match);
        assert(objective&&objective->world==world&&!objective->finished);
        const auto stand=objective->flags[1].object;carrier.attackTarget=0;
        carrier.x=stand.x;carrier.y=stand.y;carrier.z=stand.z;
        // Same-life Progress intentionally preserves the guest's own input
        // coordinates. Position both authored ends through the real API;
        // do not weaken owner-input isolation to make this fixture teleport.
        assert(client.setLocalPosition(489,stand.x,stand.y,stand.z,stand.orientation));
        h.progress(*attackerPeer);receiver.receive();
        h.sendBattleground(*attackerPeer);receiver.receive();
        const auto initialObjective=client.battlegroundObjectiveView();
        assert((validLocalWsgView(initialObjective)&&initialObjective.owner==2&&initialObjective.match==match&&
            initialObjective.instance==world&&initialObjective.phase==4&&initialObjective.flags==std::array<uint8_t,2>{1,1}));
        assert(host.battlegroundObjectiveView().match==match);
        Writer encodedObjective;assert(writeLocalWsgView(encodedObjective,initialObjective));
        assert(encodedObjective.bytes.size()==kLocalWsgViewBytes&&HeaderSize+4+kLocalWsgViewBytes==115);
        for(size_t cut=0;cut<encodedObjective.bytes.size();++cut) {
            Reader truncated(encodedObjective.bytes.data(),cut);auto sentinel=initialObjective;
            assert(!readLocalWsgView(truncated,sentinel)&&sentinel==initialObjective);
        }
        Reader fullObjective(encodedObjective.bytes.data(),encodedObjective.bytes.size());LocalWsgView roundTrip;
        assert(readLocalWsgView(fullObjective,roundTrip)&&roundTrip==initialObjective);
        // Wire structure is transactional, independently of contextual guards.
        for(const auto offset:std::array<size_t,5>{28,49,51,52,53}) {
            auto bytes=encodedObjective.bytes;bytes[offset]=255;
            Reader malformed(bytes.data(),bytes.size());auto sentinel=initialObjective;
            assert(!readLocalWsgView(malformed,sentinel)&&sentinel==initialObjective);
        }
        auto oversized=encodedObjective.bytes;oversized.push_back(0);
        Reader extra(oversized.data(),oversized.size());auto sentinel=initialObjective;
        assert(!readLocalWsgView(extra,sentinel)&&sentinel==initialObjective);
        const auto objectiveSequence=receiver.wsgSequence;
        const auto immutableScores=*h.gameplay.pvpScores(match);
        const auto rejectObjective=[&](const LocalWsgView& candidate) {
            Writer badObjective;badObjective.u32(objectiveSequence+1);assert(writeLocalWsgView(badObjective,candidate));
            h.send(Message::WsgState,receiver.session,badObjective,attackerPeer->address);receiver.receive();
            assert(receiver.wsgSequence==objectiveSequence&&receiver.localWsg==initialObjective);
        };
        auto invalidObjective=initialObjective;invalidObjective.owner=3;rejectObjective(invalidObjective);
        invalidObjective=initialObjective;++invalidObjective.match;rejectObjective(invalidObjective);
        invalidObjective=initialObjective;++invalidObjective.directorRevision;rejectObjective(invalidObjective);
        invalidObjective=initialObjective;++invalidObjective.instance;rejectObjective(invalidObjective);
        invalidObjective=initialObjective;++invalidObjective.positionRevision;rejectObjective(invalidObjective);
        invalidObjective=initialObjective;++invalidObjective.profile;rejectObjective(invalidObjective);
        invalidObjective=initialObjective;++invalidObjective.bracket;rejectObjective(invalidObjective);
        invalidObjective=initialObjective;invalidObjective.flags[0]=2;invalidObjective.carriers[0]=2;
        invalidObjective.ownerAuraApplication=123;
        rejectObjective(invalidObjective); // Own assigned team cannot carry its own flag.
        receiver.worldLoading=true;rejectObjective(initialObjective);
        assert(!client.battlegroundObjectiveView().match);receiver.worldLoading=false;
        Writer replayObjective;replayObjective.u32(objectiveSequence);assert(writeLocalWsgView(replayObjective,initialObjective));
        h.send(Message::WsgState,receiver.session,replayObjective,attackerPeer->address);receiver.receive();
        assert(receiver.wsgSequence==objectiveSequence);
        Writer authenticatedObjective;authenticatedObjective.u32(objectiveSequence+1);
        assert(writeLocalWsgView(authenticatedObjective,initialObjective));
        h.send(Message::WsgState,receiver.session,authenticatedObjective,attackerPeer->address);
        const auto objectivePackets=drain(receiver.socket);assert(objectivePackets.size()==1);
        deliver(receiver,objectivePackets.front(),receiver.session+1);assert(receiver.wsgSequence==objectiveSequence);
        { const auto& packet=objectivePackets.front();Reader incoming(packet.data(),packet.size());
          assert(incoming.u32()==WireMagic&&incoming.u8()==WireByte);const auto type=Message(incoming.u8());
          assert(incoming.u16()==packet.size());const auto packetSequence=incoming.u32();const auto token=incoming.u64();
          receiver.handleClient(type,incoming,loopback(uint16_t(h.port==65535?1:h.port+1)),token,packetSequence);
          assert(receiver.wsgSequence==objectiveSequence); }
        const auto objectiveNow=receiver.now;receiver.now=receiver.wsgLastReceived+5.01;
        assert(!client.battlegroundObjectiveView().match&&*h.gameplay.pvpScores(match)==immutableScores);
        receiver.now=objectiveNow;
        h.wsgTick=std::max(h.wsgTick,objectiveSequence+1);
        h.sendBattleground(*attackerPeer);receiver.receive();assert(client.battlegroundObjectiveView().match==match);
        h.transientObjectDeck(*attackerPeer,++h.transientTick);receiver.receive();
        assert(client.nearbyBattlegroundFlag()&&client.nearbyBattlegroundFlag()->guid==stand.guid);
        // Actual host and guest use identical display boxes, not a sphere.
        // Explicit synthetic display202 is a point expanded on each axis.
        assert(client.setLocalPosition(489,stand.x+10,stand.y,stand.z,stand.orientation));
        assert(!client.nearbyBattlegroundFlag());
        carrier.x=stand.x+4;carrier.y=stand.y+4;carrier.z=stand.z+4;
        assert(client.setLocalPosition(489,carrier.x,carrier.y,carrier.z,stand.orientation));
        const float flagDx=carrier.x-stand.x,flagDy=carrier.y-stand.y,flagDz=carrier.z-stand.z;
        assert(flagDx*flagDx+flagDy*flagDy+flagDz*flagDz>5.5555553f*5.5555553f);
        assert(client.nearbyBattlegroundFlag()&&client.nearbyBattlegroundFlag()->guid==stand.guid);
        // Actual authenticated object decks retain their world/life/phase
        // context after publication; local context changes hide old geometry.
        receiver.self.phaseMask=2;assert(client.transientObjects().empty());
        carrier.phaseMask=2;
        assert(h.transientObjectsFor(carrier).empty());
        h.transientObjectDeck(*attackerPeer,++h.transientTick);receiver.receive();
        assert(client.transientObjects().empty()&&!client.nearbyBattlegroundFlag());
        carrier.phaseMask=3;receiver.self.phaseMask=3;
        h.transientObjectDeck(*attackerPeer,++h.transientTick);receiver.receive();
        assert(!client.transientObjects().empty()&&client.nearbyBattlegroundFlag());
        receiver.worldLoading=true;assert(client.transientObjects().empty());
        receiver.worldLoading=false;
        const auto geometryNow=receiver.now;
        receiver.now=receiver.transientLastReceived+5.01;
        assert(client.transientObjects().empty()&&!client.nearbyBattlegroundFlag());
        receiver.now=geometryNow;
        ++receiver.self.positionRevision;assert(client.transientObjects().empty());
        --receiver.self.positionRevision;
        carrier.phaseMask=1;receiver.self.phaseMask=1;
        assert(client.transientObjects().empty());
        h.transientObjectDeck(*attackerPeer,++h.transientTick);receiver.receive();
        assert(client.nearbyBattlegroundFlag()&&client.nearbyBattlegroundFlag()->guid==stand.guid);
        assert(client.useBattlegroundFlag(stand.guid));client.update(0);h.receive();receiver.receive();
        assert(attackerPeer->lastCommandSuccess&&h.gameplay.battlegroundObjectives(match)->flags[1].carrier==2);
        assert(client.battlegroundObjectiveView().carriers[1]==2&&client.battlegroundObjectiveView().flags[1]==2);
        const auto carrierAura=client.battlegroundObjectiveView();
        assert(carrierAura.ownerAuraApplication&&carrierAura.ownerPhaseMask==carrier.phaseMask);
        const auto projectedRows=localWsgAuraRows(receiver.self,carrierAura,client.wsgSpellMetadata());
        assert(projectedRows.size()==1&&projectedRows[0].spellId==23333&&!projectedRows[0].durationMs);
        const auto afterPickup=client.transientObjects();
        assert(std::none_of(afterPickup.begin(),afterPickup.end(),
            [&](const auto& o){return o.guid==stand.guid;}));
        assert(client.useBattlegroundFlag(stand.guid));client.update(0);h.receive();receiver.receive();
        assert(!attackerPeer->lastCommandSuccess); // New authenticated action, stale target identity.
        LocalRealmCommand staleAura{LocalAction::CancelBattlegroundAura,carrierAura.ownerAuraApplication+1,23333};
        staleAura.bid=carrier.positionRevision;staleAura.serviceNpcGuid=match;
        assert(client.command(staleAura));client.update(0);h.receive();receiver.receive();
        assert(!attackerPeer->lastCommandSuccess&&objective->flags[1].carrier==2);
        assert(client.cancelStatAura(23333));client.update(0);h.receive();receiver.receive();
        assert(attackerPeer->lastCommandSuccess&&!objective->flags[1].carrier);
        const auto droppedAura=client.battlegroundObjectiveView();
        assert(droppedAura.recentRemainingMs==3000&&droppedAura.recentDurationMs==3000&&
               droppedAura.ownerAuraApplication!=carrierAura.ownerAuraApplication);
        auto& observer=*guests[1]->impl_;
        auto spectatorPeer=std::find_if(h.peers.begin(),h.peers.end(),[](const auto& peer){return peer.guid==3;});
        assert(spectatorPeer!=h.peers.end());
        for(unsigned deck=0;deck<3;++deck){h.sendPlayerAuras(*spectatorPeer);observer.receive();}
        const auto observedCarrier=std::find_if(observer.players.begin(),observer.players.end(),[](const auto& p){return p.guid==2;});
        assert(observedCarrier!=observer.players.end()&&observedCarrier->publicAuraIconsReady);
        const auto observedRecent=std::find_if(observedCarrier->publicAuraIcons.begin(),observedCarrier->publicAuraIcons.end(),[](const auto& aura){return aura.spellId==42792;});
        assert(observedRecent!=observedCarrier->publicAuraIcons.end()&&observedRecent->remainingMs==3000&&
               observedRecent->durationMs==3000&&(observedRecent->flags&0x20)&&!(observedRecent->flags&0x80));
        assert(client.cancelStatAura(42792));client.update(0);h.receive();receiver.receive();
        assert(attackerPeer->lastCommandSuccess&&!objective->recentlyDropped.count(2));
        const auto droppedFlag=objective->flags[1].object;
        assert(client.useBattlegroundFlag(droppedFlag.guid));client.update(0);h.receive();receiver.receive();
        assert(attackerPeer->lastCommandSuccess&&objective->flags[1].carrier==2);
        assert(client.battlegroundObjectiveView().ownerAuraApplication!=carrierAura.ownerAuraApplication);
        staleAura.target=carrierAura.ownerAuraApplication;
        assert(client.command(staleAura));client.update(0);h.receive();receiver.receive();
        assert(!attackerPeer->lastCommandSuccess&&objective->flags[1].carrier==2);
        std::cout<<"PASS actual LAN142 authenticated WSG cancellation/drop/recent/repick and stale application refusal, source-scoped owner aura projection115B\n";
        const auto beforeAutomatic=client.battlegroundObjectiveView().ownerAuraApplication;
        assert(client.command({LocalAction::CastSpell,carrier.guid,5}));
        client.update(0);h.receive();receiver.receive();observer.receive();
        assert(attackerPeer->lastCommandSuccess&&objective->flags[1].phase==LocalWsgFlagPhase::Ground);
        const auto automatic=client.battlegroundObjectiveView();
        assert(automatic.flags[1]==3&&!automatic.carriers[1]&&automatic.recentRemainingMs==3000&&
               automatic.ownerAuraApplication&&automatic.ownerAuraApplication!=beforeAutomatic);
        assert(std::any_of(carrier.statAuras.begin(),carrier.statAuras.end(),[](const auto& a){return a.spellId==5&&a.remainingMs;}));
        const auto automaticDrop=objective->flags[1].object;
        assert(client.cancelStatAura(42792));client.update(0);h.receive();receiver.receive();
        assert(attackerPeer->lastCommandSuccess&&!objective->recentlyDropped.count(carrier.guid));
        assert(client.useBattlegroundFlag(automaticDrop.guid));client.update(0);h.receive();receiver.receive();
        assert(attackerPeer->lastCommandSuccess&&objective->flags[1].carrier==carrier.guid);
        assert(std::none_of(carrier.statAuras.begin(),carrier.statAuras.end(),[](const auto& a){return a.spellId==5&&a.remainingMs;}));
        std::cout<<"PASS actual LAN142 guest committed stealth cast -> automatic flag drop -> immediate typed Ground/Recent/fresh nonce -> Recent cancel -> repick breaks stealth\n";
        const auto capture=authoredWsgCaptureVolumes().front();carrier.x=capture.x;carrier.y=capture.y;carrier.z=capture.z;
        h.gameplay.tick(.25f,h.activePlayers());h.reconcileBattlegroundTransfers();
        h.progress(*attackerPeer);h.sendBattleground(*attackerPeer);receiver.receive();
        auto view=client.arenaScoreView();assert(validLocalArenaScoreView(view)&&view.map==489&&!view.arenaSize);
        const auto row=std::find_if(view.rows.begin(),view.rows.end(),[](const auto& r){return r.identity.guid==2;});
        assert(row!=view.rows.end()&&row->score.flagCaptures==1&&row->score.flagReturns==0);
        const auto* capturedRuntime=h.gameplay.battlegroundObjectives(match);
        assert(capturedRuntime->activated&&capturedRuntime->captures[0]==1);
        for(size_t i=0;i<capturedRuntime->gates.size();++i) {
            const auto& gate=capturedRuntime->gates[i];
            if(i<4)assert(gate.visible&&gate.object.goState==0);
            if(i==4||i==5||i==8||i==9)assert(!gate.visible);
            if(i==6||i==7)assert(gate.visible==(gate.despawnMs>0));
        }
        const auto capturedObjective=client.battlegroundObjectiveView();
        assert(capturedObjective.captures[0]==1&&capturedObjective.flags[0]==4&&capturedObjective.flags[1]==4);
        assert(localWsgWorldStates(capturedObjective).at(1581)==1&&localWsgWorldStates(capturedObjective).at(2338)==1);
        for(unsigned captureCount=2;captureCount<=3;++captureCount) {
            for(unsigned frame=0;frame<92;++frame)h.gameplay.tick(.25f,h.activePlayers());
            const auto next=h.gameplay.battlegroundObjectives(match)->flags[1].object;
            assert(next.guid&&next.guid!=stand.guid);
            carrier.x=next.x;carrier.y=next.y;carrier.z=next.z;
            assert(client.setLocalPosition(489,next.x,next.y,next.z,next.orientation));
            h.progress(*attackerPeer);receiver.receive();
            h.transientObjectDeck(*attackerPeer,++h.transientTick);receiver.receive();
            assert(client.useBattlegroundFlag(next.guid));client.update(0);h.receive();receiver.receive();
            assert(attackerPeer->lastCommandSuccess);
            carrier.x=capture.x;carrier.y=capture.y;carrier.z=capture.z;
            if(captureCount==3){carrier.health=3;carrier.mana=1;carrier.attackTarget=7;}
            h.gameplay.tick(.25f,h.activePlayers());h.reconcileBattlegroundTransfers();
            h.progress(*attackerPeer);h.sendBattleground(*attackerPeer);receiver.receive();
            view=client.arenaScoreView();assert(validLocalArenaScoreView(view));
            const auto score=std::find_if(view.rows.begin(),view.rows.end(),[](const auto& r){return r.identity.guid==2;});
            assert(score!=view.rows.end()&&score->score.flagCaptures==captureCount);
        }
        assert(view.phase==5&&view.winner==0&&h.battlegroundDirector.match(2)->phase==LocalBgPhase::Finished);
        assert(carrier.health==carrier.maxHealth&&!carrier.attackTarget);
        assert(carrier.mana==((carrier.resourceType==LocalResourceType::Mana||carrier.resourceType==LocalResourceType::Energy)?carrier.maxMana:0));
        assert(receiver.self.health==carrier.health&&receiver.self.mana==carrier.mana);
        assert(!client.setLocalPosition(489,receiver.self.x+1,receiver.self.y,receiver.self.z,receiver.self.orientation));
        carrier.health=2;carrier.mana=1;h.reconcileBattlegroundTransfers();
        assert(carrier.health==2&&carrier.mana==1);
        std::cout<<"PASS actual WSG three-capture one-shot survivor end health/power/combat reset, guest progress/movement block and repeated reconciliation without healing\n";
        assert(h.gameplay.battlegroundObjectives(match)->finished&&h.gameplay.transientObjects().empty());
        const auto finishedObjective=client.battlegroundObjectiveView();
        assert(finishedObjective.phase==5&&finishedObjective.winner==0&&finishedObjective.captures[0]==3&&
            !finishedObjective.carriers[0]&&!finishedObjective.carriers[1]&&localWsgWorldStates(finishedObjective).at(4247)==0);
        assert(client.useBattlegroundFlag(stand.guid));client.update(0);h.receive();receiver.receive();
        assert(!attackerPeer->lastCommandSuccess&&client.arenaScoreView().phase==5);
        std::cout<<"PASS actual WSG guest target-GUID action to host pickup/replay refusal/capture, atomic world-owned flag UDP pages,10-row objective scoreboard and three-capture director finish; positions/geometry authored, no honor/reward/Original/PS4 claim\n";
    }
    // payload. It does not alter the existing16KiB owner Progress budget.
    static_assert(HeaderSize+4+kLocalBgOwnerViewMaxBytes==956&&956<MaxPacket);
    h.state=LocalRealmState::Stopped;host.stop();
    assert(h.battlegroundDirector.matches().empty()&&h.localBattleground.slots.empty()&&h.battlegroundSequence==0);
    assert(h.battlegroundDirector.profiles().size()==1);
    for(auto& guest:guests){guest->impl_->state=LocalRealmState::Stopped;guest->stop();assert(guest->battlegroundView().owner==0);
        assert(!guest->battlegroundObjectiveView().owner&&!guest->impl_->localWsg.owner&&!guest->impl_->wsgSequence);}
    std::cout<<"PASS bounded956-byte full status budget and session cleanup retaining immutable profiles\n";
    return 0;
}
