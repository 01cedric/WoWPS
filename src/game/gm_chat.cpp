#include "game/gm_chat.hpp"

namespace wowee {
namespace game {

const char* GmChat::chatFlag(uint8_t tag) {
    if (tag & kGm) return "GM";
    if (tag & kDev) return "DEV";
    if (tag & kDnd) return "DND";
    if (tag & kAfk) return "AFK";
    return "";
}

void GmChat::push(Line l) {
    lines_.push_back(std::move(l));
    while (lines_.size() > kMaxLines) lines_.pop_front();
}

void GmChat::received(const std::string& gm, const std::string& text) {
    lastGm_ = gm;
    push({gm, text, true});
    ++unread_;
}

void GmChat::sent(const std::string& gm, const std::string& text) {
    push({gm, text, false});
}

} // namespace game
} // namespace wowee
