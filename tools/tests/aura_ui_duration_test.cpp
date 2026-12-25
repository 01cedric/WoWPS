// Actual production blocks are extracted by aura_ui_duration_test.py.
// GameHandler/UI adapters are authored; no rendered PS4 interface is claimed.
#include "game/local_aura_presentation.hpp"
#include "game/local_wsg_aura.hpp"
#include "game/spell_defines.hpp"
#include <cassert>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <functional>
#include <iostream>
#include <utility>
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}
namespace wowee::game {
// The extracted production sync block also queries the local WSG service.
// This suite isolates owner aura conversion and deliberately supplies no match.
struct LocalRealm {
    LocalWsgView battlegroundObjectiveView()const{return {};}
    std::array<LocalWsgSpellMetadata,5> wsgSpellMetadata()const{return localEmptyWsgSpellMetadata();}
};
static LocalRealm* localServiceRealm(){return nullptr;}
struct GameHandler {
    std::vector<AuraSlot> a,mirror;
    uint32_t cancelled=0;
    auto& getPlayerAurasMut(){return a;}
    const auto& getPlayerAuras()const{return a;}
    const auto& getTargetAuras()const{return mirror;}
    const auto* getUnitAuras(uint64_t)const{return &mirror;}
    void mirrorAurasByGuid(uint64_t,const std::vector<AuraSlot>& v){mirror=v;}
    uint64_t getPlayerGuid()const{return 7;}
    uint64_t getTargetGuid()const{return 99;}
    uint64_t getFocusGuid()const{return 0;}
    uint64_t getPetGuid()const{return 0;}
    uint8_t getPlayerClass()const{return 6;}
    uint8_t getSpellDispelType(uint32_t)const{return 3;}
    std::string getSpellName(uint32_t)const{return "Authored Aura";}
    std::string getSpellIconPath(uint32_t)const{return "Interface/Icons/Authored";}
    void cancelAura(uint32_t id){cancelled=id;}
};
}
using namespace wowee::game;
namespace game=wowee::game;
static GameHandler* currentHandler=nullptr;
static GameHandler* getGameHandler(lua_State*){return currentHandler;}
static int luaReturnNil(lua_State* L){lua_pushnil(L);return 1;}
static double luaGetTimeNow(){return 100.0;}
static uint64_t resolveUnitGuid(GameHandler*,const std::string& uid){return uid=="party1"?99:0;}
static void toLowerInPlace(std::string& s){for(auto& c:s)c=char(std::tolower(static_cast<unsigned char>(c)));}
#include "aura_api.inc"
struct Content {
    std::vector<LocalSpellDefinition> spells;
    const LocalSpellDefinition* spell(uint32_t id)const {
        for(const auto& d:spells)if(d.id==id)return &d;
        return nullptr;
    }
};
struct UI {
    GameHandler sp;GameHandler* spellHandler_=&sp;
    using Event=std::pair<std::string,std::vector<std::string>>;
    std::vector<Event> events;
    std::function<void(std::string,std::vector<std::string>)> addonEventCallback_=
        [&](auto name,auto args){events.emplace_back(name,args);};
    void sync(const LocalRealmPlayer& snapshot,const Content& content){
#include "owner_sync.inc"
    }
};
static void changed(UI& ui,const LocalRealmPlayer& p,const Content& c){
    const auto before=ui.events.size();ui.sync(p,c);
    assert(ui.events.size()==before+2);
    assert((ui.events[before]==UI::Event{"UNIT_AURA",{"player"}}));
    assert((ui.events[before+1]==UI::Event{"PLAYER_AURAS_CHANGED",{}}));
    assert(ui.sp.a.size()==ui.sp.mirror.size());
}
static void unchanged(UI& ui,const LocalRealmPlayer& p,const Content& c){
    const auto before=ui.events.size();ui.sync(p,c);assert(ui.events.size()==before);
}
static float sweep(const AuraSlot& aura,int32_t remainMs){
    if(aura.maxDurationMs<=0||remainMs<=0)return -1.f;
#include "hud_sweep.inc"
    return pct;
}
static void luaCheck(lua_State* L,const char* script){
    if(luaL_dostring(L,script)!=0){std::cerr<<lua_tostring(L,-1)<<'\n';assert(false);}
}
static lua_State* luaFor(UI& ui){
    currentHandler=&ui.sp;auto* L=luaL_newstate();assert(L);luaL_openlibs(L);
    lua_register(L,"UnitAura",lua_UnitAuraGeneric);lua_register(L,"UnitBuff",lua_UnitBuff);
    lua_register(L,"UnitDebuff",lua_UnitDebuff);lua_register(L,"GetPlayerBuff",lua_GetPlayerBuff);
    lua_register(L,"GetPlayerBuffTimeLeft",lua_GetPlayerBuffTimeLeft);
    lua_register(L,"GetPlayerBuffApplications",lua_GetPlayerBuffApplications);
    lua_register(L,"GetPlayerBuffDispelType",lua_GetPlayerBuffDispelType);
    lua_register(L,"GetPlayerBuffTexture",lua_GetPlayerBuffTexture);
    lua_register(L,"CancelPlayerBuff",lua_CancelPlayerBuff);
    return L;
}
static Content content(){
    Content c;LocalSpellDefinition normal;normal.id=123;normal.durationMs=10000;c.spells.push_back(normal);
    LocalSpellDefinition rune;rune.id=900100;rune.durationMs=20000;
    rune.runeConversions[2]={LocalRuneType::Blood,1,true};c.spells.push_back(rune);return c;
}
static LocalRealmPlayer player(){LocalRealmPlayer p;p.guid=7;p.classId=6;p.level=80;return p;}
static LocalStatAura runeAura(){LocalStatAura a;a.spellId=900100;a.remainingMs=30000;
    a.hasRuneAuraSnapshot=true;a.runeAuraCounts={0,0,3};a.applicationDurationMs=40000;return a;}
static void normalAndRefresh(){
    UI ui;auto c=content();auto p=player();p.statAuras={{123,9000,0,0}};
    changed(ui,p,c);assert(ui.sp.a[0].durationMs==9000&&ui.sp.a[0].maxDurationMs==10000);
    assert(ui.sp.a[0].casterGuid==7&&ui.sp.a[0].charges==1&&(ui.sp.a[0].flags&0x10));
    unchanged(ui,p,c);p.statAuras[0].remainingMs=5000;changed(ui,p,c);
    // Max-only changes must notify even with identical remaining duration.
    c.spells[0].durationMs=12000;changed(ui,p,c);unchanged(ui,p,c);
    p.statAuras[0].stacks=3;changed(ui,p,c);unchanged(ui,p,c);
    p.statAuras[0].casterGuid=99;changed(ui,p,c);
    p.statAuras[0].remainingMs=4500;unchanged(ui,p,c);
    assert(ui.sp.a[0].durationMs==4500);p.statAuras.clear();changed(ui,p,c);
    unchanged(ui,p,c);assert(ui.sp.a.empty()&&ui.sp.mirror.empty());
    std::cout<<"PASS owner buff sync: actual production block, exact event names/arguments, max-only update, bounded refresh, stacks/caster/removal\n";
}
static void runeDurationAndConsumers(){
    UI ui;auto c=content();auto p=player();p.statAuras={runeAura()};changed(ui,p,c);
    assert(ui.sp.a[0].maxDurationMs==40000&&ui.sp.a[0].durationMs==30000);
    assert(sweep(ui.sp.a[0],30000)==.25f);unchanged(ui,p,c);
    auto* L=luaFor(ui);
    luaCheck(L,R"LUA(
        local name,rank,icon,count,kind,duration,expires,caster,_,__,id=UnitAura("player",1,"HELPFUL")
        assert(name=="Authored Aura" and duration==40 and id==900100 and caster=="player")
        assert(expires<=130 and expires>129.8)
        local slot,permanent=GetPlayerBuff(0,"HELPFUL")
        assert(slot==0 and permanent==0 and GetPlayerBuffApplications(slot)==1)
        assert(GetPlayerBuffTimeLeft(slot)<=30 and GetPlayerBuffTimeLeft(slot)>29.8)
        assert(GetPlayerBuffTexture(slot)=="Interface/Icons/Authored")
        assert(GetPlayerBuffDispelType(slot)=="Disease")
        local _,_,_,_,_,targetDuration=UnitBuff("target",1)
        assert(targetDuration==40)
        local _,_,_,_,_,partyDuration=UnitBuff("party1",1)
        assert(partyDuration==40)
    )LUA");
    p.statAuras[0].remainingMs=5000;changed(ui,p,c);
    p.statAuras[0].applicationDurationMs=60000;changed(ui,p,c);unchanged(ui,p,c);
    luaCheck(L,"local _,_,_,_,_,d=UnitBuff('player',1);assert(d==60)");
    p.statAuras[0].runeAuraCounts={};p.statAuras[0].applicationDurationMs=20000;
    changed(ui,p,c);unchanged(ui,p,c);assert(ui.sp.a[0].maxDurationMs==20000);
    assert(sweep(ui.sp.a[0],5000)==.75f);
    assert(sweep(ui.sp.a[0],30000)==0.f&&sweep(ui.sp.a[0],0)==-1.f);
    luaCheck(L,"local _,_,_,_,_,d=UnitBuff('player',1);assert(d==20);CancelPlayerBuff(0)");
    assert(ui.sp.cancelled==900100);p.statAuras.clear();changed(ui,p,c);
    luaCheck(L,"assert(UnitBuff('player',1)==nil and GetPlayerBuff(0)==-1 and GetPlayerBuffTimeLeft(0)==0)");
    lua_close(L);
    std::cout<<"PASS rune UI duration: 40s actual versus 20s definition, Lua 5.1 UnitAura/legacy buff APIs, mirrored cache, max-only/zero refresh and production HUD sweep arithmetic\n";
}
static void mixedAndMalformed(){
    auto c=content();auto p=player();p.statAuras={runeAura()};
    for(unsigned i=0;i<5;++i){auto bad=p;
        if(i==0)bad.statAuras[0].hasRuneAuraSnapshot=false;
        if(i==1)bad.statAuras[0].applicationDurationMs=0;
        if(i==2)bad.statAuras[0].applicationDurationMs=600001;
        if(i==3)bad.statAuras[0].runeAuraCounts[0]=7;
        if(i==4)bad.statAuras[0].remainingMs=40001;
        assert(localOwnerAuraAt(bad,c,0).durationMs==20000);
    }
    p.statAuras[0].spellId=123;assert(localOwnerAuraAt(p,c,0).durationMs==10000);
    p.statAuras[0].spellId=999;assert(localOwnerAuraAt(p,c,0).durationMs==30000);
    p.statAuras[0]={123,kLocalIndefiniteStatAuraMs,0,0};
    p.healingAuras={{555,2000,3000,99,2}};
    p.areaAuras={{777,0,0,99,0,0,0,false}};
    p.harmfulAuras={{888,4000,6000,99,3}};
    assert(localOwnerAuraCount(p)==4);UI ui;changed(ui,p,c);unchanged(ui,p,c);
    assert(ui.sp.a[0].durationMs==0&&ui.sp.a[0].maxDurationMs==0);
    assert(ui.sp.a[1].durationMs==2000&&ui.sp.a[1].maxDurationMs==3000&&ui.sp.a[1].charges==2);
    assert(ui.sp.a[2].durationMs==0&&ui.sp.a[2].maxDurationMs==0&&ui.sp.a[2].casterGuid==99&&!(ui.sp.a[2].flags&7));
    assert(ui.sp.a[3].maxDurationMs==6000&&(ui.sp.a[3].flags&0x80));
    assert(sweep(ui.sp.a[0],0)==-1.f&&sweep(ui.sp.a[2],0)==-1.f);
    auto* L=luaFor(ui);
    luaCheck(L,R"LUA(
        local _,_,_,_,_,d,e=UnitBuff("player",1);assert(d==0 and e==0)
        local slot,permanent=GetPlayerBuff(0);assert(slot==0 and permanent==1 and GetPlayerBuffTimeLeft(slot)==0)
        local _,_,_,count,_,d=UnitBuff("player",2);assert(count==2 and d==3)
        local _,_,_,_,_,d,e,caster=UnitBuff("player",3);assert(d==0 and e==0 and caster=="target")
        local _,_,_,count,kind,d=UnitDebuff("player",1,"HARMFUL|RAID");assert(count==3 and kind=="Disease" and d==6)
        assert(GetPlayerBuff(0,"HARMFUL")==3 and UnitBuff("player",4)==nil)
    )LUA");
    p.areaAuras.clear();changed(ui,p,c);assert(ui.sp.a[1].spellId==555&&ui.sp.a[2].spellId==888);
    unchanged(ui,p,c);lua_close(L);
    std::cout<<"PASS mixed owner aura presentation: canonical rune snapshot guard, ordinary/missing/indefinite/healing/stripped-area/harmful rows, Lua filters and stable timed indices\n";
}
static void normalApplicationConsumers(){
    UI ui;auto c=content();auto p=player();LocalStatAura a{123,30000,0,0};
    a.applicationDurationMs=40000;p.statAuras={a};changed(ui,p,c);unchanged(ui,p,c);
    assert(ui.sp.a[0].maxDurationMs==40000&&sweep(ui.sp.a[0],30000)==.25f);
    auto* L=luaFor(ui);luaCheck(L,"local _,_,_,_,_,d=UnitBuff('player',1);assert(d==40)");
    c.spells[0].durationMs=1000;unchanged(ui,p,c); // Current definition cannot overwrite application maximum.
    p.statAuras[0].applicationDurationMs=60000;changed(ui,p,c);unchanged(ui,p,c);
    luaCheck(L,"local _,_,_,_,_,d=UnitBuff('player',1);assert(d==60)");
    p.statAuras[0].remainingMs=500;p.statAuras[0].applicationDurationMs=1000;changed(ui,p,c);
    luaCheck(L,"local _,_,_,_,_,d=UnitBuff('player',1);assert(d==1)");
    assert(sweep(ui.sp.a[0],500)==.5f);lua_close(L);
    std::cout<<"PASS normal application UI: actual sync and Lua5.1 use saved maximum, definition changes stay silent, max-only/shortened refresh notify and HUD sweep tracks true lifetime\n";
}
int main(){std::cout.setf(std::ios::unitbuf);normalAndRefresh();runeDurationAndConsumers();mixedAndMalformed();normalApplicationConsumers();}
