#pragma once
#include <functional>
#include "game/local_gameplay.hpp"
#include "game/local_inventory_layout.hpp"
#include "game/local_chat.hpp"
#include "game/local_guild_bank.hpp"
#include "game/local_auction_catalog.hpp"
#include <array>
#include <algorithm>
#include <cctype>
#include <ctime>
namespace wowee::game {
struct LocalReadyMember {uint64_t guid=0;std::string name;uint8_t answer=0;bool operator==(const LocalReadyMember&)const=default;};
struct LocalReadyCheck {
    uint32_t id=0,party=0;uint64_t initiator=0;double deadline=0;
    uint8_t state=0; // 1 active, 2 finished, 3 cancelled
    std::vector<LocalReadyMember> members;
    bool operator==(const LocalReadyCheck&)const=default;
};
struct LocalTrade {
    uint32_t id=0,revision=0;uint8_t state=0; // 1 request, 2 open, 3 complete, 4 cancelled
    std::array<uint64_t,2> players{};
    std::array<std::string,2> names;
    std::array<uint32_t,2> money{};
    std::array<bool,2> accepted{};
    // Slots 0-5 change hands; 4.1045 slot 6 is TRADE_SLOT_NONTRADED: the item stays, the partner may enchant it.
    std::array<std::array<LocalTradeItem,7>,2> items{};
    std::array<uint32_t,2> enchant{}; // 4.1045 TradeData::GetSpell: side s's recipe for side 1-s's non-traded item
    std::array<uint64_t,2> fingerprints{}; // authority only
    double deadline=0;
    int side(uint64_t guid)const{return players[0]==guid?0:players[1]==guid?1:-1;}
    bool live()const{return state==1 || state==2;}
    bool operator==(const LocalTrade&)const=default;
};
// a duel (Player::duel / DuelInfo): the challenger's spell 7266 at a player within reach, the challenged
// player's answer, the 3 s countdown, then combat between the two until one is at 1 health, flees the
// flag's 50 yd for 10 s, or forfeits.
struct LocalDuel {
    uint32_t id=0;uint8_t state=0; // 1 requested, 2 countdown, 3 in progress, 4 won, 5 fled, 6 cancelled
    std::array<uint64_t,2> players{}; // challenger, challenged
    std::array<std::string,2> names;
    uint64_t winner=0;
    double deadline=0;
    bool mounted=false; // 4.1669 DuelInfo::IsMounted (Mounted Duel 62875): leaving the mount forfeits, the mounts take the blows
    float flagX=0,flagY=0,flagZ=0;uint32_t mapId=0,instanceId=0; // authority only
    std::array<double,2> outSince{}; // when each left the flag's radius (P20 LAN267: a guest's copy holds its own side's, from the social state)
    int side(uint64_t guid)const{return players[0]==guid?0:players[1]==guid?1:-1;}
    bool live()const{return state>=1&&state<=3;}
    bool operator==(const LocalDuel&)const=default;
};
// a friends list row: the name and the player's own note (SOCIALMGR_FRIEND_LIMIT 50, a note of 48 bytes).
struct LocalFriend { std::string name,note; bool operator==(const LocalFriend&)const=default; };
inline constexpr size_t kLocalFriendLimit=50;
// SocialMgr::GetFriendInfo: a friend shows FRIEND_STATUS_ONLINE (0x01) with its zone, level and class only
// while connected and of the viewer's team; an offline friend, or one of the other team, shows FRIEND_STATUS_OFFLINE
// with zeros. This realm keeps no AFK/DND flag (0x02/0x04) and knows a remote actor's zone only when it is replicated.
struct LocalFriendInfo { uint8_t status=0; uint32_t area=0; uint8_t level=0, classId=0; bool operator==(const LocalFriendInfo&)const=default; };
inline constexpr uint8_t kLocalFriendStatusOffline=0x00, kLocalFriendStatusOnline=0x01;
inline LocalFriendInfo localFriendInfo(uint8_t viewerRace, const LocalRealmPlayer* online) {
    LocalFriendInfo info;
    if(!online || localChatTeam(online->race)!=localChatTeam(viewerRace))return info;
    info.status=kLocalFriendStatusOnline;info.area=online->zoneId;info.level=online->level;info.classId=online->classId;
    return info;
}
inline bool validLocalFriendNote(const std::string& note){return note.size()<=48&&std::none_of(note.begin(),note.end(),[](char c){return c=='\n'||c=='\r'||c=='\0';});}
inline constexpr float kLocalDuelReach=10.f,kLocalDuelBounds=50.f;
inline constexpr double kLocalDuelRequestSeconds=60.0,kLocalDuelCountdownSeconds=3.0,kLocalDuelFleeSeconds=10.0;
// a guild (Guild): its name, message of the day, leader and members with their ranks - the five ranks a new
// guild gets (Guild::Create: GM, Officer, Veteran, Member, Initiate) and their rights.
// Player::SetEquipmentSet (CMSG_EQUIPMENT_SET_SAVE): up to MAX_EQUIPMENT_SET_INDEX (10) sets of the 19 worn
// slots' items, a name and an icon; an ignored slot (EQUIPMENT_SET_IGNORE_SLOT) keeps whatever is worn.
struct LocalEquipmentSet { std::string name,icon; std::array<uint32_t,19> items{}; uint32_t ignoreMask=0; bool operator==(const LocalEquipmentSet&)const=default; };
inline constexpr size_t kLocalEquipmentSetLimit=10;
inline bool validLocalEquipmentSetText(const std::string& s,size_t limit){
    if(s.empty()||s.size()>limit)return false;
    for(unsigned char c:s)if(c<32||c==127)return false;
    return true;
}
// Guild::RankInfo: the name, GuildRankRights, the gold a day (GUILD_WITHDRAW_MONEY_UNLIMITED for the guild
// master) and per bank tab its GuildBankRights and items a day (GUILD_WITHDRAW_SLOT_UNLIMITED for the master).
inline constexpr uint8_t kLocalGuildRanksMin=5,kLocalGuildRanksMax=10; // GUILD_RANKS_MIN_COUNT / MAX_COUNT
inline constexpr size_t kLocalGuildRankNameBytes=15;
inline constexpr uint32_t kLocalGuildRightAll=0x001DF1FFu,kLocalGuildRightChat=0x43u; // GR_RIGHT_ALL; GCHATLISTEN | GCHATSPEAK
inline constexpr uint32_t kLocalGuildRightWithdrawRepair=0x00040000u; // GR_RIGHT_WITHDRAW_REPAIR
inline constexpr uint32_t kLocalGuildUnlimited=0xFFFFFFFFu;
inline constexpr uint8_t kLocalGuildBankRightView=0x01,kLocalGuildBankRightPut=0x02,kLocalGuildBankRightFull=0xFF;
struct LocalGuildRank {
    std::string name; uint32_t rights=kLocalGuildRightChat, moneyPerDay=0;
    std::array<uint8_t,kLocalGuildBankMaxTabs> tabRights{}; std::array<uint32_t,kLocalGuildBankMaxTabs> tabSlots{};
    bool operator==(const LocalGuildRank&)const=default;
};
inline bool validLocalGuildRankName(const std::string& s){return !s.empty()&&s.size()<=kLocalGuildRankNameBytes&&std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;});}
// Guild::_CreateDefaultGuildRanks; RankInfo makes the master's allowances unlimited (SetGuildMasterValues).
inline LocalGuildRank localGuildMasterRank(LocalGuildRank r){r.rights=kLocalGuildRightAll;r.moneyPerDay=kLocalGuildUnlimited;r.tabRights.fill(kLocalGuildBankRightFull);r.tabSlots.fill(kLocalGuildUnlimited);return r;}
inline std::vector<LocalGuildRank> localDefaultGuildRanks(){
    std::vector<LocalGuildRank> ranks;
    for(const char* name:{"Guild Master","Officer","Veteran","Member","Initiate"}){LocalGuildRank r;r.name=name;ranks.push_back(r);}
    ranks[0]=localGuildMasterRank(ranks[0]);ranks[1].rights=kLocalGuildRightAll;
    return ranks;
}
// Guild::Member::m_bankWithdraw: the items taken from each tab and the gold (the seventh) since the daily reset
// (Guild::ResetTimes at CONFIG_GUILD_RESET_HOUR, 6:00).
struct LocalGuildMember { uint64_t guid=0; std::string name; uint8_t rank=4; std::string publicNote,officerNote; /* 4.858 */
    std::array<uint32_t,kLocalGuildBankMaxTabs+1> withdrawn{}; uint32_t withdrawDay=0; // 4.996
    bool operator==(const LocalGuildMember&)const=default; };
// Guild::EventLogEntry (GuildEventLogTypes 1 invite .. 6 leave) and BankEventLogEntry (GuildBankEventLogTypes:
// 1 deposit item, 2 withdraw item, 4 deposit money, 5 withdraw money, 6 repair), with their unix times; the event log
// keeps CONFIG_GUILD_EVENT_LOG_COUNT 100, each bank tab and the money log CONFIG_GUILD_BANK_EVENT_LOG_COUNT 25.
inline constexpr size_t kLocalGuildEventLogMax=100,kLocalGuildBankLogMax=25;
struct LocalGuildEvent { uint8_t type=0; uint64_t player1=0,player2=0; uint8_t rank=0; int64_t time=0; bool operator==(const LocalGuildEvent&)const=default; };
struct LocalGuildBankEvent { uint8_t type=0; uint64_t player=0; uint32_t item=0,count=0; uint8_t destTab=0; int64_t time=0; bool operator==(const LocalGuildBankEvent&)const=default; };
struct LocalGuild {
    uint32_t id=0; std::string name,motd; uint64_t leader=0; std::vector<LocalGuildMember> members;
    std::vector<LocalGuildEvent> events; std::array<std::vector<LocalGuildBankEvent>,kLocalGuildBankMaxTabs+1> bankLog; // 4.998
    std::string info; // 4.999 Guild::m_info (CMSG_GUILD_INFO_TEXT)
    // Guild::m_emblemInfo: style, color, border style, border color, background color (MSG_SAVE_GUILD_EMBLEM).
    std::array<uint8_t,5> emblem{};
    void logEvent(uint8_t type,uint64_t a,uint64_t b=0,uint8_t rank=0){
        events.push_back({type,a,b,rank,int64_t(std::time(nullptr))});if(events.size()>kLocalGuildEventLogMax)events.erase(events.begin());}
    void logBank(size_t tab,uint8_t type,uint64_t player,uint32_t item,uint32_t count){
        if(tab>kLocalGuildBankMaxTabs)return;auto& log=bankLog[tab];
        log.push_back({type,player,item,count,0,int64_t(std::time(nullptr))});if(log.size()>kLocalGuildBankLogMax)log.erase(log.begin());}
    uint64_t bankMoney=0; std::vector<LocalGuildBankTab> bankTabs; // 4.860
    std::vector<LocalGuildRank> ranks=localDefaultGuildRanks(); // 4.996
    const LocalGuildMember* member(uint64_t guid)const{for(const auto& m:members)if(m.guid==guid)return &m;return nullptr;}
    LocalGuildMember* member(uint64_t guid){for(auto& m:members)if(m.guid==guid)return &m;return nullptr;}
    uint32_t rankRights(uint8_t rank)const{return rank<ranks.size()?ranks[rank].rights:0u;}
    uint8_t lowestRank()const{return uint8_t(ranks.empty()?0:ranks.size()-1);}
    std::string rankName(uint8_t rank)const{return rank<ranks.size()?ranks[rank].name:std::string();}
    // Guild::_MemberHasTabRights: the master and the leader hold every right.
    bool tabRight(const LocalGuildMember& m,size_t tab,uint8_t right)const{
        if(m.rank==0||m.guid==leader)return true;
        return m.rank<ranks.size()&&tab<kLocalGuildBankMaxTabs&&(ranks[m.rank].tabRights[tab]&right)==right;}
    // _GetMemberRemainingSlots / _GetMemberRemainingMoney for the day `day` (a later day starts the counts again).
    uint32_t remainingSlots(const LocalGuildMember& m,size_t tab,uint32_t day)const{
        if(m.rank==0)return kLocalGuildUnlimited;
        if(m.rank>=ranks.size()||tab>=kLocalGuildBankMaxTabs||tab>=bankTabs.size()||!(ranks[m.rank].tabRights[tab]&kLocalGuildBankRightView))return 0;
        const uint32_t used=m.withdrawDay==day?m.withdrawn[tab]:0;return ranks[m.rank].tabSlots[tab]>used?ranks[m.rank].tabSlots[tab]-used:0;}
    uint32_t remainingMoney(const LocalGuildMember& m,uint32_t day)const{
        if(m.rank==0)return kLocalGuildUnlimited;
        if(m.rank>=ranks.size()||!(ranks[m.rank].rights&(kLocalGuildRightWithdrawRepair|0x00080000u)))return 0;
        const uint32_t used=m.withdrawDay==day?m.withdrawn[kLocalGuildBankMaxTabs]:0;return ranks[m.rank].moneyPerDay>used?ranks[m.rank].moneyPerDay-used:0;}
};
// The guild day: days since the epoch, starting at 6:00 (Guild::ResetTimes).
inline uint32_t localGuildDay(int64_t unixSeconds){return uint32_t(std::max<int64_t>(0,unixSeconds-6*3600)/86400);}
inline void localGuildWithdraw(LocalGuildMember& m,size_t index,uint32_t amount,uint32_t day){
    if(m.rank==0)return; // the master's allowances are unlimited and never counted
    if(m.withdrawDay!=day){m.withdrawn.fill(0);m.withdrawDay=day;}
    m.withdrawn[index]=uint32_t(std::min<uint64_t>(uint64_t(m.withdrawn[index])+amount,kLocalGuildUnlimited));}
struct LocalGuildMemberView {
    uint64_t guid=0; std::string name; uint8_t rank=0,level=0,classId=0; uint32_t zoneId=0; bool online=false;
    std::string publicNote,officerNote; // 4.858 the officer note only for a viewer whose rank has GR_RIGHT_VIEWOFFNOTE
    bool operator==(const LocalGuildMemberView&)const=default;
};
// one occupied guild bank slot as SMSG_GUILD_BANK_LIST writes it.
struct LocalGuildBankItemView { uint8_t tab=0,slot=0; uint32_t item=0; uint16_t count=0; uint32_t enchant=0; int32_t randomProperty=0;
    bool operator==(const LocalGuildBankItemView&)const=default; };
struct LocalGuildView {
    uint32_t id=0; std::string name,motd; uint8_t rank=0; std::vector<LocalGuildMemberView> members;
    uint32_t inviteId=0; std::string inviteGuild,inviter; // a pending invitation
    // the bank: its money, its tabs' names and icons, and whether this member may take gold out (the guild master's
    // unlimited allowance; every other default rank has none).
    uint64_t bankMoney=0; std::vector<std::pair<std::string,std::string>> bankTabs; bool bankWithdrawGold=false;
    uint32_t bankRevision=0; std::vector<LocalGuildBankItemView> bankItems; // 4.861 the slots this member's tab rights show
    // the guild's ranks and this member's remaining items per tab and gold today (MSG_GUILD_PERMISSIONS).
    std::vector<LocalGuildRank> ranks; std::array<uint32_t,kLocalGuildBankMaxTabs+1> remaining{};
    // the logs (MSG_GUILD_EVENT_LOG_QUERY, MSG_GUILD_BANK_LOG_QUERY) with absolute times; the bank tabs' only
    // for a member who may view them, the money log for everyone.
    std::vector<LocalGuildEvent> events; std::array<std::vector<LocalGuildBankEvent>,kLocalGuildBankMaxTabs+1> bankLog;
    std::string info; std::array<std::string,kLocalGuildBankMaxTabs> tabTexts; // 4.999 the tab texts only for a viewer of the tab
    std::array<uint8_t,5> emblem{}; // 4.1071 the guild's emblem (SMSG_GUILD_QUERY_RESPONSE)
    bool operator==(const LocalGuildView&)const=default;
};
inline constexpr size_t kLocalGuildMaxMembers=30,kLocalGuildMaxGuilds=64,kLocalGuildMotdBytes=128;
// EmblemInfo::ValidateEmblemColors and the texture ranges of Textures\GuildEmblems: 170 emblem styles of 17
// colours, ten border styles (the first six of 17 colours, the last four of 4) and 51 backgrounds.
inline bool validLocalGuildEmblem(const std::array<uint8_t,5>& e){
    return e[0]<170&&e[1]<17&&e[2]<10&&e[3]<(e[2]<=5?17:4)&&e[4]<51;
}
inline constexpr uint32_t kLocalGuildEmblemPrice=100000; // EMBLEM_PRICE: ten gold
// GuildRankRights: chat listen/speak 0x1 / 0x2, officer chat 0x4 / 0x8, invite 0x10, remove 0x20, promote 0x80, demote
// 0x100, MOTD 0x1000, public note 0x2000, view / edit officer note 0x4000 / 0x8000, guild info 0x10000, repair 0x40000,
// gold 0x80000 (4.996 the ranks are the guild's own, LocalGuild::ranks).
inline bool validLocalGuildName(const std::string& name){
    if(name.size()<2||name.size()>24||name.front()==' '||name.back()==' ')return false;
    bool space=false;for(char c:name){if(c==' '){if(space)return false;space=true;continue;}space=false;if(!std::isalpha(uint8_t(c)))return false;}
    return true;
}
// Guild::HandleSetMemberNote: a note of at most 31 bytes on one line.
inline constexpr size_t kLocalGuildNoteBytes=31;
inline bool validLocalGuildNote(const std::string& note){return note.size()<=kLocalGuildNoteBytes&&std::none_of(note.begin(),note.end(),[](char c){return c=='\n'||c=='\r'||c=='\0';});}
// the guild and tab texts carry at most a LAN text's 160 bytes (the client edit boxes take 500).
inline constexpr size_t kLocalGuildTextBytes=160;
inline bool validLocalGuildText(const std::string& s){return s.size()<=kLocalGuildTextBytes&&std::none_of(s.begin(),s.end(),[](char c){return c=='\0';});}
inline bool validLocalGuildMotd(const std::string& motd){return motd.size()<=kLocalGuildMotdBytes&&std::none_of(motd.begin(),motd.end(),[](char c){return c=='\n'||c=='\r'||c=='\0';});}
inline uint64_t localTradeFingerprint(const LocalRealmPlayer& p) {
    uint64_t h=1469598103934665603ULL;
    auto add=[&](uint64_t n){h^=n;h*=1099511628211ULL;};
    add(p.money);add(p.inventory.size());const auto slots=localInventoryLayout(p);size_t index=0;for(const auto& item:p.inventory){
        add(item.itemId);add(item.count);add(slots[index++]);const auto& i=item.instance;add(i.instanceFlags);add(i.permanentEnchantId);add(i.temporaryEnchantId);
        for(auto socket:i.socketEnchantIds)add(socket);add(i.curDurability);add(i.maxDurability);add(uint32_t(i.randomPropertyId));add(i.suffixFactor);add(i.soulbound?1:0);
    }
    for(auto id:p.equipment)add(id);return h;
}
inline bool localTradeAvailable(const LocalRealmPlayer& p) {
    return !p.dead && !p.attackTarget && !p.castingSpellId && !p.flight.active && !p.transportEntry;
}
inline bool localTradeReach(const LocalRealmPlayer& a,const LocalRealmPlayer& b) {
    if(!localTradeAvailable(a) || !localTradeAvailable(b) || a.mapId!=b.mapId || a.instanceId!=b.instanceId ||
       !localChatTeam(a.race) || localChatTeam(a.race)!=localChatTeam(b.race))return false;
    const double x=double(a.x)-b.x,y=double(a.y)-b.y,z=double(a.z)-b.z,d=x*x+y*y+z*z;
    return std::isfinite(d) && d<=100.0;
}
// ITEM_FLAG_IS_BOUND_TO_ACCOUNT: an heirloom goes by mail to the owner's own characters (Item::CanBeTraded(mail)).
inline constexpr uint32_t kLocalItemFlagBoundToAccount=0x08000000u;
inline bool localTradeItemValid(const LocalRealmPlayer& player,const LocalTradeItem& item,const LocalWorldContent& content,uint64_t partner=0,
                                bool ownAccountMail=false) {
    if(!item.item)return !item.count && !item.sourceCount;
    const auto* meta=localAuctionMetadata(item.item);const auto* def=content.item(item.item);
    // Transfer eligibility is an instance fact. Bind-on-equip items remain
    // tradeable until this concrete copy is actually soulbound; BoP/quest items
    // are still rejected by the catalog's tradeable() rule.
    // except a BOP_TRADEABLE copy offered in a trade to one of its other looters (Item::CanBeTraded(mail=false,
    // trade=true)); mail and the guild bank never take it.
    const auto index=localInventoryIndex(player,item.bag);
    if(!def || !meta || !item.count || index>=player.inventory.size())return false;
    const auto& stack=player.inventory[index];
    const bool bopTrade=partner && meta->bonding==1 && localBopTradeable(stack.instance,partner,player.playedTotal);
    const bool heirloomMail=ownAccountMail && (def->sourceItemFlags&kLocalItemFlagBoundToAccount);
    if(!meta->tradeable() && !bopTrade && !heirloomMail)return false;
    if(!validLocalItemInstance(stack) || (stack.instance.soulbound && !bopTrade && !heirloomMail) || (stack.instance.instanceFlags&1u) ||
       stack.itemId!=item.item || stack.count!=item.sourceCount || item.count>stack.count)return false;
    return std::find(player.equipment.begin(),player.equipment.end(),item.item)==player.equipment.end();
}
/// 4.1045 TRADE_SLOT_NONTRADED: an unequipped stack of the owner's, bound or not, shown whole.
inline bool localTradeNonTradedValid(const LocalRealmPlayer& player,const LocalTradeItem& item,const LocalWorldContent& content) {
    if(!item.item)return !item.count && !item.sourceCount;
    const auto index=localInventoryIndex(player,item.bag);
    if(!content.item(item.item)||index>=player.inventory.size())return false;
    const auto& stack=player.inventory[index];
    return validLocalItemInstance(stack)&&stack.itemId==item.item&&stack.count==item.sourceCount&&item.count==stack.count;
}
/// 4.1045 the enchantment a completed trade carries: put on the non-traded item, then paid by the enchanter.
struct LocalTradeEnchanter {
    std::function<void(LocalItemStack&,uint32_t)> apply;
    std::function<bool(LocalRealmPlayer&,uint32_t,std::string&)> consume;
};
inline bool prepareLocalTrade(const LocalTrade& trade,const LocalRealmPlayer& a,const LocalRealmPlayer& b,
        const LocalWorldContent& content,LocalRealmPlayer& outA,LocalRealmPlayer& outB,std::string& error,const LocalTradeEnchanter* enchanter=nullptr) {
    auto reject=[&](const char* text){error=text;return false;};
    if(trade.state!=2 || trade.players!=std::array<uint64_t,2>{a.guid,b.guid} || !localTradeReach(a,b))return reject("Trade partner is unavailable or too far away");
    if(localTradeFingerprint(a)!=trade.fingerprints[0] || localTradeFingerprint(b)!=trade.fingerprints[1])return reject("Inventory changed; review the trade again");
    const std::array<const LocalRealmPlayer*,2> originals{&a,&b};
    std::array<std::vector<LocalItemStack>,2> outgoing;
    for(unsigned side=0;side<2;++side) {
        if(trade.money[side]>originals[side]->money)return reject("Not enough money for this offer");
        std::array<bool,LocalGameplay::MaxInventory> seen{};
        if(const auto& kept=trade.items[side][6];kept.item) {
            if(kept.bag>=seen.size()||!localTradeNonTradedValid(*originals[side],kept,content))return reject("The item that will not be traded changed");
            seen[kept.bag]=true;
        }
        if(trade.enchant[1-side]&&(!trade.items[side][6].item||!enchanter))return reject("The enchantment has nothing to go on");
        for(size_t slot=0;slot<6;++slot)if(const auto& item=trade.items[side][slot];item.item){
            if(item.bag>=seen.size() || !localTradeItemValid(*originals[side],item,content,originals[1-side]->guid) || seen[item.bag])return reject("An offered stack is stale, bound or equipped");
            seen[item.bag]=true;const auto index=localInventoryIndex(*originals[side],item.bag);
            auto snapshot=originals[side]->inventory[index];snapshot.count=item.count;snapshot.bagSlot=255;
            // TradeHandler: a BOP_TRADEABLE item keeps its time left on the receiver's played time.
            if(!snapshot.instance.bopTradeAllowed.empty()) {
                const uint32_t used=originals[side]->playedTotal-std::min(originals[side]->playedTotal,snapshot.instance.bopTradePlayedAt);
                snapshot.instance.bopTradePlayedAt=originals[1-side]->playedTotal-std::min(originals[1-side]->playedTotal,used);
            }
            outgoing[side].push_back(std::move(snapshot));
        }
    }
    outA=a;outB=b;const std::array<LocalRealmPlayer*,2> candidates{&outA,&outB};
    for(unsigned side=0;side<2;++side) {
        auto& p=*candidates[side];normalizeLocalInventory(p);
        const uint64_t money=uint64_t(p.money)-trade.money[side]+trade.money[1-side];
        if(money>1000000000ULL)return reject("Trade would exceed the wallet limit");
        p.money=uint32_t(money);
        // the partner's cast lands on the item kept back (before any stack moves).
        if(trade.enchant[1-side])enchanter->apply(p.inventory[localInventoryIndex(p,trade.items[side][6].bag)],trade.enchant[1-side]);
        for(size_t slot=0;slot<6;++slot)if(const auto& item=trade.items[side][slot];item.item)p.inventory[localInventoryIndex(p,item.bag)].count-=item.count;
        std::erase_if(p.inventory,[](const auto& item){return !item.count;});
    }
    for(unsigned side=0;side<2;++side)if(trade.enchant[side]&&!enchanter->consume(*candidates[side],trade.enchant[side],error))return false;
    for(unsigned side=0;side<2;++side)for(const auto& snapshot:outgoing[1-side])
        if(!addLocalInventoryStack(*candidates[side],snapshot,content))return reject("Not enough backpack space for the complete trade");
    normalizeLocalInventory(outA);normalizeLocalInventory(outB);return true;
}
}
