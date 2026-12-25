#include "addons/local_party_framexml_lua.hpp"
#include <cstdio>
extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}
int main(int argc,char** argv){
    if(argc!=2)return 2;auto* L=luaL_newstate();luaL_openlibs(L);
    // Base game group APIs are registered before the local party adapter.
    // Exercise the non-raid member fixture with those bindings in place.
    const char* setup=
        "GetNumRaidMembers=function()return 0 end;IsInRaid=function()return false end;"
        "GetLootMethod=function()return IsInGroup() and 'roundrobin' or 'freeforall' end;GetLootThreshold=function()return 2 end;"
        "ConvertToRaid=function()return false end;SetLootMethod=function()return false end;"
        "UnitName=function(unit)return 'Online-'..unit end;GetNumPartyMembers=function()return 7 end;InviteUnit=function(name)return 'online-invite-'..name end;UnitHealth=function()return 999 end;TargetUnit=function(unit)return 'online-target-'..unit end";
    if(luaL_dostring(L,setup)||luaL_dostring(L,wowee::addons::kLocalPartyFrameXmlLua)||luaL_dofile(L,argv[1])){
        std::fprintf(stderr,"FAIL party Lua: %s\n",lua_tostring(L,-1));lua_close(L);return 1;
    }lua_close(L);
}
