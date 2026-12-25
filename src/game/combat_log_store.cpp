#include "game/combat_log_store.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace wowee {
namespace game {

namespace {
std::string trim(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}
bool iequals(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
        return std::toupper(static_cast<unsigned char>(x)) == std::toupper(static_cast<unsigned char>(y));
    });
}
} // namespace

std::vector<std::string> CombatLogStore::Entry::args() const {
    char t[32];
    std::snprintf(t, sizeof(t), "%.3f", time);
    std::vector<std::string> out = {t, event, sourceGuid, sourceName, std::to_string(sourceFlags),
                                    destGuid, destName, std::to_string(destFlags)};
    out.insert(out.end(), params.begin(), params.end());
    return out;
}

uint32_t CombatLogStore::unitFlags(bool isMe, bool isMyPet, bool inParty, bool inRaid, bool hostile, bool isPlayer) {
    uint32_t f = 0;
    if (isMe || isMyPet) f |= kMine;
    else if (inParty) f |= kParty;
    else if (inRaid) f |= kRaid;
    else f |= kOutsider;
    f |= (isMe || isMyPet || inParty || inRaid) ? kFriendly : hostile ? kHostile : kNeutral;
    f |= (isPlayer || isMyPet) ? kControlPlayer : kControlNpc;
    f |= isMyPet ? kTypePet : isPlayer ? kTypePlayer : kTypeNpc;
    return f;
}

bool CombatLogStore::objectIsA(uint32_t flags, uint32_t mask) {
    static constexpr uint32_t kCategories[] = {0x0000000Fu, 0x000000F0u, 0x00000300u, 0x0000FC00u};
    for (const uint32_t cat : kCategories) {
        const uint32_t wanted = mask & cat;
        if (wanted && !(flags & wanted)) return false;
    }
    const uint32_t special = mask & 0xFFFF0000u;
    return !special || (flags & special) == special;
}

bool CombatLogStore::add(Entry e) {
    const bool shown = passes(e);
    entries_.push_back(std::move(e));
    while (entries_.size() > kMaxEntries) {
        entries_.pop_front();
        if (current_ >= 0) --current_;
    }
    return shown;
}

void CombatLogStore::expire(double now) {
    while (!entries_.empty() && now - entries_.front().time > retention_) {
        entries_.pop_front();
        if (current_ >= 0) --current_;
    }
}

void CombatLogStore::addFilter(const std::string& events, const std::string& source, const std::string& dest) {
    Filter f;
    size_t start = 0;
    while (start <= events.size()) {
        const size_t comma = events.find(',', start);
        std::string ev = trim(events.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
        if (!ev.empty()) f.events.push_back(ev);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    f.source = trim(source);
    f.dest = trim(dest);
    filters_.push_back(std::move(f));
    current_ = -1;
}

bool CombatLogStore::sidePasses(const std::string& want, const std::string& guid, uint32_t flags) {
    if (want.empty() || want == "nil") return true;
    if (want.size() > 2 && want[0] == '0' && (want[1] == 'x' || want[1] == 'X') && want.size() > 10)
        return iequals(want, guid);   // a GUID
    char* end = nullptr;
    const unsigned long mask = std::strtoul(want.c_str(), &end, 0);
    if (end && *end == 0) return objectIsA(flags, static_cast<uint32_t>(mask));
    return iequals(want, guid);
}

bool CombatLogStore::passes(const Entry& e) const {
    if (filters_.empty()) return true;
    for (const auto& f : filters_) {
        const bool eventOk = f.events.empty() ||
            std::any_of(f.events.begin(), f.events.end(), [&](const std::string& ev) { return iequals(ev, e.event); });
        if (eventOk && sidePasses(f.source, e.sourceGuid, e.sourceFlags) && sidePasses(f.dest, e.destGuid, e.destFlags))
            return true;
    }
    return false;
}

size_t CombatLogStore::numEntries(bool ignoreFilter) const {
    if (ignoreFilter) return entries_.size();
    return static_cast<size_t>(std::count_if(entries_.begin(), entries_.end(), [&](const Entry& e) { return passes(e); }));
}

bool CombatLogStore::setCurrent(int index, bool ignoreFilter) {
    std::vector<long> shown;
    for (long i = 0; i < static_cast<long>(entries_.size()); ++i)
        if (ignoreFilter || passes(entries_[static_cast<size_t>(i)])) shown.push_back(i);
    current_ = -1;
    if (shown.empty()) return false;
    long pos = index >= 1 ? index - 1 : static_cast<long>(shown.size()) - 1 + index;
    if (pos < 0 || pos >= static_cast<long>(shown.size())) return false;
    current_ = shown[static_cast<size_t>(pos)];
    return true;
}

const CombatLogStore::Entry* CombatLogStore::current() const {
    if (current_ < 0 || current_ >= static_cast<long>(entries_.size())) return nullptr;
    return &entries_[static_cast<size_t>(current_)];
}

bool CombatLogStore::advance(int count, bool ignoreFilter) {
    if (current_ < 0) return false;
    const int step = count >= 0 ? 1 : -1;
    for (int moved = 0; moved != count;) {
        current_ += step;
        if (current_ < 0 || current_ >= static_cast<long>(entries_.size())) { current_ = -1; return false; }
        if (ignoreFilter || passes(entries_[static_cast<size_t>(current_)])) moved += step;
    }
    return true;
}

} // namespace game
} // namespace wowee
