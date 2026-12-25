#pragma once

// The stored combat log Blizzard_CombatLog walks when its filters change
// (CombatLogGetNumEntries / CombatLogSetCurrentEntry / CombatLogGetCurrentEntry /
// CombatLogAdvanceEntry / CombatLogAddFilter / CombatLogResetFilter / CombatLogClearEntries /
// CombatLogSetRetentionTime), and the unit flags COMBAT_LOG_EVENT_UNFILTERED carries.
//
// Each entry is the event's own argument list (timestamp, event, sourceGUID, sourceName,
// sourceFlags, destGUID, destName, destFlags, then the event's parameters), kept for the
// retention time (300 s by default, COMBATLOG_DEFAULT_RETENTION... the client's cvar
// combatLogRetentionTime) and at most kMaxEntries. A filter is (events, source, dest): events a
// comma-separated list (empty = all), source and dest either a flag mask tested the way
// CombatLog_Object_IsA tests it or a GUID string; an entry shows when any filter passes it, and
// every entry shows while no filter is set. Indexes are 1-based from the oldest shown entry;
// CombatLogSetCurrentEntry(0) and negative indexes count back from the newest - this client's
// reading of the refilter, whose Lua is not in the repository.

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace wowee {
namespace game {

class CombatLogStore {
public:
    static constexpr size_t kMaxEntries = 2000;

    // COMBATLOG_OBJECT_* (affiliation, reaction, control, type).
    static constexpr uint32_t kMine = 0x1, kParty = 0x2, kRaid = 0x4, kOutsider = 0x8;
    static constexpr uint32_t kFriendly = 0x10, kNeutral = 0x20, kHostile = 0x40;
    static constexpr uint32_t kControlPlayer = 0x100, kControlNpc = 0x200;
    static constexpr uint32_t kTypePlayer = 0x400, kTypeNpc = 0x800, kTypePet = 0x1000, kTypeGuardian = 0x2000;

    struct Entry {
        double time = 0.0;
        std::string event;
        std::string sourceGuid, sourceName, destGuid, destName;
        uint32_t sourceFlags = 0, destFlags = 0;
        std::vector<std::string> params;
        /// The argument list as COMBAT_LOG_EVENT_UNFILTERED carries it.
        [[nodiscard]] std::vector<std::string> args() const;
    };

    /// The flags of a unit as the viewer sees it.
    static uint32_t unitFlags(bool isMe, bool isMyPet, bool inParty, bool inRaid, bool hostile, bool isPlayer);
    /// CombatLog_Object_IsA(flags, mask): every constrained category of mask matches.
    static bool objectIsA(uint32_t flags, uint32_t mask);

    /// Stores the entry; true when it passes the filters set now - 4.1916 the entries the client then announces as
    /// COMBAT_LOG_EVENT, the filtered event Blizzard_CombatLog's frames listen for.
    bool add(Entry e);
    void clear() { entries_.clear(); current_ = -1; }
    void setRetention(double seconds) { retention_ = seconds; }
    /// Drop what is older than the retention time before `now`.
    void expire(double now);

    void addFilter(const std::string& events, const std::string& source, const std::string& dest);
    void resetFilter() { filters_.clear(); current_ = -1; }

    [[nodiscard]] size_t numEntries(bool ignoreFilter) const;
    /// Positions the cursor; false when nothing is there.
    bool setCurrent(int index, bool ignoreFilter);
    [[nodiscard]] const Entry* current() const;
    /// Moves the cursor by `count` shown entries; false (and no entry) past either end.
    bool advance(int count, bool ignoreFilter);

    [[nodiscard]] bool passes(const Entry& e) const;

private:
    struct Filter { std::vector<std::string> events; std::string source, dest; };
    static bool sidePasses(const std::string& want, const std::string& guid, uint32_t flags);
    std::deque<Entry> entries_;
    std::vector<Filter> filters_;
    double retention_ = 300.0;
    long current_ = -1;   // index into entries_
};

} // namespace game
} // namespace wowee
