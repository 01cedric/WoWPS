// P20 LAN267: the LAN mirror of the WoW protocol. Every LAN message has its kLanMessageMirror row (the Message -> server
// opcode table tools/local_realm/lan_mirror_census.py scores), in enum order; and the messages LAN267 added round-trip
// through the real UDP sockets: PlayerCasts (SMSG_SPELL_START / SMSG_SPELL_GO / MSG_CHANNEL_START / SMSG_SPELL_DELAYED /
// SMSG_SPELL_FAILED_OTHER of another character), PlayerEmotes (SMSG_EMOTE of a text emote) and InspectRequest /
// InspectReply (CMSG_INSPECT / SMSG_INSPECT_TALENT) and UnitMovement (the MSG_MOVE_* relays and SMSG_SPLINE_MOVE_* / SPLINE_SET_*_SPEED
// of the units around a guest), QuestPushResults, the calendar's RAID_LOCKOUT records, the progress block's logout state and
// TicketRequest / TicketPacket (the GM ticket queue), malformed and stale payloads refused.
#include "game/local_bots.hpp"
#include "game/local_threat_view.hpp"
#include "game/local_line_of_sight.hpp"
#include "game/local_spell_mod_table.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace wowee::game;
namespace net=wowee::net;
static sockaddr_in loopback(uint16_t port){sockaddr_in a{};initAddress(a);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);return a;}
static std::vector<std::vector<uint8_t>> drain(socket_t socket){
    std::vector<std::vector<uint8_t>> packets;
    for(;;){std::array<uint8_t,MaxPacket+1> buffer{};const auto n=::recvfrom(socket,reinterpret_cast<char*>(buffer.data()),buffer.size(),net::datagramFlags(),nullptr,nullptr);
        if(n<0){assert(net::isWouldBlock(net::lastError()));break;}assert(size_t(n)<=MaxPacket);packets.emplace_back(buffer.begin(),buffer.begin()+n);}
    return packets;
}
static Message typeOf(const std::vector<uint8_t>& bytes){Reader r(bytes.data(),bytes.size());r.u32();r.u8();return Message(r.u8());}
static void deliver(LocalRealm::Impl& guest,const std::vector<uint8_t>& bytes){
    Reader r(bytes.data(),bytes.size());assert(r.u32()==WireMagic && r.u8()==WireByte);const auto type=Message(r.u8());assert(r.u16()==bytes.size());
    const auto seq=r.u32();const auto token=r.u64();guest.handleClient(type,r,guest.host,token,seq);
}
static std::vector<uint8_t> only(socket_t socket,Message type){
    std::vector<uint8_t> found;for(auto& p:drain(socket))if(typeOf(p)==type){assert(found.empty());found=p;}
    assert(!found.empty());return found;
}
int main(){
    std::cout.setf(std::ios::unitbuf);
    static_assert(Version==lan::GameplayVersion&&lan::GameplayVersion>=268);
    // Every message has its mirror row, in enum order, and a host-to-guest row names its consumers.
    for(size_t i=0;i<std::size(kLanMessageMirror);++i) {
        assert(kLanMessageMirror[i].message==Message(i+1));
        assert(!*kLanMessageMirror[i].opcodes||*kLanMessageMirror[i].consumers);
    }
    assert(std::strstr(kLanMessageMirror[size_t(Message::PlayerCasts)-1].opcodes,"SMSG_SPELL_START"));
    assert(std::strstr(kLanMessageMirror[size_t(Message::PlayerEmotes)-1].opcodes,"SMSG_EMOTE"));
    assert(std::strstr(kLanMessageMirror[size_t(Message::InspectReply)-1].opcodes,"SMSG_INSPECT_TALENT"));

    char temp[]="/tmp/wowps-lan-mirror-XXXXXX";const auto* directory=mkdtemp(temp);assert(directory);
    LocalRealm hostRealm,guestRealm;auto& h=*hostRealm.impl_;auto& g=*guestRealm.impl_;
    h.state=LocalRealmState::Hosting;g.state=LocalRealmState::Connected;h.realmId=g.realmId=123;h.directory=directory;
    h.self.guid=1;h.self.name="Host";h.self.x=h.self.y=h.self.z=0;g.self=h.self;g.self.guid=2;g.self.name="Guest";
    h.saved={{{1,11},h.self},{{2,22},g.self}};
    assert(h.openSocket(0) && g.openSocket(0));g.host=loopback(h.port);g.session=987;
    LocalRealm::Impl::Peer peer;peer.guid=2;peer.identity={2,22};peer.address=loopback(g.port);peer.session=g.session;peer.loading=false;h.peers.push_back(peer);

    // PlayerCasts: the host's cast reaches the guest's copy of the host character.
    h.self.castingSpellId=133;h.self.castTarget=2;h.self.castRemainingMs=1800;h.self.castTotalMs=2500;h.self.castSequence=7;
    h.self.castStatus=LocalCastStatus::Casting;h.self.castRevision=4;h.self.lastCastSpellId=116;h.self.lastCastTarget=2;
    h.refreshPlayers();g.players=h.players;for(auto& p:g.players)if(p.guid==1){p.castingSpellId=0;p.castStatus=LocalCastStatus::None;p.castRevision=0;p.lastCastSpellId=0;p.lastCastTarget=0;p.castTarget=0;p.castRemainingMs=p.castTotalMs=p.castSequence=0;}
    const auto hostOf=[&]()->LocalRealmPlayer&{for(auto& p:g.players)if(p.guid==1)return p;assert(false);return g.players.front();};
    h.sendPlayerCasts(h.peers[0]);const auto casts=only(g.socket,Message::PlayerCasts);deliver(g,casts);
    assert(hostOf().castingSpellId==133&&hostOf().castTarget==2&&hostOf().castRemainingMs==1800&&hostOf().castTotalMs==2500&&
           hostOf().castSequence==7&&hostOf().castStatus==LocalCastStatus::Casting&&hostOf().castRevision==4&&hostOf().lastCastSpellId==116);
    // The guest's own character is never in its PlayerCasts (its cast is the owner Progress block).
    { Reader r(casts.data()+HeaderSize,casts.size()-HeaderSize);r.u32();assert(r.u8()==1);assert(r.u64()==1); }
    // A stale or replayed datagram changes nothing; a commit of the roster keeps the projection.
    h.self.castingSpellId=0;h.self.castTarget=0;h.self.castRemainingMs=h.self.castTotalMs=h.self.castSequence=0;h.self.castStatus=LocalCastStatus::Finished;h.self.castRevision=5;h.self.lastCastSpellId=133;
    h.refreshPlayers();h.sendPlayerCasts(h.peers[0]);const auto finished=only(g.socket,Message::PlayerCasts);
    deliver(g,casts);assert(hostOf().castingSpellId==133);
    deliver(g,finished);assert(!hostOf().castingSpellId&&hostOf().castStatus==LocalCastStatus::Finished&&hostOf().castRevision==5&&hostOf().lastCastSpellId==133);
    deliver(g,casts);assert(!hostOf().castingSpellId);
    {auto list=h.players;for(auto& p:list)if(p.guid==1){p.castingSpellId=0;p.castRevision=0;p.lastCastSpellId=0;}
     g.commitPlayers(std::move(list),g.incomingSequence+1);assert(hostOf().castRevision==5&&hostOf().lastCastSpellId==133);}
    // A channel: the slot channel read from the cast, not as a script channel too.
    h.self.castingSpellId=5143;h.self.castTarget=2;h.self.castRemainingMs=4000;h.self.castTotalMs=5000;h.self.castSequence=8;h.self.castChanneling=true;h.self.castStatus=LocalCastStatus::Casting;
    h.refreshPlayers();hostOf().auraChannelSpell=5143;hostOf().auraChannelTarget=2;h.sendPlayerCasts(h.peers[0]);deliver(g,only(g.socket,Message::PlayerCasts));
    assert(hostOf().castChanneling&&hostOf().castingSpellId==5143&&!hostOf().auraChannelSpell&&!hostOf().auraChannelTarget);
    // A record goes stale after a second; a record for another position revision is not applied.
    g.now+=1.5;g.projectPublicCast(hostOf());assert(!hostOf().castingSpellId&&!hostOf().castChanneling);
    g.now-=1.5;hostOf().positionRevision+=1;g.projectPublicCast(hostOf());assert(!hostOf().castingSpellId);hostOf().positionRevision-=1;
    // Malformed: truncated, an inconsistent cast (casting without a sequence), an unknown status.
    h.self.castChanneling=false;h.refreshPlayers();h.sendPlayerCasts(h.peers[0]);const auto good=only(g.socket,Message::PlayerCasts);
    std::vector<uint8_t> payload(good.begin()+HeaderSize,good.end());
    const auto before=g.publicCasts.at(1).sequence;const auto tick=g.playerCastSequence;
    auto reject=[&](std::vector<uint8_t> p){Reader r(p.data(),p.size());g.receivePlayerCasts(r);assert(g.publicCasts.at(1).sequence==before&&g.playerCastSequence==tick);};
    {auto t=payload;t.pop_back();reject(t);}
    const size_t cast=4+1+24; // tick, count, identity
    {auto t=payload;for(size_t i=0;i<4;++i)t[cast+4+8+4+4+i]=0;reject(t);} // castSequence zero while casting
    {auto t=payload;t[cast+4+8+4+4+4+4]=0x7f;reject(t);} // status beyond Failed
    {Reader r(payload.data(),payload.size());g.receivePlayerCasts(r);assert(g.publicCasts.at(1).sequence==8&&!g.publicCasts.at(1).channel);}

    // PlayerEmotes: a living character's text emote (EmotesText 34, /dance), repeated for two seconds, taken once.
    h.recordPlayerEmote(h.self,34,0);h.sendPlayerEmotes(h.peers[0]);const auto emote=only(g.socket,Message::PlayerEmotes);
    deliver(g,emote);auto taken=guestRealm.takePlayerEmotes();assert(taken.size()==1&&taken[0].guid==1&&taken[0].textEmoteId==34&&!taken[0].target);
    deliver(g,emote);assert(guestRealm.takePlayerEmotes().empty());
    h.sendPlayerEmotes(h.peers[0]);deliver(g,only(g.socket,Message::PlayerEmotes));assert(guestRealm.takePlayerEmotes().empty());
    // HandleTextEmoteOpcode: nothing for a dead character; the emoter's own emote is never sent back to it.
    auto dead=h.self;dead.dead=true;dead.health=0;const auto serial=h.emoteSerial;h.recordPlayerEmote(dead,34,0);assert(h.emoteSerial==serial);
    h.recordPlayerEmote(h.saved[1].player,101,1);h.sendPlayerEmotes(h.peers[0]);
    {const auto p=only(g.socket,Message::PlayerEmotes);Reader r(p.data()+HeaderSize,p.size()-HeaderSize);assert(r.u8()==1);} // only the host's
    assert(hostRealm.takePlayerEmotes().size()==1); // the host's own console sees the guest's
    {Writer bad;bad.u8(1);LocalPlayerEmote e{serial+50,1,0,0,0,0};writePlayerEmote(bad,e);Reader r(bad.bytes.data(),bad.bytes.size());g.receivePlayerEmotes(r);assert(guestRealm.takePlayerEmotes().empty());}
    h.now+=2.5;h.sendPlayerEmotes(h.peers[0]);assert(drain(g.socket).empty());

    // Inspect: the guest asks, the host answers from its authority (both talent groups, the glyphs, the unspent points).
    h.self.level=80;h.self.talents={{1,5},{2,3}};h.self.inactiveTalents={{3,2}};h.self.talentGroupCount=2;h.self.activeTalentGroup=0;
    h.self.glyphs={1,2,3,4,5,6};h.self.inactiveGlyphs={7,0,0,0,0,0};h.refreshPlayers();
    assert(guestRealm.requestInspect(1));const auto revision=guestRealm.inspectRevision();h.receive();
    const auto reply=only(g.socket,Message::InspectReply);deliver(g,reply);
    const auto view=guestRealm.inspectView(1);assert(view&&guestRealm.inspectRevision()==revision+1);
    assert(view->groupCount==2&&view->activeGroup==0&&view->talents[0].size()==2&&view->talents[0][0]==std::make_pair(1u,uint8_t(5))&&
           view->talents[1].size()==1&&view->glyphs[0][5]==6&&view->glyphs[1][0]==7&&view->unspentTalents==localTalentPointsAvailable(h.self));
    // MSG_INSPECT_HONOR_STATS / MSG_INSPECT_ARENA_TEAMS ride the same answer (nothing yet: zero kills, no team).
    assert(view->honorByte==0&&view->todayKills==0&&view->lifetimeKills==0&&view->arenaTeams.empty());
    deliver(g,reply);assert(guestRealm.inspectRevision()==revision+1); // no open request: ignored
    // The honour byte is the points truncated (uint8(GetHonorPoints())); today's kills on today's day, yesterday's from
    // yesterday's day; a 3v3 team: slot 1 with the team's and the member's figures.
    {const uint32_t day=uint32_t(std::time(nullptr)/86400);
     h.self.honorPoints=300;h.self.lifetimeHonorableKills=42;h.self.honorKillDay=day;h.self.todayHonorableKills=5;
     LocalArenaTeamState team;team.id=7;team.type=3;team.name="Kitchen Three";team.captain=1;team.rating=1650;team.seasonGames=12;team.seasonWins=8;
     LocalArenaTeamMemberState m;m.guid=1;m.personalRating=1580;m.seasonGames=10;m.seasonWins=7;team.members={m};
     assert(h.arenaTeams.restore(8,{team}));h.refreshPlayers();
     assert(guestRealm.requestInspect(1));h.now+=1;h.receive();deliver(g,only(g.socket,Message::InspectReply));
     const auto honor=guestRealm.inspectView(1);assert(honor&&honor->honorByte==uint8_t(300)&&honor->todayKills==5&&!honor->yesterdayKills&&honor->lifetimeKills==42);
     assert(honor->arenaTeams.size()==1&&honor->arenaTeams[0].slot==1&&honor->arenaTeams[0].teamId==7&&honor->arenaTeams[0].rating==1650&&
            honor->arenaTeams[0].seasonGames==12&&honor->arenaTeams[0].seasonWins==8&&honor->arenaTeams[0].playerGames==10&&honor->arenaTeams[0].personalRating==1580);
     h.self.honorKillDay=day-1;h.refreshPlayers();assert(guestRealm.requestInspect(1));h.now+=1;h.receive();
     auto yesterday=only(g.socket,Message::InspectReply);deliver(g,yesterday);
     assert(guestRealm.inspectView(1)->yesterdayKills==5&&!guestRealm.inspectView(1)->todayKills);
     // A forged team (more wins than games) is refused: the last byte pair of the record is the personal rating, the
     // season wins sit 12 bytes before it.
     assert(guestRealm.requestInspect(1));h.now+=1;h.receive();auto badTeam=only(g.socket,Message::InspectReply);
     const auto rev=guestRealm.inspectRevision();const size_t wins=badTeam.size()-12;badTeam[wins]=0xff;deliver(g,badTeam);
     assert(guestRealm.inspectRevision()==rev);
     h.self.honorPoints=0;h.self.lifetimeHonorableKills=0;h.self.todayHonorableKills=0;h.self.honorKillDay=0;assert(h.arenaTeams.restore(1,{}));h.refreshPlayers();
     g.inspectRequestGuid=0;}
    // Beyond INSPECT_DISTANCE the realm answers with a refusal.
    h.self.x=40;h.refreshPlayers();const auto refusedFrom=guestRealm.inspectRevision();assert(guestRealm.requestInspect(1));h.now+=1;h.receive();deliver(g,only(g.socket,Message::InspectReply));
    assert(!guestRealm.inspectView(1)&&guestRealm.inspectRevision()==refusedFrom+1);
    // The host's own console asks its authority directly.
    h.self.x=0;h.refreshPlayers();assert(hostRealm.requestInspect(2)&&hostRealm.inspectView(2)&&hostRealm.inspectView(2)->groupCount==1);
    // A malformed reply (a rank beyond 5) is refused.
    assert(guestRealm.requestInspect(1));h.now+=1;h.receive();auto forged=only(g.socket,Message::InspectReply);
    forged[HeaderSize+4+8+1+8+4+1+1+1+4]=9;deliver(g,forged);assert(!guestRealm.inspectView(1));

    // UnitMovement: the host character swims forward, pitched down (MSG_MOVE_START_SWIM / MSG_MOVE_SET_PITCH as the guest's
    // client receives them), at the base speeds of an unmodified character.
    assert(std::strstr(kLanMessageMirror[size_t(Message::UnitMovement)-1].opcodes,"MSG_MOVE_JUMP"));
    h.self.moveFlags=kLocalMoveForward|kLocalMoveSwimming;h.self.movePitch=-0.4f;h.self.jumpSerial=0;h.refreshPlayers();
    h.sendUnitMovement(h.peers[0]);const auto swimming=only(g.socket,Message::UnitMovement);deliver(g,swimming);
    {const auto* m=guestRealm.unitMovement(1);assert(m&&m->flags==(kLocalMoveForward|kLocalMoveSwimming)&&std::abs(m->pitch+0.4f)<1e-6f&&
        m->speeds==kLocalBaseMoveSpeeds&&!m->jumpSerial);}
    const auto movementRevision=guestRealm.unitMovementRevision();
    deliver(g,swimming);assert(guestRealm.unitMovementRevision()==movementRevision); // a replayed tick changes nothing
    // A jump (MSG_MOVE_JUMP: the count and the fall), and the authority's own bits: a root (MSG_MOVE_ROOT) from a stun, the
    // feather fall of a Slow Fall-like buff are the host's, never the client's.
    h.self.moveFlags=kLocalMoveForward|kLocalMoveFalling;h.self.jumpSerial=1;h.refreshPlayers();h.sendUnitMovement(h.peers[0]);
    deliver(g,only(g.socket,Message::UnitMovement));
    {const auto* m=guestRealm.unitMovement(1);assert(m&&m->jumpSerial==1&&(m->flags&kLocalMoveFalling)&&!m->pitch);}
    // Flying needs CAN_FLY (a flying mount where flight is allowed): the authority drops a reported flight without it.
    h.self.moveFlags=kLocalMoveFlying|kLocalMoveAscending;h.refreshPlayers();h.sendUnitMovement(h.peers[0]);deliver(g,only(g.socket,Message::UnitMovement));
    {const auto* m=guestRealm.unitMovement(1);assert(m&&m->flags==kLocalMoveAscending);}
    // Back to the default (standing, base speeds, the jump count reset): an empty tick clears the guest's view.
    h.self.moveFlags=0;h.self.jumpSerial=0;h.self.movePitch=0;h.refreshPlayers();h.sendUnitMovement(h.peers[0]);
    deliver(g,only(g.socket,Message::UnitMovement));assert(!guestRealm.unitMovement(1));
    // The guest's own report (MovementReport beside its Position): its input flags, pitch and jumps reach the host's record
    // and the host's own view; a report claiming an authority bit (MOVEMENTFLAG_ROOT), an impossible pitch, another position
    // revision or a replayed datagram is refused whole.
    const auto report=[&](uint32_t flags,float pitch,uint8_t jumps,uint32_t revision){
        Writer w;w.u32(revision);w.u32(g.self.mapId);w.u32(g.self.instanceId);w.u32(flags);w.f32(pitch);w.u8(jumps);
        g.send(Message::MovementReport,g.session,w,g.host);h.receive();};
    const auto heldAt=h.findSaved(2)->player.positionRevision;
    report(kLocalMoveForward|kLocalMoveWalking,0,3,heldAt);
    assert(h.findSaved(2)->player.moveFlags==(kLocalMoveForward|kLocalMoveWalking)&&h.findSaved(2)->player.jumpSerial==3);
    report(kLocalMoveForward|kLocalMoveRoot,0,4,heldAt);assert(h.findSaved(2)->player.jumpSerial==3);
    report(kLocalMoveSwimming,2.f,4,heldAt);assert(h.findSaved(2)->player.jumpSerial==3); // a pitch past straight up
    report(kLocalMoveSwimming,0,4,heldAt+1);assert(h.findSaved(2)->player.jumpSerial==3); // a stale place
    {Writer w;w.u32(heldAt);w.u32(g.self.mapId);w.u32(g.self.instanceId);w.u32(0);w.f32(0);w.u8(9);
     Reader r(w.bytes.data(),w.bytes.size());h.handleHost(Message::MovementReport,r,h.peers[0].address,h.peers[0].session,h.peers[0].movementReportSequence);
     assert(h.findSaved(2)->player.jumpSerial==3);} // a replayed sequence
    h.refreshPlayers();h.unitMovementRefreshed=-1;h.refreshOwnUnitMovement();
    {const auto* m=hostRealm.unitMovement(2);assert(m&&m->flags==(kLocalMoveForward|kLocalMoveWalking)&&m->jumpSerial==3);}
    // Forged and foreign pages: flying without CAN_FLY, a speed equal to the base sent as a change, a page for another
    // position revision, a stale tick, a page of an incomplete tick; a complete two-page tick commits.
    const auto page=[&](uint32_t tick,uint8_t index,uint8_t pages,uint32_t revision,const std::vector<LocalUnitMovement>& rows){
        Writer w;w.u32(tick);w.u8(index);w.u8(pages);w.u32(g.self.mapId);w.u32(g.self.instanceId);w.u32(revision);w.u8(uint8_t(rows.size()));
        for(const auto& m:rows)writeUnitMovement(w,m);
        Reader r(w.bytes.data(),w.bytes.size());g.receiveUnitMovement(r);};
    LocalUnitMovement walker;walker.guid=77;walker.flags=kLocalMoveWalking;walker.speeds[kLocalMoveWalk]=1.25f;
    LocalUnitMovement flier=walker;flier.guid=78;flier.flags=kLocalMoveFlying;
    const auto before2=guestRealm.unitMovementRevision();const auto t=g.unitMovementSequence;
    page(t+1,0,1,g.self.positionRevision,{walker,flier});assert(guestRealm.unitMovementRevision()==before2&&!guestRealm.unitMovement(77));
    {Writer w;w.u32(t+1);w.u8(0);w.u8(1);w.u32(g.self.mapId);w.u32(g.self.instanceId);w.u32(g.self.positionRevision);w.u8(1);
     w.u64(79);w.u32(kLocalMoveWalking);w.u16(1);w.f32(kLocalBaseMoveSpeeds[kLocalMoveWalk]);w.u8(0);
     Reader r(w.bytes.data(),w.bytes.size());g.receiveUnitMovement(r);assert(!guestRealm.unitMovement(79));}
    page(t+1,0,1,g.self.positionRevision+1,{walker});assert(!guestRealm.unitMovement(77));
    page(t+2,0,2,g.self.positionRevision,{walker});assert(!guestRealm.unitMovement(77));
    auto rooted=walker;rooted.guid=80;rooted.flags=kLocalMoveRoot;
    page(t+2,1,2,g.self.positionRevision,{rooted});
    assert(guestRealm.unitMovement(77)&&guestRealm.unitMovement(77)->speeds[kLocalMoveWalk]==1.25f&&guestRealm.unitMovement(80)&&
           guestRealm.unitMovementRevision()==before2+1);
    page(t+1,0,1,g.self.positionRevision,{});assert(guestRealm.unitMovement(77)); // stale
    g.now+=2.5;assert(!guestRealm.unitMovement(77));g.now-=2.5; // a view older than two seconds is no view
    // A creature's spline state (LocalGameplay::npcMovementView): SET_RUN's walk, SET_MOVEMENT_SPEED's run rate, a character's
    // 50 % snare on every speed, SET_ROOT; a corpse has none.
    {LocalRealmNpc n;n.guid=0xF130000000000001ULL;n.entry=0;n.health=n.maxHealth=10;n.npcWalking=true;n.npcRunSpeedRate=2.f;
     LocalNpcSnare snare;snare.spellId=116;snare.remainingMs=1000;snare.percent=50;n.snares.push_back(snare);
     auto m=h.gameplay.npcMovementView(n);
     assert(m.flags==kLocalMoveWalking&&std::abs(m.speeds[kLocalMoveRun]-7.f)<1e-4f&&std::abs(m.speeds[kLocalMoveWalk]-1.25f)<1e-4f&&
            std::abs(m.speeds[kLocalMoveRunBack]-2.25f)<1e-4f&&m.speeds[kLocalMoveTurnRate]==kLocalBaseMoveSpeeds[kLocalMoveTurnRate]);
     n.npcRooted=true;assert(h.gameplay.npcMovementView(n).flags&kLocalMoveRoot);
     n.dead=true;assert(h.gameplay.npcMovementView(n).isDefault()||!h.gameplay.npcMovementView(n).flags);}
    // P20 a script's held movement flags (SmartAI SET_FLY's SetCanFly / SetDisableGravity, SET_SWIM, SET_HOVER): the
    // creature's spline state (SMSG_SPLINE_MOVE_SET_FLYING / GRAVITY_DISABLE / SET_HOVER / START_SWIM) or, on a creature a
    // character's client controls, its SMSG_MOVE_GRAVITY_DISABLE and the others' MSG_MOVE_GRAVITY_CHNG - one UnitMovement
    // record either way; Creature::UpdateMovementFlags at a relocation keeps only a set CAN_FLY / DISABLE_GRAVITY in the
    // air and a set HOVER on the ground.
    {LocalRealmNpc n;n.guid=0xF130000000000003ULL;n.entry=0;n.health=n.maxHealth=10;
     n.npcScriptMoveMask=n.npcScriptMoveFlags=kLocalMoveCanFly|kLocalMoveDisableGravity|kLocalMoveHover;
     auto m=h.gameplay.npcMovementView(n);
     assert(m.flags==(kLocalMoveCanFly|kLocalMoveDisableGravity|kLocalMoveHover)&&validLocalUnitMovement(m));
     n.npcPossessedBy=2;n.vehicleId=0x40000000u;assert(h.gameplay.npcMovementView(n).flags==m.flags); // client-controlled: the same record
     n.npcScriptMoveFlags=kLocalMoveHover; // SET_FLY 0 0 0: SetCanFly(false), SetDisableGravity(false) - GRAVITY_ENABLE
     assert(h.gameplay.npcMovementView(n).flags==kLocalMoveHover);
     n.npcScriptMoveMask=n.npcScriptMoveFlags=kLocalMoveSwimming;assert(h.gameplay.npcMovementView(n).flags==kLocalMoveSwimming);
     Writer w;writeUnitMovement(w,m);Reader r(w.bytes.data(),w.bytes.size());LocalUnitMovement back;
     assert(readUnitMovement(r,back)&&back==m&&(back.flags&kLocalMoveDisableGravity));
     const uint32_t all=kLocalMoveCanFly|kLocalMoveDisableGravity|kLocalMoveHover|kLocalMoveSwimming;
     assert(localScriptMoveAfterRelocation(all,true)==(kLocalMoveCanFly|kLocalMoveDisableGravity));
     assert(localScriptMoveAfterRelocation(all,false)==kLocalMoveHover);
     assert(!localScriptMoveAfterRelocation(kLocalMoveSwimming,false)&&!localScriptMoveAfterRelocation(0,true));
     const char* row=kLanMessageMirror[size_t(Message::UnitMovement)-1].opcodes;
     assert(std::strstr(row,"SMSG_MOVE_GRAVITY_DISABLE")&&std::strstr(row,"SMSG_MOVE_GRAVITY_ENABLE")&&std::strstr(row,"MSG_MOVE_GRAVITY_CHNG"));}
    // P20 LAN273 a creature's whole cast on the NPC snapshot (SMSG_SPELL_START / MSG_CHANNEL_START / SMSG_SPELL_DELAYED: spell,
    // target, time left, channel and missile flags) and Spell::SendInterrupted's counter and spell (SMSG_SPELL_FAILED_OTHER).
    {auto content=rewardContent();LocalSpellDefinition bolt;bolt.id=133;bolt.name="Fireball";content->spells.push_back(bolt);
     std::sort(content->spells.begin(),content->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
     auto n=rewardNpc(0xF130000000000000ULL|10u);n.hostile=false;n.level=10;n.playerThreat.viewerGuid=2;n.npcCastingSpellId=133;n.npcCastTargetGuid=1;n.npcCastRemainingMs=1500;n.npcCastFailSerial=3;n.npcCastFailSpell=1;
     Writer w;writeNpc(w,n);assert(w.bytes.size()<=NpcWireBytes);
     {Reader r(w.bytes.data(),w.bytes.size());const auto d=readNpc(r,*content);
      assert(r.valid&&r.done()&&d.npcCastingSpellId==133&&d.npcCastTargetGuid==1&&d.npcCastRemainingMs==1500&&!d.npcChanneling&&
             !d.npcSpellLaunched&&d.npcCastFailSerial==3&&d.npcCastFailSpell==1);}
     auto c=n;c.npcChanneling=true;c.npcChannelRemainingMs=4000;Writer cw;writeNpc(cw,c);
     {Reader r(cw.bytes.data(),cw.bytes.size());const auto d=readNpc(r,*content);
      assert(r.valid&&d.npcChanneling&&d.npcChannelRemainingMs==4000&&d.npcCastingSpellId==133);}
     auto l=n;l.npcSpellLaunched=true;Writer lw;writeNpc(lw,l);
     {Reader r(lw.bytes.data(),lw.bytes.size());const auto d=readNpc(r,*content);assert(r.valid&&d.npcSpellLaunched&&!d.npcChanneling);}
     auto dead=n;dead.dead=true;dead.health=0;Writer dw;writeNpc(dw,dead); // a corpse casts nothing; its last interrupt stays
     {Reader r(dw.bytes.data(),dw.bytes.size());const auto d=readNpc(r,*content);assert(r.valid&&!d.npcCastingSpellId&&d.npcCastFailSerial==3);}
     const auto forged=[&](size_t fromEnd,uint8_t value){auto bytes=w.bytes;bytes[bytes.size()-fromEnd]=value;
         Reader r(bytes.data(),bytes.size());(void)readNpc(r,*content);return !r.valid;};
     assert(forged(6,3)); // both flags
     assert(forged(4,9)); // an interrupt of a spell no content knows
     // The wire format is big endian. Spell 1 is present in rewardContent.
     // Test that legal change, then check both unknown low and high bytes.
     auto castId=[&](uint32_t id) {
         auto bytes=w.bytes;
         Writer field;field.u32(id);
         assert(bytes.size()>=22);
         std::copy(field.bytes.begin(),field.bytes.end(),bytes.end()-22);
         Reader r(bytes.data(),bytes.size());const auto d=readNpc(r,*content);
         return r.valid && r.done() && d.npcCastingSpellId==id;
     };
     assert(castId(1) && castId(133));
     assert(!content->spell(134) && !content->spell(0x01000085));
     assert(forged(19,0x86) && forged(22,1));
     auto none=n;none.npcCastingSpellId=0;none.npcCastFailSerial=1;none.npcCastFailSpell=0;Writer nw;writeNpc(nw,none);
     {Reader r(nw.bytes.data(),nw.bytes.size());(void)readNpc(r,*content);assert(!r.valid);} // a counter without its spell
     const char* row=kLanMessageMirror[size_t(Message::Npcs)-1].opcodes;
     assert(std::strstr(row,"SMSG_SPELL_FAILED_OTHER:creatures")&&!std::strstr(row,"~SMSG_SPELL_FAILED_OTHER"));}
    // P20 a creature's swim state from the host's liquid (Creature::UpdateMovementFlags with GridTerrainData::GetLiquidData:
    // SMSG_SPLINE_MOVE_START_SWIM / STOP_SWIM) and its WATER_WALK / FEATHER_FALL / HOVER auras (SMSG_SPLINE_MOVE_WATER_WALK /
    // LAND_WALK, FEATHER_FALL / NORMAL_FALL, SET_HOVER), carried by UnitMovement to a guest.
    {assert(localGridLiquidData(10.f,0.f,2.f,kLocalCollisionHeight,1).status==kLocalLiquidUnderWater);
     assert(localGridLiquidData(10.f,0.f,9.f,kLocalCollisionHeight,1).status==kLocalLiquidInWater);
     assert(localGridLiquidData(10.f,0.f,10.05f,kLocalCollisionHeight,1).status==kLocalLiquidWaterWalk);
     assert(localGridLiquidData(10.f,0.f,12.f,kLocalCollisionHeight,1).status==kLocalLiquidAboveWater);
     assert(localGridLiquidData(-1.f,0.f,0.f,kLocalCollisionHeight,1).status==kLocalLiquidNoWater); // liquid under the ground
     assert(localGridLiquidData(10.f,0.f,-0.5f,kLocalCollisionHeight,1).status==kLocalLiquidNoWater); // below the ground
     auto content=std::make_shared<LocalWorldContent>();
     LocalSpellDefinition walk;walk.id=546;walk.buffWaterWalk=true;LocalSpellDefinition fall;fall.id=130;fall.buffFeatherFall=true;
     content->spells={fall,walk};
     LocalGameplay pool;pool.useContent(content);
     float level=10.f;
     pool.setLiquidSampler([&](uint32_t,float,float,float z,float height){return localGridLiquidData(level,0.f,z,height,1);});
     LocalRealmNpc n;n.guid=0xF130000000000002ULL;n.entry=0;n.health=n.maxHealth=10;n.z=2.f;
     assert(pool.npcMovementView(n).flags==kLocalMoveSwimming); // under the surface
     n.z=9.f;assert(pool.npcMovementView(n).flags==kLocalMoveSwimming); // in water deeper than 0.75 x the body
     level=1.f;n.z=0.f;assert(!pool.npcMovementView(n).flags); // shallow water: wading, not swimming
     level=10.f;n.z=12.f;assert(!pool.npcMovementView(n).flags); // above the surface
     n.z=2.f;n.dead=true;assert(pool.npcMovementView(n).isDefault()); // a corpse
     n.dead=false;n.z=12.f;
     LocalNpcBuff b;b.spellId=546;b.remainingMs=5000;n.npcBuffs.push_back(b);
     assert(pool.npcMovementView(n).flags==kLocalMoveWaterWalking);
     b.spellId=130;n.npcBuffs.push_back(b);
     assert(pool.npcMovementView(n).flags==(kLocalMoveWaterWalking|kLocalMoveFeatherFall));
     n.npcBuffs[0].remainingMs=0;assert(pool.npcMovementView(n).flags==kLocalMoveFeatherFall); // the aura ran out: LAND_WALK
     // ... and the guest takes the creature's swim and fall state as it does the rest (UnitMovement).
     n.z=2.f;n.npcBuffs.clear();auto view=pool.npcMovementView(n);assert(view.flags==kLocalMoveSwimming&&validLocalUnitMovement(view));
     Writer w;writeUnitMovement(w,view);Reader r(w.bytes.data(),w.bytes.size());LocalUnitMovement back;
     assert(readUnitMovement(r,back)&&back==view);}
    // InspectAchievementsRequest / Reply (CMSG_QUERY_INSPECT_ACHIEVEMENTS / SMSG_RESPOND_INSPECT_ACHIEVEMENTS): the host
    // character's earned achievements and criteria progress reach the guest in pages, committed once all arrived.
    {const size_t n=std::min<size_t>(400,std::size(kLocalAchievements));std::vector<LocalAchievementEarned> earned;
     for(size_t i=0;i<n;++i)earned.push_back({kLocalAchievements[i].id,uint32_t(1700000000+i)});
     h.self.achievementsEarned=earned;h.self.achievementProgress={{5,3,1700000000}};
     h.findSaved(1)->player.achievementsEarned=earned;h.findSaved(1)->player.achievementProgress=h.self.achievementProgress;
     h.self.x=0;h.findSaved(1)->player.x=0;h.refreshPlayers();h.now+=1;
     assert(guestRealm.requestInspectAchievements(1));const auto rev=guestRealm.inspectAchievementsRevision();h.receive();
     std::vector<std::vector<uint8_t>> pages;for(auto& p:drain(g.socket))if(typeOf(p)==Message::InspectAchievementsReply)pages.push_back(p);
     const size_t expected=(2+n*8+2+12+ProgressChunkBytes-1)/ProgressChunkBytes;assert(pages.size()==expected&&expected>=2);
     for(size_t i=0;i+1<pages.size();++i){deliver(g,pages[i]);assert(guestRealm.inspectAchievementsRevision()==rev);}
     deliver(g,pages.front()); // a replayed page changes nothing
     deliver(g,pages.back());assert(guestRealm.inspectAchievementsRevision()==rev+1);
     const auto* view=guestRealm.inspectAchievements(1);
     assert(view&&view->earned==earned&&view->progress.size()==1&&view->progress[0].counter==3);
     deliver(g,pages.back());assert(guestRealm.inspectAchievementsRevision()==rev+1); // no open request
     // Beyond INSPECT_DISTANCE: the refusal clears the view.
     h.self.x=40;h.findSaved(1)->player.x=40;h.refreshPlayers();h.now+=1;assert(guestRealm.requestInspectAchievements(1));h.receive();
     deliver(g,only(g.socket,Message::InspectAchievementsReply));assert(!guestRealm.inspectAchievements(1)&&guestRealm.inspectAchievementsRevision()==rev+2);
     // A page whose stated length disagrees with its bytes is refused.
     h.self.x=0;h.findSaved(1)->player.x=0;h.refreshPlayers();h.now+=1;assert(guestRealm.requestInspectAchievements(1));h.receive();
     for(auto& p:drain(g.socket))if(typeOf(p)==Message::InspectAchievementsReply){
         std::vector<uint8_t> payload(p.begin()+HeaderSize,p.end()-1);Reader r(payload.data(),payload.size());g.receiveInspectAchievementsReply(r);}
     assert(guestRealm.inspectAchievementsRevision()==rev+2);
     // The host's own console answers itself at once.
     assert(hostRealm.requestInspectAchievements(2)&&hostRealm.inspectAchievements(2));}
    // QuestPushResults: HandleQuestPushResult relays a member's answer to the sharer - the guest declines the host's quest
    // (the host's own console takes it), the host declines the guest's (the guest takes it once, from the repeated datagram).
    assert(std::strstr(kLanMessageMirror[size_t(Message::QuestPushResults)-1].opcodes,"MSG_QUEST_PUSH_RESULT"));
    {std::string result;auto& member=h.saved[1].player;member.questShareId=33;member.questShareFrom=1;
     assert(h.runCommand(member,{LocalAction::QuestShareAnswer,0,33,0},result)&&!member.questShareId);
     const auto atHost=hostRealm.takeQuestPushResults();assert(atHost.size()==1&&atHost[0].member==2&&atHost[0].quest==33&&atHost[0].message==3);
     assert(hostRealm.takeQuestPushResults().empty());
     h.sendQuestPushResults(h.peers[0]);assert(drain(g.socket).empty()); // the guest shared nothing
     // No open share: nothing is relayed.
     assert(!h.runCommand(member,{LocalAction::QuestShareAnswer,0,33,0},result));assert(hostRealm.takeQuestPushResults().empty());
     h.self.questShareId=34;h.self.questShareFrom=2;assert(h.runCommand(h.self,{LocalAction::QuestShareAnswer,0,34,0},result));
     h.sendQuestPushResults(h.peers[0]);const auto push=only(g.socket,Message::QuestPushResults);deliver(g,push);
     const auto atGuest=guestRealm.takeQuestPushResults();assert(atGuest.size()==1&&atGuest[0].sharer==2&&atGuest[0].member==1&&atGuest[0].quest==34&&atGuest[0].message==3);
     deliver(g,push);h.sendQuestPushResults(h.peers[0]);deliver(g,only(g.socket,Message::QuestPushResults));assert(guestRealm.takeQuestPushResults().empty());
     // Malformed: an outcome that is not an answer, or an answer for another sharer, is refused.
     {Writer bad;bad.u8(1);writeQuestPush(bad,{h.questPushSerial+1,2,1,35,5});Reader r(bad.bytes.data(),bad.bytes.size());g.receiveQuestPushResults(r);}
     {Writer bad;bad.u8(1);writeQuestPush(bad,{h.questPushSerial+2,7,1,35,2});Reader r(bad.bytes.data(),bad.bytes.size());g.receiveQuestPushResults(r);}
     assert(guestRealm.takeQuestPushResults().empty());
     h.now+=2.5;h.sendQuestPushResults(h.peers[0]);assert(drain(g.socket).empty());}
    // CalendarPacket RAID_LOCKOUT records (SendCalendarRaidLockout / SendCalendarRaidLockoutUpdated): the guest's first
    // sight only records its binds; a new permanent bind is ADDED (packed now, map, difficulty, seconds to the reset, the
    // instance guid), the extension toggled on the same save UPDATED (old and new seconds one reset period apart), the
    // bind gone REMOVED; a record of an unknown kind is refused.
    assert(std::strstr(kLanMessageMirror[size_t(Message::CalendarPacket)-1].opcodes,"SMSG_CALENDAR_RAID_LOCKOUT_UPDATED"));
    {std::string error;const auto lockRecords=[&]{std::vector<LocalCalendarPacketRecordView> out;
         for(auto& p:drain(g.socket))if(typeOf(p)==Message::CalendarPacket)deliver(g,p);
         for(auto& r:g.calendarRecordsForSelf())if(r.kind>=uint8_t(LocalCalendarPacket::RaidLockoutAdded))out.push_back(r);return out;};
     const auto u32at=[](const std::vector<uint8_t>& b,size_t o){return uint32_t(b[o])|uint32_t(b[o+1])<<8|uint32_t(b[o+2])<<16|uint32_t(b[o+3])<<24;};
     const auto today=uint32_t(LocalRealm::Impl::calendarNow()/86400);assert(today);
     LocalInstanceState naxx;naxx.id=9;naxx.mapId=533;naxx.resetDay=today+3;naxx.difficulty=1;naxx.permanentPlayers={2};
     assert(h.gameplay.restoreInstances({naxx},error));h.calendarRaidLockouts();assert(lockRecords().empty()); // first sight
     assert(h.gameplay.restoreInstances({},error));h.calendarRaidLockouts();
     auto records=lockRecords();assert(records.size()==1&&records[0].kind==uint8_t(LocalCalendarPacket::RaidLockoutRemoved)&&records[0].bytes.size()==20);
     assert(h.gameplay.restoreInstances({naxx},error));h.calendarRaidLockouts();records=lockRecords();
     {const auto& r=records.back();assert(r.kind==uint8_t(LocalCalendarPacket::RaidLockoutAdded)&&r.bytes.size()==24&&u32at(r.bytes,4)==533&&u32at(r.bytes,8)==1&&
         u32at(r.bytes,12)>2*86400&&u32at(r.bytes,12)<=4*86400&&u32at(r.bytes,16)==9&&u32at(r.bytes,20)==(0x1F40u<<16));}
     // The permanent bind reaches the guest's Raid Info rows (the progress block), which SMSG_UPDATE_INSTANCE_OWNERSHIP /
     // SMSG_UPDATE_LAST_INSTANCE present after a far teleport.
     for(int n=0;n<2;++n){h.history(h.peers[0]);h.progress(h.peers[0]);
         for(auto& p:drain(g.socket))if(typeOf(p)==Message::History||typeOf(p)==Message::Progress||typeOf(p)==Message::CalendarPacket)deliver(g,p);}
     {const auto locks=guestRealm.instanceLocks();assert(locks.size()==1&&locks[0].mapId==533&&locks[0].difficulty==1&&locks[0].resetDay==today+3&&!locks[0].extended);}
     const auto rule=localInstanceMapRule(533);assert(rule&&rule->resetDays);
     naxx.extendedPlayers={2};assert(h.gameplay.restoreInstances({naxx},error));h.calendarRaidLockouts();records=lockRecords();
     {const auto& r=records.back();assert(r.kind==uint8_t(LocalCalendarPacket::RaidLockoutUpdated)&&r.bytes.size()==20&&u32at(r.bytes,4)==533&&
         u32at(r.bytes,16)-u32at(r.bytes,12)==rule->resetDays*86400);}
     // A global reset moves the reset day and clears the extension: no record (PlayerUnbindInstanceNotExtended is silent).
     const auto count=g.calendarRecordsForSelf().size();
     naxx.extendedPlayers={};naxx.resetDay=today+3+rule->resetDays;assert(h.gameplay.restoreInstances({naxx},error));h.calendarRaidLockouts();
     assert(lockRecords().size()==records.size()&&g.calendarRecordsForSelf().size()==count);
     // The host's own console reads its records from the same outbox: nothing for the host here.
     for(const auto& r:hostRealm.impl_->calendarRecordsForSelf())assert(r.kind<uint8_t(LocalCalendarPacket::RaidLockoutAdded));
     // Forged: a kind past RaidLockoutUpdated, and a piece claiming more bytes than it carries.
     {Writer w;w.u32(h.calendarSerial+7);w.u8(uint8_t(LocalCalendarPacket::RaidLockoutUpdated)+1);w.u16(4);w.u16(0);w.u16(4);w.u32(0);
      Reader r(w.bytes.data(),w.bytes.size());g.receiveCalendarPacket(r);}
     {Writer w;w.u32(h.calendarSerial+8);w.u8(uint8_t(LocalCalendarPacket::RaidLockoutAdded));w.u16(24);w.u16(0);w.u16(24);w.u32(0);
      Reader r(w.bytes.data(),w.bytes.size());g.receiveCalendarPacket(r);}
     assert(g.calendarRecordsForSelf().size()==count);
     assert(h.gameplay.restoreInstances({},error));}
    // Logout (HandleLogoutRequestOpcode / HandleLogoutCancelOpcode / ShouldLogOut) in the owner's progress block: the guest's
    // client sends LogoutRequest; falling refuses it (LogoutResult 3); a standing character is sat down and held for twenty
    // seconds, a cancel stands it up (LogoutCancelAck), a rested one goes at once (Instant); a forged state is refused.
    assert(std::strstr(kLanMessageMirror[size_t(Message::Progress)-1].opcodes,"SMSG_LOGOUT_CANCEL_ACK"));
    {drain(g.socket);assert(guestRealm.requestLogout());
     assert(!g.pendingCommands.empty()&&g.pendingCommands.back().command.action==LocalAction::LogoutRequest); // the Command to the host
     g.pendingCommands.clear();
     auto& member=h.findSaved(2)->player;std::string result;
     const auto sync=[&]{for(int n=0;n<2;++n){h.history(h.peers[0]);h.progress(h.peers[0]);
         for(auto& p:drain(g.socket))if(typeOf(p)==Message::History||typeOf(p)==Message::Progress)deliver(g,p);}};
     member.moveFlags=kLocalMoveFalling;member.standState=0;
     assert(h.runCommand(member,{LocalAction::LogoutRequest},result)&&member.logoutPhase==kLocalLogoutRefused&&member.logoutResult==3);
     sync();assert(g.self.logoutSerial==member.logoutSerial&&g.self.logoutPhase==kLocalLogoutRefused&&g.self.logoutResult==3);
     member.moveFlags=0;
     assert(h.runCommand(member,{LocalAction::LogoutRequest},result)&&member.logoutPhase==kLocalLogoutCounting&&(member.logoutFlags&kLocalLogoutHeld)&&
            member.standState==1);
     sync();assert(g.self.logoutPhase==kLocalLogoutCounting&&g.self.logoutFlags==kLocalLogoutHeld&&!g.self.logoutResult);
     h.now+=10;h.maintainLogouts();assert(member.logoutPhase==kLocalLogoutCounting);
     assert(h.runCommand(member,{LocalAction::LogoutCancel},result)&&member.logoutPhase==kLocalLogoutCancelled&&!member.logoutFlags&&member.standState==0);
     sync();assert(g.self.logoutPhase==kLocalLogoutCancelled);
     assert(h.runCommand(member,{LocalAction::LogoutRequest},result));const auto counting=member.logoutSerial;
     h.now+=19.9;h.maintainLogouts();assert(member.logoutPhase==kLocalLogoutCounting);
     h.now+=0.2;h.maintainLogouts();assert(member.logoutPhase==kLocalLogoutComplete&&member.logoutSerial==counting);
     sync();assert(g.self.logoutPhase==kLocalLogoutComplete&&g.self.logoutSerial==counting);
     member.restFlags=1;assert(h.runCommand(member,{LocalAction::LogoutRequest},result)&&member.logoutPhase==kLocalLogoutComplete&&
                                (member.logoutFlags&kLocalLogoutInstant));member.restFlags=0;
     // Forged states: held while refused, a phase past cancelled, a result without a refusal.
     for(const auto& bad:std::vector<std::array<uint8_t,3>>{{kLocalLogoutRefused,1,kLocalLogoutHeld},{9,0,0},{kLocalLogoutCounting,2,0}}) {
         Writer w;w.u32(77);w.u8(bad[0]);w.u8(bad[1]);w.u8(bad[2]);Reader r(w.bytes.data(),w.bytes.size());LocalRealmPlayer probe;assert(!readLogout(r,probe));}
     {Writer w;w.u32(77);w.u8(kLocalLogoutCounting);w.u8(0);w.u8(kLocalLogoutHeld);Reader r(w.bytes.data(),w.bytes.size());LocalRealmPlayer probe;assert(readLogout(r,probe));}
     // A new session holds no logout.
     member.logoutPhase=kLocalLogoutNone;member.logoutFlags=member.logoutResult=0;}
    // TicketRequest / TicketPacket (Handlers/TicketHandler.cpp): the guest's CMSG_GMTICKET_* bodies reach the host's queue
    // until acknowledged; the SMSG_GMTICKET_* answers come back once each - create, the ticket's text, an update, a second
    // create refused, the queue status, delete and the empty state; a replayed request changes nothing; forged records refused.
    assert(std::strstr(kLanMessageMirror[size_t(Message::TicketPacket)-1].opcodes,"SMSG_GMTICKET_GETTICKET"));
    {drain(g.socket);drain(h.socket);
     const auto create=[](const std::string& text){LocalCalendarWriter w;w.u32(0);for(int i=0;i<3;++i)w.u32(0);w.str(text);w.u32(1);w.u8(0);w.u32(0);w.u32(0);return w.bytes;};
     const auto text=[](const std::string& s){LocalCalendarWriter w;w.str(s);return w.bytes;};
     const auto u32at=[](const std::vector<uint8_t>& b,size_t o){return uint32_t(b[o])|uint32_t(b[o+1])<<8|uint32_t(b[o+2])<<16|uint32_t(b[o+3])<<24;};
     const auto ask=[&](LocalTicketRequest kind,const std::vector<uint8_t>& body){
         const auto before=g.ticketRecordsForSelf().size();
         assert(guestRealm.ticketRequest(uint8_t(kind),body));g.maintainTickets();h.receive();
         for(auto& p:drain(g.socket))if(typeOf(p)==Message::TicketPacket)deliver(g,p);
         assert(g.ticketPending.empty());auto all=g.ticketRecordsForSelf();return std::vector<LocalCalendarPacketRecordView>(all.begin()+std::ptrdiff_t(before),all.end());};
     auto got=ask(LocalTicketRequest::Create,create("Stuck in Elwynn"));
     assert(got.size()==1&&got[0].kind==uint8_t(LocalTicketPacket::Create)&&u32at(got[0].bytes,0)==2&&h.gmTickets.size()==1&&h.gmTickets[0].player==2);
     got=ask(LocalTicketRequest::GetTicket,{});
     assert(got.size()==1&&got[0].kind==uint8_t(LocalTicketPacket::GetTicket)&&u32at(got[0].bytes,0)==0x06&&u32at(got[0].bytes,4)==h.gmTickets[0].id&&
            std::string(reinterpret_cast<const char*>(got[0].bytes.data()+8))=="Stuck in Elwynn"&&got[0].bytes.size()==8+16+1+12+2);
     got=ask(LocalTicketRequest::UpdateText,text("Still stuck"));assert(got.size()==1&&u32at(got[0].bytes,0)==4&&h.gmTickets[0].message=="Still stuck");
     got=ask(LocalTicketRequest::Create,create("Again"));assert(got.size()==1&&u32at(got[0].bytes,0)==3&&h.gmTickets.size()==1);
     got=ask(LocalTicketRequest::SystemStatus,{});assert(got.size()==1&&got[0].kind==uint8_t(LocalTicketPacket::SystemStatus)&&u32at(got[0].bytes,0)==1);
     got=ask(LocalTicketRequest::Delete,{});
     assert(got.size()==2&&got[0].kind==uint8_t(LocalTicketPacket::DeleteTicket)&&u32at(got[0].bytes,0)==9&&got[1].kind==uint8_t(LocalTicketPacket::GetTicket)&&
            u32at(got[1].bytes,0)==0x0A&&got[1].bytes.size()==4&&h.gmTickets[0].closed);
     got=ask(LocalTicketRequest::Delete,{});assert(got.empty()); // nothing to delete: no answer, the request acknowledged
     // CMSG_GMRESPONSE_RESOLVE (HandleGMResponseResolve) of an open ticket: the survey flag, the deletion, the empty state.
     got=ask(LocalTicketRequest::Create,create("Resolve me"));assert(u32at(got[0].bytes,0)==2);
     got=ask(LocalTicketRequest::Resolve,{});
     assert(got.size()==3&&got[0].kind==uint8_t(LocalTicketPacket::ResponseStatus)&&got[0].bytes.size()==1&&got[0].bytes[0]<=1&&
            got[1].kind==uint8_t(LocalTicketPacket::DeleteTicket)&&u32at(got[2].bytes,0)==0x0A&&h.gmTickets.back().closed);
     // CMSG_COMPLAIN (HandleComplainOpcode): a chat report is answered with ComplainResult 0; a spam type past chat is not.
     {LocalCalendarWriter w;w.u8(1);w.u64(1);w.u32(0);w.u32(0);w.u32(0);w.u32(0);w.str("spam");
      got=ask(LocalTicketRequest::Complain,w.bytes);assert(got.size()==1&&got[0].kind==uint8_t(LocalTicketPacket::ComplainResult)&&got[0].bytes==std::vector<uint8_t>{0});}
     {LocalCalendarWriter w;w.u8(2);w.u64(1);w.u32(0);w.u32(0);w.u32(0);got=ask(LocalTicketRequest::Complain,w.bytes);assert(got.empty());}
     // A replayed request id is acknowledged again, not handled again.
     {Writer w;w.u32(h.ticketLastRequest[2]);w.u8(uint8_t(LocalTicketRequest::Create));const auto body=create("Replay");w.u16(uint16_t(body.size()));for(auto b:body)w.u8(b);
      Reader r(w.bytes.data(),w.bytes.size());h.receiveTicketRequest(h.peers[0],r);assert(h.gmTickets.size()==2);}
     // Forged records: an unknown kind, an acknowledgement carrying bytes.
     const auto count=g.ticketRecordsForSelf().size();
     {Writer w;w.u32(h.ticketSerial+5);w.u32(0);w.u8(8);w.u16(4);w.u32(2);Reader r(w.bytes.data(),w.bytes.size());g.receiveTicketPacket(r);}
     {Writer w;w.u32(0);w.u32(0);w.u8(1);w.u16(4);w.u32(2);Reader r(w.bytes.data(),w.bytes.size());g.receiveTicketPacket(r);}
     assert(g.ticketRecordsForSelf().size()==count);
     // The host's own console asks its queue directly.
     assert(hostRealm.ticketRequest(uint8_t(LocalTicketRequest::Create),create("Host ticket")));
     {const auto own=hostRealm.ticketPackets();assert(!own.empty()&&own.back().kind==uint8_t(LocalTicketPacket::Create)&&u32at(own.back().bytes,0)==2);}}
    // PlayerZones (SocialMgr::GetFriendInfo's zone): the host character's zone reaches the guest of its team and fills the
    // friend row (SMSG_FRIEND_STATUS / SMSG_CONTACT_LIST) and the roster; another team's character sends none; a later
    // snapshot keeps the zone; forged ticks change nothing.
    assert(std::strstr(kLanMessageMirror[size_t(Message::PlayerZones)-1].opcodes,"SMSG_CONTACT_LIST"));
    {drain(g.socket);h.self.race=1;h.self.zoneId=12;h.findSaved(1)->player.race=1;h.findSaved(1)->player.zoneId=12;h.findSaved(2)->player.race=1;g.self.race=1;
     h.refreshPlayers();h.sendPlayerZones(h.peers[0]);const auto zones=only(g.socket,Message::PlayerZones);deliver(g,zones);
     assert(g.playerZones.size()==1&&g.playerZones.at(1)==12&&hostOf().zoneId==12);
     {const auto info=guestRealm.friendInfo("Host");assert(info.status==kLocalFriendStatusOnline&&info.area==12);}
     {auto list=h.players;for(auto& p:list)p.zoneId=0;g.commitPlayers(std::move(list),g.incomingSequence+1);assert(hostOf().zoneId==12);}
     const auto tick=g.playerZoneSequence;
     const auto forge=[&](uint32_t t,const std::vector<std::pair<uint64_t,uint32_t>>& rows){Writer w;w.u32(t);w.u8(uint8_t(rows.size()));
         for(const auto& [guid,zone]:rows){w.u64(guid);w.u32(zone);}Reader r(w.bytes.data(),w.bytes.size());g.receivePlayerZones(r);};
     forge(tick+1,{{1,40},{1,41}});forge(tick+1,{{2,40}});forge(tick+1,{{1,0}});forge(tick+1,{{1,100001}});forge(tick,{{1,40}});
     assert(g.playerZoneSequence==tick&&g.playerZones.at(1)==12);
     forge(tick+1,{});assert(g.playerZones.empty()&&!hostOf().zoneId);
     h.self.race=2;h.findSaved(1)->player.race=2;h.refreshPlayers();h.sendPlayerZones(h.peers[0]);deliver(g,only(g.socket,Message::PlayerZones));
     assert(g.playerZones.empty());
     h.self.race=0;h.findSaved(1)->player.race=0;h.self.zoneId=0;h.findSaved(1)->player.zoneId=0;h.findSaved(2)->player.race=0;g.self.race=0;h.refreshPlayers();}
    // The owner's kill notices in its progress block (SMSG_PVP_CREDIT / SMSG_PARTYKILLLOG): a credit and a party kill reach
    // the guest; the newest eight are kept; forged records are refused whole.
    assert(std::strstr(kLanMessageMirror[size_t(Message::Progress)-1].opcodes,"SMSG_PARTYKILLLOG"));
    {drain(g.socket);auto& member=h.findSaved(2)->player;
     const auto sync=[&]{for(int n=0;n<2;++n){h.history(h.peers[0]);h.progress(h.peers[0]);
         for(auto& p:drain(g.socket))if(typeOf(p)==Message::History||typeOf(p)==Message::Progress)deliver(g,p);}};
     LocalKillRecord credit;credit.kind=kLocalKillPvpCredit;credit.honor=62;credit.victim=1;
     LocalKillRecord kill;kill.kind=kLocalKillPartyKill;kill.killer=2;kill.victim=0xF130000000000005ULL;
     localPushKillRecord(member,credit);localPushKillRecord(member,kill);sync();
     assert(g.self.killLogSerial==member.killLogSerial&&g.self.killLog==member.killLog&&g.self.killLog[6].honor==62&&g.self.killLog[6].victim==1&&
            g.self.killLog[7].kind==kLocalKillPartyKill&&g.self.killLog[7].killer==2&&!g.self.killLog[5].serial);
     for(uint32_t i=1;i<=9;++i){credit.honor=i;localPushKillRecord(member,credit);}
     sync();assert(g.self.killLog==member.killLog&&g.self.killLog[0].honor==2&&g.self.killLog[7].honor==9&&g.self.killLogSerial==11);
     const auto read=[](uint32_t serial,const std::vector<LocalKillRecord>& records){
         Writer w;w.u32(serial);w.u8(uint8_t(records.size()));
         for(const auto& k:records){w.u32(k.serial);w.u8(k.kind);w.u32(k.honor);w.u32(k.rank);w.u64(k.killer);w.u64(k.victim);}
         Reader r(w.bytes.data(),w.bytes.size());LocalRealmPlayer probe;return readKillLog(r,probe)&&r.done();};
     const auto record=[](uint32_t serial,uint8_t kind,uint32_t honor,uint64_t killer,uint64_t victim){
         LocalKillRecord k;k.serial=serial;k.kind=kind;k.honor=honor;k.killer=killer;k.victim=victim;return k;};
     assert(read(5,{record(4,kLocalKillPvpCredit,10,0,0),record(5,kLocalKillPartyKill,0,2,9)}));
     assert(!read(5,{record(5,kLocalKillPartyKill,10,2,9)}));               // a party kill with honour
     assert(!read(5,{record(5,kLocalKillPvpCredit,10,2,9)}));               // a credit naming a killer
     assert(!read(5,{record(6,kLocalKillPvpCredit,10,0,9)}));               // a serial past the log's
     assert(!read(5,{record(5,kLocalKillPvpCredit,1,0,0),record(4,kLocalKillPvpCredit,1,0,0)})); // serials out of order
     assert(!read(5,{record(5,3,0,0,9)}));                                  // an unknown kind
     assert(!read(5,{record(5,kLocalKillPartyKill,0,9,9)}));                // a character killing itself
     assert(!read(0,{record(1,kLocalKillPvpCredit,1,0,0)}));                // records without a serial
     member.killLog={};member.killLogSerial=0;sync();assert(!g.self.killLogSerial);}
    // P20 LAN272 the guest's quest-giver markers read what the authority's gates read (localQuestChainSatisfied): the progress
    // block carries the map's spawn mode and the chain-gated repeatables rewarded once (only those a RewardedRepeatable
    // condition names), the guest keeps the area it reports; the guest's verdict then matches the host's; forged and stale
    // states are refused.
    assert(std::strstr(kLanMessageMirror[size_t(Message::Progress)-1].opcodes,"SMSG_QUESTGIVER_STATUS"));
    {auto& member=h.findSaved(2)->player;
     const auto sync=[&]{for(int n=0;n<2;++n){h.history(h.peers[0]);h.progress(h.peers[0]);
         for(auto& p:drain(g.socket))if(typeOf(p)==Message::History||typeOf(p)==Message::Progress)deliver(g,p);}};
     LocalQuestChainPlayerCondition rewarded;rewarded.kind=LocalQuestChainPlayerConditionKind::RewardedRepeatable;rewarded.id=3785;
     LocalQuestChainPlayerCondition notRewarded=rewarded;notRewarded.id=3629;notRewarded.negated=true;
     LocalQuestChainPlayerCondition heroic;heroic.kind=LocalQuestChainPlayerConditionKind::SpawnMask;heroic.id=10;
     LocalQuestChainPlayerCondition area;area.kind=LocalQuestChainPlayerConditionKind::AreaId;area.id=87;
     std::map<uint32_t,LocalQuestChainGate> gates;
     const auto gateOf=[](std::vector<LocalQuestChainPlayerCondition> conditions){LocalQuestChainGate gate;gate.defined=true;
         LocalQuestChainAlternative alternative;alternative.player=std::move(conditions);gate.alternatives.push_back(alternative);return gate;};
     gates[1928]=gateOf({rewarded});gates[1870]=gateOf({notRewarded,heroic});gates[5553]=gateOf({area,rewarded});
     const auto gated=localRewardedRepeatableGateQuests(gates);assert((gated==std::vector<uint32_t>{3629,3785}));
     for(auto* side:{&h,&g}){side->markerRepeatableIds=gated;side->markerRepeatableContent=&side->gameplay.content();
         side->markerRepeatableGates=side->gameplay.content().questChainGates.size();}
     member.mapSpawnMode=3;member.rewardedRepeatableQuests={1000,3785};member.areaId=87; // the region pass's copy of the report
     guestRealm.setLocalArea(87);sync();
     assert(g.self.mapSpawnMode==3&&(g.self.rewardedRepeatableQuests==std::vector<uint32_t>{3785})&&g.self.areaId==87);
     for(const auto& [id,gate]:gates){LocalQuestDefinition q;q.id=id;q.chainGate=gate;assert(localQuestChainSatisfied(g.self,q)==localQuestChainSatisfied(member,q));}
     {LocalQuestDefinition q;q.chainGate=gates[1870];assert(localQuestChainSatisfied(g.self,q));q.chainGate=gates[5553];assert(localQuestChainSatisfied(g.self,q));}
     // A stale page changes nothing: the page of spawn mode 3 delivered again after the one of spawn mode 1.
     std::vector<std::vector<uint8_t>> old;h.progress(h.peers[0]);for(auto& p:drain(g.socket))if(typeOf(p)==Message::Progress)old.push_back(p);
     member.mapSpawnMode=1;sync();assert(g.self.mapSpawnMode==1&&g.self.areaId==87);
     for(const auto& p:old)deliver(g,p);
     assert(g.self.mapSpawnMode==1);
     const auto read=[&](uint8_t mode,std::vector<uint32_t> ids,uint8_t count){Writer w;w.u8(mode);w.u8(count);for(const auto id:ids)w.u32(id);
         Reader r(w.bytes.data(),w.bytes.size());LocalRealmPlayer probe;return readMarkerState(r,probe,gated)&&r.done();};
     assert(read(1,{3629,3785},2)&&read(0,{},0));
     assert(!read(4,{},0));                 // no such spawn mode
     assert(!read(0,{1000},1));             // a repeatable no gate names
     assert(!read(0,{3785,3629},2));        // out of order
     assert(!read(0,{3785,3785},2));        // twice
     assert(!read(0,{3629,3785,3629},3));   // more than the gates name
     assert(!read(0,{3629},2));             // short
     member.mapSpawnMode=0;member.rewardedRepeatableQuests.clear();member.areaId=0;sync();
     assert(!g.self.mapSpawnMode&&g.self.rewardedRepeatableQuests.empty());}
    // SMSG_SET_FLAT / PCT_SPELL_MODIFIER: the owner's modifier table (Player::AddSpellMod's per-bit totals) from what its
    // progress block carries - here a timed aura's ADD_PCT_MODIFIER SPELLMOD_CASTING_TIME on bit 0 and ADD_FLAT_MODIFIER
    // SPELLMOD_COST on bits 0 and 33, twice held: the totals add, and nothing remains once the aura ends or the owner dies.
    {LocalWorldContent c;LocalSpellDefinition buff;buff.id=90001;buff.spellFamily=3;buff.buffTimedSpellMods=true;
     buff.passiveCastModifiers[0].operation=10;buff.passiveCastModifiers[0].percentage=true;buff.passiveCastModifiers[0].active=true;
     buff.passiveCastModifiers[0].amount=-20;buff.passiveCastModifiers[0].mask={1,0,0};
     buff.passiveCastModifiers[1].operation=14;buff.passiveCastModifiers[1].active=true;buff.passiveCastModifiers[1].amount=-5;
     buff.passiveCastModifiers[1].mask={1,2,0};c.spells.push_back(buff);
     LocalRealmPlayer owner;owner.guid=5;owner.classId=8;owner.level=80;owner.health=owner.maxHealth=100;
     LocalStatAura held;held.spellId=90001;held.remainingMs=5000;owner.statAuras={held,held};
     const auto table=localSpellModTable(owner,c);
     assert(table.size()==3&&table.at({true,10,0})==-40&&table.at({false,14,0})==-10&&table.at({false,14,33})==-10);
     owner.statAuras[0].remainingMs=0;assert(localSpellModTable(owner,c).at({true,10,0})==-20);
     owner.statAuras[1].remainingMs=0;assert(localSpellModTable(owner,c).empty());
     owner.statAuras[1].remainingMs=5000;owner.dead=true;assert(localSpellModTable(owner,c).empty());}
    // ThreatLists (ThreatManager::SendThreatListToClients / SendRemoveToClients / SendClearAllThreatToClients): a creature's
    // whole list reaches the guest, highest first with its victim; a removed entry and a cleared list are gone in the next
    // tick; a list longer than a page joins across pages in page order; the host's own console reads its authority.
    assert(std::strstr(kLanMessageMirror[size_t(Message::ThreatLists)-1].opcodes,"SMSG_HIGHEST_THREAT_UPDATE"));
    {LocalRealmNpc mob;mob.guid=0xF130000000000099ULL;mob.entry=0;mob.health=mob.maxHealth=100;mob.x=3;mob.y=0;mob.z=0;
     const auto setThreat=[&](std::vector<LocalNpcThreat> rows){mob.threat={};for(size_t i=0;i<rows.size();++i)mob.threat[i]=rows[i];};
     setThreat({{1,5000},{2,9000}});mob.targetGuid=2;h.gameplay.setRemoteNpcs({mob});h.self.x=0;h.findSaved(2)->player.x=0;h.refreshPlayers();
     g.self.mapId=h.findSaved(2)->player.mapId;g.self.instanceId=h.findSaved(2)->player.instanceId;g.self.positionRevision=h.findSaved(2)->player.positionRevision;
     drain(g.socket);h.sendThreatLists(h.peers[0]);const auto first=only(g.socket,Message::ThreatLists);deliver(g,first);
     {const auto* list=guestRealm.threatList(mob.guid);assert(list&&list->victim==2&&list->entries.size()==2&&list->entries[0].guid==2&&
         list->entries[0].amount==9000&&list->entries[1].guid==1&&list->entries[1].amount==5000);
      // The host character's standing as the guest's client reads it (UnitDetailedThreatSituation of a party member):
      // not tanking, 5000 / 9000 of the tank's raw threat, within melee reach of the 110 % threshold.
      const auto view=localThreatViewFromList(*list,1,true);
      assert(view.present&&view.status==0&&view.rawBasisPoints==5555&&view.scaledBasisPoints==uint16_t(5000ull*1000000/(9000*110)));
      const auto tank=localThreatViewFromList(*list,2,false);assert(tank.present&&tank.status==3&&tank.scaledBasisPoints==10000);}
     const auto threatRevision=guestRealm.threatListRevision();
     deliver(g,first);assert(guestRealm.threatListRevision()==threatRevision); // a replayed tick changes nothing
     // SMSG_THREAT_REMOVE: the host character leaves the list; SMSG_HIGHEST_THREAT_UPDATE when the victim changes.
     setThreat({{2,9000},{1,12000}});mob.targetGuid=1;h.gameplay.setRemoteNpcs({mob});h.sendThreatLists(h.peers[0]);deliver(g,only(g.socket,Message::ThreatLists));
     assert(guestRealm.threatList(mob.guid)->victim==1&&guestRealm.threatList(mob.guid)->entries[0].guid==1);
     setThreat({{2,9000}});mob.targetGuid=2;h.gameplay.setRemoteNpcs({mob});h.sendThreatLists(h.peers[0]);deliver(g,only(g.socket,Message::ThreatLists));
     assert(guestRealm.threatList(mob.guid)->entries.size()==1&&guestRealm.threatListRevision()==threatRevision+2);
     // The host's own console: its authority's lists, refreshed with the roster.
     h.threatListRefreshed=-1;h.refreshOwnThreatLists();assert(hostRealm.threatList(mob.guid)&&hostRealm.threatList(mob.guid)->entries.size()==1);
     // SMSG_THREAT_CLEAR: an empty list (and a corpse) sends no record.
     setThreat({});h.gameplay.setRemoteNpcs({mob});h.sendThreatLists(h.peers[0]);deliver(g,only(g.socket,Message::ThreatLists));
     assert(!guestRealm.threatList(mob.guid));
     setThreat({{2,1000}});mob.dead=true;h.gameplay.setRemoteNpcs({mob});h.sendThreatLists(h.peers[0]);deliver(g,only(g.socket,Message::ThreatLists));
     assert(!guestRealm.threatList(mob.guid));mob.dead=false;
     // A hundred entries (kLocalMaxNpcThreat) take two pages: the second page alone commits nothing, then the tick joins.
     {std::vector<LocalNpcThreat> rows;for(uint64_t i=0;i<kLocalMaxNpcThreat;++i)rows.push_back({100+i,1000+i});setThreat(rows);}mob.targetGuid=100;
     h.gameplay.setRemoteNpcs({mob});h.sendThreatLists(h.peers[0]);
     std::vector<std::vector<uint8_t>> pages;for(auto& p:drain(g.socket))if(typeOf(p)==Message::ThreatLists)pages.push_back(p);
     assert(pages.size()==2);const auto beforePages=guestRealm.threatListRevision();
     deliver(g,pages[1]);assert(guestRealm.threatListRevision()==beforePages&&!guestRealm.threatList(mob.guid));
     deliver(g,pages[0]);
     {const auto* list=guestRealm.threatList(mob.guid);assert(list&&list->entries.size()==kLocalMaxNpcThreat&&list->victim==100&&
         list->entries.front().guid==100+kLocalMaxNpcThreat-1&&list->entries.back().guid==100);}
     g.now+=2.5;assert(!guestRealm.threatList(mob.guid));g.now-=2.5; // a view older than two seconds is no view
     // Forged and foreign pages change nothing: a victim not on the list, an entry twice, the creature itself on its list,
     // an empty record, a creature split into two runs, another position revision, a stale tick.
     const auto page=[&](uint32_t tick,uint8_t index,uint8_t pageCount,uint32_t revision,const std::vector<std::pair<uint64_t,LocalNpcThreatList>>& rows){
         Writer w;w.u32(tick);w.u8(index);w.u8(pageCount);w.u32(g.self.mapId);w.u32(g.self.instanceId);w.u32(revision);w.u8(uint8_t(rows.size()));
         for(const auto& [npc,list]:rows){w.u64(npc);w.u64(list.victim);w.u8(uint8_t(list.entries.size()));for(const auto& e:list.entries){w.u64(e.guid);w.u64(e.amount);}}
         Reader r(w.bytes.data(),w.bytes.size());g.receiveThreatLists(r);};
     const auto at=g.threatListSequence;const auto kept=guestRealm.threatListRevision();const uint64_t other=0xF1300000000000AAULL;
     page(at+1,0,1,g.self.positionRevision,{{other,{7,{{8,10}}}}});
     page(at+1,0,1,g.self.positionRevision,{{other,{8,{{8,10},{8,20}}}}});
     page(at+1,0,1,g.self.positionRevision,{{other,{0,{{other,10}}}}});
     page(at+1,0,1,g.self.positionRevision,{{other,{0,{}}}});
     page(at+1,0,1,g.self.positionRevision,{{other,{8,{{8,10}}}},{mob.guid,{100,{{100,5}}}},{other,{8,{{9,4}}}}});
     page(at+1,0,1,g.self.positionRevision+1,{{other,{8,{{8,10}}}}});
     assert(guestRealm.threatListRevision()==kept&&!guestRealm.threatList(other)&&g.threatListSequence==at);
     page(at+1,0,1,g.self.positionRevision,{{other,{8,{{8,10},{9,4}}}}});assert(guestRealm.threatList(other)&&guestRealm.threatListRevision()==kept+1);
     page(at,0,1,g.self.positionRevision,{});assert(guestRealm.threatList(other)); // stale
     h.gameplay.setRemoteNpcs({});}
    // CombatLogs (Unit::SendAttackStateUpdate / SendSpellNonMeleeDamageLog / SendSpellMiss / SendPeriodicAuraLog /
    // SendHealSpellLog / SendEnergizeSpellLog to the clients in range): the host character's fight reaches the guest's log,
    // the guest's own hits stay with its melee views, a periodic heal and an energize reach it even on itself, a cast, another
    // map and a fight beyond the visibility distance do not; each row arrives twice and is taken once; forged rows refused.
    assert(std::strstr(kLanMessageMirror[size_t(Message::CombatLogs)-1].opcodes,"SMSG_SPELLNONMELEEDAMAGELOG"));
    {LocalRealmNpc mob;mob.guid=0xF130000000000101ULL;mob.health=mob.maxHealth=100;mob.x=4;mob.y=0;mob.z=0;
     LocalRealmNpc far1=mob,far2=mob;far1.guid=0xF130000000000102ULL;far1.x=5000;far2.guid=0xF130000000000103ULL;far2.x=5003;
     h.gameplay.setRemoteNpcs({mob,far1,far2});h.self.x=0;h.self.resourceType=LocalResourceType::Rage;h.findSaved(2)->player.x=1;h.refreshPlayers();
     const auto& viewer=h.findSaved(2)->player;
     g.self.mapId=viewer.mapId;g.self.instanceId=viewer.instanceId;g.self.positionRevision=viewer.positionRevision;
     using K=LocalCombatEventKind;
     const auto ev=[&](uint64_t seq,K kind,uint64_t source,uint64_t target,uint32_t spell,uint32_t amount,LocalMeleeOutcome outcome=LocalMeleeOutcome::Hit){
         LocalCombatEvent e;e.sequence=seq;e.kind=kind;e.source=source;e.target=target;e.spell=spell;e.effective=amount;e.outcome=outcome;
         e.mapId=viewer.mapId;e.instanceId=viewer.instanceId;return e;};
     std::vector<LocalCombatEvent> events{ev(10,K::PlayerMelee,1,mob.guid,0,120),ev(11,K::NpcMelee,mob.guid,2,0,30),ev(12,K::PeriodicHeal,2,2,139,50),
         ev(13,K::SpellCast,1,mob.guid,133,0),ev(14,K::SpellDamage,1,mob.guid,133,0,LocalMeleeOutcome::Miss),ev(15,K::DirectHeal,1,1,2050,400),
         ev(16,K::ProcPower,1,1,29131,10),ev(17,K::NpcMelee,far1.guid,far2.guid,0,8)};
     events[0].blocked=7;events[0].absorbed=5;events[5].mapId=viewer.mapId+1;
     drain(g.socket);h.sendCombatLogs(h.peers[0],events);const auto logs=only(g.socket,Message::CombatLogs);deliver(g,logs);
     auto rows=guestRealm.takeCombatLogRows();
     assert(rows.size()==4&&rows[0].sequence==10&&rows[1].sequence==12&&rows[2].sequence==14&&rows[3].sequence==16);
     assert(rows[0].kind==K::PlayerMelee&&rows[0].source==1&&rows[0].target==mob.guid&&rows[0].amount==120&&rows[0].blocked==7&&rows[0].absorbed==5&&!rows[0].powerType);
     assert(rows[2].outcome==LocalMeleeOutcome::Miss&&rows[2].spell==133&&rows[3].powerType==uint8_t(LocalResourceType::Rage)&&rows[3].amount==10);
     // Each row goes out in two sends: the second carries them again and the guest takes none twice; the third has nothing.
     h.sendCombatLogs(h.peers[0],events);deliver(g,only(g.socket,Message::CombatLogs));assert(guestRealm.takeCombatLogRows().empty());
     h.sendCombatLogs(h.peers[0],events);
     {const auto left=drain(g.socket);assert(std::none_of(left.begin(),left.end(),[](const auto& p){return typeOf(p)==Message::CombatLogs;}));}
     events.push_back(ev(18,K::SpellDamage,1,mob.guid,133,900,LocalMeleeOutcome::Critical));events.back().killed=true;
     h.sendCombatLogs(h.peers[0],events);deliver(g,only(g.socket,Message::CombatLogs));
     rows=guestRealm.takeCombatLogRows();assert(rows.size()==1&&rows[0].sequence==18&&rows[0].flags==kLocalCombatLogKilled&&rows[0].outcome==LocalMeleeOutcome::Critical);
     deliver(g,logs);assert(guestRealm.takeCombatLogRows().empty()); // a replayed page
     // The host's own console: its own swing stays with its views, the guest's fight is its log.
     {const auto own=h.combatLogRowsFor(h.self,events,0);
      assert(std::none_of(own.begin(),own.end(),[](const LocalCombatLogRow& r){return r.sequence==10||r.sequence==18;})&&
             std::any_of(own.begin(),own.end(),[](const LocalCombatLogRow& r){return r.sequence==11;}));}
     // Forged rows change nothing: the guest's own melee view kind, a cast, a power on a heal, falling sequences, another
     // position revision, a stale row.
     const auto forge=[&](uint32_t revision,std::vector<LocalCombatLogRow> list){
         Writer w;w.u32(g.self.mapId);w.u32(g.self.instanceId);w.u32(revision);w.u8(uint8_t(list.size()));for(const auto& r:list)writeCombatLogRow(w,r);
         Reader r(w.bytes.data(),w.bytes.size());g.receiveCombatLogs(r);};
     const auto row=[](uint64_t seq,K kind,uint64_t source,uint64_t target){LocalCombatLogRow r;r.sequence=seq;r.kind=kind;r.source=source;r.target=target;r.amount=1;return r;};
     const auto latest=g.combatLogLatest;
     forge(g.self.positionRevision,{row(30,K::NpcMelee,mob.guid,2)});
     forge(g.self.positionRevision,{row(30,K::SpellCast,1,mob.guid)});
     {auto r=row(30,K::DirectHeal,1,1);r.powerType=1;forge(g.self.positionRevision,{r});}
     forge(g.self.positionRevision,{row(31,K::PlayerMelee,1,mob.guid),row(30,K::PlayerMelee,1,mob.guid)});
     forge(g.self.positionRevision+1,{row(30,K::PlayerMelee,1,mob.guid)});
     forge(g.self.positionRevision,{row(5,K::PlayerMelee,1,mob.guid)});
     assert(guestRealm.takeCombatLogRows().empty()&&g.combatLogLatest==latest);
     forge(g.self.positionRevision,{row(30,K::PeriodicDamage,1,mob.guid)});rows=guestRealm.takeCombatLogRows();assert(rows.size()==1&&rows[0].sequence==30);
     // P20 LAN272 a creature's cast (its SpellCast phase: SMSG_SPELL_GO) is a row of its own - the unit it named, itself without
     // one; a character's cast and a creature out of range are not; a direct energize is a row as a proc's is; a cast row with
     // an amount, a power or without a caster or a spell is refused.
     assert(std::strstr(kLanMessageMirror[size_t(Message::CombatLogs)-1].opcodes,"SMSG_SPELL_GO:creatures")&&
            std::strstr(kLanMessageMirror[size_t(Message::CombatLogs)-1].opcodes,"SMSG_SPELLENERGIZELOG")&&
            !std::strstr(kLanMessageMirror[size_t(Message::Npcs)-1].opcodes,"SMSG_SPELL_GO"));
     {std::vector<LocalCombatEvent> casts{ev(40,K::SpellCast,mob.guid,2,9053,0),ev(41,K::SpellCast,mob.guid,0,6268,0),ev(42,K::SpellCast,1,mob.guid,133,0),
          ev(43,K::SpellCast,far1.guid,far2.guid,9053,0),ev(44,K::ProcMana,1,2,31818,500)};
      casts[2].actorIsPlayer=true;
      h.peers[0].combatLogSent=h.peers[0].combatLogPrevious=0;drain(g.socket);h.sendCombatLogs(h.peers[0],casts);deliver(g,only(g.socket,Message::CombatLogs));
      rows=guestRealm.takeCombatLogRows();
      assert(rows.size()==3&&rows[0].kind==K::SpellCast&&rows[0].source==mob.guid&&rows[0].target==2&&rows[0].spell==9053&&
             rows[1].target==mob.guid&&rows[1].spell==6268&&rows[2].kind==K::ProcMana&&rows[2].target==2&&rows[2].amount==500);
      const auto cast=[&](uint64_t seq,uint64_t source,uint64_t target,uint32_t spell,uint32_t amount){LocalCombatLogRow r;r.sequence=seq;r.kind=K::SpellCast;
          r.source=source;r.target=target;r.spell=spell;r.amount=amount;return r;};
      const auto latest=g.combatLogLatest;
      forge(g.self.positionRevision,{cast(latest+1,0,mob.guid,9053,0)});
      forge(g.self.positionRevision,{cast(latest+1,mob.guid,mob.guid,0,0)});
      forge(g.self.positionRevision,{cast(latest+1,mob.guid,2,9053,7)});
      {auto r=cast(latest+1,mob.guid,2,9053,0);r.powerType=1;forge(g.self.positionRevision,{r});}
      forge(g.self.positionRevision,{cast(latest-1,mob.guid,2,9053,0)});
      assert(guestRealm.takeCombatLogRows().empty()&&g.combatLogLatest==latest);
      forge(g.self.positionRevision,{cast(latest+1,mob.guid,2,9053,0)});rows=guestRealm.takeCombatLogRows();assert(rows.size()==1&&rows[0].spell==9053);}
     h.gameplay.setRemoteNpcs({});}
    // UnitNotices: SMSG_CANCEL_COMBAT / SMSG_CANCEL_AUTO_REPEAT to the character, SMSG_FISH_ESCAPED to the fisher alone,
    // SMSG_BREAK_TARGET to the others in range, SMSG_CLEAR_TARGET to the enemies in range; forged notices refused.
    assert(std::strstr(kLanMessageMirror[size_t(Message::UnitNotices)-1].opcodes,"SMSG_CLEAR_TARGET"));
    {h.self.race=2;h.findSaved(1)->player.race=2;h.findSaved(2)->player.race=1;h.refreshPlayers();
     const auto& viewer=h.findSaved(2)->player;
     const auto notice=[&](uint64_t seq,uint8_t kind,uint64_t subject,bool broadcast,float x=0){LocalUnitNotice n;n.sequence=seq;n.kind=kind;n.subject=subject;
         n.recipient=broadcast?0:subject;n.mapId=viewer.mapId;n.instanceId=viewer.instanceId;n.x=x;return n;};
     std::vector<LocalUnitNotice> notices{notice(1,kLocalNoticeCancelCombat,2,false),notice(2,kLocalNoticeFishEscaped,1,false),
         notice(3,kLocalNoticeBreakTarget,1,true),notice(4,kLocalNoticeClearTarget,1,true),notice(5,kLocalNoticeBreakTarget,2,true),
         notice(6,kLocalNoticeBreakTarget,1,true,5000),notice(7,kLocalNoticeCancelAutoRepeat,2,false)};
     drain(g.socket);h.sendUnitNotices(h.peers[0],notices);const auto sent=only(g.socket,Message::UnitNotices);deliver(g,sent);
     auto got=guestRealm.takeUnitNotices();
     assert(got.size()==4&&got[0].kind==kLocalNoticeCancelCombat&&got[1].kind==kLocalNoticeBreakTarget&&got[1].subject==1&&
            got[2].kind==kLocalNoticeClearTarget&&got[3].kind==kLocalNoticeCancelAutoRepeat&&got[3].subject==2);
     deliver(g,sent);assert(guestRealm.takeUnitNotices().empty());
     // A friend of the same team gets the BREAK_TARGET but not the CLEAR_TARGET (MessageDistDelivererToHostile).
     h.findSaved(2)->player.race=2;h.refreshPlayers();
     {const auto friendly=h.noticesFor(h.findSaved(2)->player,notices,0);
      assert(std::count_if(friendly.begin(),friendly.end(),[](const LocalUnitNotice& n){return n.kind==kLocalNoticeClearTarget;})==0&&
             std::count_if(friendly.begin(),friendly.end(),[](const LocalUnitNotice& n){return n.kind==kLocalNoticeBreakTarget;})==1);}
     // The host's console takes the fisher's notice; a guest is never told of it.
     {const auto own=h.noticesFor(h.self,notices,0);assert(std::any_of(own.begin(),own.end(),[](const LocalUnitNotice& n){return n.kind==kLocalNoticeFishEscaped;}));}
     // SMSG_ENCHANTMENTLOG (SendMessageToSet with the owner): the guest's own item's log reaches it, a neighbour's too.
     {h.findSaved(2)->player.race=1;h.refreshPlayers();
      std::vector<LocalUnitNotice> logs{notice(40,kLocalNoticeEnchantmentLog,2,true,1),notice(41,kLocalNoticeEnchantmentLog,1,true)};
      logs[0].caster=2;logs[0].item=25;logs[0].enchant=1897;logs[1].caster=0;logs[1].item=2489;logs[1].enchant=241;
      h.peers[0].noticeSent=h.peers[0].noticePrevious=0;h.sendUnitNotices(h.peers[0],logs);deliver(g,only(g.socket,Message::UnitNotices));
      const auto seen=guestRealm.takeUnitNotices();
      assert(seen.size()==2&&seen[0].subject==2&&seen[0].caster==2&&seen[0].item==25&&seen[0].enchant==1897&&seen[1].subject==1&&!seen[1].caster);
      LocalUnitNotice bad=logs[0];bad.enchant=0;assert(!validLocalUnitNotice(bad));
      bad=notices[0];bad.item=25;assert(!validLocalUnitNotice(bad));}
     const auto forge=[&](uint32_t map,std::vector<std::tuple<uint64_t,uint8_t,uint64_t>> list){
         Writer w;w.u32(map);w.u32(g.self.instanceId);w.u32(g.self.positionRevision);w.u8(uint8_t(list.size()));
         for(const auto& [seq,kind,subject]:list){w.u64(seq);w.u8(kind);w.u64(subject);w.u64(0);w.u32(0);w.u32(0);}
         Reader r(w.bytes.data(),w.bytes.size());g.receiveUnitNotices(r);};
     const auto latest=g.noticeLatest;
     forge(g.self.mapId,{{60,kLocalNoticeCancelCombat,1}});      // addressed to another character
     forge(g.self.mapId,{{60,kLocalNoticeBreakTarget,2}});       // a broadcast naming the guest itself
     forge(g.self.mapId,{{60,18,1}});                             // no such notice
     forge(g.self.mapId,{{60,kLocalNoticeEnchantmentLog,1}});    // an enchantment log without item and enchantment
     forge(g.self.mapId+1,{{60,kLocalNoticeBreakTarget,1}});     // another map
     forge(g.self.mapId,{{61,kLocalNoticeBreakTarget,1},{60,kLocalNoticeBreakTarget,1}}); // falling sequences
     forge(g.self.mapId,{{2,kLocalNoticeBreakTarget,1}});        // stale
     assert(guestRealm.takeUnitNotices().empty()&&g.noticeLatest==latest);
     forge(g.self.mapId,{{60,kLocalNoticeFishEscaped,2}});got=guestRealm.takeUnitNotices();assert(got.size()==1&&got[0].kind==kLocalNoticeFishEscaped);}
    // P20 LAN272 SMSG_TRIGGER_MOVIE, SMSG_OVERRIDE_LIGHT and SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT addressed to each character,
    // SMSG_ENVIRONMENTAL_DAMAGE_LOG to the set (the victim too): the guest takes its own, not another's; forged ones refused.
    for(const char* op:{"SMSG_TRIGGER_MOVIE","SMSG_OVERRIDE_LIGHT","SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT","SMSG_ENVIRONMENTAL_DAMAGE_LOG"})
        assert(std::strstr(kLanMessageMirror[size_t(Message::UnitNotices)-1].opcodes,op));
    {const auto& viewer=h.findSaved(2)->player;const uint64_t boss=0xF130000000000201ULL;
     const auto mk=[&](uint64_t seq,uint8_t kind,uint64_t subject,uint64_t recipient,uint32_t item,uint32_t enchant,uint64_t caster=0){
         LocalUnitNotice n;n.sequence=seq;n.kind=kind;n.subject=subject;n.recipient=recipient;n.item=item;n.enchant=enchant;n.caster=caster;
         n.mapId=viewer.mapId;n.instanceId=viewer.instanceId;n.x=viewer.x;n.y=viewer.y;n.z=viewer.z;return n;};
     const auto base=g.noticeLatest+100;
     std::vector<LocalUnitNotice> list{mk(base,kLocalNoticeTriggerMovie,2,2,14,0),mk(base+1,kLocalNoticeOverrideLight,2,2,1824,5000),
         mk(base+2,kLocalNoticeEncounterUnit,boss,2,0,0u|1u<<8),mk(base+3,kLocalNoticeEncounterUnit,2,2,0,7),
         mk(base+4,kLocalNoticeEnvironmentalDamage,2,0,120,2,uint64_t(5)<<32|3),mk(base+5,kLocalNoticeEnvironmentalDamage,1,0,80,1),
         mk(base+6,kLocalNoticeTriggerMovie,1,1,14,0),mk(base+7,kLocalNoticeEncounterUnit,boss,1,0,1)};
     for(const auto& n:list)assert(validLocalUnitNotice(n));
     h.peers[0].noticeSent=h.peers[0].noticePrevious=0;drain(g.socket);h.sendUnitNotices(h.peers[0],list);
     const auto sent=only(g.socket,Message::UnitNotices);deliver(g,sent);
     auto got=guestRealm.takeUnitNotices();
     assert(got.size()==6&&got[0].kind==kLocalNoticeTriggerMovie&&got[0].item==14&&got[0].recipient==2&&
            got[1].item==1824&&got[1].enchant==5000&&got[2].subject==boss&&got[2].enchant==(1u<<8)&&got[3].subject==2&&got[3].enchant==7&&
            got[4].subject==2&&!got[4].recipient&&got[4].item==120&&got[4].enchant==2&&got[4].caster==(uint64_t(5)<<32|3)&&got[5].subject==1);
     deliver(g,sent);assert(guestRealm.takeUnitNotices().empty()); // replayed
     auto bad=list[0];bad.item=0;assert(!validLocalUnitNotice(bad));                     // a movie without its id
     bad=list[1];bad.caster=9;assert(!validLocalUnitNotice(bad));                         // a light with a caster
     bad=list[2];bad.enchant=8;assert(!validLocalUnitNotice(bad));                        // no such frame type
     bad=list[2];bad.subject=2;assert(!validLocalUnitNotice(bad));                        // ENGAGE without its unit
     bad=list[3];bad.subject=boss;assert(!validLocalUnitNotice(bad));                     // REFRESH_FRAMES naming a unit
     bad=list[2];bad.enchant=1u<<24;assert(!validLocalUnitNotice(bad));                   // bits past param2
     bad=list[4];bad.enchant=6;assert(!validLocalUnitNotice(bad));                        // FALL_TO_VOID goes out as FALL
     bad=list[4];bad.recipient=2;assert(!validLocalUnitNotice(bad));                      // the log is the set's, not addressed
     const auto forgeRows=[&](std::vector<LocalUnitNotice> rows){
         Writer w;w.u32(g.self.mapId);w.u32(g.self.instanceId);w.u32(g.self.positionRevision);w.u8(uint8_t(rows.size()));
         for(const auto& n:rows){w.u64(n.sequence);w.u8(n.kind);w.u64(n.subject);w.u64(n.caster);w.u32(n.item);w.u32(n.enchant);}
         Reader r(w.bytes.data(),w.bytes.size());g.receiveUnitNotices(r);};
     const auto latest=g.noticeLatest;
     forgeRows({mk(latest+1,kLocalNoticeTriggerMovie,1,0,14,0)});                // another's movie
     forgeRows({mk(latest+1,kLocalNoticeEncounterUnit,2,0,0,0)});                // ENGAGE naming the guest itself
     forgeRows({mk(latest+1,kLocalNoticeEncounterUnit,boss,0,0,7)});             // REFRESH_FRAMES naming a creature
     forgeRows({mk(latest+1,kLocalNoticeEnvironmentalDamage,2,0,10,9)});         // no such damage type
     forgeRows({mk(latest+1,kLocalNoticeOverrideLight,2,0,1824,700000)});        // a fade past ten minutes
     forgeRows({mk(latest-1,kLocalNoticeTriggerMovie,2,0,14,0)});                // stale
     assert(guestRealm.takeUnitNotices().empty()&&g.noticeLatest==latest);
     forgeRows({mk(latest+1,kLocalNoticeEncounterUnit,boss,0,0,1u|2u<<8)});got=guestRealm.takeUnitNotices();
     assert(got.size()==1&&got[0].subject==boss&&got[0].recipient==2&&got[0].enchant==(1u|2u<<8));}
    // The Dungeon Finder's extras: SMSG_LFG_PARTY_INFO as BuildPartyLockDungeonBlock writes it (no group, no answer) and
    // SMSG_LFG_UPDATE_SEARCH (SendLfgLfrList(false)) at logout.
    {const auto bytes=localLfgPartyInfo({{5,{{1,2}}}});
     assert(bytes.size()==1+8+4+8&&bytes[0]==1&&bytes[1]==5&&bytes[13]==uint8_t(localLfgEntry(1))&&bytes[17]==2);
     assert(validLocalLfgPacket(uint8_t(LocalLfgPacket::PartyInfo))&&validLocalLfgPacket(uint8_t(LocalLfgPacket::UpdateSearch))&&
            !validLocalLfgPacket(uint8_t(LocalLfgPacket::UpdateSearch)+1));
     auto& member=h.findSaved(2)->player;std::string result;
     assert(h.executeLfg(member,{LocalAction::LfgPartyLockInfo},result));
     const auto has=[&](LocalLfgPacket kind){const auto& box=h.lfgOutbox[2];return std::any_of(box.begin(),box.end(),[&](const auto& r){return r.kind==uint8_t(kind);});};
     assert(!has(LocalLfgPacket::PartyInfo));
     h.lfgLogout(member);assert(has(LocalLfgPacket::UpdateSearch));
     for(const auto& r:h.lfgOutbox[2])if(r.kind==uint8_t(LocalLfgPacket::UpdateSearch))assert(r.bytes==std::vector<uint8_t>{0});}
    // P20 LAN269 the loot window. A guest kills a creature alone (Unit::Kill's SMSG_LOOT_LIST to the set), opens the corpse
    // (CMSG_LOOT -> LootWindow: SMSG_LOOT_RESPONSE), takes its item (CMSG_AUTOSTORE_LOOT_ITEM -> SMSG_LOOT_REMOVED) and its
    // coin (CMSG_LOOT_MONEY -> SMSG_LOOT_MONEY_NOTIFY notice, SMSG_LOOT_CLEAR_MONEY) and releases it
    // (SMSG_LOOT_RELEASE_RESPONSE); stale, foreign and malformed windows, commands and notices are refused.
    assert(std::strstr(kLanMessageMirror[size_t(Message::LootWindow)-1].opcodes,"SMSG_LOOT_RESPONSE"));
    assert(std::strstr(kLanMessageMirror[size_t(Message::UnitNotices)-1].opcodes,"SMSG_LOOT_MONEY_NOTIFY"));
    {constexpr uint64_t corpse=0xf13000000000000aULL;
     char lootTemp[]="/tmp/wowps-lan-loot-XXXXXX";const auto* lootDir=mkdtemp(lootTemp);assert(lootDir);
     LocalRealm hostLoot,guestLoot;auto& lh=*hostLoot.impl_;auto& lg=*guestLoot.impl_;
     lh.state=LocalRealmState::Hosting;lg.state=LocalRealmState::Connected;lh.realmId=lg.realmId=124;lh.directory=lootDir;
     lh.self=rewardPlayer(1);lg.self=rewardPlayer(2);
     lh.gameplay.useContent(rewardContent());lg.gameplay.useContent(rewardContent());lh.gameplay.tick(0,{});lg.gameplay.tick(0,{});
     lh.saved={{{1,11},lh.self},{{2,22},lg.self}};
     assert(lh.openSocket(0)&&lg.openSocket(0));lg.host=loopback(lh.port);lg.session=654;
     LocalRealm::Impl::Peer lp;lp.guid=2;lp.identity={2,22};lp.address=loopback(lg.port);lp.session=lg.session;lp.loading=false;lh.peers.push_back(lp);
     lh.refreshPlayers();lg.players=lh.players;
     const auto receiveGuest=[&]{for(const auto& p:drain(lg.socket))deliver(lg,p);};
     lh.history(lh.peers[0]);receiveGuest();
     auto* member=&lh.saved[1].player;
     rewardKill(lh.gameplay,*member,lh.activePlayers(),rewardNpc(corpse,2));
     const auto corpseState=[&]()->const LocalRealmNpc&{return lh.gameplay.npcs()[0];};
     assert(corpseState().lootOwner==2&&corpseState().lootable&&!corpseState().lootOpened);
     const uint32_t coin=corpseState().lootMoney;assert(coin);
     {const auto notices=lh.gameplay.unitNotices();   // SMSG_LOOT_LIST (uint8 0, uint8 0) to the killer's set
      assert(std::any_of(notices.begin(),notices.end(),[&](const LocalUnitNotice& n){return n.kind==kLocalNoticeLootListSolo&&n.subject==corpse&&!n.recipient&&!n.caster;}));}
     // Another character may not open a corpse reserved for the guest; nobody takes from a window it never opened.
     std::string why;
     assert(!lh.runCommand(lh.self,{LocalAction::LootOpen,corpse,0},why)&&why=="Loot is reserved for another player");
     assert(!lh.runCommand(*member,{LocalAction::LootItem,corpse,0},why)&&why=="That loot window is closed");
     assert(!lh.runCommand(*member,{LocalAction::LootRelease,corpse,0},why)&&why=="No loot window is open");
     // CMSG_LOOT from the guest: the window crosses the wire (SMSG_LOOT_RESPONSE: the coin and the one item in slot 0).
     assert(guestLoot.openLoot(corpse));guestLoot.update(.01f);lh.receive();receiveGuest();
     assert(lg.localLootWindow.npc==corpse&&lg.localLootWindow.openSerial&&lg.localLootWindow.money==coin&&
            (lg.localLootWindow.slots==std::vector<LocalLootWindowSlot>{{0,117,1}})&&corpseState().lootOpened);
     const auto opened=lg.localLootWindow;const auto openRevision=guestLoot.lootWindowRevision();
     drain(lg.socket);lh.sendLootWindow(lh.peers[0]);const auto openBytes=only(lg.socket,Message::LootWindow);
     // CMSG_AUTOSTORE_LOOT_ITEM: the item is the guest's, its slot leaves the window (SMSG_LOOT_REMOVED); again: refused.
     assert(guestLoot.lootSlot(0));guestLoot.update(.21f);lh.receive();receiveGuest();
     assert(member->inventory.size()==1&&member->inventory[0].itemId==117&&lg.localLootWindow.slots.empty()&&lg.localLootWindow.money==coin);
     assert(!lh.runCommand(*member,{LocalAction::LootItem,corpse,0},why)&&why=="That item is no longer there");
     assert(!lh.runCommand(*member,{LocalAction::LootItem,corpse,7},why)&&why=="That item is no longer there");
     // The window seen before the take is stale now: replayed, it changes nothing.
     deliver(lg,openBytes);assert(lg.localLootWindow.slots.empty()&&guestLoot.lootWindowRevision()>openRevision);
     // CMSG_LOOT_MONEY: the coin is the guest's alone (SMSG_LOOT_MONEY_NOTIFY uint8 1) and leaves the window
     // (SMSG_LOOT_CLEAR_MONEY); the corpse is empty now (AllLootRemovedFromCorpse).
     const uint32_t before=member->money;
     assert(guestLoot.lootMoney());guestLoot.update(.21f);lh.receive();receiveGuest();
     assert(member->money==before+coin&&!lg.localLootWindow.money&&lg.localLootWindow.npc==corpse&&!corpseState().lootable);
     lh.peers[0].noticeSent=lh.peers[0].noticePrevious=0;lh.sendUnitNotices(lh.peers[0]);receiveGuest();
     {const auto got=guestLoot.takeUnitNotices();
      assert(std::count_if(got.begin(),got.end(),[&](const LocalUnitNotice& n){return n.kind==kLocalNoticeLootMoney&&n.subject==2&&n.item==coin&&n.enchant==1;})==1);
      assert(std::count_if(got.begin(),got.end(),[&](const LocalUnitNotice& n){return n.kind==kLocalNoticeLootListSolo&&n.subject==corpse;})==1);}
     assert(!lh.runCommand(*member,{LocalAction::LootMoney,corpse,0},why));
     // SMSG_PLAYERBOUND crosses as the bound character's notice (the binder, the area); SMSG_SPELLDISPELLOG reaches the set of
     // the caster, the dispelled guest among them (SendMessageToSet(self too)), and a far one does not.
     {LocalUnitNotice b;b.sequence=lh.gameplay.unitNotices().back().sequence+1;b.kind=kLocalNoticePlayerBound;b.subject=b.recipient=2;b.caster=corpse;b.item=12;
      b.mapId=member->mapId;b.instanceId=member->instanceId;auto list=lh.gameplay.unitNotices();list.push_back(b);
      LocalUnitNotice d=b;d.sequence=b.sequence+1;d.kind=kLocalNoticeDispelLog;d.recipient=0;d.caster=1;d.item=4987;d.enchant=8282;list.push_back(d);
      LocalUnitNotice far=d;far.sequence=d.sequence+1;far.x=5000;list.push_back(far);
      LocalUnitNotice steal=d;steal.sequence=far.sequence+1;steal.kind=kLocalNoticeStealLog;steal.subject=corpse;steal.caster=2;steal.item=30449;steal.enchant=1459;list.push_back(steal);
      LocalUnitNotice entered=b;entered.sequence=steal.sequence+1;entered.kind=kLocalNoticeBfEntered;entered.caster=0;entered.item=1;entered.enchant=0;list.push_back(entered);
      lh.sendUnitNotices(lh.peers[0],list);receiveGuest();
      const auto got=guestLoot.takeUnitNotices();
      assert(got.size()==4&&got[0].kind==kLocalNoticePlayerBound&&got[0].caster==corpse&&got[0].item==12&&
             got[1].kind==kLocalNoticeDispelLog&&got[1].subject==2&&got[1].caster==1&&got[1].item==4987&&got[1].enchant==8282&&
             got[2].kind==kLocalNoticeStealLog&&got[2].subject==corpse&&got[2].enchant==1459&&got.size()==4&&got[3].kind==kLocalNoticeBfEntered&&got[3].item==1);}
     // CMSG_LOOT_RELEASE: the window closes (SMSG_LOOT_RELEASE_RESPONSE).
     assert(guestLoot.releaseLoot());guestLoot.update(.21f);lh.receive();receiveGuest();
     assert(!lg.localLootWindow.npc&&lg.localLootWindow.slots.empty());
     // Forged windows: a falling tick, a player as the corpse, a closed window with coin, slots out of order or beyond the
     // bound, an empty item, trailing bytes - none is taken.
     const auto forgeWindow=[&](uint32_t tick,uint64_t npc,uint32_t serial,uint32_t money,std::vector<std::tuple<uint8_t,uint32_t,uint32_t>> slots,bool trailing=false,int type=-1){
         Writer w;w.u32(tick);w.u64(npc);w.u32(serial);w.u32(money);w.u8(uint8_t(type>=0?type:npc?1:0));w.u8(uint8_t(slots.size()));
         for(const auto& [slot,item,count]:slots){w.u8(slot);w.u32(item);w.u32(count);}
         if(trailing)w.u8(0);
         Reader r(w.bytes.data(),w.bytes.size());lg.receiveLootWindow(r);};
     const auto tick=lg.lootWindowReceived;
     forgeWindow(tick,corpse,9,1,{{0,117,1}});                         // not newer
     forgeWindow(tick+1,2,9,1,{{0,117,1}});                            // a character is no corpse
     forgeWindow(tick+1,0,0,5,{});                                     // a closed window has no coin
     forgeWindow(tick+1,corpse,0,1,{{0,117,1}});                       // an open window has its serial
     forgeWindow(tick+1,corpse,9,1,{{3,117,1},{2,117,1}});             // falling slots
     forgeWindow(tick+1,corpse,9,1,{{uint8_t(kLocalLootWindowMax),117,1}}); // beyond the bound
     forgeWindow(tick+1,corpse,9,1,{{0,0,1}});                         // no item
     forgeWindow(tick+1,corpse,9,1,{{0,117,1}},true);                  // trailing bytes
     forgeWindow(tick+1,corpse,9,1,{{0,117,1}},false,0);               // P20 LAN270 an open window names its LootType
     forgeWindow(tick+1,corpse,9,1,{{0,117,1}},false,5);               // 5 is no LootType
     forgeWindow(tick+1,corpse,9,1,{{0,117,1}},false,20);              // LOOT_FISHINGHOLE is sent as LOOT_FISHING
     forgeWindow(tick+1,0,0,0,{},false,1);                              // a closed window has none
     assert(!lg.localLootWindow.npc&&lg.lootWindowReceived==tick);
     forgeWindow(tick+1,corpse,9,1,{{0,117,1},{4,117,2}});assert(lg.localLootWindow.npc==corpse&&lg.localLootWindow.slots.size()==2&&lg.localLootWindow.type==1);
     // P20 LAN270 a GameObject's window (a node's LOOT_SKINNING) and an item's (a container's LOOT_CORPSE) are taken.
     forgeWindow(tick+2,localGameObjectGuid(77),9,0,{{0,117,1}},false,6);assert(lg.localLootWindow.npc==localGameObjectGuid(77)&&lg.localLootWindow.type==6);
     forgeWindow(tick+3,0x4000000000000003ULL,9,5,{},false,1);assert(lg.localLootWindow.npc==0x4000000000000003ULL&&lg.localLootWindow.money==5);
     (void)opened;
     // The notices: a group loot list names its member beside the corpse, a money notice its copper and a 0/1 flag.
     {LocalUnitNotice n;n.sequence=1;n.kind=kLocalNoticeLootListGroup;n.subject=corpse;n.recipient=2;n.caster=1;n.enchant=1;assert(validLocalUnitNotice(n));
      n.recipient=corpse;assert(!validLocalUnitNotice(n));n.recipient=0;assert(!validLocalUnitNotice(n));n.recipient=2;n.enchant=2;assert(!validLocalUnitNotice(n));
      LocalUnitNotice m;m.sequence=1;m.kind=kLocalNoticeLootMoney;m.subject=m.recipient=2;m.item=5;assert(validLocalUnitNotice(m));
      m.caster=1;assert(!validLocalUnitNotice(m));m.caster=0;m.item=0;assert(!validLocalUnitNotice(m));m.item=5;m.recipient=1;assert(!validLocalUnitNotice(m));
      // forged on the wire: a group loot list naming the guest as the corpse, a money notice to another character
      const auto latest=lg.noticeLatest;
      const auto forgeNotice=[&](uint64_t seq,uint8_t kind,uint64_t subject,uint64_t caster,uint32_t item,uint32_t enchant){
          Writer w;w.u32(lg.self.mapId);w.u32(lg.self.instanceId);w.u32(lg.self.positionRevision);w.u8(1);
          w.u64(seq);w.u8(kind);w.u64(subject);w.u64(caster);w.u32(item);w.u32(enchant);
          Reader r(w.bytes.data(),w.bytes.size());lg.receiveUnitNotices(r);};
      forgeNotice(latest+5,kLocalNoticeLootListGroup,2,1,0,0);
      forgeNotice(latest+5,kLocalNoticeLootMoney,1,0,5,1);
      forgeNotice(latest+5,kLocalNoticeLootMoney,2,0,5,3);
      assert(guestLoot.takeUnitNotices().empty()&&lg.noticeLatest==latest);
      forgeNotice(latest+5,kLocalNoticeLootListGroup,corpse,1,0,1);
      const auto got=guestLoot.takeUnitNotices();assert(got.size()==1&&got[0].recipient==2&&got[0].caster==1&&got[0].enchant==1);
      // SMSG_PLAYERBOUND: the binder and the area to the bound character; one without a binder, or to another, is refused.
      LocalUnitNotice b;b.sequence=1;b.kind=kLocalNoticePlayerBound;b.subject=b.recipient=2;b.caster=corpse;b.item=12;assert(validLocalUnitNotice(b));
      b.caster=0;assert(!validLocalUnitNotice(b));b.caster=corpse;b.enchant=1;assert(!validLocalUnitNotice(b));
      forgeNotice(latest+6,kLocalNoticePlayerBound,2,0,12,0);forgeNotice(latest+6,kLocalNoticePlayerBound,1,corpse,12,0);
      assert(guestLoot.takeUnitNotices().empty());
      forgeNotice(latest+6,kLocalNoticePlayerBound,2,corpse,12,0);
      const auto bound=guestLoot.takeUnitNotices();assert(bound.size()==1&&bound[0].caster==corpse&&bound[0].item==12);
      // the dispel logs: a caster, the dispel spell and the aura, or nothing.
      LocalUnitNotice dl;dl.sequence=1;dl.kind=kLocalNoticeDispelLog;dl.subject=2;dl.caster=1;dl.item=4987;dl.enchant=8282;assert(validLocalUnitNotice(dl));
      dl.recipient=2;assert(!validLocalUnitNotice(dl));dl.recipient=0;dl.enchant=0;assert(!validLocalUnitNotice(dl));
      dl.enchant=8282;dl.caster=0;assert(!validLocalUnitNotice(dl));
      forgeNotice(latest+7,kLocalNoticeDispelLog,2,0,4987,8282);forgeNotice(latest+7,kLocalNoticeStealLog,corpse,1,30449,0);
      forgeNotice(latest+7,kLocalNoticeDispelLog,2,1,0,8282);
      assert(guestLoot.takeUnitNotices().empty());
      forgeNotice(latest+7,kLocalNoticeDispelLog,2,1,4987,8282);forgeNotice(latest+8,kLocalNoticeStealLog,corpse,2,30449,1459);
      const auto logs=guestLoot.takeUnitNotices();assert(logs.size()==2&&logs[0].subject==2&&!logs[0].recipient&&logs[1].kind==kLocalNoticeStealLog);
      // the Battlefield Manager: the guest's own invitations, a battle id, the field's bounds; another's, or none, is refused.
      forgeNotice(latest+9,kLocalNoticeBfEntryInvite,2,0,1,0);forgeNotice(latest+9,kLocalNoticeBfEntryInvite,1,0,1,20);
      forgeNotice(latest+9,kLocalNoticeBfEjected,2,1,1,8);forgeNotice(latest+9,kLocalNoticeBfQueueInvite,2,0,0,1);
      forgeNotice(latest+9,kLocalNoticeBfQueueResponse,2,0,1,4);
      assert(guestLoot.takeUnitNotices().empty());
      for(uint8_t k=kLocalNoticeBfQueueInvite;k<=kLocalNoticeBfEjected;++k)forgeNotice(latest+9+k,k,2,0,1,k==kLocalNoticeBfEntryInvite?20:k==kLocalNoticeBfEjected?8:1);
      const auto bf=guestLoot.takeUnitNotices();assert(bf.size()==5&&bf[2].kind==kLocalNoticeBfEntryInvite&&bf[2].enchant==20&&bf[4].enchant==8);
      // P20 LAN270 SMSG_PLAY_SPELL_VISUAL (a unit and its kit), SMSG_PLAY_SPELL_IMPACT (the unit the kit plays on, its sender)
      // and SMSG_SPELLINSTAKILLLOG (the victim, the caster, the spell): broadcast to the set; a visual with a sender, an
      // impact or a log without one, a kit or spell of 0 are refused.
      LocalUnitNotice v;v.sequence=1;v.kind=kLocalNoticeSpellVisual;v.subject=corpse;v.item=179;assert(validLocalUnitNotice(v));
      v.caster=1;assert(!validLocalUnitNotice(v));v.caster=0;v.item=0;assert(!validLocalUnitNotice(v));v.item=179;v.recipient=2;assert(!validLocalUnitNotice(v));
      LocalUnitNotice im=v;im.recipient=0;im.kind=kLocalNoticeSpellImpact;im.subject=2;im.caster=corpse;im.item=362;assert(validLocalUnitNotice(im));
      im.caster=0;assert(!validLocalUnitNotice(im));
      LocalUnitNotice ik=v;ik.recipient=0;ik.kind=kLocalNoticeInstakillLog;ik.caster=2;ik.item=48743;assert(validLocalUnitNotice(ik));ik.enchant=1;assert(!validLocalUnitNotice(ik));
      forgeNotice(latest+30,kLocalNoticeSpellVisual,corpse,1,179,0);forgeNotice(latest+30,kLocalNoticeSpellImpact,2,0,362,0);
      forgeNotice(latest+30,kLocalNoticeInstakillLog,corpse,2,0,0);
      assert(guestLoot.takeUnitNotices().empty());
      forgeNotice(latest+30,kLocalNoticeSpellVisual,corpse,0,179,0);forgeNotice(latest+31,kLocalNoticeSpellImpact,2,corpse,362,0);
      forgeNotice(latest+32,kLocalNoticeInstakillLog,corpse,2,48743,0);
      const auto fx=guestLoot.takeUnitNotices();
      assert(fx.size()==3&&fx[0].item==179&&fx[1].subject==2&&fx[1].caster==corpse&&fx[2].caster==2&&fx[2].item==48743);}
     // A save that fails restores the corpse's loot: the host's own kill, opened, its item taken into a missing directory.
     rewardKill(lh.gameplay,lh.self,lh.activePlayers(),rewardNpc(corpse,1));
     assert(hostLoot.openLoot(corpse)&&hostLoot.lootWindow().npc==corpse&&hostLoot.lootWindow().slots.size()==1);
     lh.directory+="/missing/loot";
     assert(!hostLoot.lootSlot(0)&&lh.self.inventory.empty()&&corpseState().lootable&&!corpseState().lootSlots[0].taken&&hostLoot.lootWindow().slots.size()==1);
     lh.directory=lootDir;assert(hostLoot.lootSlot(0)&&lh.self.inventory.size()==1&&hostLoot.lootWindow().slots.empty());
     hostLoot.stop();guestLoot.stop();std::filesystem::remove_all(lootDir);}
    // P20 LAN270 every other loot source opens the same window. The guest's client turns its loot windows on (LootWindows)
    // and opens a container (HandleOpenItemOpcode -> SendLoot of the item: LOOT_CORPSE under an item guid), takes its item
    // and releases it (DoLootRelease: the looted container is destroyed); a second one released with its loot left keeps
    // it (sLootItemStorage) and shows the same Loot when opened again. The host without windows opens one in one step.
    {char lootTemp[]="/tmp/wowps-lan-items-XXXXXX";const auto* lootDir=mkdtemp(lootTemp);assert(lootDir);
     auto content=rewardContent();
     LocalItemDefinition box;box.id=901;box.name="Reward box";box.stack=5;box.contents={{117,100.f,0,2,2,false}};content->items.push_back(box);
     LocalRealm hostLoot,guestLoot;auto& lh=*hostLoot.impl_;auto& lg=*guestLoot.impl_;
     lh.state=LocalRealmState::Hosting;lg.state=LocalRealmState::Connected;lh.realmId=lg.realmId=125;lh.directory=lootDir;
     lh.self=rewardPlayer(1);lg.self=rewardPlayer(2);
     LocalItemStack boxes;boxes.itemId=901;boxes.count=2;lh.self.inventory={boxes};lg.self.inventory={boxes};
     lh.gameplay.useContent(content);lg.gameplay.useContent(content);lh.gameplay.tick(0,{});lg.gameplay.tick(0,{});
     lh.saved={{{1,11},lh.self},{{2,22},lg.self}};
     assert(lh.openSocket(0)&&lg.openSocket(0));lg.host=loopback(lh.port);lg.session=655;
     LocalRealm::Impl::Peer lp;lp.guid=2;lp.identity={2,22};lp.address=loopback(lg.port);lp.session=lg.session;lp.loading=false;lh.peers.push_back(lp);
     lh.refreshPlayers();lg.players=lh.players;
     const auto receiveGuest=[&]{for(const auto& p:drain(lg.socket))deliver(lg,p);};
     lh.history(lh.peers[0]);receiveGuest();
     auto* member=&lh.saved[1].player;
     const auto count=[](const LocalRealmPlayer& p,uint32_t id){uint32_t n=0;for(const auto& s:p.inventory)if(s.itemId==id)n+=s.count;return n;};
     std::string why;
     assert(!lh.runCommand(*member,{LocalAction::LootWindows,0,2},why)&&why=="Invalid loot window setting");
     assert(guestLoot.setLootWindows(true));guestLoot.update(.01f);lh.receive();
     assert(guestLoot.useItem(901,0));guestLoot.update(.21f);lh.receive();receiveGuest();
     const uint64_t first=lg.localLootWindow.npc;
     assert((first>>48)==0x4000&&lg.localLootWindow.type==1&&lg.localLootWindow.openSerial&&
            (lg.localLootWindow.slots==std::vector<LocalLootWindowSlot>{{0,117,2}})&&count(*member,901)==2&&!count(*member,117));
     assert(!lh.runCommand(lh.self,{LocalAction::LootItem,first,0},why)&&why=="Loot is reserved for another player");
     assert(guestLoot.lootSlot(0));guestLoot.update(.21f);lh.receive();receiveGuest();
     assert(count(*member,117)==2&&lg.localLootWindow.npc==first&&lg.localLootWindow.slots.empty()&&count(*member,901)==2);
     assert(guestLoot.releaseLoot());guestLoot.update(.21f);lh.receive();receiveGuest();
     assert(!lg.localLootWindow.npc&&count(*member,901)==1);
     // The second container released with its loot in it: kept, the same Loot (the same guid) at its next opening.
     assert(guestLoot.useItem(901,0));guestLoot.update(.21f);lh.receive();receiveGuest();
     const uint64_t second=lg.localLootWindow.npc;assert(second&&second!=first&&lg.localLootWindow.slots.size()==1);
     assert(guestLoot.releaseLoot());guestLoot.update(.21f);lh.receive();receiveGuest();
     assert(!lg.localLootWindow.npc&&count(*member,901)==1&&count(*member,117)==2);
     assert(guestLoot.useItem(901,0));guestLoot.update(.21f);lh.receive();receiveGuest();
     assert(lg.localLootWindow.npc==second&&lg.localLootWindow.slots.size()==1);
     assert(guestLoot.lootSlot(0));guestLoot.update(.21f);lh.receive();
     assert(guestLoot.releaseLoot());guestLoot.update(.21f);lh.receive();receiveGuest();
     assert(!lg.localLootWindow.npc&&!count(*member,901)&&count(*member,117)==4);
     // The host's console without loot windows: the one-step loot-all of the container, no window.
     assert(hostLoot.useItem(901,0)&&!hostLoot.lootWindow().npc&&count(lh.self,901)==1&&count(lh.self,117)==2);
     hostLoot.stop();guestLoot.stop();std::filesystem::remove_all(lootDir);}
    hostRealm.stop();guestRealm.stop();std::filesystem::remove_all(directory);
    std::cout<<"PASS LAN"<<lan::GameplayVersion<<" mirror: "<<std::size(kLanMessageMirror)<<" message rows in enum order; PlayerCasts start/finish/channel/stale/forged; "
               "PlayerEmotes once-only, dead refused, own not echoed; InspectRequest/Reply talents, glyphs, honour stats, arena teams, distance refusal, forged rank and team refused; "
               "UnitMovement swim/pitch/jump/fly-without-can-fly, Position report and forged root refused, paged assembly, stale and forged pages, creature spline state; InspectAchievements pages, replay, distance refusal, forged length; "
               "QuestPushResults to host and guest sharers, once-only, forged refused; calendar RAID_LOCKOUT added/updated/removed, first sight and reset silent, forged kind refused; logout refused/held/cancelled/completed/instant through the progress block, forged state refused; GM tickets create/get/update/refused/status/delete, complaint answered, response resolved, replay and forged records refused; "
               "ThreatLists update/highest/remove/clear, party member standing, two-page list, stale view, forged and foreign pages refused; "
               "kill notices (PvP credit, party kill) through the progress block, eight kept, forged records refused; spell modifier table totals; "
               "PlayerZones friend zone, same team only, kept across snapshots, forged ticks refused; "
               "CombatLogs others' melee/spell/miss/heal/energize, own views not repeated, range and map, twice sent once taken, forged rows refused; "
               "UnitNotices cancel combat/auto repeat, fish escaped, break/clear target to the others/enemies, forged refused; LFG party info and logout search update; "
               "LAN269 LootWindow open/take item/take coin/release round trip, loot list and money notices, reserved corpse, closed window, taken slot, stale and forged windows and notices refused, failed save restores the corpse; "
               "LAN270 LootWindows: a container's item-guid window (LOOT_CORPSE), taken and released (destroyed), kept loot reopened, one-step without windows, forged LootTypes refused; spell visual / impact / instakill log notices, forged refused; "
               "LAN272 the marker state (spawn mode, gated repeatables, kept area) round trip and markers matching the host, stale and forged refused; creature SPELL_GO and energize rows, forged cast rows refused; movie / override light / encounter unit / environmental damage notices, another's and forged refused; "
               "script-held fly / gravity / hover / swim (SMSG_MOVE_GRAVITY_*, MSG_MOVE_GRAVITY_CHNG) and their relocation rule; LAN273 creature cast, channel, missile and interrupt counter round trip, forged refused\n";
}
