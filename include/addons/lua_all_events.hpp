#pragma once

// frame:RegisterAllEvents() and the debug profiler (Blizzard_DebugTools: EventTraceFrame
// calls RegisterAllEvents and stamps each event with debugprofilestop()).
//
// A frame that registers for all events goes into the global list __WoweeAllEventFrames; every
// event fired is then handed to its OnEvent, unless the frame also registered for that event by
// name (the ordinary dispatch reaches it then, and it must not hear the event twice).
// UnregisterAllEvents takes it off the list again.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

extern "C" {
struct lua_State;
}

namespace wowee::addons {

/// frame at stack index `frameIndex` (a table) listens to every event.
void luaRegisterAllEvents(lua_State* L, int frameIndex);
/// Removes the frame from the all-events list (part of UnregisterAllEvents).
void luaUnregisterAllEvents(lua_State* L, int frameIndex);
/// Hands `event` to the all-events frames' OnEvent(self, event, ...). `pushArg` pushes one
/// argument; `onError` receives a script error. Returns how many frames heard it.
int luaDispatchAllEvents(lua_State* L, const std::string& event, const std::vector<std::string>& args,
                         const std::function<void(lua_State*, const std::string&)>& pushArg,
                         const std::function<void(const std::string&)>& onError);

/// debugprofilestart() / debugprofilestop(): milliseconds since the last start.
class DebugProfiler {
public:
    void start(double nowMs) { startMs_ = nowMs; }
    [[nodiscard]] double stop(double nowMs) const { return nowMs - startMs_; }
private:
    double startMs_ = 0.0;
};

} // namespace wowee::addons
