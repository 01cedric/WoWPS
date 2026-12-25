#pragma once

#include "network/net_platform.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace wowee::game::lan {
// Discovery is deliberately separate from the authenticated gameplay messages.
// No user identity, character data or address is advertised in the payload.
inline constexpr uint16_t Port = 3725;
inline constexpr uint16_t GameplayVersion = 276; // LAN276 variable snapshot page counts to accommodate full pet spellbooks and cooldowns.
// P14 LAN275: a harmful aura view carries a second damage-done flat amount and school (Hex of Ravenclaw 6922 / 7656) and the level term of each base stat percentage (Shrink 35013); P20 LAN274: P20 LAN274: the NPC snapshot carries every creature cast with its time left and missile flag (SMSG_SPELL_START / MSG_CHANNEL_START / MSG_CHANNEL_UPDATE / SMSG_SPELL_DELAYED of the creatures, beyond the LAN262 channel) and Spell::SendInterrupted's counter and spell (SMSG_SPELL_FAILURE / SMSG_SPELL_FAILED_OTHER of a creature); P4 LAN273: a harmful aura view's control kind 11 (a character possessed by a character - Mind Control: Unit::SetCharmedBy CHARM_TYPE_POSSESS, no client control; older peers refuse kind 11); P20 LAN272: the owner's progress block carries its quest-giver marker state (the map's spawn mode and the chain-gated repeatable quests rewarded once), the UnitNotices kinds SMSG_TRIGGER_MOVIE / SMSG_OVERRIDE_LIGHT / SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT / SMSG_ENVIRONMENTAL_DAMAGE_LOG, and the CombatLogs rows a creature's SpellCast (SMSG_SPELL_GO) and the direct energizes (SMSG_SPELLENERGIZELOG); P13 LAN271: every item instance carries its prismatic socket (PRISMATIC_ENCHANTMENT_SLOT) and wrapped gift (character_gifts, ITEM_FIELD_GIFTCREATOR), and the WrapItem command (CMSG_WRAP_ITEM); P20 LAN270: the LootWindow message carries the LootType and any loot guid (a GameObject, an item), the LootWindows command (every loot source - chests and nodes, containers, salvaged items, fishing, pickpocketing, skinning - opens its Loot in the window) and the UnitNotices kinds SMSG_PLAY_SPELL_VISUAL / SMSG_PLAY_SPELL_IMPACT / SMSG_SPELLINSTAKILLLOG; P20 LAN269: the LootWindow message (the corpse loot window a guest's character has open - SMSG_LOOT_RESPONSE / SMSG_LOOT_REMOVED / SMSG_LOOT_CLEAR_MONEY / SMSG_LOOT_RELEASE_RESPONSE), the LootOpen / LootItem / LootMoney / LootRelease commands (CMSG_LOOT / CMSG_AUTOSTORE_LOOT_ITEM / CMSG_LOOT_MONEY / CMSG_LOOT_RELEASE) and the UnitNotices kinds SMSG_LOOT_MONEY_NOTIFY and SMSG_LOOT_LIST (group and solo); P20 LAN268: the ThreatLists message (every creature's threat list around a guest - SMSG_THREAT_UPDATE / SMSG_HIGHEST_THREAT_UPDATE / SMSG_THREAT_REMOVE / SMSG_THREAT_CLEAR), the progress block's PvP credit and party kill records (SMSG_PVP_CREDIT / SMSG_PARTYKILLLOG), the CombatLogs message (the combat log rows of the fights around a guest beyond its own melee views), the UnitNotices message (SMSG_CANCEL_COMBAT / CANCEL_AUTO_REPEAT / FISH_ESCAPED / BREAK_TARGET / CLEAR_TARGET / ENCHANTMENTLOG), the LfgPartyLockInfo command and the LFG records SMSG_LFG_PARTY_INFO / SMSG_LFG_UPDATE_SEARCH; P20 LAN267: the UnitMovement message (the movement state of the units around a guest - the MSG_MOVE_* relays of the other characters and the SMSG_SPLINE_MOVE_* / SPLINE_SET_*_SPEED of the creatures), the MovementReport message (a guest client's MovementInfo input flags, pitch and jump count beside its Position), the InspectAchievementsRequest / Reply messages (CMSG_QUERY_INSPECT_ACHIEVEMENTS / SMSG_RESPOND_INSPECT_ACHIEVEMENTS in pages), the QuestPushResults message (MSG_QUEST_PUSH_RESULT's accept / decline relayed to the sharer), the TicketRequest / TicketPacket messages (the GM ticket queue's CMSG_GMTICKET_* / SMSG_GMTICKET_*), the progress block's logout state (SMSG_LOGOUT_RESPONSE / COMPLETE / CANCEL_ACK), the calendar's RAID_LOCKOUT record kinds, the inspect answer's MSG_INSPECT_HONOR_STATS and MSG_INSPECT_ARENA_TEAMS, the social state's duel out-of-bounds flag and the progress block's party-accept flag (SMSG_QUEST_CONFIRM_ACCEPT); the PlayerCasts, PlayerEmotes, InspectRequest and InspectReply messages (the other characters' public casts - SMSG_SPELL_START / SMSG_SPELL_GO / MSG_CHANNEL_START / SMSG_SPELL_DELAYED / SMSG_SPELL_FAILED_OTHER -, their text emote animations - SMSG_EMOTE - and CMSG_INSPECT / SMSG_INSPECT_TALENT); P16 LAN266: the MotionTransports message (the viewer's instance hulls - the Icecrown gunships' MotionTransport state at the snapshot rate); P14 LAN265: the vehicle-cast record carries the hull's bar entry and Vehicle.dbc id (u32 each: a summoned or bar-swapped hull's kit); P14 LAN264: a creature buff's stack count is a u16 (Drain Power 54315 stacks to 999); P16 LAN263: each character's override spells id in the network vitals (PLAYER_FIELD_BYTES2's OverrideSpellData row - the override action bar: Frenzied Bloodthirst's Vampiric Bite); P19 LAN262: the channel spell and channel object of every character (network vitals) and creature (NPC snapshot) - UNIT_CHANNEL_SPELL / UNIT_FIELD_CHANNEL_OBJECT for the guests' channel beams; 4.1907 LAN261: the lobby's character change request (operation 3) and reply (its ResponseCode), and each roster character's at-login flags; 4.1905 LAN260: the progress block's at-login flags; 4.1898 LAN259: the raid browser's searches (LfrSearchJoin / Leave) and its SMSG_UPDATE_LFG_LIST record; 4.1887 LAN258: every auction carries its house (AuctionEntry::houseId), the progress block its known currencies, and the chat queue Channel.cpp's commands and notices; 4.1669 LAN257: the NPC snapshot's possessor (UNIT_FIELD_CHARMEDBY) and the social state's mounted duel flag (spell 62875); 4.1665 LAN256: the version is a uint16 now - the datagram header carries the escape byte WireVersionEscape (0) and Hello/Welcome carry the 16-bit version (LocalAction::HearthAndResurrect is the first change behind it; it also keeps LAN255 peers, which refuse a recipe book above 1024, away from 4.1664's 1536-recipe book - the u16 recipe count and the MaxRecipes check carry 1536 unchanged); 4.1660 the network vitals' inebriation (the last uint8 protocol value: the next wire change must widen the field in Hello/Welcome first), 4.1580 the NPC snapshot's vehicle bar template, 4.1565 quest progress with up to eleven objectives, 4.1549 the vitals' Brewfest ram state, 4.1543 the vehicle ability command's ground point, 4.1497 the vitals' pet spellbook and pet cooldowns, 4.1492 the party's master looter and the held master loot, 4.1487 the progress block's remaining taxi legs, 4.1490 the reconnect's fresh command and chat ids (4.1211 the creature's companion owner and spell (4.1103 the open world's script objects on the world deck (4.1092 the stun-and-fear and root-and-fear control kinds (4.1090 the root-and-silence control kind (4.1088 the creature's unit bytes and dynamic flags (4.1087 the creature's mount, equipment and scale (4.1086 the creature's emote state (4.1085 the script dialogue's emote (4.1084 the script dialogue's sound (4.1071 the guild emblem and its save command (4.1061 the charm control kind (4.1060 the guest's quest timers and Raid Info (4.1051 the raid difficulty (4.1047 the dungeon difficulty (4.1045 the trade's non-traded slot and enchantment (4.1043 the pending instance bind (4.1042 the raid lock extension (4.1041 the loot opt-out (4.1040 the hidden helm and cloak (4.1037 the pet abandon and stable commands (4.1030 the zone weather (4.1028 the battleground AFK report (4.1024 the temporary enchant cancel (4.1021 the FFA PvP flag (4.1020 the pet rename (4.1016 the rest bonus (4.1008 the talent reset cost (4.1007 the keyring cells (4.1006 the bank's bag slots (4.1005 the quest share (4.1004 the bags (4.1001 the reputation flags (4.999 the guild texts (4.998 the guild logs (4.996 the guild ranks (4.992 the fatigue timer (4.991 the creature control's transform model (4.987 main tank / assist member flags (4.981 the loot roll view's disenchant flag; 4.980 mail expiry; 4.976 the auction deposit; 4.970 liquid aura bits in the movement state; 4.968 the Random Battleground queue; 4.966 skinnable corpses; 4.962 charters: petitioner NPC flags, commands and the petition state (4.957 three players per snapshot page (4.950 the Isle of Conquest state (4.944 the Strand of the Ancients state (4.927 the outdoor PvP state (4.926 the network vitals' PvP flags (4.920 the calendar requests and packets (4.917 the Dungeon Finder commands and packets (4.910 the Alterac Valley state and three score columns (4.904 the Eye of the Storm state (4.890 the score rows' honorable kills (4.889 the paged achievement state (4.878 the set-title command (4.874 barber chair and appearance commands (4.872 spirit healer resurrection, durability (4.871 breath timer, drowning, lava (4.869 fishing (4.868 disenchanting, prospecting, milling (4.867 Dust Cloud, Spore Cloud, Warp, Prowl (4.866 raid groups (paged party snapshot, subgroups, assistants) (4.863 gem socketing (4.862 group loot rolls and loot method (4.861 the guild bank items (4.860 the guild bank (4.859 the progress's played time (4.858 guild notes (4.857 chat channels (4.855 the party state's raid target icons (4.854 the random roll command (4.853 guild and officer chat (4.852 the guild state and commands (4.850 the social state's duel (4.385 the vitals' pet spell buttons (4.382 the vitals' pet talents (4.375 the possessed eye's movement command (4.373 the vitals' flight permission (4.369 a cast command's ground destination (4.368 summon); older peers reject the layout.))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))
// Versions above 255 do not fit the one-byte header field older builds compare. Every datagram of a
// post-255 build carries this escape value there - no build ever used version 0 - so any older peer sees a
// different version and answers with its existing "protocol differs" rejection; the real 16-bit version is
// compared in Hello/Welcome. Discovery replies carry the same escape in the old protocol byte and the 16-bit
// version in the last two bytes of the reply (realm names are capped at MaxAdvertisedName for it).
inline constexpr uint8_t WireVersionEscape = 0;
inline constexpr size_t MaxAdvertisedName = 46;
inline constexpr size_t MaxRealms = 32, MaxName = 48, QuerySize = 16, ReplySize = 80;
inline constexpr double ScanSeconds = 3.0, ExpirySeconds = 10.0;
inline bool validName(const std::string& name) {
    if (name.empty() || name.size() > MaxName || name.front() == ' ' || name.back() == ' ') return false;
    for (unsigned char c : name)
        if (!(c == ' ' || c == '-' || c == '_' || c == '\'' ||
              (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) return false;
    return true;
}
inline void addressInit(sockaddr_in& address) {
    address = {}; address.sin_family = AF_INET;
#if defined(WOWEE_PS4) || defined(__FreeBSD__) || defined(__APPLE__)
    address.sin_len = sizeof(address);
#endif
}
inline uint64_t get(const uint8_t* p, size_t n) {
    uint64_t v = 0; for (size_t i = 0; i < n; ++i) v = (v << 8) | p[i]; return v;
}
inline void put(uint8_t* p, uint64_t v, size_t n) {
    for (size_t i = n; i > 0; --i) { p[i-1] = uint8_t(v); v >>= 8; }
}
inline bool header(const uint8_t* p, size_t size, uint8_t kind, size_t expected) {
    return p && size == expected && std::memcmp(p, "WPD1", 4) == 0 &&
        p[4] == 1 && p[5] == kind && get(p+6,2) == expected;
}
inline std::array<uint8_t, QuerySize> query(uint64_t nonce) {
    std::array<uint8_t, QuerySize> p{}; std::memcpy(p.data(),"WPD1",4);
    p[4]=1; p[5]=1; put(p.data()+6,QuerySize,2); put(p.data()+8,nonce,8); return p;
}
inline bool readQuery(const uint8_t* p, size_t n, uint64_t& nonce) {
    if (!header(p,n,1,QuerySize)) return false;
    nonce = get(p+8,8); return nonce != 0;
}
struct Advertisement {
    uint64_t realmId = 0;
    uint16_t port = Port, players = 0, capacity = 8;
    uint16_t protocol = GameplayVersion; // 4.1665 16-bit (see WireVersionEscape)
    std::string name = "LAN Realm";
};
inline std::array<uint8_t, ReplySize> reply(uint64_t nonce, const Advertisement& a) {
    std::array<uint8_t, ReplySize> p{}; std::memcpy(p.data(),"WPD1",4);
    p[4]=1; p[5]=2; put(p.data()+6,ReplySize,2); put(p.data()+8,nonce,8);
    put(p.data()+16,a.realmId,8); put(p.data()+24,a.port,2);
    put(p.data()+26,a.players,2); put(p.data()+28,a.capacity,2);
    // versions above 255: the escape in the old byte, the 16-bit version in the reply's last two bytes.
    const bool wide=a.protocol>255; p[30]=wide?WireVersionEscape:uint8_t(a.protocol);
    std::string name = validName(a.name) ? a.name : "LAN Realm";
    if(wide&&name.size()>MaxAdvertisedName){name.resize(MaxAdvertisedName);while(!name.empty()&&name.back()==' ')name.pop_back();if(!validName(name))name="LAN Realm";}
    p[31]=uint8_t(name.size()); std::memcpy(p.data()+32,name.data(),name.size());
    if(wide)put(p.data()+ReplySize-2,a.protocol,2);
    return p;
}
inline bool readReply(const uint8_t* p, size_t n, uint64_t nonce, Advertisement& a) {
    if (!nonce || !header(p,n,2,ReplySize) || get(p+8,8)!=nonce || !p[31] || p[31]>MaxName) return false;
    Advertisement next;
    next.realmId=get(p+16,8); next.port=uint16_t(get(p+24,2)); next.players=uint16_t(get(p+26,2));
    next.capacity=uint16_t(get(p+28,2)); next.protocol=p[30]; next.name.assign(reinterpret_cast<const char*>(p+32),p[31]);
    if (!next.realmId || !next.port || next.capacity<2 || next.capacity>100 ||
        !next.players || next.players>next.capacity || !validName(next.name)) return false;
    size_t padEnd=n;
    if(p[30]==WireVersionEscape){ // 4.1665 a post-255 build: the 16-bit version sits in the last two bytes
        if(p[31]>MaxAdvertisedName)return false;
        next.protocol=uint16_t(get(p+ReplySize-2,2)); if(next.protocol<=255)return false; padEnd=ReplySize-2;
    }
    for(size_t i=32+p[31]; i<padEnd; ++i) if(p[i]) return false;
    a=std::move(next); return true;
}
struct Realm : Advertisement {
    // Private transport metadata: never pass these members to a UI label/log.
    uint32_t ipv4 = 0;
    double lastSeen = 0;
    bool compatible() const { return protocol == GameplayVersion; }
    bool joinable() const { return compatible() && players < capacity; }
    std::string key() const { return std::to_string(realmId)+"/"+std::to_string(ipv4)+"/"+std::to_string(port); }
    std::string endpoint() const {
        in_addr address{}; address.s_addr=ipv4; char text[INET_ADDRSTRLEN]{};
        return ::inet_ntop(AF_INET,&address,text,sizeof(text)) ? text : "";
    }
};

class Browser {
public:
    Browser() = default;
    Browser(const Browser&)=delete; Browser& operator=(const Browser&)=delete;
    ~Browser(){ close(); }
    bool refresh() {
        close(); realms_.clear(); error_.clear();
        net::ensureInit(); socket_=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
        if(socket_==INVALID_SOCK) return fail("LAN search could not open a socket.");
        int enabled=1;
#ifdef WOWEE_PS4
        // Kernel socket interface uses BSD SOL_SOCKET/SO_BROADCAST, not Linux musl values.
        constexpr int level=0xffff, option=0x0020;
#else
        constexpr int level=SOL_SOCKET, option=SO_BROADCAST;
#endif
        if(::setsockopt(socket_,level,option,reinterpret_cast<const char*>(&enabled),sizeof(enabled))!=0 ||
           !net::configureDatagramNonBlocking(socket_)) return fail("LAN broadcast search is unavailable.");
        sockaddr_in address{}; addressInit(address); address.sin_addr.s_addr=htonl(INADDR_ANY);
        if(::bind(socket_,reinterpret_cast<const sockaddr*>(&address),sizeof(address))!=0)
            return fail("LAN search could not bind a socket.");
        started_=Clock::now(); now_=0; nextQuery_=0; nonce_=uint64_t(started_.time_since_epoch().count()) ^ (++serial_ * 0x9e3779b97f4a7c15ULL);
        if(!nonce_) nonce_=1;
        searching_=true; tick(); return true;
    }
    void close() { if(socket_!=INVALID_SOCK) net::closeSocket(socket_); socket_=INVALID_SOCK; searching_=false; }
    void tick() {
        if(socket_==INVALID_SOCK) return;
        now_=std::chrono::duration<double>(Clock::now()-started_).count();
        realms_.erase(std::remove_if(realms_.begin(),realms_.end(),[&](const Realm& r){return now_-r.lastSeen>=ExpirySeconds;}),realms_.end());
        if(now_>=ScanSeconds) searching_=false;
        if(searching_ && now_>=nextQuery_) {
            const auto data=query(nonce_); sockaddr_in address{}; addressInit(address);
            address.sin_port=htons(Port); address.sin_addr.s_addr=htonl(INADDR_BROADCAST);
            const auto n=::sendto(socket_,reinterpret_cast<const char*>(data.data()),int(data.size()),net::datagramFlags(),
                                 reinterpret_cast<const sockaddr*>(&address),sizeof(address));
            if(n<0 && !net::isWouldBlock(net::lastError())) error_="LAN broadcast failed. Check the network connection.";
            nextQuery_=now_+0.5;
        }
        std::array<uint8_t,ReplySize+1> buffer{};
        for(unsigned i=0; i<64; ++i) {
            sockaddr_in source{}; socklen_t length=sizeof(source);
            const auto n=::recvfrom(socket_,reinterpret_cast<char*>(buffer.data()),int(buffer.size()),net::datagramFlags(),
                                    reinterpret_cast<sockaddr*>(&source),&length);
            if(n<0) break;
            if(!searching_ || length!=sizeof(source) || source.sin_family!=AF_INET ||
               !source.sin_addr.s_addr || source.sin_addr.s_addr==htonl(INADDR_BROADCAST)) continue;
            Advertisement a;
            if(!readReply(buffer.data(),size_t(n),nonce_,a) || a.port!=ntohs(source.sin_port)) continue;
            auto it=std::find_if(realms_.begin(),realms_.end(),[&](const Realm& r){return r.realmId==a.realmId && r.ipv4==source.sin_addr.s_addr && r.port==a.port;});
            if(it==realms_.end()) {
                if(realms_.size()>=MaxRealms) continue;
                realms_.emplace_back(); it=realms_.end()-1;
            }
            static_cast<Advertisement&>(*it)=std::move(a); it->ipv4=source.sin_addr.s_addr; it->lastSeen=now_;
        }
        std::stable_sort(realms_.begin(),realms_.end(),[](const Realm& a,const Realm& b){return a.name==b.name ? a.key()<b.key() : a.name<b.name;});
    }
    const std::vector<Realm>& realms() const {return realms_;}
    const std::string& error() const {return error_;}
    bool searching() const {return searching_;}
private:
    using Clock=std::chrono::steady_clock;
    bool fail(const char* text){error_=text;close();return false;}
    socket_t socket_=INVALID_SOCK;
    Clock::time_point started_{};
    uint64_t nonce_=0,serial_=0;
    double now_=0,nextQuery_=0;
    bool searching_=false;
    std::vector<Realm> realms_;
    std::string error_;
};
} // namespace wowee::game::lan
