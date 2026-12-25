#include "game/local_bots.hpp"
#include "game/local_arena_scoreboard.hpp"
#include <sstream>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include "local_bg_spirit_templates_fixture.hpp"
#include "local_ab_objectives_fixture.hpp"
#include "game/local_battleground_catalog.hpp"
#include "game/local_ab_spirit_guide_layout.hpp"
#include <cassert>
#include <iostream>

using namespace wowee::game;
namespace net=wowee::net;

static sockaddr_in loopback(uint16_t port) {
    sockaddr_in address{};initAddress(address);
    address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);address.sin_port=htons(port);return address;
}
static void reportPosition(LocalRealm::Impl& guest,uint32_t map,uint32_t instance,uint32_t revision) {
    auto reported=guest.self;reported.mapId=map;
    Writer packet;writePosition(packet,reported);packet.u32(revision);packet.u32(instance);
    packet.u8(0);packet.u8(0);packet.u32(0);packet.f32(0);packet.f32(0);packet.f32(0);
    guest.send(Message::Position,guest.session,packet,guest.host);
}

int main() {
    static_assert(Version==lan::GameplayVersion&&/* 4.1669 no longer pinned */ SaveVersion>=103); // 4.1747 at least that save format (the version moves on)
    std::cout.setf(std::ios::unitbuf);
    LocalRealm host;auto& authority=*host.impl_;
    LocalRealm client;auto& guest=*client.impl_;
    auto content=rewardContent();
    LocalSpellDefinition prep;prep.id=44521;prep.clientSpell=true;prep.triggeredOnly=true;
    prep.buffSelfOnly=true;prep.indefiniteDuration=true;prep.effectMask=1;
    prep.sourceEffect[0]=6;prep.effectAura[0]=215;content->spells.push_back(prep);
    auto& lethal=content->spells.front();lethal.damage=lethal.damageMax=1000000;lethal.clientSpell=true;
    lethal.sourceDamageClass=1;lethal.schoolMask=4;lethal.sourceAlwaysHit=lethal.sourceCantCrit=true;lethal.resourceType=255;
    LocalNpcDefinition battlemaster;battlemaster.id=88;battlemaster.name="Synthetic AB battlemaster";
    battlemaster.npcFlags=kLocalNpcFlagBattlemaster;content->npcs.push_back(battlemaster);
    addAuthoredBgSpiritTemplates(*content);
    addAuthoredAbObjectives(*content);
    authority.gameplay.useContent(content);guest.gameplay.useContent(content);
    std::vector<LocalHumanRatingRatio> ratios;
    for(unsigned cls=1;cls<=11;++cls)if(cls!=10)for(unsigned level=1;level<=80;++level)
        ratios.push_back({uint8_t(cls),uint8_t(level),{.25f,.5f,.75f}});
    std::string spiritResult;
    assert(host.setFactionReputationBases(authoredAbReputationBases()));
    assert(client.setFactionReputationBases(authoredAbReputationBases()));
    assert(authority.gameplay.setHumanRatingRatios(ratios,spiritResult));
    assert(guest.gameplay.setHumanRatingRatios(ratios,spiritResult));
    assert(host.setGraveyards(buildPinnedLocalGraveyards()));assert(client.setGraveyards(buildPinnedLocalGraveyards()));
    const std::vector<LocalMapDefinition> maps={{0,0,0,0,"World fixture"},{529,3,30,0,"Synthetic AB fixture"}};
    assert(host.setClientMaps(maps));assert(client.setClientMaps(maps));

    const auto templateRow=std::find_if(kPinnedLocalBgTemplates.begin(),kPinnedLocalBgTemplates.end(),
        [](const auto& row){return row.id==3;});
    assert(templateRow!=kPinnedLocalBgTemplates.end());
    const auto allianceStart=std::find_if(kPinnedLocalBgStartSites.begin(),kPinnedLocalBgStartSites.end(),
        [&](const auto& row){return row.id==templateRow->allianceStart;});
    const auto hordeStart=std::find_if(kPinnedLocalBgStartSites.begin(),kPinnedLocalBgStartSites.end(),
        [&](const auto& row){return row.id==templateRow->hordeStart;});
    assert(allianceStart!=kPinnedLocalBgStartSites.end()&&hordeStart!=kPinnedLocalBgStartSites.end());
    LocalBgProfile profile;profile.id=3;profile.map=529;profile.minTeam=1;profile.maxTeam=1;
    profile.preparationMs=120000;profile.brackets={{80,80}}; // Authored long prep for strict5000ms UDP tests.
    profile.start={{{529,allianceStart->x,allianceStart->y,allianceStart->z,templateRow->allianceO},
                    {529,hordeStart->x,hordeStart->y,hordeStart->z,templateRow->hordeO}}};
    const std::vector<LocalBgProfile> profiles={profile};const std::vector<LocalBgBattlemaster> bindings={{88,3}};
    assert(host.setBattlegroundContent(profiles,bindings));assert(client.setBattlegroundContent(profiles,bindings));
    assert(authority.networkContentFingerprint()==guest.networkContentFingerprint());

    authority.state=LocalRealmState::Hosting;authority.realmId=98231;authority.playerLimit=4;
    authority.self=rewardPlayer(1);authority.self.race=1;authority.self.classId=8;authority.self.level=80; // Human mage: actual mana pool.
    guest.state=LocalRealmState::Connected;guest.realmId=authority.realmId;guest.playerLimit=4;
    guest.self=rewardPlayer(2);guest.self.race=2;guest.self.classId=7;guest.self.level=80;guest.session=12002; // Orc shaman: actual mana pool.
    assert(authority.openSocket(0));assert(guest.openSocket(0));guest.host=loopback(authority.port);
    LocalRealmNpc npc=rewardNpc(8800);npc.entry=88;npc.hostile=false;authority.gameplay.setRemoteNpcs({npc});
    LocalRealm::Impl::Peer peer;peer.guid=2;peer.identity={2,22};peer.address=loopback(guest.port);
    peer.session=guest.session;peer.loading=false;authority.peers.push_back(peer);
    authority.saved.push_back({peer.identity,guest.self});

    assert(host.joinBattleground(npc.guid,3));
    assert(client.joinBattleground(npc.guid,3));client.update(0);authority.receive();guest.receive();
    assert(authority.battlegroundDirector.matches().size()==1);
    const auto match=authority.battlegroundDirector.matches().front().id;
    authority.sendBattleground(authority.peers.front());guest.receive();
    assert(host.answerBattleground(match,true));
    authority.sendBattleground(authority.peers.front());guest.receive();
    assert(client.answerBattleground(match,true));client.update(0);authority.receive();guest.receive();
    assert(authority.battlegroundDirector.matches().front().phase==LocalBgPhase::Preparing);
    assert(authority.gameplay.arathiBasinObjectives(match));
    assert(std::count_if(authority.gameplay.npcs().begin(),authority.gameplay.npcs().end(),[](const auto& actor){
        return actor.bgSpiritChannel&&actor.mapId==529;
    })==2);
    const auto world=authority.self.instanceId;assert(world&&authority.self.mapId==529);

    auto& activePeer=authority.peers.front();
    authority.sendBattleground(activePeer);authority.progress(activePeer);authority.history(activePeer);guest.receive();
    assert(guest.self.statAuras.size()==1&&guest.self.statAuras.front().spellId==44521&&
           guest.self.statAuras.front().remainingMs==kLocalIndefiniteStatAuraMs&&
           guest.self.statAuras.front().mapId==529&&guest.self.statAuras.front().instanceId==world);
    std::cout<<"PASS actual AB UDP canonical preparation owner aura replicated during Preparing\n";
    host.setWorldLoading(false);assert(host.confirmWorldEntry(529,world,authority.self.positionRevision));
    client.setWorldLoading(false);assert(client.confirmWorldEntry(529,world,guest.self.positionRevision));
    authority.receive();
    auto& preparationGuest=authority.findSaved(2)->player;
    assert(authority.self.resourceType==LocalResourceType::Mana&&preparationGuest.resourceType==LocalResourceType::Mana);
    assert(authority.self.maxMana>=3&&preparationGuest.maxMana>=3); // Never forge an invalid owner snapshot.
    authority.self.health=9;authority.self.mana=1;preparationGuest.health=11;preparationGuest.mana=3;
    authority.now=5.0;authority.syncBattlegrounds();authority.progress(activePeer);guest.receive();
    assert(authority.battlegroundDirector.matches().front().phase==LocalBgPhase::Preparing);
    std::cout<<"PREP boundary host="<<authority.self.health<<'/'<<authority.self.mana
             <<" peer="<<preparationGuest.health<<'/'<<preparationGuest.mana
             <<" guest="<<guest.self.health<<'/'<<guest.self.mana
             <<" seq="<<authority.sequence<<'/'<<guest.progressSequence<<'/'<<guest.vitalsSequence
             <<" history="<<activePeer.historyRevision<<'/'<<guest.historyRevision
             <<" maxima="<<preparationGuest.maxHealth<<'/'<<preparationGuest.maxMana
             <<" resource="<<unsigned(preparationGuest.resourceType)
             <<" clock="<<authority.battlegroundNow()<<'/'<<authority.battlegroundPreparationResetAt.at(match)<<'\n';
    assert(authority.self.health==9&&authority.self.mana==1&&guest.self.health==11&&guest.self.mana==3);
    authority.now=5.001;authority.syncBattlegrounds();authority.progress(activePeer);guest.receive();
    assert(authority.self.health==authority.self.maxHealth&&authority.self.mana==authority.self.maxMana);
    assert(guest.self.health==preparationGuest.maxHealth&&guest.self.mana==preparationGuest.maxMana);
    preparationGuest.health=5;preparationGuest.mana=2;
    authority.syncBattlegrounds();authority.progress(activePeer);guest.receive();
    assert(guest.self.health==5&&guest.self.mana==2);
    std::cout<<"PASS actual AB UDP shared preparation strict5000ms reset and guest progress without repeat healing\n";
    authority.self.health=8;authority.self.mana=1;preparationGuest.health=7;preparationGuest.mana=1;
    authority.now=double(authority.battlegroundDirector.matches().front().startAt)/1000.0;
    authority.syncBattlegrounds();
    reportPosition(guest,529,world,guest.self.positionRevision);authority.receive();
    authority.syncBattlegrounds();
    assert(authority.battlegroundDirector.matches().front().phase==LocalBgPhase::Active);
    authority.progress(activePeer);guest.receive();
    assert(authority.self.health==authority.self.maxHealth&&authority.self.mana==authority.self.maxMana);
    assert(guest.self.health==preparationGuest.maxHealth&&guest.self.mana==preparationGuest.maxMana);
    assert(authority.self.statAuras.empty()&&preparationGuest.statAuras.empty()&&guest.self.statAuras.empty());
    std::cout<<"PASS actual AB UDP start removes canonical preparation from host, authoritative peer and replicated guest\n";
    preparationGuest.health=6;preparationGuest.mana=2;
    authority.syncBattlegrounds();authority.progress(activePeer);guest.receive();
    assert(guest.self.health==6&&guest.self.mana==2);
    std::cout<<"PASS actual AB UDP one-shot start health/power reset and guest active repeat-noheal\n";
    assert(authority.gameplay.setPvpMatchActive(match,true));
    authority.sendBattleground(activePeer);authority.transientObjectDeck(activePeer,++authority.transientTick);guest.receive();
    assert(client.arathiBasinView().match==match&&client.arathiBasinView().map==529);
    assert(client.transientObjects().size()==LocalArathiBasin::NodeCount);

    assert(client.setLocalPosition(529,kLocalAbNodePositions[0].x,kLocalAbNodePositions[0].y,
        kLocalAbNodePositions[0].z+100,kLocalAbNodePositions[0].orientation));
    assert(!client.nearbyArathiBasinNode()); // Client consumer mirrors the actual 3D admission gate.
    assert(client.setLocalPosition(529,kLocalAbNodePositions[0].x,kLocalAbNodePositions[0].y,
        kLocalAbNodePositions[0].z,kLocalAbNodePositions[0].orientation));
    guest.self.phaseMask=2;assert(!client.nearbyArathiBasinNode());guest.self.phaseMask=1;

    assert(client.setLocalPosition(529,kLocalAbNodePositions[0].x,kLocalAbNodePositions[0].y,
        kLocalAbNodePositions[0].z,kLocalAbNodePositions[0].orientation));
    reportPosition(guest,529,world,guest.self.positionRevision);authority.receive();
    authority.sendBattleground(activePeer);authority.transientObjectDeck(activePeer,++authority.transientTick);guest.receive();
    const auto nearby=client.nearbyArathiBasinNode();
    assert(nearby&&nearby->entry==kLocalAbNodeBannerEntries[0]);
    const auto member=std::find_if(authority.battlegroundDirector.matches().front().players.begin(),
        authority.battlegroundDirector.matches().front().players.end(),[](const auto& row){return row.guid==2;});
    assert(member!=authority.battlegroundDirector.matches().front().players.end());
    const auto expected=member->team==0?LocalAbNodePhase::AllianceContested:LocalAbNodePhase::HordeContested;
    assert(client.useArathiBasinNode(nearby->guid));client.update(0);authority.receive();guest.receive();
    assert(activePeer.lastCommandSuccess);
    const auto* state=authority.gameplay.arathiBasinObjectives(match);
    assert(state&&state->nodes()[0].phase==expected);
    assert(client.arathiBasinView().nodes[0]==expected);
    assert(client.transientObjects().front().entry==localAbBannerEntry(0,expected));
    authority.sendBattleground(activePeer);guest.receive();
    const auto scoreboard=client.arenaScoreView();
    assert(validLocalArenaScoreView(scoreboard)&&scoreboard.match==match&&scoreboard.map==kLocalArathiBasinMap);
    assert(scoreboard.rows.size()==2);
    const auto ownScore=std::find_if(scoreboard.rows.begin(),scoreboard.rows.end(),[](const auto& row){return row.identity.guid==2;});
    assert(ownScore!=scoreboard.rows.end()&&ownScore->score.flagCaptures==1&&ownScore->score.flagReturns==0);
    const auto presented=localArenaScoreboard(scoreboard);
    const auto ownPresentation=std::find_if(presented.players.begin(),presented.players.end(),[](const auto& row){return row.guid==2;});
    assert(ownPresentation!=presented.players.end());
    assert((ownPresentation->bgStats==std::vector<std::pair<std::string,uint32_t>>{
        {"Bases Assaulted",1},{"Bases Defended",0}}));

    // Actual AB death, guide NPC replication, authenticated UDP query/queue
    // and host-only resurrection. Templates/characters remain authored inputs.
    auto& victim=authority.findSaved(2)->player;
    const auto livePlayers=authority.activePlayers();
    for(unsigned i=0;i<240;++i)authority.gameplay.tick(.25f,livePlayers);
    authority.self.x=victim.x;authority.self.y=victim.y;authority.self.z=victim.z;
    authority.self.globalCooldownMs=0;authority.self.cooldowns.clear();authority.self.categoryCooldowns.clear();
    assert(authority.gameplay.execute(authority.self,{LocalAction::CastSpell,victim.guid,1},livePlayers,spiritResult));
    assert(victim.dead&&!victim.health);
    // P20 LAN268 the kill's notices: RewardHonor's SMSG_PVP_CREDIT (the honour, the victim, rank 0) and Unit::Kill's
    // SMSG_PARTYKILLLOG (killer, victim) to the killer; none to the victim.
    {const auto& log=authority.self.killLog;
     assert(log[6].kind==kLocalKillPvpCredit&&log[6].victim==victim.guid&&log[6].honor>0&&!log[6].rank&&!log[6].killer&&
            log[7].kind==kLocalKillPartyKill&&log[7].killer==authority.self.guid&&log[7].victim==victim.guid&&log[7].serial==authority.self.killLogSerial);
     assert(std::none_of(victim.killLog.begin(),victim.killLog.end(),[&](const LocalKillRecord& k){return k.victim==victim.guid;}));}
    for(unsigned i=0;i<12;++i)authority.gameplay.tick(.25f,livePlayers);
    // 4.1879 as 4.1669 did for the battleground LAN test: since 4.989/4.1673 the spirit is not freed by itself in an
    // instanceable map (Player::Update); the player releases it (CMSG_REPOP_REQUEST -> LocalAction::Respawn).
    assert(!victim.ghost&&authority.gameplay.execute(victim,{LocalAction::Respawn},livePlayers,spiritResult));
    assert(victim.dead&&victim.ghost&&victim.corpseInstanceId==world);
    const auto publishSpirit=[&]{
        authority.refreshPlayers();
        for(const auto& page:authority.snapshotPages())authority.send(Message::Snapshot,activePeer.session,page,activePeer.address);
        authority.progress(activePeer);authority.sendBattleground(activePeer);guest.receive();
    };
    publishSpirit();assert(guest.self.dead&&guest.self.ghost&&guest.self.positionRevision==victim.positionRevision);
    const auto actualGuide=std::find_if(authority.gameplay.npcs().begin(),authority.gameplay.npcs().end(),[&](const auto& actor){
        return actor.bgSpiritChannel&&actor.entry==13116u+member->team&&actor.x==kLocalAbSpiritGuidePositions[0].x;
    });
    assert(actualGuide!=authority.gameplay.npcs().end());const auto guideId=actualGuide->guid;
    const auto guideX=actualGuide->x,guideY=actualGuide->y,guideZ=actualGuide->z;
    assert(client.setLocalPosition(529,guideX,guideY,guideZ,guest.self.orientation));
    reportPosition(guest,529,world,guest.self.positionRevision);authority.receive();
    authority.worldTick=std::max(authority.worldTick,guest.worldSequence);
    authority.world(activePeer,++authority.worldTick);guest.receive();
    const auto receivedGuide=std::find_if(client.npcs().begin(),client.npcs().end(),[&](const auto& actor){return actor.guid==guideId;});
    assert(receivedGuide!=client.npcs().end()&&receivedGuide->mapId==529&&localBgSpiritChannelActive(*receivedGuide));
    assert(client.queryBattlegroundSpiritHealer(guideId));authority.receive();guest.receive();
    assert(client.battlegroundSpiritView().match==match&&!client.battlegroundSpiritView().queued);
    // Actual previous-LAN155 datagram: identical otherwise valid AB queue payload
    // must be rejected before it can modify current guide/ticket authority.
    auto oldRequest=guest.localBgSpiritQuery;oldRequest.queue=true;++oldRequest.requestId;
    Writer oldBody;assert(writeLocalBgSpiritRequest(oldBody,oldRequest));
    Writer oldPacket;oldPacket.u32(WireMagic);oldPacket.u8(156);oldPacket.u8(uint8_t(Message::BgSpiritRequest));
    oldPacket.u16(uint16_t(HeaderSize+oldBody.bytes.size()));oldPacket.u32(++guest.sequence);oldPacket.u64(guest.session);
    oldPacket.bytes.insert(oldPacket.bytes.end(),oldBody.bytes.begin(),oldBody.bytes.end());
    const auto beforeOldProtocol=activePeer.bgSpiritRequestSequence;
    const auto sent=::sendto(guest.socket,reinterpret_cast<const char*>(oldPacket.bytes.data()),int(oldPacket.bytes.size()),0,
        reinterpret_cast<const sockaddr*>(&guest.host),sizeof(guest.host));
    assert(sent==int(oldPacket.bytes.size()));authority.receive();
    assert(activePeer.bgSpiritRequestSequence==beforeOldProtocol&&
        !authority.gameplay.battlegroundResurrectionStatus(victim,guideId)->queued);
    std::cout<<"PASS actual LAN157 rejects valid LAN156 AB queue datagram before request sequence or ticket admission\n";
    assert(client.queueBattlegroundSpiritHeal(guideId));authority.receive();guest.receive();
    assert(client.battlegroundSpiritView().queued&&authority.gameplay.battlegroundResurrectionStatus(victim,guideId)->queued);
    const auto deathScores=*authority.gameplay.pvpScores(match);
    for(unsigned i=0;i<108;++i)authority.gameplay.tick(.25f,livePlayers);
    assert(victim.dead);for(unsigned i=0;i<2;++i)authority.gameplay.tick(.25f,livePlayers);assert(victim.dead);
    authority.gameplay.tick(.25f,livePlayers);assert(!victim.dead&&!victim.ghost&&victim.health==victim.maxHealth);
    assert(*authority.gameplay.pvpScores(match)==deathScores);
    publishSpirit();assert(!guest.self.dead&&!guest.self.ghost&&!client.battlegroundSpiritView().match);
    std::cout<<"PASS actual AB UDP guide NPC/channel, query and explicit queue, host 30s/strict>500ms revival, unchanged scores and terminal guest clear; authored templates, not Original-data/PS4 acceptance\n";

    // Exercise the actual guest receiver with an 80-player AB roster (four MTU-bounded
    // pages), delivered out of order; the two-player UDP fixture above covers the socket path.
    auto expandedBg=guest.localBattleground;expandedBg.players.clear();
    const auto guestTeam=expandedBg.slots.front().team;
    LocalArenaScoreView expandedScore;expandedScore.owner=guest.self.guid;expandedScore.match=match;
    expandedScore.directorRevision=expandedBg.revision;expandedScore.profile=3;expandedScore.map=kLocalArathiBasinMap;
    expandedScore.instance=world;expandedScore.positionRevision=guest.self.positionRevision;
    expandedScore.phase=4;expandedScore.winner=2;
    for(uint64_t guid=1;guid<=80;++guid) {
        uint8_t team=uint8_t(guid<=40?0:1);
        if(guestTeam==1){if(guid==2)team=1;else if(guid==41)team=0;}
        expandedBg.players.push_back({guid,team,true,true});
        LocalArenaScoreRow row;row.identity={guid,"Ab"+std::to_string(guid),team,1,uint8_t(team+1)};
        row.score.guid=guid;row.score.flagCaptures=uint32_t(guid%3);expandedScore.rows.push_back(std::move(row));
    }
    assert(validLocalBgOwnerView(expandedBg)&&validLocalArenaScoreView(expandedScore));
    guest.localBattleground=std::move(expandedBg);
    uint32_t pageTick=guest.arenaScoreSequence+1;if(!pageTick)++pageTick;
    constexpr std::array<uint8_t,kLocalArenaScoreMaxPages> pageOrder={3,1,0,4,2}; // 4.949 five pages of 80 rows, out of order
    for(const auto index:pageOrder) {
        Writer pageWire;assert(writeLocalArenaScorePage(pageWire,expandedScore,pageTick,index));
        Reader pageReader(pageWire.bytes.data(),pageWire.bytes.size());guest.receiveArenaScore(pageReader);
    }
    assert(guest.arenaScoreSequence==pageTick&&guest.localArenaScore==expandedScore);

    std::cout<<"PASS synthetic UDP AB transfer/input/scoreboard plus 80-player out-of-order score-page receive; not original-DBC admission evidence\n";
    // Return from the synthetic paging case to actual authoritative snapshots.
    authority.arenaScoreTick=std::max(authority.arenaScoreTick,guest.arenaScoreSequence);
    authority.sendBattleground(activePeer);guest.receive();
    assert(victim.honorPoints==0&&authority.self.honorPoints==124); // 4.887 the honorable kill above
    for(size_t node=1;node<LocalArathiBasin::NodeCount;++node) {
        const auto& point=kLocalAbNodePositions[node];
        assert(client.setLocalPosition(529,point.x,point.y,point.z,point.orientation));
        reportPosition(guest,529,world,guest.self.positionRevision);authority.receive();
        authority.transientObjectDeck(activePeer,++authority.transientTick);guest.receive();
        const auto banner=client.nearbyArathiBasinNode();assert(banner);
        assert(client.useArathiBasinNode(banner->guid));client.update(0);authority.receive();guest.receive();
        assert(activePeer.lastCommandSuccess);
    }
    for(unsigned frame=0;frame<1200&&!authority.gameplay.arathiBasinObjectives(match)->finished();++frame)
        authority.gameplay.tick(.25f,livePlayers);
    state=authority.gameplay.arathiBasinObjectives(match);
    assert(state&&state->finished()&&uint8_t(state->winner())==member->team);
    assert(victim.honorPoints==992&&authority.self.honorPoints==248);
    // Authored injured/low-power survivor state at the actual finished-match
    // reconciliation boundary; no manufactured winner or bypassed reward path.
    authority.self.health=7;authority.self.mana=1;authority.self.attackTarget=victim.guid;
    victim.health=3;victim.mana=1;victim.attackTarget=authority.self.guid;
    authority.syncBattlegrounds();
    assert(authority.self.health==authority.self.maxHealth&&authority.self.mana==authority.self.maxMana&&!authority.self.attackTarget);
    assert(victim.health==victim.maxHealth&&victim.mana==victim.maxMana&&!victim.attackTarget);
    authority.progress(activePeer);authority.history(activePeer);guest.receive();
    authority.sendBattleground(activePeer);guest.receive();
    assert(guest.self.honorPoints==992);
    const auto finalScore=client.arenaScoreView();
    const auto finalOwn=std::find_if(finalScore.rows.begin(),finalScore.rows.end(),[](const auto& row){return row.identity.guid==2;});
    assert(finalOwn!=finalScore.rows.end()&&finalOwn->score.bonusHonor==992);
    assert(!host.setLocalPosition(529,authority.self.x+1,authority.self.y,authority.self.z,authority.self.orientation));
    assert(!client.setLocalPosition(529,guest.self.x+1,guest.self.y,guest.self.z,guest.self.orientation));
    const auto endX=victim.x,endY=victim.y,endZ=victim.z,endFacing=victim.orientation;
    const auto endRevision=victim.positionRevision;
    guest.self.x+=1;guest.self.orientation+=.5f;
    reportPosition(guest,529,world,endRevision);authority.receive();guest.receive();
    assert(victim.x==endX&&victim.y==endY&&victim.z==endZ&&victim.orientation==endFacing&&victim.positionRevision==endRevision+1);
    assert(guest.self.x==endX&&guest.self.orientation==endFacing&&guest.self.positionRevision==victim.positionRevision);
    authority.self.health=2;authority.self.mana=1;victim.health=2;victim.mana=1;
    authority.syncBattlegrounds();
    assert(authority.self.health==2&&authority.self.mana==1&&victim.health==2&&victim.mana==1);
    std::cout<<"PASS actual AB one-shot end health/mana/combat reset, host/guest movement block and authenticated forged post-result position/facing correction without repeat healing\n";
    auto projected=victim;assert(authority.projectBattlegroundSave(projected));
    assert(projected.mapId==0&&!projected.instanceId&&projected.honorPoints==992);
    Writer durableWire;writeProgress(durableWire,projected);
    auto reloaded=projected;reloaded.honorPoints=0;
    Reader durableReader(durableWire.bytes.data(),durableWire.bytes.size());
    assert(readProgress(durableReader,reloaded)&&durableReader.offset==durableReader.size&&reloaded.honorPoints==992);
    authority.syncBattlegrounds();authority.progress(activePeer);guest.receive();
    assert(victim.honorPoints==992&&guest.self.honorPoints==992);
    std::cout<<"PASS actual AB UDP four further node inputs, resource/end honor992/124, guest currency/score receipt, duplicate reconciliation and safe-return Save64 progress codec; not atomic filesystem save or Original-data/PS4 acceptance\n";
    const char* saveDirectory=std::getenv("WOWPS_AB_SAVE_DIR");assert(saveDirectory&&*saveDirectory);
    authority.directory=saveDirectory;std::filesystem::create_directories(authority.directory);
    assert(authority.saveRealm());
    LocalRealm diskReload;diskReload.impl_->gameplay.useContent(content);
    assert(diskReload.setClientMaps(maps));
    assert(diskReload.impl_->parseSave(authority.directory+"/realm.wprs"));
    const auto* diskPlayer=diskReload.impl_->findSaved(2);assert(diskPlayer);
    assert(diskPlayer->player.honorPoints==992&&diskPlayer->player.mapId==0&&!diskPlayer->player.instanceId);
    assert(victim.mapId==529&&victim.instanceId==world); // Saving did not move the live owner.
    std::cout<<"PASS actual AB award atomic realm save and disk parse: honor992 retained outside transient world, live participant unchanged; authored inputs, not Original-data/PS4 acceptance\n";
    authority.state=LocalRealmState::Stopped;host.stop();guest.state=LocalRealmState::Stopped;client.stop();
}
