#include "game/local_aura_presentation.hpp"
#include "game/local_wsg_aura.hpp"
#include "local_wsg_metadata_fixture.hpp"
#include "game/spell_defines.hpp"
#include "game/group_defines.hpp"
#include <cassert>
#include <chrono>
#include <functional>
#include <iostream>
#include <map>
#include <variant>
namespace game=wowee::game;
using namespace game;
struct Content { const LocalSpellDefinition* spell(uint32_t)const{return nullptr;} };
struct Spells {
    std::map<uint64_t,std::vector<AuraSlot>> cache;
    std::vector<AuraSlot> owner;
    const std::vector<AuraSlot>* getUnitAuras(uint64_t id)const{auto i=cache.find(id);return i==cache.end()?nullptr:&i->second;}
    void mirrorAurasByGuid(uint64_t id,const std::vector<AuraSlot>& a){assert(id!=1);cache[id]=a;}
};
struct UI {
    Spells spells;Spells* spellHandler_=&spells;uint64_t playerGuid=1,target=6,focus=6,mouseover=6;
    GroupListData group;
    std::vector<std::string> events;
    std::function<void(std::string,std::vector<std::string>)> addonEventCallback_=[&](auto name,auto args){assert(name=="UNIT_AURA"&&args.size()==1);events.push_back(args[0]);};
    uint64_t getPlayerGuid()const{return playerGuid;}uint64_t getTargetGuid()const{return target;}
    uint64_t getFocusGuid()const{return focus;}uint64_t getMouseoverGuid()const{return mouseover;}uint64_t getPetGuid()const{return 0;}
    const auto& getPartyData()const{return group;}const auto& getPlayerAuras()const{return spells.owner;}
    const auto& getTargetAuras()const{static const std::vector<AuraSlot> empty;const auto* a=spells.getUnitAuras(target);return a?*a:empty;}
    const auto* getUnitAuras(uint64_t id)const{return spells.getUnitAuras(id);}
    uint8_t getPlayerClass()const{return 5;}uint8_t getSpellDispelType(uint32_t)const{return 1;}
    std::string getSpellName(uint32_t id)const{return "spell"+std::to_string(id);}
    std::string getSpellIconPath(uint32_t id)const{return "icon"+std::to_string(id);}
    void sync(const LocalRealmPlayer& snapshot,const Content& content){
#include "actual_remote_aura_producer.inc"
    }
};
namespace luaShim {
using Value=std::variant<std::monostate,std::string,double,bool>;
struct lua_State{UI* game;std::string token="target",filter;int index=1;std::vector<Value> output;};
UI* getGameHandler(lua_State* L){return L->game;}
const char* luaL_optstring(lua_State* L,int i,const char*){return (i==1?L->token:L->filter).c_str();}
double luaL_optnumber(lua_State* L,int,double){return L->index;}
void lua_pushnil(lua_State* L){L->output.emplace_back(std::monostate{});}
int luaReturnNil(lua_State* L){lua_pushnil(L);return 1;}
void lua_pushstring(lua_State* L,const char* v){L->output.emplace_back(std::string(v));}
void lua_pushnumber(lua_State* L,double v){L->output.emplace_back(v);}
void lua_pushboolean(lua_State* L,int v){L->output.emplace_back(bool(v));}
double luaGetTimeNow(){return 100.;}
void toLowerInPlace(std::string& s){for(auto& c:s)c=char(std::tolower(static_cast<unsigned char>(c)));}
uint64_t resolveUnitGuid(UI* ui,const std::string& s){
    if(s=="focus")return ui->focus;if(s=="mouseover")return ui->mouseover;
    if(s=="party1"){for(const auto& m:ui->group.members)if(m.guid!=ui->playerGuid)return m.guid;}
    if(s=="raid2"&&ui->group.members.size()>1)return ui->group.members[1].guid;
    return 0;
}
#include "actual_remote_aura_consumer.inc"
}
int main(){
    UI ui;GroupMember owner,remote;owner.guid=1;remote.guid=6;ui.group.members={owner,remote};
    AuraSlot own;own.spellId=99;own.durationMs=777;ui.spells.owner={own};
    LocalRealmPlayer p;p.guid=6;p.health=p.maxHealth=1000;p.level=80;p.publicAuraIconsReady=true;
    p.publicAuraIcons={{10,4000,6000,1,3,0x1f},{11,2000,6000,7,2,0x8f}};
    Content content;
    // Actual typed WSG producer rows feed the existing remote/UI/Lua path.
    auto metadata=authoredWsgMetadata();LocalWsgView objective;
    p.mapId=489;p.instanceId=1;p.positionRevision=1;p.phaseMask=1;
    objective.owner=p.guid;objective.match=1;objective.directorRevision=1;objective.profile=2;
    objective.map=489;objective.instance=1;objective.positionRevision=1;objective.ownerPhaseMask=1;
    objective.phase=4;objective.remainingMs=600000;objective.flags={2,2};objective.carriers={6,7};
    objective.ownerAuraApplication=99;objective.assaultSpell=46392;
    p.publicAuraIcons=localWsgAuraRows(p,objective,metadata);
    ui.sync(p,content);assert(ui.spells.cache[6].size()==2);
    assert(ui.spells.cache[6][0].spellId==23335&&ui.spells.cache[6][1].spellId==46392);
    assert(!(ui.spells.cache[6][0].flags&0x80)&&(ui.spells.cache[6][1].flags&0x80));
    ++p.positionRevision;assert(localWsgAuraRows(p,objective,metadata).empty());--p.positionRevision;
    p.phaseMask=2;assert(localWsgAuraRows(p,objective,metadata).empty());p.phaseMask=1;
    p.dead=true;assert(localWsgAuraRows(p,objective,metadata).empty());p.dead=false;
    metadata[1].hidden=true;assert(localWsgAuraRows(p,objective,metadata).size()==1);
    assert(localWsgAuraRows(p,objective,metadata,true).size()==2);
    objective.flags={1,1};objective.carriers={0,0};objective.assaultSpell=0;
    objective.recentRemainingMs=1000;objective.recentDurationMs=3000;
    const auto recent=localWsgAuraRows(p,objective,metadata);
    assert(recent.size()==1&&recent[0].spellId==42792&&recent[0].remainingMs==1000&&recent[0].durationMs==3000);
    ui.spells.cache.clear();ui.events.clear();
    p.publicAuraIcons={{10,4000,6000,1,3,0x1f},{11,2000,6000,7,2,0x8f}};
    ui.sync(p,content);
    assert((ui.events==std::vector<std::string>{"target","focus","mouseover","raid2","party1"}));
    assert(ui.spells.cache[6].size()==2&&ui.spells.owner[0].spellId==99&&ui.spells.owner[0].durationMs==777);
    ui.sync(p,content);assert(ui.events.size()==5);
    using namespace luaShim;lua_State L{&ui};
    for(const char* token:{"target","focus","mouseover","party1","raid2"}){
        L.token=token;L.output.clear();assert(lua_UnitAura(&L,true)==11);
        assert(std::get<std::string>(L.output[0])=="spell10"&&std::get<double>(L.output[3])==3);
        assert(std::get<double>(L.output[5])==6&&std::get<double>(L.output[6])>103.9);
        assert(std::get<std::string>(L.output[7])=="player"&&std::get<double>(L.output[10])==10);
        L.output.clear();assert(lua_UnitAura(&L,false)==11&&std::get<double>(L.output[10])==11);
        assert(std::get<std::string>(L.output[7])=="0x0000000000000007");
    }
    p.publicAuraIcons[0].remainingMs=1000;ui.sync(p,content);assert(ui.events.size()==10);
    p.publicAuraIcons.clear();ui.sync(p,content);assert(ui.events.size()==15&&ui.spells.cache[6].empty());
    L.output.clear();assert(lua_UnitAura(&L,false)==1&&std::holds_alternative<std::monostate>(L.output[0]));
    p.publicAuraIcons.resize(60,{10,4000,6000,1,1,0x1f});ui.sync(p,content);assert(ui.spells.cache[6].size()==kLocalMaxPublicAuraIcons);
    p.dead=true;p.health=0;ui.sync(p,content);assert(ui.spells.cache[6].empty());
    p.dead=false;p.health=1000;p.publicAuraIconsReady=false;p.publicAuraIcons.clear();
    p.harmfulAuras={{11,2000,6000,7}};ui.sync(p,content);
    assert(ui.spells.cache[6].size()==1&&ui.spells.cache[6][0].flags&0x80);
    L.game=nullptr;L.output.clear();assert(lua_UnitAura(&L,true)==1);
    std::cout<<"PASS actual remote aura UI producer and Lua UnitAura consumer bodies: typed WSG carrier/assault/recent rows, target/focus/mouseover/party/raid, buff/debuff/caster/stack/duration, bounded50, death/phase/life/empty clear, hidden-effect separation, event stability and owner isolation; not live Lua/render/hardware acceptance\n";
}
