// 4.1895 Blizzard_DebugTools (EventTraceFrame): frame:RegisterAllEvents() hands every event to the
// frame once (not twice when it also registered the event by name), UnregisterAllEvents stops it,
// and debugprofilestop() counts milliseconds from debugprofilestart(). In a real Lua VM.
#include "addons/lua_all_events.hpp"
#include "synthetic_dbc.hpp"

extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}

using testdbc::check;
using namespace wowee::addons;

namespace {
int dispatch(lua_State* L, const char* ev, std::vector<std::string> args = {}) {
    return luaDispatchAllEvents(L, ev, args, [](lua_State* S, const std::string& a) { lua_pushstring(S, a.c_str()); },
                                [](const std::string& e) { std::printf("script error: %s\n", e.c_str()); });
}
int count(lua_State* L, const char* expr) {
    luaL_dostring(L, (std::string("return ") + expr).c_str());
    const int n = static_cast<int>(lua_tonumber(L, -1));
    lua_pop(L, 1);
    return n;
}
} // namespace

int main() {
    lua_State* L = luaL_newstate();
    luaL_openlibs(L);
    // EventTraceFrame-like frame: OnEvent records event names.
    luaL_dostring(L, "seen = {} ; trace = { __scripts = { OnEvent = function(self, ev, a) seen[#seen+1] = ev .. ':' .. tostring(a) end } }"
                     " named = { __events = { PLAYER_TARGET_CHANGED = true }, __scripts = { OnEvent = function() namedHits = (namedHits or 0) + 1 end } }");
    lua_getglobal(L, "trace");
    luaRegisterAllEvents(L, -1);
    luaRegisterAllEvents(L, -1);   // twice: still once on the list
    lua_pop(L, 1);
    check(dispatch(L, "UNIT_HEALTH", {"player"}) == 1, "a RegisterAllEvents frame hears an event nobody named");
    check(count(L, "#seen") == 1, "once, though it registered twice");
    luaL_dostring(L, "return seen[1]");
    check(std::string(lua_tostring(L, -1)) == "UNIT_HEALTH:player", "with the event's arguments");
    lua_pop(L, 1);

    lua_getglobal(L, "named");
    luaRegisterAllEvents(L, -1);
    lua_pop(L, 1);
    check(dispatch(L, "PLAYER_TARGET_CHANGED") == 1, "a frame that also named the event is left to the ordinary dispatch");
    check(count(L, "namedHits or 0") == 0 && count(L, "#seen") == 2, "so it is not handed the event a second time");

    lua_getglobal(L, "trace");
    luaUnregisterAllEvents(L, -1);
    lua_pop(L, 1);
    dispatch(L, "BAG_UPDATE");
    check(count(L, "#seen") == 2, "UnregisterAllEvents takes the frame off the list");
    check(count(L, "namedHits or 0") == 1, "the other all-events frame still hears the rest");

    // A handler that unregisters itself while running does not skip the next frame.
    luaL_dostring(L, "a = { __scripts = { OnEvent = function(self) aHits = (aHits or 0) + 1 ; unreg(self) end } }"
                     " b = { __scripts = { OnEvent = function() bHits = (bHits or 0) + 1 end } }");
    lua_pushcfunction(L, [](lua_State* S) -> int { luaUnregisterAllEvents(S, 1); return 0; });
    lua_setglobal(L, "unreg");
    lua_getglobal(L, "a"); luaRegisterAllEvents(L, -1); lua_pop(L, 1);
    lua_getglobal(L, "b"); luaRegisterAllEvents(L, -1); lua_pop(L, 1);
    dispatch(L, "X");
    dispatch(L, "Y");
    check(count(L, "aHits") == 1 && count(L, "bHits") == 2, "unregistering inside OnEvent is safe for the others");
    lua_close(L);

    DebugProfiler p;
    p.start(1000.0);
    check(p.stop(1250.5) == 250.5, "debugprofilestop: milliseconds since debugprofilestart");
    p.start(2000.0);
    check(p.stop(2000.0) == 0.0, "a new start resets the count");
    return testdbc::finish();
}
