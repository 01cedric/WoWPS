#include "game/local_pvp_presentation.hpp"
#include "game/local_social.hpp"
#include <cassert>
#include <cctype>
#include <iostream>
#include <map>
namespace wowee::game {
enum class ObjectType { PLAYER, UNIT };
struct Unit { ObjectType type=ObjectType::PLAYER;bool hostile=false;
    ObjectType getType()const{return type;}bool isHostile()const{return hostile;} };
// 4.850 the pair producers also read the duel view (an in-progress duel makes the two duelists enemies); no duel here.
struct LocalRealm { LocalRealmPlayer owner;std::vector<LocalRealmPlayer> roster;LocalBgOwnerView view;LocalDuel duel;
    const LocalDuel& duelView()const{return duel;}
    const LocalRealmPlayer* localPlayer()const{return &owner;}
    const auto& players()const{return roster;}const auto& battlegroundView()const{return view;} };
struct GameHandler { LocalRealm* realm=nullptr;std::map<std::string,uint64_t> ids;std::map<uint64_t,Unit> units;
    LocalRealm* localServiceRealm(){return realm;}uint64_t getPlayerGuid()const{return 1;} };
}
namespace wowee::addons {
struct lua_State { game::GameHandler* game=nullptr;std::string first,second;bool result=false; };
game::GameHandler* getGameHandler(lua_State* L){return L->game;}
const char* luaL_checkstring(lua_State* L,int i){return (i==1?L->first:L->second).c_str();}
void toLowerInPlace(std::string& s){std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return char(std::tolower(c));});}
uint64_t resolveUnitGuid(game::GameHandler* g,const std::string& s){const auto i=g->ids.find(s);return i==g->ids.end()?0:i->second;}
game::Unit* resolveUnit(lua_State* L,const char* token){if(!L->game)return nullptr;std::string s(token);toLowerInPlace(s);
    auto id=resolveUnitGuid(L->game,s);auto i=L->game->units.find(id);return i==L->game->units.end()?nullptr:&i->second;}
void lua_pushboolean(lua_State* L,int value){L->result=value!=0;}
int luaReturnFalse(lua_State* L){L->result=false;return 1;}
#include "actual_pair_producers.inc"
}
int main(){using namespace wowee::game;using namespace wowee::addons;
LocalRealm realm;auto& owner=realm.owner;owner.guid=1;owner.mapId=489;owner.instanceId=9;owner.health=100;owner.race=1;
auto enemy=owner;enemy.guid=6;auto ally=owner;ally.guid=2;auto enemy2=enemy;enemy2.guid=7;
realm.roster={owner,ally,enemy,enemy2};realm.view.owner=1;
LocalBgQueueView slot;slot.ticket=1;slot.profile=2;slot.map=489;slot.instanceId=9;slot.match=8;slot.phase=4;
realm.view.slots={slot};realm.view.players={{1,0,true,true},{2,0,true,true},{6,1,true,true},{7,1,true,true}};
GameHandler game;game.realm=&realm;game.ids={{"player",1},{"target",6},{"party1",2},{"focus",7},{"forged",99},{"npc",50}};
// Deliberately friendly flags: actual admitted sides must win without race.
for(auto id:{1,2,6,7,99})game.units[id]={ObjectType::PLAYER,false};game.units[50]={ObjectType::UNIT,true};
lua_State L{&game};
auto check=[&](const char* a,const char* b,bool attack,bool cooperate){L.first=a;L.second=b;
    assert(lua_UnitCanAttack(&L)==1&&L.result==attack);
    assert(lua_UnitCanCooperate(&L)==1&&L.result==cooperate);
    assert(lua_UnitCanAssist(&L)==1&&L.result==cooperate);};
check("player","target",true,false);check("target","PLAYER",true,false);
check("party1","target",true,false);check("target","party1",true,false);
check("target","focus",false,true);check("focus","target",false,true);
check("player","party1",false,true);check("party1","player",false,true);
check("player","player",false,true);check("target","target",false,true);
check("player","unknown",false,false);check("forged","player",false,false);
realm.roster[2].instanceId=10;check("target","player",false,false);realm.roster[2].instanceId=9;
realm.view.players[2].entered=false;check("target","player",false,false);realm.view.players[2].entered=true;
realm.view.players.push_back(realm.view.players.back());check("player","target",false,false);realm.view.players.pop_back();
realm.view.owner=2;check("player","target",false,false);realm.view.owner=1;
check("npc","player",true,false);check("player","npc",true,false);
game.realm=nullptr;game.units[6].hostile=true;check("target","player",true,false);check("player","target",true,false);
check("party1","player",false,true);check("target","focus",false,false);
L.game=nullptr;check("player","target",false,false);
std::cout<<"PASS actual Lua attack/assist/cooperate pair bodies: both orders, remote pairs, admitted host sides, unknown/crossworld/duplicate refusal and non-BG owner/NPC fallback; not live Lua/FrameXML/hardware acceptance\n";
}
