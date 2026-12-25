#include "game/local_battleground_snapshot.hpp"
#include "game/local_arathi_basin_snapshot.hpp"
#include "game/local_gameplay.hpp"
#include "game/handler_types.hpp"
#include "game/local_arena_scoreboard.hpp"
#include "game/local_bg_spirit_snapshot.hpp"
#include "game/local_wsg_snapshot.hpp"
#include "game/local_eye_of_the_storm_snapshot.hpp"
#include "game/local_alterac_valley_snapshot.hpp"
#include "game/local_strand_of_the_ancients_snapshot.hpp"
#include "game/local_isle_of_conquest_snapshot.hpp"
#include "game/local_outdoor_pvp.hpp"
#include "game/local_npc_spirit_flags.hpp"
#include "game/local_bg_spirit_channel.hpp"
#include "game/local_bg_spirit_channel_fields.hpp"
#include <unordered_map>
#include <unordered_set>
#include <tuple>
#include "game/entity.hpp"
#include "game/protocol_constants.hpp"
#include "game/bg_score_defs.hpp"
#include <cassert>
#include <functional>
#include <map>
#include <cstdio>
#include <cmath>
#include <limits>
#include <string_view>
#include <iostream>
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}
#define LOG_WARNING(...) ((void)0)
#define LOG_INFO(...) ((void)0)
#define LOG_DEBUG(...) ((void)0)
namespace wowee::game {
// Socket facade only: actual handler bodies below choose Native vs external.
enum class Opcode { CMSG_AREA_SPIRIT_HEALER_QUERY,CMSG_AREA_SPIRIT_HEALER_QUEUE,CMSG_SPELLCLICK };
static uint16_t wireOpcode(Opcode op){return uint16_t(op);}
namespace network {struct Packet {uint16_t op;uint64_t guid=0;explicit Packet(uint16_t o):op(o){}void writeUInt64(uint64_t g){guid=g;}};}
namespace request { inline network::Packet enableTaxi(uint64_t guid) { network::Packet p(100); p.writeUInt64(guid); return p; } }
struct UiSocket {unsigned sent=0;uint64_t guid=0;void send(const network::Packet& p){++sent;guid=p.guid;}};
struct GossipHelloPacket {static network::Packet build(uint64_t guid){network::Packet p(99);p.writeUInt64(guid);return p;}};
// 4.1878 the external realm's direct flight master / trainer / tabard designer requests (none in this fixture).
struct TaxiQueryAvailableNodesPacket {static network::Packet build(uint64_t guid){network::Packet p(100);p.writeUInt64(guid);return p;}};
struct TrainerListPacket {static network::Packet build(uint64_t guid){network::Packet p(101);p.writeUInt64(guid);return p;}};
struct TabardVendorActivatePacket {static network::Packet build(uint64_t guid){network::Packet p(102);p.writeUInt64(guid);return p;}};
struct UiRealm {
    unsigned interactions=0;uint64_t interactionGuid=0;bool interactionAccepted=true;
    bool interact(uint64_t guid){++interactions;interactionGuid=guid;return interactionAccepted;}
    LocalBgOwnerView view;
    LocalArenaScoreView score;
    LocalArenaScoreView arenaScoreView()const{return score;}
    LocalWsgView wsg;
    LocalWsgView battlegroundObjectiveView()const{return wsg;}
    LocalAbView ab;
    LocalAbView arathiBasinView()const{return ab;}
    // 4.950 the later battlegrounds' views (empty: no such match) and the outdoor PvP states.
    LocalEyView eyeOfTheStormView()const{return {};}
    LocalAvView alteracValleyView()const{return {};}
    LocalSaView strandOfTheAncientsView()const{return {};}
    LocalIcView isleOfConquestView()const{return {};}
    std::vector<std::pair<uint32_t,uint32_t>> outdoorWorldStates()const{return {};}
    LocalBgSpiritView spirit;
    unsigned spiritQueries=0,spiritQueues=0;uint64_t spiritGuide=0;bool spiritAdmitted=true;
    LocalBgSpiritView battlegroundSpiritView()const{return spirit;}
    bool queryBattlegroundSpiritHealer(uint64_t guide){++spiritQueries;spiritGuide=guide;return spiritAdmitted;}
    bool queueBattlegroundSpiritHeal(uint64_t guide){++spiritQueues;spiritGuide=guide;return spiritAdmitted;}
    std::vector<LocalBgProfile> profiles;
    LocalMapDefinition map{489,3,20,0,"Warsong"};
    uint64_t answered=0,left=0,npc=0;uint32_t joined=0;bool accept=false,group=false;
    unsigned departed=0,joins=0;uint8_t arenaSize=0;bool rated=false,offersEnabled=true;
    bool leaveInstance(){++departed;return true;}
    const LocalBgOwnerView& battlegroundView()const{return view;}
    const std::vector<LocalBgProfile>& battlegroundProfiles()const{return profiles;}
    const LocalMapDefinition* clientMap(uint32_t)const{return &map;}
    bool answerBattleground(uint64_t id,bool yes){answered=id;accept=yes;return true;}
    std::vector<uint32_t> battlegroundProfilesForNpc(uint64_t service)const{
        if(!offersEnabled)return {};if(service==8800)return {2};if(service==8801)return {4};return {};
    }
    bool leaveBattlegroundQueue(uint64_t id){left=id;return true;}
    bool joinBattleground(uint64_t service,uint32_t id,bool asGroup,uint8_t size=0,bool isRated=false){
        ++joins;npc=service;joined=id;group=asGroup;arenaSize=size;rated=isRated;return true;
    }
};
struct UiSocial {
    std::array<BgQueueSlot,3> queues{};std::vector<AvailableBgInfo> available;
    unsigned declined=0,accepted=0,joined=0,listed=0,left=0;
    BgScoreboardData scoreboard;unsigned pvpRequests=0;
    const BgScoreboardData* getBgScoreboard()const{return &scoreboard;}
    void requestPvpLog(){++pvpRequests;}
    void leaveBattlefield(){++left;}
    const auto& getBgQueues()const{return queues;}
    const auto& getAvailableBgs()const{return available;}
    void declineBattlefield(uint32_t){++declined;}
    void acceptBattlefield(uint32_t){++accepted;}
    void joinBattlefield(uint64_t,uint32_t,uint32_t,bool){++joined;}
    void requestBattlefieldList(uint32_t){++listed;}
    bool hasPendingBgInvite()const{return true;}
};
class GameHandler {
public:
    using BgQueueSlot=wowee::game::BgQueueSlot;using AvailableBgInfo=wowee::game::AvailableBgInfo;
    using BgScoreboardData=wowee::game::BgScoreboardData;
    bool localExploration_=true;
    std::unordered_map<uint64_t,bool> taxiNpcHasRoutes_;
    mutable BgScoreboardData localArenaScoreboard_;LocalArenaScoreView localArenaScoreEventView_;
    uint64_t localBgSpiritEventGuid_=0;uint32_t localBgSpiritEventPosition_=0;
    mutable std::unordered_map<uint32_t,uint32_t> localWsgWorldStates_;
    mutable uint32_t localWsgWorldStateMap_=0;
    mutable std::optional<uint32_t> localWsgRemainingMs_;
    std::unordered_map<uint32_t,uint32_t> localWsgEventStates_;
    uint32_t localWsgEventMap_=0,localWsgEventSecond_=0;
    std::unordered_map<uint32_t,uint32_t> worldStates_;uint32_t worldStateMapId_=0;
    bool refreshLocalWsgWorldStates()const;
    void updateLocalWsgWorldStateEvents();
    const std::unordered_map<uint32_t,uint32_t>& getWorldStates()const;
    std::optional<uint32_t> getWorldState(uint32_t)const;
    uint32_t getWorldStateMapId()const;
    std::optional<uint32_t> getLocalWsgRemainingMs()const;
    uint64_t areaSpiritHealerGuid_=0;float areaSpiritHealerSeconds_=0;
    UiSocket* socket=nullptr;bool inWorld=true;
    EntityManager entities;bool playerDead=false,playerGhost=false;
    EntityManager& getEntityManager(){return entities;}
    bool isPlayerDead()const{return playerDead;}
    bool isPlayerGhost()const{return playerGhost;}
    bool isInWorld()const{return inWorld;}
    float getAreaSpiritHealerTime()const{return areaSpiritHealerSeconds_;}
    UiRealm* realm=nullptr;UiSocial* socialHandler_=nullptr;
    mutable std::array<BgQueueSlot,3> localBgUiQueues_{};
    mutable std::array<uint64_t,3> localBgUiTickets_{};mutable uint64_t localBgUiOwner_=0;
    mutable std::vector<AvailableBgInfo> localBgAvailable_;uint32_t localBgRequestedProfile_=0;
    uint64_t localBgBattlemasterGuid_=0;
    std::unordered_map<uint64_t,uint32_t> localSpiritChannelUnits_;
    std::function<uint32_t(uint64_t)> unitRenderInstanceResolver_;
    std::function<void(uint64_t,bool,bool,SpellCastType)> spellCastAnimCallback_;
    void syncLocalRealmSpiritChannel(const LocalRealmNpc&,Unit&);
    void clearLocalRealmSpiritChannel(uint64_t);
    void clearLocalRealmSpiritChannels();
    uint32_t currentMap=0;
    uint64_t localBgEventRevision_=UINT64_MAX,localBgEventOwner_=0;
    struct BattlemasterEntry{std::string name;};std::map<uint32_t,BattlemasterEntry> battlemasterList_;
    std::function<void(const std::string&,const std::vector<std::string>&)> addonEventCallback_;
    bool resurrectRequestPending_=false,resurrectIsSpiritHealer_=false;uint64_t resurrectCasterGuid_=0;std::string resurrectCasterName_; // 4.950
    void fireAddonEvent(const std::string& event,const std::vector<std::string>& args){if(addonEventCallback_)addonEventCallback_(event,args);}
    UiRealm* localServiceRealm()const{return realm;}
    void getBattlemasterInfo(uint32_t){}
    uint64_t getLocalBattlemasterGuid()const;
    bool isLocalBattlemasterArena()const;
    uint32_t getCurrentMapId()const{return currentMap;}
    bool isArenaMap(uint32_t map)const{return map==559;}
    bool isGossipWindowOpen()const{return false;}
    struct Gossip {uint64_t npcGuid=0;};Gossip getCurrentGossip()const{return {};}
    bool openLocalBattlemaster(uint64_t);
    void closeLocalBattlemaster();
    bool refreshLocalBattlegroundQueues()const;
    void updateLocalBattlegroundClientEvents();
    const std::array<BgQueueSlot,3>& getBgQueues()const;
    const std::vector<AvailableBgInfo>& getAvailableBgs()const;
    void declineBattlefield(uint32_t);void acceptBattlefield(uint32_t);
    bool hasPendingBgInvite()const;
    void joinBattlefield(uint64_t,uint32_t,uint32_t,bool,uint8_t=0,bool=false);
    void requestBattlefieldList(uint32_t);
    void leaveBattlefield();
    const BgScoreboardData* getBgScoreboard()const;
    void requestPvpLog();
    void queryAreaSpiritHealer(uint64_t);void queueAreaSpiritHeal();
    bool interactWithAreaSpiritHealer(uint64_t);
    void interactWithNpc(uint64_t);
    std::function<void(uint64_t)> localNpcDialogueCallback_;
    // 4.1508 / 4.1512 the external realm's arena join, battlemaster hello and player-vehicle entry: no vehicle or
    // party in this fixture, and the hello / arena join are never reached by its gossip units.
    std::unordered_set<uint64_t> playerVehicleIds_;uint32_t vehicleId_=0;
    struct PartyMember{uint64_t guid=0;};struct PartyData{std::vector<PartyMember> members;};
    const PartyData& getPartyData()const{static const PartyData none;return none;}
    void sendEnterPlayerVehicle(uint64_t){}
    void sendBattlemasterHello(uint64_t){}
    void sendBattlemasterJoinArena(uint64_t,uint8_t,bool,bool){}
};
// Actual current producer/getter/callback bodies extracted by the runner. The
// service/renderer facade is a fixture, not a FrameXML or physical PS4 proof.
#include "bg_ui_producers.inc"
} // namespace wowee::game
using namespace wowee::game;
static GameHandler* currentHandler=nullptr;
static GameHandler* getGameHandler(lua_State*){return currentHandler;}
static uint32_t& selectedBattlegroundTypeId(){static uint32_t id=0;return id;}
namespace game=wowee::game;
static int luaReturnNil(lua_State* L){lua_pushnil(L);return 1;}
// Actual consumer bodies, executed by the vendored Lua5.1 VM. Service/renderer
// facades remain authored; this is not installed FrameXML or physical PS4 proof.
#include "bg_ui_lua_consumers.inc"
static int& scoreFaction=battlefieldScoreFaction();
static std::string& scoreColumn=battlefieldSortColumn();
static bool& scoreDescending=battlefieldSortDescending();
static void eval(lua_State* L,const char* source){
    if(luaL_dostring(L,source)!=0){std::cerr<<lua_tostring(L,-1)<<'\n';assert(false);}
    lua_settop(L,0);
}
int main(int argc,char** argv){
    assert(argc==2);
    UpdateFieldTable fieldTable;assert(fieldTable.loadFromJson(argv[1]));
    setActiveUpdateFieldTable(&fieldTable);
    assert(fieldIndex(UF::UNIT_FIELD_CHANNEL_OBJECT_LO)==20);
    assert(fieldIndex(UF::UNIT_FIELD_CHANNEL_OBJECT_HI)==21);
    assert(fieldIndex(UF::UNIT_CHANNEL_SPELL)==22);
    assert(fieldIndex(UF::UNIT_MOD_CAST_SPEED)==80);
    {
        GameHandler channels;LocalRealmNpc guide;
        guide.guid=0xf130000940000001ULL;guide.entry=13116;guide.mapId=489;guide.instanceId=9;
        guide.health=500;guide.npcSpiritServicesKnown=true;guide.npcSpiritGuide=true;
        auto actor=std::make_shared<Unit>(guide.guid);channels.entities.addEntity(guide.guid,actor);
        actor->setField(0,73);actor->setField(18,91);actor->setField(24,500);actor->setField(83,17);
        unsigned starts=0,stops=0;
        channels.unitRenderInstanceResolver_=[](uint64_t){return 7u;};
        channels.spellCastAnimCallback_=[&](uint64_t guid,bool start,bool channel,SpellCastType type) {
            assert(guid==guide.guid&&channel&&type==SpellCastType::OMNI);
            start?++starts:++stops;
        };
        channels.syncLocalRealmSpiritChannel(guide,*actor);
        assert(!starts&&!actor->hasField(22)); // Role/template alone cannot manufacture a channel.
        guide.bgSpiritChannel=true;assert(localBgSpiritChannelActive(guide));
        channels.syncLocalRealmSpiritChannel(guide,*actor);
        channels.syncLocalRealmSpiritChannel(guide,*actor);
        assert(starts==1&&!stops&&actor->getField(20)==uint32_t(guide.guid));
        assert(actor->getField(21)==uint32_t(guide.guid>>32)&&actor->getField(22)==22011);
        assert(actor->getField(80)==0x3f800000u);
        assert(actor->getField(0)==73&&actor->getField(18)==91&&actor->getField(24)==500&&actor->getField(83)==17);
        guide.npcFlagsOverridden=true;guide.npcFlagsOverride=0;
        channels.syncLocalRealmSpiritChannel(guide,*actor);
        channels.syncLocalRealmSpiritChannel(guide,*actor);
        assert(stops==1&&!actor->getField(20)&&!actor->getField(21)&&!actor->getField(22));
        guide.npcFlagsOverridden=false;channels.syncLocalRealmSpiritChannel(guide,*actor);
        assert(starts==2);
        guide.dead=true;channels.syncLocalRealmSpiritChannel(guide,*actor);assert(stops==2);
        guide.dead=false;channels.syncLocalRealmSpiritChannel(guide,*actor);assert(starts==3);
        channels.clearLocalRealmSpiritChannel(guide.guid);
        channels.clearLocalRealmSpiritChannel(guide.guid);
        assert(stops==3&&channels.localSpiritChannelUnits_.empty()&&!actor->getField(22));
        channels.syncLocalRealmSpiritChannel(guide,*actor);assert(starts==4);
        channels.entities.removeEntity(guide.guid);channels.clearLocalRealmSpiritChannel(guide.guid);
        assert(stops==4&&channels.localSpiritChannelUnits_.empty());
        auto second=guide;second.guid+=1;second.entry=13117;
        auto secondActor=std::make_shared<Unit>(second.guid);
        channels.entities.addEntity(guide.guid,actor);channels.entities.addEntity(second.guid,secondActor);
        channels.spellCastAnimCallback_=[&](uint64_t guid,bool start,bool channel,SpellCastType type) {
            assert((guid==guide.guid||guid==second.guid)&&channel&&type==SpellCastType::OMNI);
            start?++starts:++stops;
        };
        channels.syncLocalRealmSpiritChannel(guide,*actor);
        channels.syncLocalRealmSpiritChannel(second,*secondActor);
        assert(starts==6&&channels.localSpiritChannelUnits_.size()==2);
        channels.clearLocalRealmSpiritChannels();channels.clearLocalRealmSpiritChannels();
        assert(stops==6&&channels.localSpiritChannelUnits_.empty()&&!actor->getField(22)&&!secondActor->getField(22));
        for(const auto change:{0,1,2,3}) {
            auto invalid=guide;
            if(change==0)invalid.mapId=0;
            if(change==1)invalid.instanceId=10;
            if(change==2)invalid.entry=88;
            if(change==3)invalid.health=0;
            assert(!localBgSpiritChannelActive(invalid));
        }
        GameHandler pending;uint32_t renderInstance=0;unsigned pendingStarts=0,pendingStops=0;
        pending.entities.addEntity(guide.guid,actor);
        pending.unitRenderInstanceResolver_=[&](uint64_t){return renderInstance;};
        pending.spellCastAnimCallback_=[&](uint64_t,bool start,bool channel,SpellCastType) {
            assert(channel);start?++pendingStarts:++pendingStops;
        };
        pending.syncLocalRealmSpiritChannel(guide,*actor);
        assert(!pendingStarts&&pending.localSpiritChannelUnits_.at(guide.guid)==0&&actor->getField(22)==22011);
        renderInstance=17;pending.syncLocalRealmSpiritChannel(guide,*actor);
        pending.syncLocalRealmSpiritChannel(guide,*actor);assert(pendingStarts==1);
        renderInstance=0;pending.syncLocalRealmSpiritChannel(guide,*actor);
        assert(pending.localSpiritChannelUnits_.at(guide.guid)==0&&!pendingStops);
        renderInstance=19;pending.syncLocalRealmSpiritChannel(guide,*actor);
        assert(pendingStarts==2);
        renderInstance=23;pending.syncLocalRealmSpiritChannel(guide,*actor);
        assert(pendingStarts==3);
        pending.clearLocalRealmSpiritChannels();assert(pendingStops==1);
        renderInstance=0;pending.syncLocalRealmSpiritChannel(guide,*actor);
        guide.bgSpiritChannel=false;pending.syncLocalRealmSpiritChannel(guide,*actor);
        assert(!actor->getField(22)&&pending.localSpiritChannelUnits_.empty()&&pendingStops==1);
        guide.bgSpiritChannel=true;pending.syncLocalRealmSpiritChannel(guide,*actor);
        pending.clearLocalRealmSpiritChannels();
        assert(!actor->getField(22)&&pending.localSpiritChannelUnits_.empty()&&pendingStops==1);
        setActiveUpdateFieldTable(nullptr);
        Unit unmapped(guide.guid);unmapped.setField(0,123);
        setLocalBgSpiritChannelFields(unmapped,guide.guid,true);
        assert(unmapped.getField(0)==123&&!unmapped.hasField(0xffff)&&!unmapped.hasField(22));
        setActiveUpdateFieldTable(&fieldTable);
        std::cout<<"PASS actual guide channel producer/Unit/WotLK field map, edge-only animation start/stop, service/death/despawn cleanup and unmapped expansion safety; animation callback is an authored facade, not Original visual or PS4 evidence\n";
    }
    UiRealm realm;realm.view.owner=1;realm.view.revision=1;
    LocalBgProfile p;p.id=2;p.map=489;p.minTeam=5;p.maxTeam=10;p.brackets={{10,19},{80,80}};
    realm.profiles={p};p.id=3;p.map=529;realm.profiles.push_back(p);
    realm.view.slots={{11,0,2,489,0,1,0,1,0,2,false},{12,0,3,529,0,1,0,1,0,2,false}};
    GameHandler gh;gh.realm=&realm;gh.battlemasterList_[2]={"Original Warsong name"};
    unsigned shows=0;
    gh.addonEventCallback_=[&](const auto& event,const auto&){
        assert(event=="BATTLEFIELDS_SHOW");++shows;
        assert(gh.getLocalBattlemasterGuid()==8800);
        assert(gh.getAvailableBgs().size()==1&&gh.getAvailableBgs().back().bgTypeId==2);
    };
    assert(!gh.openLocalBattlemaster(9900)&&shows==0);
    assert(gh.openLocalBattlemaster(8800)&&shows==1&&gh.getLocalBattlemasterGuid()==8800);
    gh.joinBattlefield(0,2,0,false);assert(realm.npc==8800&&realm.joined==2);
    gh.localBgBattlemasterGuid_=9900;assert(gh.getLocalBattlemasterGuid()==0);
    gh.localBgBattlemasterGuid_=8800;gh.addonEventCallback_={};
    gh.requestBattlefieldList(3);assert(gh.getAvailableBgs().empty());
    gh.closeLocalBattlemaster();assert(gh.getLocalBattlemasterGuid()==0&&gh.getAvailableBgs().size()==2);
    auto q=gh.getBgQueues();assert(q[0].statusId==1&&q[0].bgTypeId==2&&q[0].minLevel==80&&q[0].maxLevel==80);
    assert(q[0].bgName=="Original Warsong name"&&q[0].instanceId==0);
    assert(gh.localBgUiTickets_[0]==11&&gh.localBgUiTickets_[1]==12);
    realm.view.slots.erase(realm.view.slots.begin());q=gh.getBgQueues();
    assert(q[0].statusId==0&&q[1].bgTypeId==3&&gh.localBgUiTickets_[1]==12);
    realm.view.slots.push_back({13,700,2,489,30000,1,0,2,0,2,false});
    q=gh.getBgQueues();assert(q[0].statusId==2&&q[0].inviteTimeout==30&&q[1].bgTypeId==3);
    assert(gh.hasPendingBgInvite());gh.acceptBattlefield(0);assert(realm.answered==700&&realm.accept);
    gh.declineBattlefield(0);assert(realm.answered==700&&!realm.accept);
    gh.declineBattlefield(1);assert(realm.left==12);
    realm.answered=0;gh.acceptBattlefield(9);assert(!realm.answered);
    gh.acceptBattlefield(UINT32_MAX);assert(realm.answered==700&&realm.accept);
    gh.joinBattlefield(8800,2,0,true);assert(realm.npc==8800&&realm.joined==2&&realm.group);
    realm.joined=0;gh.joinBattlefield(8800,2,99,false);assert(!realm.joined); // No silently substituted instance.
    gh.requestBattlefieldList(2);const auto& list=gh.getAvailableBgs();assert(list.size()==1&&list.back().bgTypeId==2&&list.back().isRegistered);
    unsigned events=0;
    gh.addonEventCallback_=[&](const auto& event,const auto&){assert(event=="UPDATE_BATTLEFIELD_STATUS");++events;assert(gh.getBgQueues()[0].statusId==2);};
    gh.updateLocalBattlegroundClientEvents();assert(events==1);
    realm.view.slots.back().remainingMs=29000;gh.updateLocalBattlegroundClientEvents();assert(events==1);
    ++realm.view.revision;gh.updateLocalBattlegroundClientEvents();assert(events==2);
    realm.view.slots.back().phase=3;realm.view.slots.back().instanceId=42;
    gh.leaveBattlefield();assert(realm.departed==1);
    q=gh.getBgQueues();assert(q[0].instanceId==42);
    realm.view.owner=2;realm.view.slots.clear();q=gh.getBgQueues();assert(q[0].statusId==0&&q[1].statusId==0);
    assert(q[0].instanceId==0&&q[1].instanceId==0);
    gh.leaveBattlefield();assert(realm.departed==1);
    // Arena context must be ready when the synchronous show event asks Lua.
    gh.addonEventCallback_={};auto arena=realm.profiles.front();arena.id=4;arena.map=559;
    arena.arena=true;arena.minTeam=0;arena.maxTeam=5;realm.profiles.push_back(arena);
    auto* L=luaL_newstate();assert(L);luaL_openlibs(L);currentHandler=&gh;
    lua_register(L,"JoinBattlefield",lua_JoinBattlefield);
    lua_register(L,"IsBattlefieldArena",lua_IsBattlefieldArena);
    lua_register(L,"CloseBattlefield",lua_CloseBattlefield);
    gh.addonEventCallback_=[&](const auto& event,const auto&){assert(event=="BATTLEFIELDS_SHOW");eval(L,"assert(IsBattlefieldArena())");};
    selectedBattlegroundTypeId()=3;assert(gh.openLocalBattlemaster(8801));
    assert(gh.getAvailableBgs().size()==1&&gh.getAvailableBgs().front().bgTypeId==4);
    eval(L,"JoinBattlefield(1)");assert(realm.joined==4&&realm.arenaSize==2&&!realm.group&&!realm.rated);
    eval(L,"JoinBattlefield(2,1)");assert(realm.arenaSize==3&&realm.group&&!realm.rated);
    eval(L,"JoinBattlefield(3,false,false)");assert(realm.arenaSize==5&&!realm.group&&!realm.rated);
    auto joinedCount=realm.joins;
    eval(L,"JoinBattlefield(1,false,true)");
    assert(realm.joins==joinedCount+1&&realm.arenaSize==2&&!realm.group&&realm.rated);
    joinedCount=realm.joins;
    eval(L,"JoinBattlefield(0);JoinBattlefield(4);JoinBattlefield(-1);JoinBattlefield(1.5);JoinBattlefield(1/0);JoinBattlefield(0/0);JoinBattlefield(1e100)");
    assert(realm.joins==joinedCount);
    gh.joinBattlefield(8801,4,0,false,0);gh.joinBattlefield(8801,4,0,false,4);
    gh.joinBattlefield(8801,4,0,false,2,true);gh.joinBattlefield(8800,4,0,false,2);
    assert(realm.joins==joinedCount+1&&realm.rated&&realm.arenaSize==2);
    joinedCount=realm.joins;
    gh.joinBattlefield(8801,2,0,false);assert(realm.joins==joinedCount);
    realm.offersEnabled=false;assert(!gh.isLocalBattlemasterArena()&&gh.getAvailableBgs().empty());
    eval(L,"assert(not IsBattlefieldArena());JoinBattlefield(1)");assert(realm.joins==joinedCount);
    realm.offersEnabled=true;gh.addonEventCallback_={};
    eval(L,"CloseBattlefield();assert(not IsBattlefieldArena());JoinBattlefield(1)");assert(realm.joins==joinedCount);
    gh.currentMap=559;eval(L,"assert(IsBattlefieldArena())");gh.currentMap=0;
    assert(gh.openLocalBattlemaster(8800));
    eval(L,"assert(not IsBattlefieldArena());JoinBattlefield(0,false,false)");
    assert(realm.joins==joinedCount+1&&realm.joined==2&&!realm.arenaSize&&!realm.rated);
    joinedCount=realm.joins;eval(L,"JoinBattlefield(1);JoinBattlefield(0,false,true);JoinBattlefield(0.5)");assert(realm.joins==joinedCount);
    lua_register(L,"GetNumBattlefieldScores",lua_GetNumBattlefieldScores);
    lua_register(L,"GetBattlefieldScore",lua_GetBattlefieldScore);
    lua_register(L,"GetBattlefieldStatData",lua_GetBattlefieldStatData);
    lua_register(L,"GetBattlefieldStatInfo",lua_GetBattlefieldStatInfo);
    lua_register(L,"GetBattlefieldTeamInfo",lua_GetBattlefieldTeamInfo);
    lua_register(L,"GetBattlefieldWinner",lua_GetBattlefieldWinner);
    lua_register(L,"RequestBattlefieldScoreData",lua_RequestBattlefieldScoreData);
    lua_register(L,"SetBattlefieldScoreFaction",lua_SetBattlefieldScoreFaction);
    lua_register(L,"SortBattlefieldScoreData",lua_SortBattlefieldScoreData);
    UiSocial stale;stale.scoreboard.hasWinner=true;stale.scoreboard.winner=0;
    BgPlayerScore old;old.guid=99;old.name="External";stale.scoreboard.players.push_back(old);gh.socialHandler_=&stale;
    assert(!gh.getBgScoreboard()); // Native empty must not reveal an external result.
    auto& score=realm.score;score.owner=1;score.match=700;score.directorRevision=10;score.profile=6;
    score.map=559;score.instance=5;score.positionRevision=1;score.arenaSize=2;score.phase=4;score.rated=true;
    score.teamNames={"Alliance Team","Horde Team"};score.teamRatingBefore={1500,1480};score.teamRatingAfter={1490,1500};
    const char* names[]={"Alice","Bob","Clara","David"};
    for(unsigned i=0;i<4;++i) {
        LocalArenaScoreIdentity identity{i+1,names[i],uint8_t(i<2?0:1),uint8_t(i==0?8:i==2?5:1),1};
        LocalPvpScoreRow row;row.guid=i+1;row.damageDone=(i+1)*100;row.healingDone=(i+1)*10;score.rows.push_back({identity,row});
    }
    score.rows[1].score.damageDone=UINT64_MAX;
    unsigned scoreEvents=0;gh.addonEventCallback_=[&](const auto& event,const auto&) {
        if(event=="UPDATE_BATTLEFIELD_SCORE") {++scoreEvents;
            assert(bool(gh.getBgScoreboard())==validLocalArenaScoreView(realm.score));
        } else assert(event=="UPDATE_BATTLEFIELD_STATUS");
    };
    gh.updateLocalBattlegroundClientEvents();assert(scoreEvents==1);
    gh.updateLocalBattlegroundClientEvents();assert(scoreEvents==1);
    eval(L,"assert(GetNumBattlefieldScores()==4 and GetBattlefieldWinner()==nil);"
           "local n,k,h,d,b,f,rank,r,c,t,damage,heal=GetBattlefieldScore(1);"
           "assert(n=='Alice' and k==0 and h==0 and d==0 and b==0 and f==1 and rank==0 and r=='Human' and c=='Mage' and t=='MAGE' and damage==100 and heal==10);"
           "local n,old,new,mmr=GetBattlefieldTeamInfo(0);assert(n=='Horde Team' and old==1480 and new==1500 and mmr==nil);"
           "assert(GetBattlefieldTeamInfo(0/0)==nil and GetBattlefieldTeamInfo(math.huge)==nil and GetBattlefieldTeamInfo(.5)==nil);"
           "assert(GetBattlefieldScore(0/0)==nil and GetBattlefieldScore(math.huge)==nil and GetBattlefieldScore(-math.huge)==nil and GetBattlefieldScore(.5)==nil and GetBattlefieldScore(2147483648)==nil);"
           "assert(GetBattlefieldStatData(math.huge,1)==0 and GetBattlefieldStatData(1,0/0)==0 and GetBattlefieldStatData(1,.5)==0);RequestBattlefieldScoreData()");
    eval(L,"assert(GetBattlefieldStatInfo(0/0)==nil and GetBattlefieldStatInfo(math.huge)==nil and GetBattlefieldStatInfo(.5)==nil)");
    assert(scoreEvents==2&&stale.pvpRequests==0);
    scoreFaction=0;eval(L,"assert(GetNumBattlefieldScores()==2);local n,_,_,_,_,f,_,_,_,t=GetBattlefieldScore(1);assert(n=='Clara' and f==0 and t=='PRIEST')");
    scoreFaction=-1;scoreColumn="damage";scoreDescending=true;
    eval(L,"local n,_,_,_,_,_,_,_,_,_,damage=GetBattlefieldScore(1);assert(n=='Bob' and damage==4294967295)");
    scoreColumn.clear();scoreDescending=false;
    eval(L,"SortBattlefieldScoreData('class');assert(GetBattlefieldScore(1)=='Bob' and GetBattlefieldScore(2)=='David' and GetBattlefieldScore(3)=='Clara' and GetBattlefieldScore(4)=='Alice');"
           "SortBattlefieldScoreData('class');assert(GetBattlefieldScore(1)=='Alice' and GetBattlefieldScore(2)=='Clara' and GetBattlefieldScore(3)=='Bob' and GetBattlefieldScore(4)=='David');"
           "SetBattlefieldScoreFaction(0);assert(GetNumBattlefieldScores()==2 and GetBattlefieldScore(1)=='Clara');"
           "SetBattlefieldScoreFaction(0/0);SetBattlefieldScoreFaction(math.huge);SetBattlefieldScoreFaction(.5);SetBattlefieldScoreFaction(2147483648);assert(GetNumBattlefieldScores()==2);"
           "SetBattlefieldScoreFaction(nil);assert(GetNumBattlefieldScores()==4)");
    scoreColumn.clear();scoreDescending=false;
    score.phase=5;score.winner=0;gh.updateLocalBattlegroundClientEvents();assert(scoreEvents==3);
    eval(L,"assert(GetBattlefieldWinner()==1)");score.winner=1;eval(L,"assert(GetBattlefieldWinner()==0)");
    score.winner=2;eval(L,"assert(GetBattlefieldWinner()==2)");
    score={};gh.updateLocalBattlegroundClientEvents();assert(scoreEvents==4);
    eval(L,"assert(GetNumBattlefieldScores()==0 and GetBattlefieldWinner()==nil and GetBattlefieldScore(1)==nil)");
    gh.realm=nullptr;assert(!gh.getBgScoreboard()); // Native provider disappeared, still no external leakage.
    gh.realm=&realm;gh.socialHandler_=nullptr;gh.addonEventCallback_={};
    std::puts("PASS actual native Arena score getter/event/request and Lua5.1 bodies: historical class/race, rated team names/old-new ratings, winner mapping, saturation, sorting/filtering, malformed numbers and external isolation");
    score={};score.owner=1;score.match=55;score.directorRevision=realm.view.revision;
    score.profile=2;score.map=489;score.instance=8;score.positionRevision=1;score.phase=4;gh.currentMap=489;
    for(unsigned i=0;i<20;++i) {
        LocalArenaScoreIdentity identity{i+1,"Wsg"+std::to_string(i+1),uint8_t(i<10?0:1),8,1};
        LocalPvpScoreRow row;row.guid=i+1;if(i==0){row.flagCaptures=3;row.flagReturns=2;row.bonusHonor=496;}
        score.rows.push_back({identity,row});
    }
    assert(validLocalArenaScoreView(score)&&gh.getBgScoreboard()&&!gh.getBgScoreboard()->isArena);
    eval(L,"assert(GetNumBattlefieldScores()==20);assert(GetBattlefieldStatInfo(1)=='Flags Captured');"
           "assert(GetBattlefieldStatInfo(2)=='Flags Returned');assert(GetBattlefieldStatInfo(3)==nil);"
           "local _,_,_,_,honor=GetBattlefieldScore(1);assert(honor==496);"
           "assert(GetBattlefieldStatData(1,1)==3 and GetBattlefieldStatData(1,2)==2);"
           "assert(GetBattlefieldTeamInfo(0)==nil and GetBattlefieldTeamInfo(1)==nil);"
           "SetBattlefieldScoreFaction(1);assert(GetNumBattlefieldScores()==10);SetBattlefieldScoreFaction(nil)");
    score.phase=5;score.winner=0;eval(L,"assert(GetBattlefieldWinner()==1)");
    score.winner=1;eval(L,"assert(GetBattlefieldWinner()==0)");
    score.winner=2;eval(L,"assert(GetBattlefieldWinner()==2)");
    score={};gh.currentMap=0;
    std::puts("PASS actual20-row Native WSG scoreboard projection and Lua51 objective labels/BonusHonor/team filtering/winner; no rated Arena data");
    {
        GameHandler world;UiRealm worldRealm;world.realm=&worldRealm;
        world.worldStateMapId_=529;world.worldStates_={{1776,140},{1777,200}};
        currentHandler=&world;
        lua_register(L,"GetNumWorldStateUI",lua_GetNumWorldStateUI);
        lua_register(L,"GetWorldStateUIInfo",lua_GetWorldStateUIInfo);
        assert(world.getWorldStateMapId()==0&&world.getWorldStates().empty());
        eval(L,"assert(GetNumWorldStateUI()==0 and GetWorldStateUIInfo(1)==nil)");
        auto& objective=worldRealm.wsg;objective.owner=1;objective.match=55;objective.directorRevision=10;
        objective.profile=2;objective.map=489;objective.instance=5;objective.positionRevision=1;
        objective.ownerPhaseMask=1;
        objective.phase=4;objective.remainingMs=1500000;objective.flags={1,1};
        assert(validLocalWsgView(objective));
        unsigned worldEvents=0;world.addonEventCallback_=[&](const auto& event,const auto&){
            if(event=="UPDATE_WORLD_STATES") {
                ++worldEvents;
                const auto& ab=worldRealm.ab;
                assert(world.getWorldStateMapId()==(ab.match?529:(objective.match?489:0)));
                if(ab.match)assert(world.getWorldState(1776)==ab.score[0]);
                else if(objective.match)assert(world.getWorldState(1581)==objective.captures[0]);
                else assert(world.getWorldStates().empty());
            } else assert(event=="UPDATE_BATTLEFIELD_STATUS");
        };
        world.updateLocalBattlegroundClientEvents();assert(worldEvents==1);
        assert(world.getWorldStates().size()==7&&world.getWorldState(1601)==3);
        eval(L,"assert(GetNumWorldStateUI()==3);local a,b,text=GetWorldStateUIInfo(1);"
               "assert(a==0 and b==1 and text=='Alliance: 0/3');"
               "local _,_,h=GetWorldStateUIInfo(2);assert(h=='Horde: 0/3');"
               "local _,_,t=GetWorldStateUIInfo(3);assert(t=='Time remaining: 25:00');"
               "assert(select('#',GetWorldStateUIInfo(1))==11);"
               "assert(GetWorldStateUIInfo(0/0)==nil and GetWorldStateUIInfo(math.huge)==nil and GetWorldStateUIInfo(-math.huge)==nil);"
               "assert(GetWorldStateUIInfo(.5)==nil and GetWorldStateUIInfo(1e100)==nil and GetWorldStateUIInfo(0)==nil and GetWorldStateUIInfo(4)==nil)");
        objective.remainingMs-=250;world.updateLocalBattlegroundClientEvents();assert(worldEvents==2); // Exact source minute-key edge26->25.
        objective.remainingMs-=250;world.updateLocalBattlegroundClientEvents();assert(worldEvents==2);
        objective.remainingMs-=750;world.updateLocalBattlegroundClientEvents();assert(worldEvents==3);
        eval(L,"local _,_,t=GetWorldStateUIInfo(3);assert(t=='Time remaining: 24:59')");
        objective.flags[1]=2;objective.carriers[1]=1;objective.ownerAuraApplication=99;
        world.updateLocalBattlegroundClientEvents();assert(worldEvents==4);
        assert(world.getWorldState(2338)==2&&world.getWorldState(2339)==1);
        objective.captures[0]=1;objective.flags={4,4};objective.carriers={};objective.ownerAuraApplication=0;
        world.updateLocalBattlegroundClientEvents();assert(worldEvents==5&&world.getWorldState(2338)==1);
        objective.phase=5;objective.winner=0;objective.captures[0]=3;
        world.updateLocalBattlegroundClientEvents();assert(worldEvents==6&&world.getWorldState(4247)==0&&!world.getLocalWsgRemainingMs());
        eval(L,"assert(GetNumWorldStateUI()==2);local _,_,text=GetWorldStateUIInfo(1);assert(text=='Alliance: 3/3')");
        objective={};world.updateLocalBattlegroundClientEvents();assert(worldEvents==7);
        eval(L,"assert(GetNumWorldStateUI()==0)");
        worldRealm.ab.owner=1;worldRealm.ab.match=88;worldRealm.ab.directorRevision=11;
        worldRealm.ab.profile=3;worldRealm.ab.map=529;worldRealm.ab.instance=5;worldRealm.ab.positionRevision=1;
        worldRealm.ab.score={300,120};worldRealm.ab.controlled={2,1};
        worldRealm.ab.nodes={LocalAbNodePhase::AllianceOccupied,LocalAbNodePhase::HordeOccupied,
            LocalAbNodePhase::AllianceOccupied,LocalAbNodePhase::AllianceContested,LocalAbNodePhase::Neutral};
        worldRealm.ab.captureRemainingMs={0,0,0,41750,0};worldRealm.ab.phase=4;
        assert(validLocalAbView(worldRealm.ab));world.updateLocalBattlegroundClientEvents();assert(worldEvents==8);
        assert(world.getWorldStateMapId()==529&&world.getWorldState(1776)==300&&world.getWorldState(1777)==120);
        assert(world.getWorldState(1783)==1&&world.getWorldState(1794)==1&&world.getWorldState(1843)==1);
        eval(L,"assert(GetNumWorldStateUI()==2);local _,_,a=GetWorldStateUIInfo(1);"
            "local _,_,h=GetWorldStateUIInfo(2);assert(a=='Alliance: 300/1600' and h=='Horde: 120/1600')");
        worldRealm.ab={};world.updateLocalBattlegroundClientEvents();assert(worldEvents==9);
        world.realm=nullptr;world.addonEventCallback_={};
        assert(world.getWorldStateMapId()==529&&world.getWorldState(1776)==140&&world.getWorldState(1777)==200&&
            !world.getWorldState(1218)&&!world.getWorldState(1219)&&world.worldStates_.size()==2);
        eval(L,"assert(GetNumWorldStateUI()==2);local _,_,text=GetWorldStateUIInfo(1);assert(text=='Alliance: 140/1600');assert(GetWorldStateUIInfo(3)==nil)");
        currentHandler=&gh;
        std::puts("PASS actual Native WSG worldstate getter/event/Lua51 bodies, score/flag/clock before synchronous events, one-second clock edges, malformed indexes and external isolation; authored UI text, not installed Original FrameXML/PS4 proof");
    }
    lua_close(L);currentHandler=nullptr;
    std::puts("PASS actual Arena/BG Lua consumer bodies in vendored Lua5.1: offer-before-event,2/3/5/group/rated arguments, invalid/stale refusal, map fallback, close and BG isolation");
    // Actual query/queue/event producers and actual social Lua consumers.
    gh.addonEventCallback_={};gh.updateLocalBattlegroundClientEvents();
    L=luaL_newstate();assert(L);luaL_openlibs(L);currentHandler=&gh;
    lua_register(L,"AcceptAreaSpiritHeal",lua_AcceptAreaSpiritHeal);
    lua_register(L,"CancelAreaSpiritHeal",lua_CancelAreaSpiritHeal);
    lua_register(L,"GetAreaSpiritHealerTime",lua_GetAreaSpiritHealerTime);
    UiSocket spiritSocket;gh.socket=&spiritSocket;
    realm.spirit={1,700,0xf130000140000002ULL,realm.view.revision,489,1,7,1250,false,1};
    LocalRealmNpc npcGuide;npcGuide.guid=realm.spirit.guide;npcGuide.entry=13117;
    LocalNpcDefinition guideDefinition;guideDefinition.id=13117;guideDefinition.npcFlags=NPC_FLAG_SPIRIT_GUIDE;
    auto unitGuide=std::make_shared<Unit>(npcGuide.guid);
    unitGuide->setNpcFlags(localNpcServicePresentationFlags(npcGuide,&guideDefinition));
    assert(unitGuide->getNpcFlags()==NPC_FLAG_SPIRIT_GUIDE);
    npcGuide.npcFlagsOverridden=true;npcGuide.npcFlagsOverride=0;
    assert(!localNpcSpiritFlags(npcGuide,&guideDefinition));
    assert(!(localNpcServicePresentationFlags(npcGuide,&guideDefinition)&NPC_FLAG_GOSSIP));
    npcGuide.npcFlagsOverride=NPC_FLAG_SPIRIT_HEALER;
    assert(localNpcSpiritFlags(npcGuide,&guideDefinition)==NPC_FLAG_SPIRIT_HEALER);
    npcGuide.npcFlagsOverridden=false;
    assert(!localNpcSpiritFlags(npcGuide,nullptr));
    npcGuide.npcSpiritServicesKnown=true;
    assert(!localNpcSpiritFlags(npcGuide,&guideDefinition)); // Explicit host removal wins over template.
    npcGuide.npcSpiritHealer=true;
    assert(localNpcSpiritFlags(npcGuide,&guideDefinition)==NPC_FLAG_SPIRIT_HEALER);
    npcGuide.npcSpiritHealer=false;npcGuide.npcSpiritGuide=true;
    assert(localNpcSpiritFlags(npcGuide,nullptr)==NPC_FLAG_SPIRIT_GUIDE);
    gh.entities.addEntity(unitGuide->getGuid(),unitGuide);
    assert(!gh.interactWithAreaSpiritHealer(unitGuide->getGuid())); // Alive.
    gh.playerDead=true;gh.playerGhost=true;
    unitGuide->setNpcFlags(NPC_FLAG_SPIRIT_HEALER);
    assert(!gh.interactWithAreaSpiritHealer(unitGuide->getGuid())&&!realm.spiritQueries);
    unitGuide->setNpcFlags(localNpcSpiritFlags(npcGuide,&guideDefinition));
    assert(!gh.interactWithAreaSpiritHealer(123)); // Missing actual unit.
    auto otherUnit=std::make_shared<Unit>(124);otherUnit->setNpcFlags(NPC_FLAG_GOSSIP);
    gh.entities.addEntity(124,otherUnit);assert(!gh.interactWithAreaSpiritHealer(124));
    unsigned inRange=0,outOfRange=0;
    gh.addonEventCallback_=[&](const auto& event,const auto&){
        if(event=="AREA_SPIRIT_HEALER_IN_RANGE") {
            ++inRange;eval(L,"assert(GetAreaSpiritHealerTime()>0);AcceptAreaSpiritHeal()");
            assert(gh.areaSpiritHealerGuid_==realm.spirit.guide);
        } else if(event=="AREA_SPIRIT_HEALER_OUT_OF_RANGE") {
            ++outOfRange;eval(L,"assert(GetAreaSpiritHealerTime()==0)");
        } else assert(false);
    };
    assert(gh.interactWithAreaSpiritHealer(realm.spirit.guide));
    assert(inRange==1&&realm.spiritQueries==1&&realm.spiritQueues==1&&!spiritSocket.sent);
    eval(L,"assert(GetAreaSpiritHealerTime()==1.25);CancelAreaSpiritHeal()");assert(realm.spiritQueues==1);
    realm.spirit.remainingMs=1000;gh.updateLocalBattlegroundClientEvents();
    eval(L,"assert(GetAreaSpiritHealerTime()==1)");assert(inRange==1&&realm.spiritQueues==1);
    ++realm.spirit.positionRevision;gh.updateLocalBattlegroundClientEvents();assert(inRange==2&&realm.spiritQueues==2);
    realm.spirit={};gh.updateLocalBattlegroundClientEvents();assert(outOfRange==1&&!gh.areaSpiritHealerGuid_);
    gh.inWorld=false;gh.queryAreaSpiritHealer(123);eval(L,"AcceptAreaSpiritHeal()");
    assert(realm.spiritQueries==1&&realm.spiritQueues==2&&!spiritSocket.sent);gh.inWorld=true;
    gh.realm=nullptr;gh.addonEventCallback_={};
    assert(!gh.interactWithAreaSpiritHealer(unitGuide->getGuid()));eval(L,"AcceptAreaSpiritHeal()");
    assert(spiritSocket.sent==2&&spiritSocket.guid==unitGuide->getGuid()&&realm.spiritQueues==2);
    lua_close(L);currentHandler=nullptr;gh.socket=nullptr;
    std::puts("PASS actual native spirit query/queue producers and real Lua51 time/accept/cancel consumers; state-before-event, one event per life, countdown refresh, stale clear and preserved external socket delegation");
    UiSocial external;gh.realm=nullptr;gh.socialHandler_=&external;gh.localExploration_=false;
    gh.getBgQueues();gh.getAvailableBgs();assert(gh.hasPendingBgInvite());
    gh.acceptBattlefield(0);gh.declineBattlefield(0);gh.joinBattlefield(1,2,0,false);gh.requestBattlefieldList(2);
    gh.leaveBattlefield();assert(external.left==1);
    assert(external.accepted==1&&external.declined==1&&external.joined==1&&external.listed==1);
    gh.joinBattlefield(1,4,0,false,2,true);assert(external.joined==1);
    external.scoreboard.isArena=true;external.scoreboard.hasWinner=true;external.scoreboard.winner=0;
    external.scoreboard.arenaTeams[0].newRating=1500;external.scoreboard.arenaTeams[0].ratingChange=20;
    BgPlayerScore e1;e1.guid=1;e1.name="Zed";e1.damageDone=10;e1.bgStats={{"Objective",111}};
    auto e2=e1;e2.guid=2;e2.name="Amy";e2.damageDone=20;e2.bgStats[0].second=222;
    external.scoreboard.players={e1,e2};scoreColumn="damage";scoreDescending=true;
    L=luaL_newstate();assert(L);luaL_openlibs(L);currentHandler=&gh;
    lua_register(L,"GetBattlefieldScore",lua_GetBattlefieldScore);lua_register(L,"GetBattlefieldStatData",lua_GetBattlefieldStatData);
    lua_register(L,"GetBattlefieldTeamInfo",lua_GetBattlefieldTeamInfo);lua_register(L,"RequestBattlefieldScoreData",lua_RequestBattlefieldScoreData);
    lua_register(L,"SortBattlefieldScoreData",lua_SortBattlefieldScoreData);
    eval(L,"local n,_,_,_,_,_,_,r,c,t=GetBattlefieldScore(1);assert(n=='Amy' and r=='' and c=='' and t==nil);"
           "assert(GetBattlefieldStatData(1,1)==222 and GetBattlefieldStatData(2,1)==111);"
           "local _,old,new,mmr=GetBattlefieldTeamInfo(0);assert(old==1480 and new==1500 and mmr==nil);RequestBattlefieldScoreData()");
    assert(external.pvpRequests==1);
    eval(L,"SortBattlefieldScoreData('class');assert(GetBattlefieldScore(1)=='Zed' and GetBattlefieldScore(2)=='Amy');"
           "SortBattlefieldScoreData('class');assert(GetBattlefieldScore(1)=='Zed' and GetBattlefieldScore(2)=='Amy');assert(GetBattlefieldStatData(1,1)==111)");
    lua_close(L);currentHandler=nullptr;
    std::puts("PASS actual UI producer/getter/callback bodies: stable slots, invitation/metadata, selected profile, event edges and preserved external delegation");
    {
        GameHandler click;UiRealm clickRealm;UiSocket clickSocket;
        click.realm=&clickRealm;click.socket=&clickSocket;
        auto npc=std::make_shared<Unit>(9988);npc->setNpcFlags(NPC_FLAG_GOSSIP);
        click.entities.addEntity(npc->getGuid(),npc);
        unsigned opened=0;click.localNpcDialogueCallback_=[&](uint64_t guid){assert(guid==9988);++opened;};
        click.interactWithNpc(9988);
        assert(clickRealm.interactions==1&&clickRealm.interactionGuid==9988&&opened==1&&!clickSocket.sent);
        clickRealm.interactionAccepted=false;click.interactWithNpc(9988);
        assert(clickRealm.interactions==2&&opened==1&&!clickSocket.sent);
        npc->setNpcFlags(0);click.interactWithNpc(9988);assert(clickRealm.interactions==2);
        npc->setNpcFlags(NPC_FLAG_GOSSIP);click.inWorld=false;click.interactWithNpc(9988);assert(clickRealm.interactions==2);
        click.inWorld=true;click.realm=nullptr;click.interactWithNpc(9988);
        assert(clickSocket.sent==1&&clickSocket.guid==9988&&opened==1);
        click.socket=nullptr;click.interactWithNpc(9988);
        std::puts("PASS actual NPC click handler: local authority before dialogue, refusal/no flags/not-in-world, no external send in local mode and preserved external hello");
    }
    return 0;
}
