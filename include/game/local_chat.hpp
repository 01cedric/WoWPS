#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace wowee::game {
// 2.41: TextEmote (CHAT_MSG_TEXT_EMOTE) carries the narrated line of a text
// emote to the peers within say range of either faction; the sender prints
// its own line itself (WorldSession::HandleTextEmoteOpcode's SendMessageToSetInRange).
enum class LocalChatChannel : uint8_t { Say=1, Party=2, Guild=4, Officer=5, Yell=6, Whisper=7, WhisperInform=9, TextEmote=11, Channel=17, // 4.853 Guild, Officer
    // CHAT_MSG_RAID, _EMOTE (the /e line), _RAID_LEADER, _RAID_WARNING, _BATTLEGROUND, _PARTY_LEADER.
    Raid=3, Emote=10, RaidLeader=39, RaidWarning=40, Battleground=44, PartyLeader=51,
    // CMSG_JOIN_CHANNEL / CMSG_LEAVE_CHANNEL through the chat queue (the name in the target, "z<zone>" as the join's
    // text), answered by a line of the same kind to the member (YOU_JOINED / YOU_LEFT); CHAT_MSG_CHANNEL carries the name.
    ChannelJoin=240, ChannelLeave=241,
    // Channel.cpp's commands (CMSG_CHANNEL_PASSWORD, _SET_OWNER, _MODERATOR, _UNMODERATOR, _MUTE, _UNMUTE, _KICK,
    // _BAN, _UNBAN, _INVITE, _ANNOUNCEMENTS, _OWNER) and the SMSG_CHANNEL_NOTIFY line that answers them.
    ChannelPassword=242, ChannelSetOwner=243, ChannelModerator=244, ChannelUnmoderator=245, ChannelMute=246, ChannelUnmute=247,
    ChannelKick=248, ChannelBan=249, ChannelUnban=250, ChannelInvite=251, ChannelAnnounce=252, ChannelOwnerQuery=253, ChannelNotice=254 };
inline constexpr bool localChannelCommand(LocalChatChannel c){
    return uint8_t(c)>=uint8_t(LocalChatChannel::ChannelPassword)&&uint8_t(c)<=uint8_t(LocalChatChannel::ChannelOwnerQuery);
}
// ChannelMgr: a channel is its team's (Alliance and Horde never share one); General and LocalDefense are a zone's
// (ChatChannels.dbc CHANNEL_DBC_FLAG_ZONE_DEP: the member's zone at its join, rejoined at a zone change), every other
// channel the team's. The names this realm takes: 1-16 letters, digits, '_' or '-' (its chat wire's name field).
inline constexpr size_t kLocalChannelLimit=10;
inline bool localChannelZoneDependent(const std::string& name){return name=="General"||name=="LocalDefense";}
inline bool validLocalChannelName(const std::string& s){
    if(s.empty()||s.size()>16)return false;
    for(unsigned char c:s)if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return false;
    return true;
}
struct LocalChannelMembership {std::string name;uint32_t zone=0;};
// Channel.cpp's rights over a channel. A built-in channel (ChatChannels.dbc: General, Trade, LocalDefense,
// WorldDefense, LookingForGroup, GuildRecruitment) is constant: no owner and no join/leave announcements. Any other
// channel is custom: its first member owns it (Channel::SetOwner makes the owner a moderator too), and when the owner
// leaves or is kicked, ownership passes to a remaining member. Moderators set the password, mute and unmute, kick and
// ban (CHANNEL_BAN_DURATION, sixty days), unban and toggle announcements; only the owner hands ownership on, and only
// the owner may moderate the owner. A muted member's lines are refused (MakeMuted), a banned player cannot join
// (MakeBanned) and a wrong password refuses the join (MakeWrongPassword). The channel outlives its last member, as
// ChannelMgr keeps it: the password and the bans stay for the next joiner, who becomes its owner.
// The commands ride the chat queue: the channel's name is the target, the argument the text (a player's name; for the
// password, 'p' then the password, a bare 'p' clearing it). Their results come back as ChannelNotice lines whose text is
// the SMSG_CHANNEL_NOTIFY type, then an optional player name or the mode flags.
enum : uint8_t {kLocalChannelMemberOwner=0x01,kLocalChannelMemberModerator=0x02,kLocalChannelMemberMuted=0x08}; // MEMBER_FLAG_*
enum class LocalChannelNotice : uint8_t { PlayerJoined=0x00, PlayerLeft=0x01, PasswordChanged=0x07, OwnerChanged=0x08,
    ChannelOwner=0x0B, ModeChange=0x0C, AnnouncementsOn=0x0D, AnnouncementsOff=0x0E, PlayerKicked=0x12, PlayerBanned=0x14,
    PlayerUnbanned=0x15, PlayerAlreadyMember=0x17, Invite=0x18, PlayerInvited=0x1D };
inline constexpr double kLocalChannelBanSeconds=60.0*86400.0;
inline constexpr size_t kLocalChannelRoomLimit=256;
inline bool localChannelConstant(const std::string& name){
    return name=="General"||name=="Trade"||name=="LocalDefense"||name=="WorldDefense"||name=="LookingForGroup"||name=="GuildRecruitment";
}
// A password: up to 31 visible ASCII characters (the realm's chat text carries it); empty means none.
inline bool validLocalChannelPassword(const std::string& s){
    return s.size()<=31&&std::all_of(s.begin(),s.end(),[](char c){return c>32&&c<127;});
}
struct LocalChannelRoomMember {uint64_t guid=0;uint8_t flags=0;};
struct LocalChannelRoom {
    bool constant=false,announce=true;uint64_t owner=0;std::string password;
    std::vector<LocalChannelRoomMember> members; // in join order (the succession's order)
    std::vector<std::pair<uint64_t,double>> banned; // guid, until
    LocalChannelRoomMember* member(uint64_t guid){
        const auto it=std::find_if(members.begin(),members.end(),[&](const auto& m){return m.guid==guid;});
        return it==members.end()?nullptr:&*it;
    }
    bool isOn(uint64_t guid){return member(guid)!=nullptr;}
    bool isModerator(uint64_t guid){const auto* m=member(guid);return m&&(m->flags&kLocalChannelMemberModerator);}
    bool isMuted(uint64_t guid){const auto* m=member(guid);return m&&(m->flags&kLocalChannelMemberMuted);}
    bool isBanned(uint64_t guid,double now){
        std::erase_if(banned,[&](const auto& b){return b.second<=now;});
        return std::any_of(banned.begin(),banned.end(),[&](const auto& b){return b.first==guid;});
    }
    void ban(uint64_t guid,double now){if(!isBanned(guid,now))banned.push_back({guid,now+kLocalChannelBanSeconds});}
    bool unban(uint64_t guid,double now){
        if(!isBanned(guid,now))return false;
        std::erase_if(banned,[&](const auto& b){return b.first==guid;});return true;
    }
    // Channel::SetOwner(guid): the old owner keeps its moderator flag, the new one gains owner and moderator. The old
    // flags of the new owner come back (MakeModeChange's).
    uint8_t setOwner(uint64_t guid){
        if(auto* old=member(owner))old->flags&=uint8_t(~kLocalChannelMemberOwner);
        owner=guid;auto* m=member(guid);if(!m){owner=0;return 0;}
        const uint8_t before=m->flags;m->flags|=kLocalChannelMemberOwner|kLocalChannelMemberModerator;return before;
    }
    // Channel::JoinChannel: the first member of a custom channel without an owner owns it.
    void join(uint64_t guid){
        if(!isOn(guid))members.push_back({guid,0});
        if(!constant&&!owner)setOwner(guid);
    }
    // Channel::LeaveChannel / KickOrBan: the member goes; an owner's leave passes ownership to the first remaining
    // member (none left: no owner). The new owner comes back (its flags before in *before), or 0 when ownership did
    // not move.
    uint64_t leave(uint64_t guid,uint8_t* before=nullptr){
        std::erase_if(members,[&](const auto& m){return m.guid==guid;});
        if(constant||owner!=guid)return 0;
        owner=0;if(members.empty())return 0;
        const uint8_t flags=setOwner(members.front().guid);if(before)*before=flags;
        return owner;
    }
};
struct LocalChatLine {
    LocalChatChannel channel=LocalChatChannel::Say;
    uint64_t sender=0;
    std::string senderName, receiverName, text;
};
struct LocalChatActor {
    uint64_t guid=0;
    std::string name;
    uint32_t map=0, instance=0, party=0;
    uint8_t race=0;
    float x=0,y=0,z=0;
    bool loading=false,dead=false;
    uint32_t guild=0;uint8_t guildRank=255;uint32_t guildRights=0; // 4.853 the guild and rank the host's registry gives (4.996 the rank's rights)
    // the group's raid state, the actor's subgroup, leadership and assistance; the battleground it fights in.
    bool raid=false,leader=false,assistant=false;uint8_t subgroup=0;uint32_t battleground=0;uint8_t bgTeam=0;
};
inline bool localGroupChatChannel(LocalChatChannel c){
    return c==LocalChatChannel::Raid||c==LocalChatChannel::RaidLeader||c==LocalChatChannel::RaidWarning||c==LocalChatChannel::PartyLeader||c==LocalChatChannel::Battleground;}
inline uint8_t localChatTeam(uint8_t race) {
    switch(race){case 1:case 3:case 4:case 7:case 11:return 1;case 2:case 5:case 6:case 8:case 10:return 2;default:return 0;}
}
inline bool validLocalChatText(const std::string& text) {
    if(text.empty() || text.size()>160)return false;
    bool visible=false;
    for(size_t i=0;i<text.size();) {
        const uint8_t c=uint8_t(text[i++]);
        if(c<32 || c==127)return false;
        if(c<128){visible=visible||c!=' ';continue;}
        uint32_t cp=0,minimum=0;unsigned extra=0;
        if(c>=0xc2 && c<=0xdf){cp=c&31;extra=1;minimum=0x80;}
        else if(c>=0xe0 && c<=0xef){cp=c&15;extra=2;minimum=0x800;}
        else if(c>=0xf0 && c<=0xf4){cp=c&7;extra=3;minimum=0x10000;}
        else return false;
        if(text.size()-i<extra)return false;
        for(unsigned n=0;n<extra;++n){const auto b=uint8_t(text[i++]);if((b&0xc0)!=0x80)return false;cp=(cp<<6)|(b&63);}
        if(cp<minimum || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff) || (cp>=0x80 && cp<=0x9f))return false;
        visible=true;
    }
    return visible;
}
inline bool localChatNameEqual(const std::string& a,const std::string& b) {
    if(a.size()!=b.size())return false;
    auto lower=[](unsigned char c){return c>='A' && c<='Z'?c+32:c;};
    for(size_t i=0;i<a.size();++i)if(lower(a[i])!=lower(b[i]))return false;
    return true;
}
struct LocalChatRoute {std::vector<uint64_t> recipients;std::string receiver,error;};
inline LocalChatRoute routeLocalChat(const std::vector<LocalChatActor>& actors,uint64_t sender,
        LocalChatChannel channel,const std::string& text,const std::string& target) {
    LocalChatRoute out;
    auto reject=[&](const char* reason){out.error=reason;return out;};
    if(!validLocalChatText(text))return reject("Chat needs 1-160 UTF-8 bytes without control characters");
    if(channel!=LocalChatChannel::Say && channel!=LocalChatChannel::Yell && channel!=LocalChatChannel::Party && channel!=LocalChatChannel::Whisper &&
       channel!=LocalChatChannel::TextEmote && channel!=LocalChatChannel::Guild && channel!=LocalChatChannel::Officer &&
       channel!=LocalChatChannel::Emote && !localGroupChatChannel(channel))
        return reject("This chat channel is not available in a local realm");
    const LocalChatActor* from=nullptr;
    for(const auto& a:actors)if(a.guid==sender)from=&a;
    if(!from || from->loading || !localChatTeam(from->race))return reject("Chat is unavailable while the character is loading");
    // WorldSession::HandleMessagechatOpcode's group lines: a raid's (RAID_LEADER the leader's, RAID_WARNING the leader's
    // or an assistant's), PARTY / PARTY_LEADER to the sender's own subgroup, BATTLEGROUND to its team in the battleground.
    if(localGroupChatChannel(channel)) {
        if(!target.empty())return reject("Only whispers accept a target name");
        if(channel==LocalChatChannel::Battleground) {
            if(!from->battleground)return reject("You aren't in a battleground");
            for(const auto& a:actors)if(!a.loading&&a.battleground==from->battleground&&a.bgTeam==from->bgTeam)out.recipients.push_back(a.guid);
            return out;
        }
        if(!from->party)return reject("You are not in a party");
        if(channel==LocalChatChannel::PartyLeader) {
            if(!from->leader)return reject("You are not the party leader");
            for(const auto& a:actors)if(!a.loading&&a.party==from->party&&a.subgroup==from->subgroup)out.recipients.push_back(a.guid);
            return out;
        }
        if(!from->raid)return reject("You are not in a raid group");
        if(channel==LocalChatChannel::RaidLeader&&!from->leader)return reject("You are not the raid leader");
        if(channel==LocalChatChannel::RaidWarning&&!from->leader&&!from->assistant)return reject("You don't have permission to do that");
        for(const auto& a:actors)if(!a.loading&&a.party==from->party)out.recipients.push_back(a.guid);
        return out;
    }
    if(channel==LocalChatChannel::TextEmote) {
        // Everyone else within say range, whatever their faction; nobody
        // near is no error (the sender's own line is already printed).
        if(!target.empty())return reject("Only whispers accept a target name");
        for(const auto& a:actors) {
            if(a.guid==from->guid || a.loading || a.map!=from->map || a.instance!=from->instance)continue;
            const double dx=double(a.x)-from->x,dy=double(a.y)-from->y,dz=double(a.z)-from->z;
            const double distance=dx*dx+dy*dy+dz*dz;
            if(!std::isfinite(distance) || distance>25.0*25.0)continue;
            out.recipients.push_back(a.guid);
        }
        return out;
    }
    if(channel==LocalChatChannel::Whisper) {
        const LocalChatActor* to=nullptr;
        for(const auto& a:actors)if(localChatNameEqual(a.name,target)) {if(to)return reject("Player name is ambiguous");to=&a;}
        if(!to || to->loading || localChatTeam(to->race)!=localChatTeam(from->race))return reject("That player is not available for whispers");
        out.receiver=to->name;
        out.recipients.push_back(from->guid);
        if(to->guid!=from->guid)out.recipients.push_back(to->guid);
        return out;
    }
    if(!target.empty())return reject("Only whispers accept a target name");
    // Guild::BroadcastToGuild / BroadcastToOfficers: every connected member (the officers: GR_RIGHT_OFFCHATLISTEN).
    if(channel==LocalChatChannel::Guild||channel==LocalChatChannel::Officer) {
        if(!from->guild)return reject("You are not in a guild");
        // the rank's GR_RIGHT_GCHATSPEAK / OFFCHATSPEAK to send, GCHATLISTEN / OFFCHATLISTEN to hear.
        const bool officerChannel=channel==LocalChatChannel::Officer;
        if(!(from->guildRights&(officerChannel?0x8u:0x2u)))return reject("You don't have permission to do that");
        for(const auto& a:actors)if(!a.loading&&a.guild==from->guild&&(a.guildRights&(officerChannel?0x4u:0x1u)))out.recipients.push_back(a.guid);
        return out;
    }
    if(channel==LocalChatChannel::Party && !from->party)return reject("You are not in a party");
    for(const auto& a:actors) {
        if(a.loading || localChatTeam(a.race)!=localChatTeam(from->race))continue;
        if(channel==LocalChatChannel::Party){if(a.party!=from->party||a.subgroup!=from->subgroup)continue;} // 4.1003 a raid's: the subgroup
        else {
            if(a.map!=from->map || a.instance!=from->instance || a.dead!=from->dead)continue;
            const double dx=double(a.x)-from->x,dy=double(a.y)-from->y,dz=double(a.z)-from->z;
            const double distance=dx*dx+dy*dy+dz*dz,range=channel==LocalChatChannel::Say||channel==LocalChatChannel::Emote?25.0:300.0; // 4.1003 an emote at say range
            if(!std::isfinite(distance) || distance>range*range)continue;
        }
        out.recipients.push_back(a.guid);
    }
    if(out.recipients.empty())return reject("No valid chat location is available");
    return out;
}
struct LocalChatRate {
    double tokens=4,last=0;
    bool consume(double now) {
        if(!std::isfinite(now) || now<last)return false;
        tokens=std::min(4.0,tokens+now-last);last=now;
        if(tokens<1)return false;
        tokens-=1;return true;
    }
};
// User text is plain text, never authority to embed FrameXML texture/link markup.
inline std::string localChatDisplayText(const std::string& text) {
    std::string out;out.reserve(text.size());
    for(char c:text){out+=c;if(c=='|')out+='|';}
    return out;
}
}
