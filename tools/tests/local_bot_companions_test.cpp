// Playerbots as party companions (game/local_bots.hpp, LocalRealm's `.bot` commands): a bot joins the player's party
// through the party commands a LAN guest's client sends (PartyInvite / PartyAccept), plays its role - the tank taunts a
// creature off the healer, the healer casts the right-sized heal on the lowest member, damage assists the leader's
// target - follows in formation, travels to its leader across maps (the summon relocation) and into the leader's
// instance through the group's binding, votes Pass / Greed on the group's loot rolls, keeps Solo-Balance's instance
// scaling off while grouped, returns to its own goals when it leaves (out of the instance first), and a LAN guest of the
// party sees it as an ordinary member through the existing party and player snapshots. None of it needs a `.bot` line:
// the normal invite, the group's composition and the leader's own movements drive it (the commands only override).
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

static sockaddr_in loopback(uint16_t port){sockaddr_in a{};initAddress(a);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);return a;}
static std::vector<std::vector<uint8_t>> drain(socket_t socket){
    std::vector<std::vector<uint8_t>> packets;
    for(;;){std::array<uint8_t,MaxPacket+1> buffer{};const auto n=::recvfrom(socket,reinterpret_cast<char*>(buffer.data()),buffer.size(),net::datagramFlags(),nullptr,nullptr);
        if(n<0){assert(net::isWouldBlock(net::lastError()));break;}assert(size_t(n)<=MaxPacket);packets.emplace_back(buffer.begin(),buffer.begin()+n);}
    return packets;
}
static void deliver(LocalRealm::Impl& guest,const std::vector<uint8_t>& bytes){
    Reader r(bytes.data(),bytes.size());assert(r.u32()==WireMagic && r.u8()==WireByte);const auto type=Message(r.u8());assert(r.u16()==bytes.size());
    const auto seq=r.u32();const auto token=r.u64();guest.handleClient(type,r,guest.host,token,seq);
}
static std::shared_ptr<LocalWorldContent> companionContent(){
    auto c=rewardContent();c->quests.clear();
    c->npcs[0].health=1000;c->npcs[0].level=10;
    LocalNpcDefinition hoard=c->npcs[0];hoard.id=51;hoard.name="Hoarder";hoard.health=10;hoard.loot={{727,1},{2775,1}};c->npcs.push_back(hoard);
    LocalItemDefinition sword;sword.id=727;sword.name="Notched Shortsword";sword.stack=1;sword.quality=2;c->items.push_back(sword);
    LocalItemDefinition ore;ore.id=2775;ore.name="Silver Ore";ore.stack=20;ore.quality=2;c->items.push_back(ore);
    std::sort(c->items.begin(),c->items.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    LocalSpellDefinition taunt;taunt.id=900;taunt.name="Taunt";taunt.range=30;taunt.tauntProfile=1;taunt.durationMs=3000;
    taunt.sourceEffect[0]=114;taunt.effectAura[1]=11;c->spells.push_back(taunt);
    for(const auto& [id,amount,cost]:{std::tuple{901u,15u,1u},std::tuple{902u,40u,2u},std::tuple{903u,90u,3u}}){
        LocalSpellDefinition heal;heal.id=id;heal.name="Heal "+std::to_string(amount);heal.range=40;heal.heal=amount;heal.mana=cost;c->spells.push_back(heal);
    }
    std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    return c;
}
static LocalRealmNpc enemy(uint64_t guid,float x,float y,uint64_t target=0,uint32_t entry=50){
    auto n=rewardNpc(guid,0);n.entry=entry;n.level=10;n.health=n.maxHealth=entry==50?1000:10;n.x=n.homeX=x;n.y=n.homeY=y;n.targetGuid=target;return n;
}
static void startRealm(LocalRealm& realm,LocalRealmState state,const std::shared_ptr<LocalWorldContent>& content){
    auto& h=*realm.impl_;h.gameplay.useContent(content);h.state=state;h.realmId=321;
    h.self=rewardPlayer(1);h.self.name="Leader";h.self.level=10;h.self.race=1;h.self.classId=8;h.self.quests.clear();
    h.saved={{{1,11},h.self}};
}
static LocalRealmPlayer& bot(LocalRealm::Impl& h,uint64_t guid){for(auto& b:h.botPlayers)if(b.guid==guid)return b;assert(false);return h.botPlayers[0];}
static const LocalRealmNpc& npcOf(LocalRealm::Impl& h,uint64_t guid){for(const auto& n:h.gameplay.npcs())if(n.guid==guid)return n;assert(false);return h.gameplay.npcs()[0];}
static float distance(const LocalRealmPlayer& a,const LocalRealmPlayer& b){return std::hypot(a.x-b.x,a.y-b.y);}

int main(){
    for(const auto* id:{"261","262"}) for(uint8_t roles:{9,11,5}) {
        LocalRealm finder;
        startRealm(finder,LocalRealmState::SinglePlayer,companionContent());
        auto& host=*finder.impl_;
        host.self.level=80;
        host.self.mapId=0;host.self.x=-8949.f;host.self.y=-132.f;host.self.z=83.f;
        assert(!finder.lfgAction(LocalAction::LfgJoin,0,1,id));
        host.lastPump=std::chrono::steady_clock::now();
        assert(finder.lfgAction(LocalAction::LfgJoin,0,roles,id));
        assert(host.botPlayers.empty() && !host.lfgParty(host.self.guid));
        const auto joined=finder.lfgPackets();
        assert(!joined.empty() && finder.lfgPackets(joined.back().serial).empty());
        assert(host.pendingFinderBots.size()==4);
        const auto* helper=host.lfgPlayer(host.pendingFinderBots.front());
        std::string status;
        assert(helper);
        host.deliverChat({LocalChatChannel::Say,helper->guid,helper->name,"","automated"}, {host.self.guid},status);
        assert(host.chatInbox.empty());
        assert(host.deliverChat({LocalChatChannel::Say,host.self.guid,host.self.name,"","manual"},{host.self.guid},status));
        assert(host.chatInbox.size()==1 && host.chatInbox.front().text=="manual");
        for(int step=0;step<12;++step) finder.update(.1f);
        assert(host.botPlayers.empty() && !host.self.instanceId);
        assert(host.activePlayers().size()==1);
        const auto updates=finder.lfgPackets(joined.back().serial);
        const auto offer=std::find_if(updates.begin(),updates.end(),[](const auto& r){
            return r.kind==uint8_t(LocalLfgPacket::ProposalUpdate);
        });
        assert(offer!=updates.end() && offer->bytes.size()==60 && !offer->bytes[4] &&
               !offer->bytes[13] && offer->bytes[14]==5);
        assert(!finder.lfgAction(LocalAction::LfgJoin,0,roles,id));
        assert(host.lfg.queue().proposals().size()==1);
        const auto proposal=host.lfg.queue().proposals().begin()->second;
        unsigned tanks=0,healers=0,damage=0;
        for (const auto& [guid,v]:proposal.players) {
            tanks+=bool(v.role&2);healers+=bool(v.role&4);damage+=bool(v.role&8);
            assert(v.accept==(guid==host.self.guid?LocalLfgAnswer::Pending:LocalLfgAnswer::Agree));
        }
        assert(tanks==1 && healers==1 && damage==3);
        const auto* place=localLfgDungeon(proposal.dungeon);
        std::string maps;
        assert(place && place->map && host.gameplay.setClientMaps({{place->map,1,5,0,"Dungeon"}},maps));
        assert(!finder.lfgAction(LocalAction::LfgProposalResult,proposal.id+1,1));
        host.self.x=-8837.f;host.self.y=61.f;host.self.z=59.f;host.self.orientation=1.25f;
        assert(finder.lfgAction(LocalAction::LfgProposalResult,proposal.id,1));
        assert(!finder.lfgAction(LocalAction::LfgProposalResult,proposal.id,1));
        assert(host.botPlayers.size()==4 && host.pendingFinderBots.empty());
        host.now+=1;host.maintainLfg();
        assert(host.partyDirector.party(host.self.guid) && host.partyDirector.party(host.self.guid)->members.size()==5);
        assert(host.self.instanceId);
        for (const auto& b:host.botPlayers) assert(b.instanceId==host.self.instanceId && b.mapId==host.self.mapId);
        const auto instance=host.self.instanceId;
        assert(!finder.dungeonReturnSeconds());
        host.finishLocalDungeon(place->id,place->map,instance+1);
        assert(!finder.dungeonReturnSeconds());
        host.finishLocalDungeon(place->id,place->map,instance);
        assert(finder.dungeonReturnSeconds()==30);
        host.now+=10;
        host.finishLocalDungeon(place->id,place->map,instance);
        assert(finder.dungeonReturnSeconds()==20);
        host.now+=19.9;host.maintainLfg();
        assert(finder.dungeonReturnSeconds()==1 && host.self.instanceId==instance);
        if (roles==5) {
            assert(finder.lfgAction(LocalAction::LfgTeleport,0,1));
            assert(!finder.dungeonReturnSeconds() && !host.self.instanceId);
        }
        host.now+=.11;host.maintainLfg();
        assert(!host.self.instanceId && !host.self.hasInstanceReturn && host.self.mapId==0);
        assert(host.self.x==-8837.f && host.self.y==61.f && host.self.z==59.f && host.self.orientation==1.25f);
        assert(!host.lfgParty(host.self.guid) && host.botPlayers.empty() && !finder.dungeonReturnSeconds());
        assert(finder.lfgAction(LocalAction::LfgJoin,0,roles,id));
        assert(finder.lfgAction(LocalAction::LfgLeave,0,0));
        std::cerr<<"PASS random "<<id<<" roles="<<int(roles)<<" proposal, accept, shared instance, final boss return and requeue\n";
        host.state=LocalRealmState::Stopped;
    }
    {
        LocalRealm finder;
        startRealm(finder,LocalRealmState::SinglePlayer,companionContent());
        auto& h=*finder.impl_;
        h.self.level=80;
        assert(finder.lfgAction(LocalAction::LfgJoin,0,2,"261"));
        assert(finder.lfgAction(LocalAction::LfgLeave,0,0));
        assert(h.pendingFinderBots.empty() && h.botPlayers.empty());
        std::string status;
        assert(h.botChatCommand(".bot raid heal",status));
        auto* raid=h.partyDirector.party(h.self.guid);
        assert(raid && raid->raid && raid->members.size()==10);
        int tanks=0,healers=1,dps=0;
        for (const auto& b:h.botDirector.bots()) {
            tanks+=b.role==LocalBotRole::Tank;healers+=b.role==LocalBotRole::Healer;dps+=b.role==LocalBotRole::Dps;
        }
        assert(tanks==2 && healers==2 && dps==6);
        std::set<std::string> roster{h.self.name};
        for (const auto& p:h.botPlayers) assert(roster.insert(p.name).second);
        assert(roster.size()==10);
        std::cerr<<"PASS cancellation and single-player raid composition\n";
        h.state=LocalRealmState::Stopped;
    }

    // Exercise actual combat credit. Unclaimed loot must not hold the party.
    {
        auto content=companionContent();
        for (auto entry:{639u,644u}) {
            auto npc=content->npcs[0];npc.id=entry;npc.health=1;
            content->npcs.push_back(npc);
        }
        LocalRealm finder;
        startRealm(finder,LocalRealmState::SinglePlayer,content);
        auto& h=*finder.impl_;h.self.level=20;h.self.mapId=0;h.self.x=-8900;h.self.z=92;
        std::string why;
        assert(h.gameplay.setClientMaps({{0,0,0,0,"World"},{36,1,5,0,"Deadmines"}},why));
        assert(finder.lfgAction(LocalAction::LfgJoin,0,9,"6"));
        for(int i=0;i<10;++i){h.now+=.1;h.maintainLfg();}
        assert(h.lfg.queue().proposals().size()==1);
        const auto offer=h.lfg.queue().proposals().begin()->first;
        h.self.falling=true;
        assert(!finder.lfgAction(LocalAction::LfgProposalResult,offer,1));
        assert(h.botPlayers.empty() && !h.self.instanceId);
        h.self.falling=false;
        assert(finder.lfgAction(LocalAction::LfgProposalResult,offer,1));
        assert(h.self.mapId==36 && h.self.instanceId);
        for (auto entry:{644u,639u}) {
            auto enemy=rewardNpc(10000+entry,1);enemy.entry=entry;enemy.mapId=36;enemy.instanceId=h.self.instanceId;
            enemy.x=enemy.homeX=h.self.x;enemy.y=enemy.homeY=h.self.y;enemy.z=enemy.homeZ=h.self.z;
            enemy.health=enemy.maxHealth=1;
            rewardKill(h.gameplay,h.self,h.activePlayers(),enemy);
            h.maintainLfg();
            assert(finder.dungeonReturnSeconds()==(entry==639?30:0));
        }
        assert(h.gameplay.npcs().front().lootable);
        h.now+=29.99;h.maintainLfg();
        assert(h.self.instanceId && finder.dungeonReturnSeconds()==1);
        h.now+=.02;h.maintainLfg();
        assert(!h.self.instanceId && h.self.x==-8900 && h.self.z==92 && h.botPlayers.empty());
        std::cerr<<"PASS Deadmines kill credit, no early exit on first boss, 30s return with unclaimed loot\n";
        h.state=LocalRealmState::Stopped;
    }
    for (bool declined:{false,true}) {
        LocalRealm finder;
        startRealm(finder,LocalRealmState::SinglePlayer,companionContent());
        auto& h=*finder.impl_;h.self.level=80;
        assert(finder.lfgAction(LocalAction::LfgJoin,0,11,"262"));
        for(int i=0;i<10;++i){h.now+=.1;h.maintainLfg();}
        assert(h.lfg.queue().proposals().size()==1);
        const auto offer=h.lfg.queue().proposals().begin()->second;
        if (declined) assert(finder.lfgAction(LocalAction::LfgProposalResult,offer.id,0));
        else h.now+=41;
        h.maintainLfg();
        assert(!finder.lfgAction(LocalAction::LfgProposalResult,offer.id,1));
        assert(!h.self.instanceId && h.pendingFinderBots.empty() && h.finderSeats.empty());
        assert(h.botPlayers.empty() && h.botDirector.bots().empty() && !h.lfgParty(h.self.guid));
        assert(h.lfg.queue().queueEntries().empty());
        h.state=LocalRealmState::Stopped;
    }
    const auto content=companionContent();
    LocalRealm realm;startRealm(realm,LocalRealmState::SinglePlayer,content);auto& h=*realm.impl_;
    // Invite and accept: `.bot add` makes a companion of the leader's level beside it and sends the leader's own
    // PartyInvite; the bot answers with PartyAccept on its next tick and is an ordinary member of the party.
    assert(realm.sendChat(LocalChatChannel::Say,".bot add warrior"));
    assert(h.botPlayers.size()==1&&h.partyDirector.invitation(h.botPlayers[0].guid));
    const uint64_t tank=h.botPlayers[0].guid;
    h.tickBots(.25f);h.tickBots(.25f);h.syncParty(true); // the answer, then the group it joined
    assert(h.partyDirector.party(1)&&h.partyDirector.party(1)->members.size()==2&&h.partyDirector.party(tank)==h.partyDirector.party(1));
    assert(h.botDirector.state(tank)->leader==1&&h.botDirector.state(tank)->role==LocalBotRole::Tank&&bot(h,tank).level==10);
    assert(realm.sendChat(LocalChatChannel::Say,".bot add priest"));const uint64_t healer=h.botPlayers.back().guid;
    assert(realm.sendChat(LocalChatChannel::Say,".bot add mage dps"));const uint64_t dps=h.botPlayers.back().guid;
    h.tickBots(.25f);h.tickBots(.25f);h.syncParty(true);
    assert(h.partyDirector.party(1)->members.size()==4&&realm.partyView().members.size()==4);
    assert(h.botDirector.state(healer)->role==LocalBotRole::Healer&&h.botDirector.state(dps)->role==LocalBotRole::Dps);
    assert(std::any_of(realm.partyView().members.begin(),realm.partyView().members.end(),[&](const auto& m){return m.guid==healer&&m.classId==5;}));
    // A bot more than ten levels from the inviter declines (PartyDecline).
    {LocalRealm other;startRealm(other,LocalRealmState::SinglePlayer,content);auto& o=*other.impl_;
     std::string why;const auto far=o.spawnCompanion(1,LocalBotRole::Tank,why);bot(o,far).level=30;
     assert(o.runCommand(o.self,LocalRealmCommand{LocalAction::PartyInvite,far},why));o.tickBots(.25f);
     assert(!o.partyDirector.party(far)&&!o.partyDirector.invitation(far));}
    std::cout<<"PASS bot companions: .bot add spawns a level-matched bot, the leader's PartyInvite, the bot's PartyAccept (a bot ten levels off declines)\n";

    // Their spellbooks for the fights below: the tank's taunt, the healer's three heals, the damage spell.
    bot(h,tank).knownSpells={1,900};bot(h,healer).knownSpells={901,902,903};bot(h,dps).knownSpells={1};
    for(const auto guid:{tank,healer,dps}){auto& b=bot(h,guid);b.resourceType=LocalResourceType::Mana;b.mana=b.maxMana=100;b.health=b.maxHealth=100;b.x=-3;b.y=0;b.z=0;}
    const auto ticks=[&](int n){for(int i=0;i<n;++i){h.tickBots(.25f);for(auto& b:h.botPlayers){b.globalCooldownMs=0;b.cooldowns.clear();b.castingSpellId=0;}}};
    // Tank: a creature on the healer is taunted off it (SPELL_EFFECT_ATTACK_ME + MOD_TAUNT through the cast path).
    h.gameplay.setRemoteNpcs({enemy(20,6,0,healer)});
    ticks(4);
    assert(bot(h,tank).attackTarget==20);
    {const auto& n=npcOf(h,20);assert(std::any_of(n.taunts.begin(),n.taunts.end(),[&](const LocalNpcTaunt& t){return t.casterGuid==tank&&t.spellId==900;}));}
    std::cout<<"PASS bot companions: the tank taunts the creature attacking the healer and fights it\n";
    // Healer: the lowest member gets the smallest heal that covers what it misses (60 missing: the 90; 30: the 40).
    h.gameplay.setRemoteNpcs({});ticks(2);
    h.self.health=40;bot(h,dps).health=90;uint32_t mana=bot(h,healer).mana;
    ticks(2);
    assert(h.self.health>40&&mana-bot(h,healer).mana==3);
    h.self.health=70;mana=bot(h,healer).mana;ticks(2);
    assert(h.self.health>70&&mana-bot(h,healer).mana==2);
    h.self.health=h.self.maxHealth;bot(h,dps).health=100;mana=bot(h,healer).mana;ticks(2);
    assert(mana==bot(h,healer).mana); // nobody below 75 %: no heal
    std::cout<<"PASS bot companions: the healer heals the lowest member with the right-sized heal and spends nothing when all are well\n";
    // Damage: the leader's target, not the nearer creature that attacks nobody.
    h.gameplay.setRemoteNpcs({enemy(30,8,4),enemy(31,4,-2)});h.self.attackTarget=30;
    ticks(4);
    assert(bot(h,dps).attackTarget==30&&npcOf(h,30).health<1000&&npcOf(h,31).health==1000);
    h.self.attackTarget=0;
    std::cout<<"PASS bot companions: damage assists the leader's target\n";

    // Commands: .bot stay holds them, .bot follow brings them along in formation, .bot attack names the selected
    // creature, .bot role changes a role, .bot list reports the party.
    h.gameplay.setRemoteNpcs({});ticks(2);
    assert(realm.sendChat(LocalChatChannel::Say,".bot stay"));
    ticks(2);const auto held=bot(h,dps);
    h.self.x=30;h.self.y=0;ticks(20);
    assert(std::hypot(bot(h,dps).x-held.x,bot(h,dps).y-held.y)<0.6f&&h.botDirector.state(dps)->staying);
    assert(realm.sendChat(LocalChatChannel::Say,".bot follow"));
    ticks(40);
    for(const auto guid:{tank,healer,dps})assert(distance(bot(h,guid),h.self)<8.f&&h.botDirector.state(guid)->activity==LocalBotActivity::Following);
    h.gameplay.setRemoteNpcs({enemy(40,40,6)});realm.setChatSelection(40);
    assert(realm.sendChat(LocalChatChannel::Say,".bot attack"));
    ticks(6);
    assert(bot(h,dps).attackTarget==40&&bot(h,tank).attackTarget==40&&npcOf(h,40).health<1000);
    assert(realm.sendChat(LocalChatChannel::Say,".bot role heal "+bot(h,dps).name)&&h.botDirector.state(dps)->role==LocalBotRole::Healer);
    assert(realm.sendChat(LocalChatChannel::Say,".bot role dps "+bot(h,dps).name)&&h.botDirector.state(dps)->role==LocalBotRole::Dps);
    assert(realm.sendChat(LocalChatChannel::Say,".bot list")&&realm.actionStatus().find(bot(h,healer).name)!=std::string::npos);
    assert(!realm.sendChat(LocalChatChannel::Say,".bot add nobody"));
    h.gameplay.setRemoteNpcs({});assert(realm.sendChat(LocalChatChannel::Say,".bot follow"));ticks(30);
    std::cout<<"PASS bot companions: .bot stay / follow / attack / role / list\n";

    // Loot: the group's roll (GROUP_LOOT, uncommon and up) - the bots pass on the sword the leader may wear and greed
    // the ore, through LootRollVote.
    {
        h.gameplay.setRemoteNpcs({enemy(50,h.self.x+3,0,0,51)});
        for(auto& b:h.botPlayers){b.x=h.self.x-2;b.y=1;}
        std::string why;h.self.globalCooldownMs=0;
        assert(h.executeCommand(h.self,LocalRealmCommand{LocalAction::CastSpell,50,1},why));
        assert(npcOf(h,50).dead);
        assert(h.executeCommand(h.self,LocalRealmCommand{LocalAction::Loot,50},why));
        assert(h.gameplay.lootRolls().size()==2);
        ticks(1);
        for(const auto& roll:h.gameplay.lootRolls()){
            for(size_t i=0;i<roll.players.size();++i)if(h.botDirector.state(roll.players[i]))
                assert(roll.votes[i]==(roll.itemId==727?0:2));
        }
    }
    std::cout<<"PASS bot companions: group loot rolls - Pass on gear the leader can use, Greed on the rest, never Need\n";

    // Travel: far on the same map and onto another map, the summon relocation to the leader.
    h.self.x=400;ticks(1);
    for(const auto guid:{tank,healer,dps})assert(distance(bot(h,guid),h.self)<5.f);
    h.self.mapId=1;h.self.x=100;h.self.y=100;ticks(1);
    for(const auto guid:{tank,healer,dps})assert(bot(h,guid).mapId==1&&bot(h,guid).instanceId==0&&distance(bot(h,guid),h.self)<5.f);
    std::cout<<"PASS bot companions: they travel to the leader beyond 100 yd and across maps\n";

    // The instance: the leader zones in through the group's binding; the bots follow into the same instance (the
    // party's instance owner), Solo-Balance's instance scaling stays off while they are grouped.
    {
        std::string error;assert(h.gameplay.setClientMaps({{36,1,10,0,"Deadmines"}},error));
        LocalSoloBalance dungeons;dungeons.enabled=dungeons.instanceScaling=true;realm.setSoloBalance(dungeons);
        h.syncParty(true);
        assert(h.gameplay.teleportToFinderDungeon(h.self,36,10,10,0,0,h.activePlayers(),error));
        const auto instance=h.self.instanceId;assert(instance);
        ticks(1);
        for(const auto guid:{tank,healer,dps})assert(bot(h,guid).mapId==36&&bot(h,guid).instanceId==instance);
        auto boss=enemy(60,20,10);boss.mapId=36;boss.instanceId=instance;boss.health=500;h.gameplay.setRemoteNpcs({boss});
        for(int i=0;i<4;++i)h.tickAuthoritySimulation(.25f);
        assert(realm.effectiveSoloBalance().instances()&&!npcOf(h,60).soloScaled&&npcOf(h,60).maxHealth==1000);
        std::cout<<"PASS bot companions: into the leader's instance through the group binding; solo instance scaling off while grouped\n";
        // Leaving: a removed bot returns to its own goals, out of the instance first; .bot remove dismisses the rest.
        assert(realm.partyCommand(LocalPartyAction::Remove,tank));
        h.tickBots(.25f);
        assert(!h.botDirector.state(tank)->leader&&bot(h,tank).instanceId==0&&h.botDirector.state(tank)->activity==LocalBotActivity::Idle);
        assert(realm.sendChat(LocalChatChannel::Say,".bot remove all"));
        assert(!h.partyDirector.party(1)&&h.botPlayers.size()==1);
        h.syncParty(true);for(int i=0;i<4;++i)h.tickAuthoritySimulation(.25f);
        assert(npcOf(h,60).soloScaled); // alone again: the instance is sized for one
        std::cout<<"PASS bot companions: a removed bot leaves the instance and plays on its own; .bot remove dismisses companions; alone, scaling returns\n";
    }

    // The default, without a single `.bot` line: bots met in the world are invited by name through the party UI's own
    // invite (InviteUnit -> partyPlayerByName -> PartyInvite); the group's composition picks their roles (the paladin
    // tanks, the warrior then deals damage, the priest heals, the shaman deals damage), they follow, defend a member,
    // sit when the leader sits and get up with it.
    {
        LocalRealm world;startRealm(world,LocalRealmState::SinglePlayer,content);auto& w=*world.impl_;
        std::string why;std::vector<uint64_t> met;
        for(const uint8_t cls:{uint8_t(2),uint8_t(1),uint8_t(5),uint8_t(7)})met.push_back(w.spawnCompanion(cls,LocalBotRole::Dps,why,false));
        for(auto& b:w.botPlayers){b.x=30;b.y=5;b.z=0;}
        w.refreshPlayers();
        const auto beat=[&](int n){for(int i=0;i<n;++i){w.tickBots(.25f);for(auto& b:w.botPlayers){b.globalCooldownMs=0;b.cooldowns.clear();b.castingSpellId=0;}}};
        for(const auto guid:met){
            assert(world.partyCommand(LocalPartyAction::Invite,world.partyPlayerByName(bot(w,guid).name)));
            beat(2);assert(w.partyDirector.party(guid)==w.partyDirector.party(1));
        }
        const auto role=[&](size_t i){return w.botDirector.state(met[i])->role;};
        assert(role(0)==LocalBotRole::Tank&&role(1)==LocalBotRole::Dps&&role(2)==LocalBotRole::Healer&&role(3)==LocalBotRole::Dps);
        for(const auto guid:met){auto& b=bot(w,guid);b.knownSpells={1};b.resourceType=LocalResourceType::Mana;b.mana=b.maxMana=100;b.health=b.maxHealth=100;}
        bot(w,met[0]).knownSpells={1,900};
        w.self.x=60;w.self.y=0;beat(40);
        for(const auto guid:met)assert(distance(bot(w,guid),w.self)<8.f&&w.botDirector.state(guid)->activity==LocalBotActivity::Following);
        w.gameplay.setRemoteNpcs({enemy(70,66,3,met[3])});beat(4);
        assert(bot(w,met[0]).attackTarget==70&&bot(w,met[1]).attackTarget==70&&npcOf(w,70).health<1000);
        {const auto& n=npcOf(w,70);assert(std::any_of(n.taunts.begin(),n.taunts.end(),[&](const LocalNpcTaunt& t){return t.casterGuid==met[0];}));}
        w.gameplay.setRemoteNpcs({});beat(4);
        w.self.standState=kLocalStandStateSit;beat(4);
        for(const auto guid:met)assert(bot(w,guid).standState!=kLocalStandStateStand&&w.botDirector.state(guid)->activity==LocalBotActivity::Resting);
        w.self.standState=kLocalStandStateStand;w.self.x=90;beat(30);
        for(const auto guid:met)assert(bot(w,guid).standState==kLocalStandStateStand&&distance(bot(w,guid),w.self)<8.f);
        std::cout<<"PASS bot companions (no commands): the normal invite by name, roles from the group's composition, following, defending a member, resting with the leader\n";
    }

    // Pets through the realm's own paths: a warlock companion summons its demon out of combat (CMSG_CAST_SPELL ->
    // Spell::EffectSummonPet), admitted into the bot's transient stable - no durable record, the realm's pet number
    // counter untouched; the demon is sent at the leader's target and attacks it; a dismissed demon is summoned
    // again once the fight is over; the realm's save leaves the bot's pet out (its learned Firebolt included).
    {
        auto pc=std::make_shared<LocalWorldContent>(*content);
        LocalSpellDefinition summon;summon.id=50000;summon.name="Summon Imp";summon.clientSpell=true;summon.summonPetEntry=416;
        summon.summonPetKind=uint8_t(LocalPetKind::Controlled);summon.summonPetEffectSlot=0;
        pc->spells.push_back(summon);
        std::sort(pc->spells.begin(),pc->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        char temp[]="/tmp/wowps-bot-pet-XXXXXX";const auto* directory=mkdtemp(temp);assert(directory);
        LocalRealm pets;startRealm(pets,LocalRealmState::SinglePlayer,pc);auto& p=*pets.impl_;p.directory=directory;
        assert(pets.sendChat(LocalChatChannel::Say,".bot add warlock"));const uint64_t lock=p.botPlayers.back().guid;
        // Its spellbook before it joins (a warlock that knows no summon looks again only after PetProbeSeconds).
        {auto& b=bot(p,lock);b.knownSpells={1,50000};b.resourceType=LocalResourceType::Mana;b.mana=b.maxMana=100;b.health=b.maxHealth=100;b.x=-3;b.y=0;b.z=0;}
        p.tickBots(.25f);p.tickBots(.25f);p.syncParty(true);
        assert(p.partyDirector.party(lock)&&p.partyDirector.party(lock)==p.partyDirector.party(1));
        const auto counter=p.nextStablePetNumber;
        const auto beat=[&](int n){for(int i=0;i<n;++i){p.tickBots(.25f);p.tickAuthoritySimulation(.25f);
            for(auto& b:p.botPlayers){b.globalCooldownMs=0;b.cooldowns.clear();}}};
        beat(12);
        const auto* imp=p.gameplay.controlledPet(lock);
        assert(imp&&imp->entry==416&&imp->ownerGuid==lock&&imp->petNumber>=0xF0000000u);
        assert(p.botStables.count(lock)&&p.botStables[lock].currentPet&&p.botStables[lock].currentPet->petNumber==imp->petNumber);
        assert(p.nextStablePetNumber==counter&&!p.findSaved(lock));
        const uint64_t first=imp->guid;
        p.gameplay.setRemoteNpcs({enemy(20,4,0,1)});
        p.self.attackTarget=20;
        beat(8);
        assert(p.botDirector.state(lock)->petVictim==20&&bot(p,lock).attackTarget==20&&p.gameplay.controlledPet(lock)&&p.gameplay.controlledPet(lock)->targetGuid==20);
        std::string why;assert(p.runCommand(bot(p,lock),LocalRealmCommand{LocalAction::DismissPet},why));
        assert(!p.gameplay.controlledPet(lock));
        beat(8);
        assert(!p.gameplay.controlledPet(lock)); // not in the fight
        p.gameplay.setRemoteNpcs({});p.self.attackTarget=0;
        bot(p,lock).mana=bot(p,lock).maxMana; // done drinking: a bot low on mana sits first, then summons
        beat(12);
        assert(p.gameplay.controlledPet(lock)&&p.gameplay.controlledPet(lock)->guid!=first);
        assert(!p.gameplay.controlledPet(lock)->spellBook.spells.empty()&&p.saveRealm());
        LocalRealm loaded;loaded.impl_->gameplay.useContent(pc);
        assert(loaded.impl_->parseSave(std::string(directory)+"/realm.wprs"));
        assert(std::none_of(loaded.impl_->gameplay.pets().begin(),loaded.impl_->gameplay.pets().end(),[&](const LocalRealmPet& s){return s.ownerGuid==lock;}));
        std::cout<<"PASS bot companions: a warlock bot summons its demon through the cast path (transient stable), sends it at the leader's target, summons again after a dismissal out of combat; not saved\n";
    }

    // LAN: the host's party with a guest and a bot. The guest sees the bot in the party snapshot (PartyState) and in
    // the player snapshot, through the existing packets.
    {
        char temp[]="/tmp/wowps-bot-lan-XXXXXX";const auto* directory=mkdtemp(temp);assert(directory);
        LocalRealm hostRealm,guestRealm;startRealm(hostRealm,LocalRealmState::Hosting,content);auto& host=*hostRealm.impl_;auto& g=*guestRealm.impl_;
        g.state=LocalRealmState::Connected;g.realmId=host.realmId;host.directory=directory;
        g.self=host.self;g.self.guid=2;g.self.name="Guest";
        host.saved={{{1,11},host.self},{{2,22},g.self}};
        assert(host.openSocket(0)&&g.openSocket(0));g.host=loopback(host.port);g.session=987;
        LocalRealm::Impl::Peer peer;peer.guid=2;peer.identity={2,22};peer.address=loopback(g.port);peer.session=g.session;peer.loading=false;host.peers.push_back(peer);
        assert(hostRealm.partyCommand(LocalPartyAction::Invite,2));
        std::string why;const auto id=host.partyDirector.invitation(2)->id;
        assert(host.runCommand(host.saved[1].player,LocalRealmCommand{LocalAction::PartyAccept,0,id},why));
        assert(hostRealm.sendChat(LocalChatChannel::Say,".bot add priest"));const auto priest=host.botPlayers.back().guid;
        host.tickBots(.25f);host.syncParty(true);
        assert(host.partyDirector.party(2)->members.size()==3);
        host.refreshPlayers();
        host.sendParty(host.peers[0]);for(const auto& p:drain(g.socket))deliver(g,p);
        assert(guestRealm.partyView().members.size()==3&&std::any_of(guestRealm.partyView().members.begin(),guestRealm.partyView().members.end(),
            [&](const LocalPartyMember& m){return m.guid==priest&&m.classId==5&&m.name==host.botPlayers.back().name;}));
        for(const auto& page:host.snapshotPages())host.send(Message::Snapshot,host.peers[0].session,page,host.peers[0].address);
        for(const auto& p:drain(g.socket))deliver(g,p);
        assert(std::any_of(g.players.begin(),g.players.end(),[&](const LocalRealmPlayer& p){return p.guid==priest;}));
        // A guest's own `.bot` line is no order: the host runs the bots.
        assert(!guestRealm.sendChat(LocalChatChannel::Say,".bot list"));
        std::cout<<"PASS bot companions: a LAN guest of the party sees the bot as a member (party and player snapshots)\n";
    }
    return 0;
}
