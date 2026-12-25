#pragma once
// P19 the FrameXML events the 3.3.5a client raises from server notices that this client handled without them.
// tools/framexml_event_census.py lists every event the original interface registers and whether the client names it;
// these are the ones a server packet the client already reads should raise. Each builder answers the event and its
// arguments exactly as the original FrameXML handler reads them (the file:line is that handler).
//
//   NEW_TITLE_EARNED / OLD_TITLE_LOST (title)       ChatFrame.lua:2636-2645, from SMSG_TITLE_EARNED (Player::SetTitle)
//   RAID_INSTANCE_WELCOME (name, seconds, locked, extended)
//                                                   UIParent.lua:1059-1082, from SMSG_RAID_INSTANCE_MESSAGE type 4
//                                                   (Player::SendRaidReset / InstanceMap::AddPlayerToMap)
//   ARENA_TEAM_INVITE_REQUEST (inviter, team)       UIParent.lua:560-563 -> StaticPopup ARENA_TEAM_INVITE
//                                                   (AcceptArenaTeam / DeclineArenaTeam), from SMSG_ARENA_TEAM_INVITE
//   CHANNEL_INVITE_REQUEST (channel, inviter)       UIParent.lua:530-536 -> StaticPopup CHAT_CHANNEL_INVITE
//                                                   (JoinPermanentChannel), from SMSG_CHANNEL_NOTIFY CHAT_INVITE_NOTICE
//   CHANNEL_PASSWORD_REQUEST (channel)              UIParent.lua:537-543 -> StaticPopup CHAT_CHANNEL_PASSWORD, from
//                                                   SMSG_CHANNEL_NOTIFY CHAT_WRONG_PASSWORD_NOTICE (Channel::JoinChannel)
//   CINEMATIC_START / CINEMATIC_STOP                CinematicFrame.lua:27-31, around SMSG_TRIGGER_CINEMATIC
//   BARBER_SHOP_SUCCESS                             Blizzard_BarberShopUI.lua:40-44, SMSG_BARBER_SHOP_RESULT 0
#include <cstdint>
#include <string>
#include <vector>

namespace wowee::game {

struct FrameXmlEvent {
    std::string name;
    std::vector<std::string> args;
};

/// SMSG_TITLE_EARNED: ChatFrame prints NEW_TITLE_EARNED / OLD_TITLE_LOST with the title as the player wears it.
inline FrameXmlEvent titleChangeEvent(bool lost, const std::string& title) {
    return {lost ? "OLD_TITLE_LOST" : "NEW_TITLE_EARNED", {title}};
}

/// SMSG_RAID_INSTANCE_MESSAGE RAID_INSTANCE_WELCOME: the dungeon's name, the seconds to its reset, and AC's locked and
/// extended bytes, which pick RAID_INSTANCE_WELCOME[_LOCKED][_EXTENDED].
inline FrameXmlEvent raidInstanceWelcomeEvent(const std::string& dungeon, uint32_t seconds, bool locked, bool extended) {
    return {"RAID_INSTANCE_WELCOME", {dungeon, std::to_string(seconds), locked ? "1" : "0", extended ? "1" : "0"}};
}

inline FrameXmlEvent arenaTeamInviteEvent(const std::string& inviter, const std::string& team) {
    return {"ARENA_TEAM_INVITE_REQUEST", {inviter, team}};
}

inline FrameXmlEvent channelInviteEvent(const std::string& channel, const std::string& inviter) {
    return {"CHANNEL_INVITE_REQUEST", {channel, inviter}};
}

inline FrameXmlEvent channelPasswordEvent(const std::string& channel) {
    return {"CHANNEL_PASSWORD_REQUEST", {channel}};
}

} // namespace wowee::game
