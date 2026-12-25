#pragma once

// Game master chat (Blizzard_GMChatUI: GMChatFrame and GMChatStatusFrame).
//
// AzerothCore Player::GetChatTag marks a sender with CHAT_TAG_AFK 0x01, DND 0x02, GM 0x04,
// COM 0x08, DEV 0x10, and the tag rides on every SMSG_MESSAGECHAT. The interface takes one word
// beside the name (arg6 of CHAT_MSG_*: CHAT_FLAG_GM, _DEV, _DND, _AFK), and a whisper whose flag
// is "GM" is what the GM chat frame takes over from the ordinary chat frame. The conversation log
// and its unread count behind GMChatStatusFrame are the client's own.

#include <cstdint>
#include <deque>
#include <string>

namespace wowee {
namespace game {

class GmChat {
public:
    static constexpr uint8_t kAfk = 0x01, kDnd = 0x02, kGm = 0x04, kCom = 0x08, kDev = 0x10;
    static constexpr size_t kMaxLines = 128;

    /// The one flag word the interface shows for a chat tag: GM before DEV before DND before AFK.
    static const char* chatFlag(uint8_t tag);
    /// A whisper (incoming or the player's reply to one) the GM chat frame shows.
    static bool isGameMasterWhisper(bool isWhisper, uint8_t tag) { return isWhisper && (tag & kGm); }

    struct Line { std::string sender, text; bool incoming = true; };

    /// An incoming GM whisper: logged and unread until the frame is shown.
    void received(const std::string& gm, const std::string& text);
    /// The player's reply to the GM the conversation is with.
    void sent(const std::string& gm, const std::string& text);
    /// GMChatFrame shown: everything read.
    void markRead() { unread_ = 0; }

    [[nodiscard]] size_t unread() const { return unread_; }
    [[nodiscard]] const std::deque<Line>& lines() const { return lines_; }
    [[nodiscard]] const std::string& lastGameMaster() const { return lastGm_; }

private:
    void push(Line l);
    std::deque<Line> lines_;
    size_t unread_ = 0;
    std::string lastGm_;
};

} // namespace game
} // namespace wowee
