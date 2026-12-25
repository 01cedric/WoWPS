// 4.962 guild and arena team charters on the host (PetitionsHandler.cpp): buying at a petitioner, offering, signing
// (one signature per account, at most `type` of them), declining, renaming, and turning in - the guild or the arena
// team appears with every signer - while GuildCreate and ArenaTeamCreate found nothing.
#include "game/local_bots.hpp"
#include "game/local_petitions.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private

#include "../../src/game/local_realm.cpp"
#include "local_group_rewards_fixture.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>

namespace {
struct Fixture {
    LocalRealm realm;LocalRealm::Impl& h=*realm.impl_;std::string result;
    explicit Fixture(const std::string& directory) {
        h.directory=directory;std::filesystem::remove_all(directory);std::filesystem::create_directories(directory);
        auto c=rewardContent();
        for(uint32_t id:{5863u,23560u,23561u,23562u}){LocalItemDefinition item;item.id=id;item.name="Charter";item.stack=1;item.maxCount=1;c->items.push_back(item);}
        std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        LocalNpcDefinition guildMaster;guildMaster.id=4974;guildMaster.name="Aldwin Laughlin";guildMaster.npcFlags=0xC0001;c->npcs.push_back(guildMaster);
        LocalNpcDefinition organizer;organizer.id=19856;organizer.name="Steamwheedle Sam";organizer.npcFlags=0x40000;c->npcs.push_back(organizer);
        h.gameplay.useContent(c);
        h.state=LocalRealmState::Hosting;h.realmId=7;h.playerLimit=100;
        h.self=rewardPlayer(1);h.self.name="Founder";h.self.level=80;h.self.race=1;h.self.money=3000000;
        h.saved.push_back({{1,21},h.self});
        for(uint64_t id=2;id<=12;++id){auto player=rewardPlayer(id);player.name="Signer"+std::to_string(id);player.level=80;player.race=1;player.money=100;
            LocalRealm::Impl::Peer peer;peer.guid=id;peer.identity={id,id+20};peer.session=id+1000;peer.loading=false;
            h.peers.push_back(peer);h.saved.push_back({peer.identity,player});}
        auto master=rewardNpc(9001);master.entry=4974;master.hostile=false;master.petitioner=master.tabardDesigner=true;
        auto arena=rewardNpc(9002);arena.entry=19856;arena.hostile=false;arena.petitioner=true;
        h.gameplay.setRemoteNpcs({master,arena});
    }
    ~Fixture(){h.state=LocalRealmState::Stopped;}
    LocalRealmPlayer& player(uint64_t guid){return guid==1?h.self:h.findSaved(guid)->player;}
    bool run(uint64_t guid,LocalAction action,uint64_t target,uint32_t id,const std::string& text={}) {
        LocalRealmCommand cmd{action,target,id};cmd.guildText=text;return h.runCommand(player(guid),cmd,result);
    }
    const LocalPetition* petition(uint64_t owner,uint8_t type){for(const auto& p:h.petitions)if(p.owner==owner&&p.type==type)return &p;return nullptr;}
    size_t charters(uint64_t guid,uint32_t item){size_t n=0;for(const auto& s:player(guid).inventory)if(s.itemId==item)n+=s.count;return n;}
};
}

int main(int argc,char** argv) {
    const std::string root=argc>1?argv[1]:"petition-test";
    {
        Fixture f(root+"/guild");
        // HandleGuildCreateOpcode creates nothing; neither does a direct arena team creation.
        assert(!f.run(1,LocalAction::GuildCreate,0,0,"Direct Guild"));assert(f.h.guilds.empty());
        LocalRealmCommand team{LocalAction::ArenaTeamCreate};team.id=2;team.arenaTeamName="Direct Team";
        assert(!f.h.runCommand(f.h.self,team,f.result));assert(f.h.arenaTeams.teams().empty());
        // A tabard designer sells the guild charter for Guild.CharterCost, an invalid name is refused first.
        assert(!f.run(1,LocalAction::PetitionBuy,9001,0,"Bad  Name"));assert(f.h.self.money==3000000);
        assert(f.run(1,LocalAction::PetitionBuy,9001,0,"Stormwind Guard"));
        assert(f.h.self.money==3000000-1000&&f.charters(1,5863)==1);
        const auto* p=f.petition(1,9);assert(p&&p->name=="Stormwind Guard"&&p->signs.empty());const auto id=p->id;
        assert(f.realm.petitionView().own.size()==1&&f.realm.petitionView().own[0].id==id);
        // maxcount 1: a second guild charter does not fit beside the first.
        assert(!f.run(1,LocalAction::PetitionBuy,9001,0,"Other Name"));
        // MSG_PETITION_RENAME revalidates the name.
        assert(f.run(1,LocalAction::PetitionRename,0,id,"Stormwind Watch"));assert(f.petition(1,9)->name=="Stormwind Watch");
        // Not enough signatures: PETITION_TURN_NEED_MORE_SIGNATURES, and the charter stays.
        assert(!f.run(1,LocalAction::PetitionTurnIn,0,id));assert(f.charters(1,5863)==1);
        // CMSG_OFFER_PETITION shows it to the player; the owner cannot sign it.
        assert(f.run(1,LocalAction::PetitionOffer,2,id));assert(f.h.petitionViewFor(2).offer.id==id);
        // The LAN state carries the offer to the guest without the signers' accounts.
        {LocalRealm::Impl guest;guest.self.guid=2;auto w=f.h.petitionState(2);Reader r(w.bytes.data(),w.bytes.size());guest.receivePetitions(r);
         assert(guest.localPetitions.offer.id==id&&guest.localPetitions.offer.name=="Stormwind Watch"&&guest.localPetitions.offer.owner==1&&guest.petitionRevision==1);
         auto again=f.h.petitionState(2);Reader stale(again.bytes.data(),again.bytes.size());again.bytes[0]=0;guest.receivePetitions(stale);assert(guest.petitionRevision==1);}
        assert(!f.run(1,LocalAction::PetitionSign,0,id));
        // MSG_PETITION_DECLINE clears the offer and tells the owner.
        assert(f.run(2,LocalAction::PetitionDecline,0,id));assert(!f.h.petitionViewFor(2).offer.id);
        assert(f.h.petitionViewFor(1).decliner=="Signer2"&&f.h.petitionViewFor(1).declineSerial);
        // Nine signers; a second character of a signer's account is PETITION_SIGN_ALREADY_SIGNED.
        for(uint64_t g=2;g<=9;++g)assert(f.run(g,LocalAction::PetitionSign,0,id));
        const auto account12=f.h.findSaved(12)->identity;f.h.findSaved(12)->identity=f.h.findSaved(3)->identity;
        assert(!f.run(12,LocalAction::PetitionSign,0,id));f.h.findSaved(12)->identity=account12;
        assert(!f.run(3,LocalAction::PetitionSign,0,id)); // a signer cannot sign twice
        assert(f.run(10,LocalAction::PetitionSign,0,id));assert(f.petition(1,9)->signs.size()==9);
        assert(!f.run(11,LocalAction::PetitionSign,0,id)); // "++signs > type": nine is the most a guild charter holds
        // The store survives a reload with its accounts.
        {LocalRealm::Impl copy;copy.directory=f.h.directory;copy.state=LocalRealmState::Hosting;copy.loadPetitions();
         assert(copy.petitionsWritable&&copy.petitions.size()==1&&copy.petitions[0].signs.size()==9&&copy.petitions[0].signs[0].accountA==2);copy.state=LocalRealmState::Stopped;}
        // HandleTurnInPetitionOpcode: the charter is destroyed, the guild has the founder as master and every signer.
        assert(f.run(1,LocalAction::PetitionTurnIn,0,id));
        assert(f.charters(1,5863)==0&&f.h.petitions.empty());
        assert(f.h.guilds.size()==1);const auto& g=f.h.guilds[0];
        assert(g.name=="Stormwind Watch"&&g.leader==1&&g.members.size()==10&&g.members[0].rank==0&&g.members[1].rank==4);
        // A member of a guild may buy no guild charter.
        assert(!f.run(1,LocalAction::PetitionBuy,9001,0,"Another Guild"));
        // A player's own guild charter and signatures vanish once it joins a guild (RemovePetitionsAndSigns).
        f.player(11).money=5000;assert(f.run(11,LocalAction::PetitionBuy,9001,0,"Eleven Guild"));
        const auto eleven=f.petition(11,9)->id;assert(f.run(12,LocalAction::PetitionSign,0,eleven));
        assert(!f.run(11,LocalAction::PetitionBuy,9001,0,"Stormwind Watch")); // the name is taken now
        LocalGuild joined;joined.id=++f.h.nextGuild;joined.name="Other Guild";joined.leader=11;joined.members.push_back({11,"Signer11",0});
        f.h.guilds.push_back(joined);f.h.maintainPetitions();assert(!f.petition(11,9));
    }
    {
        Fixture f(root+"/arena");
        // An arena charter needs max level; the petitioner sells the bracket of the client's index.
        f.player(2).level=79;f.player(2).money=900000;assert(!f.run(2,LocalAction::PetitionBuy,9002,1,"Low Team"));
        assert(!f.run(1,LocalAction::PetitionBuy,9002,4,"No Bracket"));
        assert(f.run(1,LocalAction::PetitionBuy,9002,2,"Three Wolves"));assert(f.h.self.money==3000000-1200000);
        const auto id=f.petition(1,3)->id;assert(f.charters(1,23561)==1);
        // An under-level player cannot sign an arena charter.
        assert(!f.run(2,LocalAction::PetitionSign,0,id));
        assert(f.run(3,LocalAction::PetitionSign,0,id));
        assert(!f.run(1,LocalAction::PetitionTurnIn,0,id)); // 3v3 needs two signatures
        assert(f.run(4,LocalAction::PetitionSign,0,id));
        assert(f.run(5,LocalAction::PetitionSign,0,id));assert(!f.run(6,LocalAction::PetitionSign,0,id)); // at most three
        assert(f.run(1,LocalAction::PetitionTurnIn,0,id));
        const auto* team=f.h.arenaTeams.teamFor(1,3);assert(team&&team->name=="Three Wolves"&&team->captain==1&&team->members.size()==4);
        assert(f.h.arenaTeams.teamFor(4,3)&&f.charters(1,23561)==0&&f.h.petitions.empty());
        // A team of that size already: no second charter of the bracket.
        assert(!f.run(1,LocalAction::PetitionBuy,9002,2,"Second Wolves"));
        // Out of reach of the petitioner nothing is sold.
        f.h.self.x=500;assert(!f.run(1,LocalAction::PetitionBuy,9002,1,"Far Team"));
    }
    std::cout<<"local petitions host tests passed\n";
    return 0;
}
