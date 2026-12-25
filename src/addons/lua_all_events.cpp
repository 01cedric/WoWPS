#include "addons/lua_all_events.hpp"

extern "C" {
#include <lua.h>
#include <lauxlib.h>
}

namespace wowee::addons {

namespace {
constexpr const char* kList = "__WoweeAllEventFrames";

int absIndex(lua_State* L, int i) { return (i > 0 || i <= LUA_REGISTRYINDEX) ? i : lua_gettop(L) + i + 1; }

void pushList(lua_State* L) {
    lua_getglobal(L, kList);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_pushvalue(L, -1);
        lua_setglobal(L, kList);
    }
}
} // namespace

void luaRegisterAllEvents(lua_State* L, int frameIndex) {
    frameIndex = absIndex(L, frameIndex);
    if (!lua_istable(L, frameIndex)) return;
    pushList(L);
    const int len = static_cast<int>(lua_objlen(L, -1));
    for (int i = 1; i <= len; ++i) {
        lua_rawgeti(L, -1, i);
        const bool same = lua_rawequal(L, -1, frameIndex) != 0;
        lua_pop(L, 1);
        if (same) { lua_pop(L, 1); return; }
    }
    lua_pushvalue(L, frameIndex);
    lua_rawseti(L, -2, len + 1);
    lua_pop(L, 1);
}

void luaUnregisterAllEvents(lua_State* L, int frameIndex) {
    frameIndex = absIndex(L, frameIndex);
    lua_getglobal(L, kList);
    if (!lua_istable(L, -1)) { lua_pop(L, 1); return; }
    const int len = static_cast<int>(lua_objlen(L, -1));
    for (int i = 1; i <= len; ++i) {
        lua_rawgeti(L, -1, i);
        const bool same = lua_rawequal(L, -1, frameIndex) != 0;
        lua_pop(L, 1);
        if (!same) continue;
        for (int j = i; j < len; ++j) {
            lua_rawgeti(L, -1, j + 1);
            lua_rawseti(L, -2, j);
        }
        lua_pushnil(L);
        lua_rawseti(L, -2, len);
        break;
    }
    lua_pop(L, 1);
}

int luaDispatchAllEvents(lua_State* L, const std::string& event, const std::vector<std::string>& args,
                         const std::function<void(lua_State*, const std::string&)>& pushArg,
                         const std::function<void(const std::string&)>& onError) {
    lua_getglobal(L, kList);
    if (!lua_istable(L, -1)) { lua_pop(L, 1); return 0; }
    // A copy: a handler may unregister while it runs.
    const int len = static_cast<int>(lua_objlen(L, -1));
    lua_createtable(L, len, 0);
    for (int i = 1; i <= len; ++i) { lua_rawgeti(L, -2, i); lua_rawseti(L, -2, i); }
    lua_remove(L, -2);
    int heard = 0;
    for (int i = 1; i <= len; ++i) {
        lua_rawgeti(L, -1, i);
        if (!lua_istable(L, -1)) { lua_pop(L, 1); continue; }
        // Registered by name as well: the ordinary dispatch has already delivered it.
        lua_getfield(L, -1, "__events");
        bool named = false;
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, event.c_str());
            named = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        if (named) { lua_pop(L, 1); continue; }
        lua_getfield(L, -1, "__scripts");
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, "OnEvent");
            if (lua_isfunction(L, -1)) {
                lua_pushvalue(L, -3);
                lua_pushstring(L, event.c_str());
                for (const auto& a : args) pushArg(L, a);
                ++heard;
                if (lua_pcall(L, 2 + static_cast<int>(args.size()), 0, 0) != 0) {
                    const char* err = lua_tostring(L, -1);
                    if (onError) onError(err ? err : "(unknown)");
                    lua_pop(L, 1);
                }
            } else {
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 2);   // __scripts, frame
    }
    lua_pop(L, 1);       // the copy
    return heard;
}

} // namespace wowee::addons
