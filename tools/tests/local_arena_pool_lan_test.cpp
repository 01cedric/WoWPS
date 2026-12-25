#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include "game/local_arena_maps.hpp"
#include <iostream>
using namespace wowee::game;
// Authored content, real host/client HELLO, UDP packets and actual gameplay.
// Not Original-DBC/installed FrameXML/PS4 hardware or rewards/rating acceptance.
static sockaddr_in loopback(uint16_t port){sockaddr_in a{};initAddress(a);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);return a;}
static void writeRawArenaScorePage(Writer& w,const LocalArenaScoreView& v,uint32_t tick) {
    w.u32(tick);w.u8(0);w.u8(1);w.u8(uint8_t(v.rows.size()));
    w.u64(v.owner);w.u64(v.match);w.u64(v.directorRevision);
    w.u32(v.profile);w.u32(v.map);w.u32(v.instance);w.u32(v.positionRevision);
    w.u8(v.bracket);w.u8(v.arenaSize);w.u8(v.phase);w.u8(v.winner);w.u8(uint8_t(v.rows.size()));
    for(const auto& row:v.rows) {
        const auto& i=row.identity;const auto& s=row.score;
        w.u64(i.guid);w.name(i.name);w.u8(i.team);w.u8(i.classId);w.u8(i.race);
        w.u64(s.damageDone);w.u64(s.healingDone);w.u32(s.killingBlows);w.u32(s.deaths);
        w.u32(s.flagCaptures);w.u32(s.flagReturns);w.u32(s.bonusHonor);
    }
    w.u8(v.rated?1:0);
    if(v.rated)for(size_t side=0;side<2;++side) {
        w.name(v.teamNames[side]);w.u32(v.teamRatingBefore[side]);w.u32(v.teamRatingAfter[side]);
    }
}
static std::vector<LocalBgProfile> catalog(){
    LocalBgProfile p;p.id=4;p.map=559;p.arena=true;p.minTeam=0;p.maxTeam=5;
    p.preparationMs=1000;p.brackets={{80,80}};p.start={{{559,0,0,0,0},{559,1,0,0,0}}};
    auto second=p;second.id=5;second.map=562;for(auto& site:second.start)site.map=562;
    auto pool=p;pool.id=6;pool.map=0;pool.start={};pool.pool={{4,1},{5,3}};
    return {p,second,pool};
}
struct Fixture{
    LocalRealm host;LocalRealm::Impl& h=*host.impl_;std::shared_ptr<LocalWorldContent> content;
    std::vector<std::unique_ptr<LocalRealm>> guests;
    explicit Fixture(const std::string& directory,uint32_t seed){
        content=rewardContent();content->spells.clear();
        // 4.924 the arenas' own doors and buffs need their object templates.
        const auto addArenaObjects=[&](const auto& spawns){for(const auto& spawn:spawns)if(!content->objectTemplates.contains(spawn.entry)){
            LocalObjectTemplate row;row.entry=spawn.entry;row.type=0;row.displayId=411;row.size=1;row.name="Authored arena object";
            content->objectTemplates[row.entry]=std::move(row);}};
        addArenaObjects(kLocalArenaNagrand);addArenaObjects(kLocalArenaBladesEdge);
        LocalNpcDefinition service;service.id=88;service.name="Battlemaster";service.npcFlags=kLocalNpcFlagBattlemaster;content->npcs.push_back(service);
        LocalSpellDefinition damage;damage.id=40000;damage.clientSpell=true;damage.damage=damage.damageMax=1000000;
        damage.range=30;damage.schoolMask=4;damage.sourceDamageClass=1;damage.sourceAlwaysHit=damage.sourceCantCrit=true;
        damage.resourceType=255;content->spells.push_back(damage);
        configure(host,catalog(),{{88,6}});h.battlegroundDirector.seedArenaRandom(seed);
        h.directory=directory;std::filesystem::create_directories(directory);
        h.state=LocalRealmState::Hosting;h.realmId=123;h.playerLimit=100;h.identity={1,21};
        static const char* names[] = {"Alice","Bob","Clara","David"};
        for(uint64_t id=1;id<=4;++id){auto p=rewardPlayer(id);p.name=names[id-1];p.race=1;p.classId=8;p.level=80;
            p.health=p.maxHealth=1000;p.mana=p.maxMana=10000;p.knownSpells={40000};h.saved.push_back({{id,id+20},p});}
        h.self=h.saved.front().player;assert(h.openSocket(0));
        auto npc=rewardNpc(8800);npc.entry=88;npc.hostile=false;npc.battlemaster=true;h.gameplay.setRemoteNpcs({npc});
    }
    ~Fixture(){h.state=LocalRealmState::Stopped;}
    void configure(LocalRealm& realm,const std::vector<LocalBgProfile>& profiles,const std::vector<LocalBgBattlemaster>& bindings){
        realm.impl_->gameplay.useContent(content);
        assert(realm.setClientMaps({{0,0,0,0,"Authored world"},{559,4,10,0,"Authored arena"},{562,4,10,0,"Authored second arena"}}));
        assert(realm.setBattlegroundContent(profiles,bindings));
    }
    std::unique_ptr<LocalRealm> connecting(uint64_t id,const std::vector<LocalBgProfile>& profiles,const std::vector<LocalBgBattlemaster>& bindings,uint64_t nonce){
        auto realm=std::make_unique<LocalRealm>();configure(*realm,profiles,bindings);auto& g=*realm->impl_;
        g.self=h.findSaved(id)->player;g.identity={id,id+20};g.requestedRace=1;g.requestedClass=8;
        g.selectedGuid=id;g.joinNonce=nonce;g.expectedRealmId=123;g.state=LocalRealmState::Connecting;
        assert(g.openSocket(0));g.host=loopback(h.port);return realm;
    }
    void position(LocalRealm::Impl& g,uint64_t token=0,uint32_t map=UINT32_MAX,uint32_t instance=UINT32_MAX,uint32_t revision=UINT32_MAX,bool loading=false){
        auto report=g.self;if(map!=UINT32_MAX)report.mapId=map;Writer w;writePosition(w,report);
        w.u32(revision==UINT32_MAX?g.self.positionRevision:revision);w.u32(instance==UINT32_MAX?g.self.instanceId:instance);
        w.u8(loading);w.u8(0);w.u32(0);w.f32(0);w.f32(0);w.f32(0);
        g.send(Message::Position,token?token:g.session,w,g.host);h.receive();
    }
    void command(LocalRealm& guest){guest.update(0);h.receive();guest.impl_->receive();assert(guest.impl_->pendingCommands.empty());}
    void publish(){for(auto& peer:h.peers){h.sendBattleground(peer);h.progress(peer);h.history(peer);}for(auto& guest:guests)guest->impl_->receive();}
    bool entered(uint64_t guid){const auto* match=h.battlegroundDirector.match(guid);assert(match);
        const auto member=std::find_if(match->players.begin(),match->players.end(),[&](const auto& p){return p.guid==guid;});assert(member!=match->players.end());return member->entered;}
};
#define main localArenaEntryItemsFixture
#include "local_arena_entry_items_test.cpp"
#undef main
int main(int argc,char** argv){
    assert(localArenaEntryItemsFixture()==0);
    assert(argc==2);std::cout.setf(std::ios::unitbuf);static_assert(Version==lan::GameplayVersion&&/* 4.1669 no longer pinned */ SaveVersion>=103&&MaxPacket==1400); // 4.1747 at least that save format (the version moves on)
    // Actual native writer/reader, maximum five-versus-five payload and exact
    // framing. This is not a substitute for the real UDP cases below.
    for(const uint8_t size:{2,3,5}) {
        LocalArenaScoreView v;v.owner=1;v.match=7;v.directorRevision=11;v.profile=6;
        v.map=559;v.instance=2;v.positionRevision=1;v.arenaSize=size;v.phase=4;
        for(unsigned i=0;i<2u*size;++i) {
            LocalArenaScoreIdentity identity{i+1,"Player"+std::to_string(i+1),uint8_t(i<size?0:1),8,1};
            LocalPvpScoreRow score;score.guid=i+1;score.damageDone=UINT64_MAX;score.healingDone=i;
            v.rows.push_back({identity,score});
        }
        Writer w;assert(writeLocalArenaScoreView(w,v));
        assert(w.bytes.size()==kLocalArenaScoreViewBytes+v.rows.size()*kLocalArenaScoreRowBytes+1&&HeaderSize+4+w.bytes.size()<=MaxPacket);
        LocalArenaScoreView decoded;Reader r(w.bytes.data(),w.bytes.size());assert(readLocalArenaScoreView(r,decoded)&&decoded==v);
        for(size_t length=0;length<w.bytes.size();++length) {
            auto unchanged=v;Reader truncated(w.bytes.data(),length);
            assert(!readLocalArenaScoreView(truncated,unchanged)&&unchanged==v);
        }
        auto rated=v;rated.rated=true;rated.teamNames={"Gold Team","Green Team"};
        rated.teamRatingBefore={1500,1480};rated.teamRatingAfter={1512,1493};
        Writer ratedWire;assert(writeLocalArenaScoreView(ratedWire,rated));
        assert(ratedWire.bytes.size()>w.bytes.size()&&HeaderSize+4+ratedWire.bytes.size()<=MaxPacket);
        LocalArenaScoreView ratedDecoded;Reader ratedReader(ratedWire.bytes.data(),ratedWire.bytes.size());
        assert(readLocalArenaScoreView(ratedReader,ratedDecoded)&&ratedDecoded==rated);
        auto invalidRated=rated;invalidRated.teamNames[0].clear();
        assert(!validLocalArenaScoreView(invalidRated));Writer invalidRatedWire;
        assert(!writeLocalArenaScoreView(invalidRatedWire,invalidRated));
        invalidRated=rated;invalidRated.teamRatingBefore[1]=5001;
        assert(!validLocalArenaScoreView(invalidRated));
        invalidRated=rated;invalidRated.teamRatingAfter[0]=5001;
        assert(!validLocalArenaScoreView(invalidRated));
        auto corruptRatedWire=ratedWire.bytes;
        const size_t teamRatingBeforeOffset=kLocalArenaScoreViewBytes+v.rows.size()*kLocalArenaScoreRowBytes+1+
            1+rated.teamNames[0].size();
        corruptRatedWire[teamRatingBeforeOffset]=uint8_t(5001);
        corruptRatedWire[teamRatingBeforeOffset+1]=uint8_t(5001>>8);
        corruptRatedWire[teamRatingBeforeOffset+2]=uint8_t(5001>>16);
        corruptRatedWire[teamRatingBeforeOffset+3]=uint8_t(5001>>24);
        auto retainedRated=rated;Reader corruptRated(corruptRatedWire.data(),corruptRatedWire.size());
        assert(!readLocalArenaScoreView(corruptRated,retainedRated)&&retainedRated==rated);
        for(size_t cut=0;cut<ratedWire.bytes.size();++cut) {
            auto retained=rated;Reader shortRated(ratedWire.bytes.data(),cut);
            assert(!readLocalArenaScoreView(shortRated,retained)&&retained==rated);
        }
        auto bytes=w.bytes;bytes.push_back(0);Reader trailing(bytes.data(),bytes.size());
        assert(!readLocalArenaScoreView(trailing,decoded)&&decoded==v);
        auto bad=v;bad.rows[1].identity.guid=bad.rows[0].identity.guid;assert(!validLocalArenaScoreView(bad));
        bad=v;bad.rows[0].score.guid=99;assert(!validLocalArenaScoreView(bad));
        bad=v;bad.rows[0].identity.classId=10;assert(!validLocalArenaScoreView(bad));
        bad=v;bad.rows[0].identity.name=std::string(17,'a');assert(!validLocalArenaScoreView(bad));
        bad=v;bad.rows[0].identity.team=1;assert(!validLocalArenaScoreView(bad));
        bad=v;bad.rated=true;assert(!validLocalArenaScoreView(bad));
        bad=v;bad.phase=3;assert(!validLocalArenaScoreView(bad));
        bad=v;bad.rows[0].score.bonusHonor=1;assert(!validLocalArenaScoreView(bad));
    }
    std::cout<<"PASS actual Arena score codec for2/3/5, MTU bound, all truncations, trailing data and canonical identity/topology refusal\n";
    for(unsigned count:{10u,20u}) {
        LocalArenaScoreView v;v.owner=1;v.match=7;v.directorRevision=11;v.profile=2;
        v.map=489;v.instance=2;v.positionRevision=1;v.phase=4;
        for(unsigned i=0;i<count;++i) {
            LocalArenaScoreIdentity identity{i+1,"Player"+std::to_string(i+1),uint8_t(i<count/2?0:1),8,1};
            LocalPvpScoreRow score;score.guid=i+1;score.flagCaptures=i;score.flagReturns=2*i;score.bonusHonor=496;
            v.rows.push_back({identity,score});
        }
        Writer wire;assert(writeLocalArenaScoreView(wire,v));
        assert(wire.bytes.size()==kLocalArenaScoreViewBytes+count*kLocalArenaScoreRowBytes+1&&HeaderSize+4+wire.bytes.size()<=MaxPacket);
        Reader valid(wire.bytes.data(),wire.bytes.size());LocalArenaScoreView decoded;
        assert(readLocalArenaScoreView(valid,decoded)&&decoded==v);
        for(size_t cut=0;cut<wire.bytes.size();++cut) {
            auto retained=v;Reader shortWire(wire.bytes.data(),cut);
            assert(!readLocalArenaScoreView(shortWire,retained)&&retained==v);
        }
        // The shared codec now supports Arathi Basin (529) as well. It is
        // localArenaScoreCurrent that binds a valid board to its actual match;
        // an unsupported battleground must still fail structural validation.
        auto bad=v;bad.map=571;assert(!validLocalArenaScoreView(bad)); // 4.904-4.950 EY, AV, SA, IC score; Northrend (571) does not
        bad=v;bad.rows[0].identity.team=1;assert(!validLocalArenaScoreView(bad));
        bad=v;bad.arenaSize=5;assert(!validLocalArenaScoreView(bad)); // WSG flags never become Arena stats.
    }
    std::cout<<"PASS actual WSG10/20-row flag-counter/BonusHonor codec,1349-byte worst-case datagram, every truncation and Arena/unsupported-BG refusal\n";
    bool seen559=false,seen562=false;
    for(uint32_t seed=0;seed<8;++seed){Fixture f(std::string(argv[1])+"/seed-"+std::to_string(seed),seed);auto& h=f.h;
        for(unsigned kind=0;kind<2;++kind){auto profiles=catalog();auto bindings=std::vector<LocalBgBattlemaster>{{88,6}};
            if(kind==0)++profiles.back().pool.front().weight;else bindings.front().entry=89;
            auto bad=f.connecting(2,profiles,bindings,900+kind);bad->update(0);h.receive();bad->impl_->receive();
            assert(h.peers.empty()&&bad->state()!=LocalRealmState::Connected&&bad->error().find("content differs")!=std::string::npos);
        }
        for(uint64_t id=2;id<=4;++id){auto guest=f.connecting(id,catalog(),{{88,6}},1000+id);
            assert(guest->impl_->networkContentFingerprint()==h.networkContentFingerprint());guest->update(0);h.receive();guest->impl_->receive();
            assert(guest->state()==LocalRealmState::Connected&&guest->localPlayer()->guid==id&&guest->impl_->session);
            const auto session=guest->impl_->session; // Duplicate real HELLO keeps the live session.
            Writer hello;hello.u16(Version);/* 4.1665 */hello.u64(id);hello.u64(id+20);hello.name(guest->localPlayer()->name);hello.u8(1);hello.u8(8);hello.u8(0);
            hello.u32(guest->impl_->networkContentFingerprint());LocalRealmPlayer appearance;writeAppearance(hello,appearance);hello.u64(id);
            guest->impl_->send(Message::Hello,1000+id,hello,guest->impl_->host);h.receive();guest->impl_->receive();
            assert(guest->impl_->session==session&&h.peers.size()==id-1);f.position(*guest->impl_);f.guests.push_back(std::move(guest));
        }
        if(seed==0) {
            auto& invited=*f.guests[0];auto& impostor=*f.guests[1];
            // 4.962 no command founds a team: only a turned-in charter does (HandleTurnInPetitionOpcode), whose
            // ArenaTeam::Create is seeded on the host here.
            const auto found=[&](uint64_t captain,uint8_t type,const std::string& name){uint32_t id=0;
                assert(h.arenaTeams.create(captain,type,name,0,1500,id));h.dirty=true;assert(h.saveRealm());h.syncArenaTeams(true);};
            LocalArenaTeamRequest guestCreate;guestCreate.action=LocalArenaTeamAction::Create;guestCreate.type=3;guestCreate.name="Guest Threes";
            assert(invited.arenaTeamCommand(guestCreate));f.command(invited);
            assert(!h.peers[0].lastCommandSuccess&&!h.arenaTeams.teamFor(2,3));found(2,3,"Guest Threes");
            assert(h.arenaTeams.teamFor(2,3)&&h.arenaTeams.teamFor(2,3)->name=="Guest Threes");
            LocalArenaTeamRequest hostCreate;hostCreate.action=LocalArenaTeamAction::Create;hostCreate.type=2;hostCreate.name="Host Twos";
            assert(!f.host.arenaTeamCommand(hostCreate));found(1,2,"Host Twos");const auto* team=h.arenaTeams.teamFor(1,2);assert(team);
            LocalArenaTeamRequest teamInvite;teamInvite.action=LocalArenaTeamAction::Invite;teamInvite.teamId=team->id;teamInvite.target=2;
            assert(f.host.arenaTeamCommand(teamInvite));
            impostor.impl_->receive();invited.impl_->receive();
            assert(invited.arenaTeamView().owner==2&&invited.arenaTeamView().teams.size()==1&&
                invited.arenaTeamView().teams.front().type==3&&invited.arenaTeamView().invitations.size()==1&&
                invited.arenaTeamView().invitations.front().fromName=="Alice");
            LocalArenaTeamRequest spoofAccept;spoofAccept.action=LocalArenaTeamAction::Accept;
            spoofAccept.inviteId=invited.arenaTeamView().invitations.front().id;
            assert(impostor.arenaTeamCommand(spoofAccept));f.command(impostor);
            assert(!h.peers[1].lastCommandSuccess&&h.arenaTeamDirector.invitation(2,2)&&!h.arenaTeams.teamFor(3,2));
            assert(invited.arenaTeamCommand(spoofAccept));f.command(invited);
            assert(h.arenaTeams.teamFor(2,2)&&h.arenaTeams.teamFor(2,3));
            assert(invited.arenaTeamView().owner==2&&invited.arenaTeamView().teams.size()==2&&invited.arenaTeamView().invitations.empty());
            const auto* hostTeam=h.arenaTeams.teamFor(1,2);assert(hostTeam);
            assert(invited.requestArenaTeamRoster(hostTeam->id));f.command(invited);
            const auto& roster=invited.arenaTeamRosterView();
            assert(roster.owner==2&&roster.teamId==hostTeam->id&&roster.members.size()==2);
            assert(roster.members[0].guid==1&&roster.members[0].name=="Alice"&&roster.members[0].captain&&roster.members[0].level==80&&roster.members[0].classId==8&&roster.members[0].online);
            assert(roster.members[1].guid==2&&roster.members[1].name=="Bob"&&!roster.members[1].captain&&roster.members[1].online);
            assert(h.peers[0].requestedArenaTeamRoster==hostTeam->id);
            assert(impostor.requestArenaTeamRoster(hostTeam->id));f.command(impostor);
            assert(!h.peers[1].lastCommandSuccess&&h.peers[1].requestedArenaTeamRoster==0&&impostor.arenaTeamRosterView().teamId==0);
            assert(invited.requestArenaTeamRoster(0));f.command(invited);
            assert(h.peers[0].requestedArenaTeamRoster==0&&invited.arenaTeamRosterView().owner==2&&invited.arenaTeamRosterView().teamId==0);
            h.peers[0].loading=true;
            assert(f.host.requestArenaTeamRoster(hostTeam->id));
            const auto& hostRoster=f.host.arenaTeamRosterView();
            assert(hostRoster.owner==1&&hostRoster.teamId==hostTeam->id&&hostRoster.members.size()==2);
            assert(hostRoster.members[1].guid==2&&hostRoster.members[1].name=="Bob"&&!hostRoster.members[1].online);
            h.peers[0].loading=false;
            std::cout<<"PASS real UDP LAN157 Arena teams/roster: recipient deck, authenticated private name/class/level/stats, non-member refusal and subscription close\n";

            auto& opposingCaptain=*f.guests[1];auto& opposingMember=*f.guests[2];
            LocalArenaTeamRequest opposingCreate;opposingCreate.action=LocalArenaTeamAction::Create;
            opposingCreate.type=2;opposingCreate.name="Guest Twos";
            assert(opposingCaptain.arenaTeamCommand(opposingCreate));f.command(opposingCaptain);
            assert(!h.arenaTeams.teamFor(3,2));found(3,2,"Guest Twos");
            const auto* opposingTeam=h.arenaTeams.teamFor(3,2);assert(opposingTeam);
            LocalArenaTeamRequest opposingInvite;opposingInvite.action=LocalArenaTeamAction::Invite;
            opposingInvite.teamId=opposingTeam->id;opposingInvite.target=4;
            assert(opposingCaptain.arenaTeamCommand(opposingInvite));f.command(opposingCaptain);f.publish();
            const auto* guestInvite=h.arenaTeamDirector.invitation(4,2);assert(guestInvite);
            LocalArenaTeamRequest opposingAccept;opposingAccept.action=LocalArenaTeamAction::Accept;
            opposingAccept.inviteId=guestInvite->id;
            assert(opposingMember.arenaTeamCommand(opposingAccept));f.command(opposingMember);
            assert(h.arenaTeams.teamFor(4,2)&&h.arenaTeams.teamFor(3,2)->members.size()==2);

            assert(f.host.partyCommand(LocalPartyAction::Invite,2));
            const auto hostPartyInvite=h.partyDirector.invitation(2);assert(hostPartyInvite);
            f.publish();assert(invited.partyCommand(LocalPartyAction::Accept,0,hostPartyInvite->id));f.command(invited);
            assert(opposingCaptain.partyCommand(LocalPartyAction::Invite,4));f.command(opposingCaptain);
            const auto guestPartyInvite=h.partyDirector.invitation(4);assert(guestPartyInvite);
            f.publish();assert(opposingMember.partyCommand(LocalPartyAction::Accept,0,guestPartyInvite->id));f.command(opposingMember);
            assert(h.partyDirector.party(1)&&h.partyDirector.party(1)->members.size()==2&&
                   h.partyDirector.party(3)&&h.partyDirector.party(3)->members.size()==2);
        }
        assert(h.battlegroundActors().size()==4);
        if(seed==0) {
            auto mixedTeams=h.arenaTeams.teams();
            for(auto& team:mixedTeams)for(auto& member:team.members) {
                member.matchmakerRating=member.guid==1?1000:member.guid==2?2001:member.guid==3?1200:1800;
                member.maxMatchmakerRating=std::max(member.maxMatchmakerRating,member.matchmakerRating);
            }
            assert(h.arenaTeams.restore(h.arenaTeams.nextId(),std::move(mixedTeams)));
            assert(f.host.joinBattleground(8800,6,true,2,true));
            assert(f.guests[1]->joinBattleground(8800,6,true,2,true));f.command(*f.guests[1]);f.publish();
            const auto& ratedMatch=h.battlegroundDirector.matches().front();
            assert(ratedMatch.key.rated&&ratedMatch.key.arenaSize==2&&ratedMatch.groups.size()==2&&
                   ratedMatch.players.size()==4&&h.battlegroundDirector.queues().empty());
            const auto* team1=h.arenaTeams.teamFor(1,2);const auto* team3=h.arenaTeams.teamFor(3,2);
            assert(team1&&team3&&ratedMatch.groups[0].arenaTeam==team1->id&&ratedMatch.groups[1].arenaTeam==team3->id);
            assert(ratedMatch.groups[0].matchmakingRating==1500&&ratedMatch.groups[1].matchmakingRating==1500);
            std::cout<<"PASS actual LAN157 UDP Rated 2v2 rosters, parties, queue authority and match formation\n";
        } else assert(f.host.joinBattleground(8800,6,false,2,false));
        assert(f.host.battlegroundView().slots.front().profile==6&&
               (seed==0?(f.host.battlegroundView().slots.front().phase==2&&f.host.battlegroundView().slots.front().map):
                        !f.host.battlegroundView().slots.front().map));
        if(seed!=0) {
            assert(f.guests[0]->joinBattleground(8800,6,false,2,false));f.command(*f.guests[0]);f.publish();
            assert(f.guests[0]->battlegroundView().slots.front().phase==1&&!f.guests[0]->battlegroundView().slots.front().map);
            for(size_t i=1;i<f.guests.size();++i){assert(f.guests[i]->joinBattleground(8800,6,false,2,false));f.command(*f.guests[i]);}
        }
        assert(h.battlegroundDirector.matches().size()==1);f.publish();
        const auto match=h.battlegroundDirector.matches().front().id;const auto map=h.battlegroundDirector.venue(h.battlegroundDirector.matches().front())->map;
        seen559|=map==559;seen562|=map==562;
        for(auto& guest:f.guests){const auto& view=guest->battlegroundView();assert(view.slots.size()==1&&view.slots.front().profile==6&&view.slots.front().phase==2&&view.slots.front().map==map);}
        auto& g=*f.guests[0]->impl_;const auto before=g.battlegroundSequence;
        auto bad=h.battlegroundOwnerView(2);bad.slots.front().map=489;Writer malformed;malformed.u32(h.battlegroundTick+1);assert(writeLocalBgOwnerView(malformed,bad));
        h.send(Message::BattlegroundState,g.session,malformed,h.peers[0].address);g.receive();assert(g.battlegroundSequence==before);
        auto valid=h.battlegroundOwnerView(2);Writer packet;packet.u32(h.battlegroundTick+1);assert(writeLocalBgOwnerView(packet,valid));
        h.send(Message::BattlegroundState,g.session+1,packet,h.peers[0].address);g.receive();assert(g.battlegroundSequence==before);
        // Even a valid payload/token from another UDP socket cannot impersonate the host.
        f.guests[1]->impl_->send(Message::BattlegroundState,g.session,packet,loopback(g.port));g.receive();assert(g.battlegroundSequence==before);
        assert(f.host.answerBattleground(match,true));for(auto& guest:f.guests){assert(guest->answerBattleground(match,true));f.command(*guest);}f.publish();
        const auto world=h.self.instanceId;assert(world&&h.self.mapId==map);
        for(auto& guest:f.guests)assert(guest->localPlayer()->mapId==map&&guest->localPlayer()->instanceId==world);
        assert(!f.entered(2));f.position(g,g.session+1);assert(!f.entered(2));f.position(g,0,489);assert(!f.entered(2));
        f.position(g,0,map,world+1);assert(!f.entered(2));f.position(g,0,map,world,g.self.positionRevision+1);assert(!f.entered(2));
        f.position(g,0,map,world,g.self.positionRevision,true);assert(!f.entered(2));
        f.host.setWorldLoading(false);assert(f.host.confirmWorldEntry(map,world,h.self.positionRevision));
        for(auto& guest:f.guests){guest->setWorldLoading(false);assert(guest->confirmWorldEntry(map,world,guest->localPlayer()->positionRevision));f.position(*guest->impl_);assert(f.entered(guest->localPlayer()->guid));}
        h.now=double(h.battlegroundDirector.matches().front().startAt)/1000;h.syncBattlegrounds();assert(h.battlegroundDirector.matches().front().phase==LocalBgPhase::Active);f.publish();
        assert(validLocalArenaScoreView(f.host.arenaScoreView()));
        for(auto& guest:f.guests) {
            const auto score=guest->arenaScoreView();assert(validLocalArenaScoreView(score)&&score.owner==guest->localPlayer()->guid&&score.phase==4);
            assert(score.rows.size()==4&&std::all_of(score.rows.begin(),score.rows.end(),[](const auto& row){
                return row.identity.classId==8&&row.identity.race==1&&!row.score.damageDone&&!row.score.healingDone;
            }));
            if(seed==0)assert((score.rated&&score.teamNames[0]=="Host Twos"&&score.teamNames[1]=="Guest Twos"&&
                score.teamRatingBefore==std::array<uint32_t,2>{0,0}&&score.teamRatingAfter==score.teamRatingBefore));
            else assert(!score.rated);
        }
        const auto scoreSequence=g.arenaScoreSequence;const auto acceptedScore=g.localArenaScore;
        uint32_t injectedScoreTick=h.arenaScoreTick;
        const auto nextInjectedScoreTick=[&](){if(!++injectedScoreTick)++injectedScoreTick;return injectedScoreTick;};
        auto sendScore=[&](const LocalArenaScoreView& score,uint64_t token=0){
            Writer w;const auto tick=nextInjectedScoreTick();
            if(validLocalArenaScoreView(score))assert(writeLocalArenaScorePage(w,score,tick,0));
            else writeRawArenaScorePage(w,score,tick);
            h.send(Message::ArenaScore,token?token:g.session,w,h.peers[0].address);g.receive();
            assert(g.arenaScoreSequence==scoreSequence&&g.localArenaScore==acceptedScore);
        };
        auto actual=h.arenaScoreViewFor(2);assert(validLocalArenaScoreView(actual));
        sendScore(actual,g.session+1);
        for(unsigned mode=0;mode<8;++mode) {
            auto badScore=actual;
            if(mode==0)badScore.owner=3;if(mode==1)++badScore.match;if(mode==2)badScore.map=489;
            if(mode==3)++badScore.instance;if(mode==4)++badScore.positionRevision;if(mode==5)++badScore.directorRevision;
            if(mode==6){badScore.phase=5;badScore.winner=0;}if(mode==7)++badScore.profile;
            sendScore(badScore);
        }
        Writer foreignScore;assert(writeLocalArenaScorePage(foreignScore,actual,nextInjectedScoreTick(),0));
        f.guests[1]->impl_->send(Message::ArenaScore,g.session,foreignScore,loopback(g.port));g.receive();
        assert(g.arenaScoreSequence==scoreSequence&&g.localArenaScore==acceptedScore);
        Writer replayScore;assert(writeLocalArenaScorePage(replayScore,actual,scoreSequence,0));
        h.send(Message::ArenaScore,g.session,replayScore,h.peers[0].address);g.receive();assert(g.arenaScoreSequence==scoreSequence);
        g.worldLoading=true;sendScore(actual);assert(!validLocalArenaScoreView(f.guests[0]->arenaScoreView()));g.worldLoading=false;
        // Identity follows the historical entered roster, not mutable save data.
        h.findSaved(2)->player.name="Renamed";
        const auto historical=h.arenaScoreViewFor(2);
        const auto bob=std::find_if(historical.rows.begin(),historical.rows.end(),[](const auto& row){return row.identity.guid==2;});
        assert(bob!=historical.rows.end()&&bob->identity.name=="Bob");
        std::cout<<"PASS real UDP Arena score authentication/session/source/replay/loading and world/match/revision/phase/owner admission seed "<<seed<<'\n';
        const auto roster=h.battlegroundDirector.matches().front().players;
        const auto source=std::find_if(roster.begin(),roster.end(),[](const auto& p){return p.guid==2;});assert(source!=roster.end());
        std::vector<uint64_t> victims;for(const auto& p:roster)if(p.team!=source->team)victims.push_back(p.guid);assert(victims.size()==2);
        for(auto victim:victims){h.findSaved(2)->player.globalCooldownMs=0;assert(f.guests[0]->castSpell(40000,victim));f.command(*f.guests[0]);assert(h.peers[0].lastCommandSuccess);}
        assert(h.battlegroundDirector.matches().front().phase==LocalBgPhase::Finished&&h.battlegroundDirector.matches().front().winner==source->team);
        if(seed==0) {
            h.syncBattlegrounds();(void)h.captureArenaResults();assert(h.arenaResultJournal.size()==1);
            const auto& ratedResult=h.arenaResultJournal.front();
            assert(ratedResult.rated&&ratedResult.settled&&ratedResult.teamIds[0]&&ratedResult.teamIds[1]&&
                   ratedResult.teamIds[0]!=ratedResult.teamIds[1]);
            assert((ratedResult.matchmakingCaptured&&ratedResult.matchmakingRatings==std::array<uint32_t,2>{1500,1500}));
            for(const auto teamId:ratedResult.teamIds){const auto* team=h.arenaTeams.team(teamId);
                assert(team&&team->seasonGames==1&&team->weekGames==1);}
            assert(h.saveRealm());LocalRealm reloaded;reloaded.impl_->gameplay.useContent(rewardContent());
            assert(reloaded.setClientMaps(h.gameplay.clientMaps())&&reloaded.impl_->parseSave(h.directory+"/realm.wprs"));
            assert(reloaded.impl_->arenaResultJournal==h.arenaResultJournal&&
                   reloaded.impl_->arenaTeams.teams()==h.arenaTeams.teams());
            const auto settledTeams=reloaded.impl_->arenaTeams.teams();reloaded.impl_->state=LocalRealmState::Hosting;
            assert(!reloaded.impl_->captureArenaResults()&&reloaded.impl_->arenaTeams.teams()==settledTeams);
            std::cout<<"PASS actual Rated Arena mixed-MMR result, exactly-once receipt and Save67 reload\n";
        }
        const auto* scoreRows=h.gameplay.pvpScores(match);assert(scoreRows&&scoreRows->size()==4);
        const auto sourceScore=std::find_if(scoreRows->begin(),scoreRows->end(),[](const auto& row){return row.guid==2;});
        assert(sourceScore!=scoreRows->end()&&sourceScore->damageDone==2000000&&sourceScore->killingBlows==2&&!sourceScore->deaths);
        for(auto victim:victims){const auto row=std::find_if(scoreRows->begin(),scoreRows->end(),[&](const auto& s){return s.guid==victim;});assert(row!=scoreRows->end()&&row->deaths==1);}
        const auto frozenScores=*scoreRows;
        f.publish();for(auto& guest:f.guests)assert(guest->battlegroundView().slots.front().phase==5&&guest->battlegroundView().slots.front().winner==source->team);
        for(auto& guest:f.guests) {
            const auto score=guest->arenaScoreView();assert(validLocalArenaScoreView(score)&&score.phase==5&&score.winner==source->team);
            if(seed==0) {
                const auto& settled=h.arenaResultJournal.front();assert(score.rated);
                for(size_t side=0;side<2;++side) {
                    const auto* team=h.arenaTeams.team(settled.teamIds[side]);assert(team);
                    assert(score.teamNames[side]==team->name&&score.teamRatingBefore[side]==0&&
                           score.teamRatingAfter[side]==team->rating);
                }
            }
            const auto row=std::find_if(score.rows.begin(),score.rows.end(),[](const auto& r){return r.identity.guid==2;});
            assert(row!=score.rows.end()&&row->identity.name=="Bob"&&row->score.damageDone==2000000&&row->score.killingBlows==2);
        }
        assert(f.guests[0]->leaveInstance());f.command(*f.guests[0]);f.publish();assert(!f.guests[0]->localPlayer()->instanceId&&f.guests[0]->localPlayer()->mapId==0);
        assert(*h.gameplay.pvpScores(match)==frozenScores);
        assert(!validLocalArenaScoreView(f.guests[0]->arenaScoreView()));
        h.now=double(h.battlegroundDirector.matches().front().removeAt)/1000;h.syncBattlegrounds();f.publish();
        assert(h.battlegroundDirector.matches().empty()&&h.battlegroundTransfers.empty()&&h.gameplay.pvpInstances().empty());
        assert(!h.gameplay.pvpScores(match));
        assert(h.arenaScoreIdentities.empty()&&!validLocalArenaScoreView(f.host.arenaScoreView()));
        for(auto& guest:f.guests)assert(!guest->localPlayer()->instanceId&&guest->localPlayer()->mapId==0&&guest->battlegroundView().slots.empty());
        std::cout<<"PASS real UDP ArenaPool HELLO/reject/retry, selected map "<<map<<", entry guards, actual kills/winner/leave/cleanup seed "<<seed<<'\n';
    }
    assert(seen559&&seen562);std::cout<<"PASS ArenaPool venues and Arena team create/invite/accept/roster over actual LAN157 UDP; Save67\n";
}
