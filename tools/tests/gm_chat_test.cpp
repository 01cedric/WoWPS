// 4.1895 Blizzard_GMChatUI (GMChatFrame / GMChatStatusFrame) over game::GmChat: the chat flag word
// from AzerothCore Player::GetChatTag's bits, which whispers the GM frame takes, and the
// conversation log with its unread count.
#include "game/gm_chat.hpp"
#include "synthetic_dbc.hpp"

#include <string>

using testdbc::check;
using wowee::game::GmChat;

int main() {
    check(std::string(GmChat::chatFlag(GmChat::kGm | GmChat::kAfk)) == "GM", "GM outranks AFK");
    check(std::string(GmChat::chatFlag(GmChat::kDev | GmChat::kDnd)) == "DEV", "DEV outranks DND");
    check(std::string(GmChat::chatFlag(GmChat::kDnd | GmChat::kAfk)) == "DND", "DND outranks AFK");
    check(std::string(GmChat::chatFlag(GmChat::kCom)).empty() && std::string(GmChat::chatFlag(0)).empty(),
          "commentator and nothing show no flag");
    check(GmChat::isGameMasterWhisper(true, GmChat::kGm) && !GmChat::isGameMasterWhisper(false, GmChat::kGm) &&
          !GmChat::isGameMasterWhisper(true, GmChat::kAfk), "only a whisper from a GM goes to GMChatFrame");

    GmChat c;
    c.received("Gm Bob", "Hello, how can I help?");
    c.received("Gm Bob", "Are you there?");
    check(c.unread() == 2 && c.lastGameMaster() == "Gm Bob", "two unread lines light GMChatStatusFrame");
    c.sent("Gm Bob", "Yes, stuck in a wall");
    check(c.lines().size() == 3 && !c.lines().back().incoming && c.unread() == 2, "the reply is logged, not unread");
    c.markRead();
    check(c.unread() == 0, "showing the frame reads everything");
    for (size_t i = 0; i < GmChat::kMaxLines + 10; ++i) c.received("Gm Bob", "x");
    check(c.lines().size() == GmChat::kMaxLines, "the log is bounded");
    return testdbc::finish();
}
