#pragma once
// P15 go_firework_show (Events/firework_show/firework_show.cpp), the Midsummer Fireworks Spectacular of the Cheer Speakers
// (gameobject 180749 spawns with that script name, game event 72): FireworkShowStore's show of the speaker's (map, zone) -
// generate_firework_shows.py writes the ten city shows from the AzerothCore headers. Every 4.2 s a speaker without a running
// show checks the local time; in minutes 0-11 of the hour the show starts (a late start fast-forwarded past the minutes
// gone: StartShow(minutesOffset)), and each schedule entry summons its firework object at its launch point, the next one
// the schedule's time difference later. The show's end (StopShow) makes the city's Revelers (revelerId) within 1420 yd
// cheer (SmartAI SetData(0, 1)). The runtime is LocalGameplay::Impl::updateFireworkShows.
#include <cstdint>

namespace wowee::game {
struct LocalFireworkSpawn { float x, y, z, o; };
struct LocalFireworkScheduleEntry { uint32_t ms, object, spawn; }; // spawn: an index into kLocalFireworkSpawns (or past it)
struct LocalFireworkShow { uint32_t mapId, zone, begin, end; uint32_t revelers[2]; };
struct LocalFireworkSpeaker { uint32_t spawnGuid, mapId; float x, y, z; uint32_t event, show; };
#include "game/local_firework_shows_generated.inc"
inline constexpr uint32_t kLocalFireworkCheckMs = 4200, kLocalFireworkShowMinutes = 12;
inline constexpr float kLocalFireworkRevelerRange = 1420.f;
inline constexpr uint32_t kLocalToastingGoblet = 180754; // GO_TOASTING_GOBLET (firework_show.h), SetData(0, 1) at StopShow
}
