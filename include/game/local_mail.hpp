#pragma once
#include "game/local_item_durations.hpp"
#include "game/local_social.hpp"
#include <array>
#include <ctime>
#include <unordered_set>

namespace wowee::game {
inline constexpr uint32_t kLocalMailDeliveryDelay=3600; // 4.1038 MailDeliveryDelay
struct LocalMail {
    uint32_t id=0;
    uint64_t sender=0,recipient=0;
    std::string senderName,subject,body;
    uint32_t money=0,cod=0;
    std::array<LocalItemStack,12> items{};
    bool read=false,returned=false,system=false;
    // Mail::expire_time in Unix seconds (MailDraft::SendMailTo: 3 days with COD, else 30); 0 until appended.
    uint32_t expiresAt=0;
    // Mail::deliver_time (Unix seconds; 0 at once): HandleSendMail's CONFIG_MAIL_DELIVERY_DELAY (3600 s) for
    // items sent to another account's character. Save97; a guest never receives an undelivered letter.
    uint32_t deliverAt=0;
    bool delivered(uint32_t now)const{return deliverAt<=now;}
    bool operator==(const LocalMail&)const=default;
    bool hasItems()const {return std::any_of(items.begin(),items.end(),[](const auto& s){return s.itemId!=0;});}
};
class LocalMailbox {
public:
    static constexpr size_t MaxMessages=2048,MaxInbox=64;
    std::vector<LocalMail> messages;
    uint32_t nextId=1;
    size_t count(uint64_t owner)const {return std::count_if(messages.begin(),messages.end(),[&](const auto& m){return m.recipient==owner;});}
    LocalMail* find(uint64_t owner,uint32_t id) {
        const auto now=uint32_t(std::time(nullptr));
        for(auto& m:messages)if(m.id==id && m.recipient==owner && m.delivered(now))return &m;return nullptr;}
    bool room(uint64_t owner)const {return owner && count(owner)<MaxInbox && messages.size()<MaxMessages && nextId && nextId<UINT32_MAX;}
    static constexpr uint32_t kDay=86400;
    static uint32_t expiryFor(const LocalMail& mail){
        const auto now=uint32_t(std::time(nullptr)); // 4.1038 counted from the delivery
        return std::max(now,mail.deliverAt)+(mail.cod?3u:30u)*kDay;}
    bool append(LocalMail mail) {if(!room(mail.recipient))return false;mail.id=nextId;if(!mail.expiresAt)mail.expiresAt=expiryFor(mail);messages.push_back(std::move(mail));++nextId;return true;}
    /// 4.980 ObjectMgr::ReturnOrDeleteOldMails: an expired letter with items goes back to a player sender
    /// (not a system, returned or COD-payment letter) for another 30 days; any other expired letter is deleted,
    /// its items and money with it. `senderKnown` says whether the sender is a saved character, `nameOf` a character's name.
    template<class Known,class NameOf>
    bool expire(uint32_t now,Known&& senderKnown,NameOf&& nameOf) {
        bool changed=false;
        for(auto it=messages.begin();it!=messages.end();) {
            if(!it->expiresAt||it->expiresAt>now){++it;continue;}
            changed=true;
            if(it->hasItems()&&!it->system&&!it->returned&&it->sender&&senderKnown(it->sender)) {
                std::swap(it->sender,it->recipient);it->senderName=nameOf(it->sender);it->returned=true;it->read=false;it->cod=0;
                it->expiresAt=now+30u*kDay;++it;continue;
            }
            it=messages.erase(it);
        }
        return changed;
    }
    bool valid()const {
        if(!nextId || messages.size()>MaxMessages)return false;
        std::unordered_set<uint32_t> ids;
        for(const auto& m:messages){
            if(!m.id || m.id>=nextId || !ids.insert(m.id).second || !m.recipient ||
               m.senderName.size()>16 || m.subject.size()>64 || m.body.size()>160 ||
               m.money>1000000000 || m.cod>1000000000 || (!m.system && !m.sender) ||
               (m.cod && (m.money || !m.hasItems())) || count(m.recipient)>MaxInbox)return false;
            for(const auto& item:m.items)if(!validLocalItemInstance(item))return false;
        }
        return true;
    }
};
inline bool localMailTextValid(const std::string& text,size_t max) {
    if(text.size()>max)return false;
    for(unsigned char c:text)if(c==0 || (c<32 && c!='\n' && c!='\t'))return false;
    return true;
}
inline bool prepareLocalMail(const LocalRealmPlayer& sender,const LocalRealmPlayer& recipient,
        const std::string& subject,const std::string& body,uint32_t money,uint32_t cod,
        const std::vector<LocalTradeItem>& attachments,const LocalWorldContent& content,
        LocalRealmPlayer& out,LocalMail& mail,std::string& error,bool sameAccount=false) {
    auto reject=[&](const char* why){error=why;return false;};
    if(sender.guid==recipient.guid || !recipient.guid || localChatTeam(sender.race)!=localChatTeam(recipient.race))return reject("Choose another saved character of your faction");
    if(!localMailTextValid(subject,64) || !localMailTextValid(body,160) || attachments.size()>12 || money>1000000000 || cod>1000000000 || (cod && (money || attachments.empty())))return reject("Invalid letter, attachment count or money");
    std::array<bool,LocalGameplay::MaxInventory> seen{};
    for(const auto& item:attachments){
        if(!item.item || item.bag>=seen.size() || seen[item.bag])return reject("An attachment changed, is equipped or cannot be mailed");
        if(!localTradeItemValid(sender,item,content,0,sameAccount)) {
            // HandleSendMail: EQUIP_ERR_ARTEFACTS_ONLY_FOR_OWN_CHARACTERS for an heirloom to another account.
            const auto* def=content.item(item.item);
            if(def&&(def->sourceItemFlags&kLocalItemFlagBoundToAccount)&&localTradeItemValid(sender,item,content,0,true))
                return reject("You can only send that item to your own characters");
            return reject("An attachment changed, is equipped or cannot be mailed");
        }
        // HandleSendMail: a conjured item or one of limited duration cannot be mailed (EQUIP_ERR_MAIL_BOUND_ITEM).
        if(const auto* def=content.item(item.item);def&&((def->sourceItemFlags&2u)||localItemDuration(item.item)))return reject("You can't mail that item");
        seen[item.bag]=true;
    }
    const uint64_t postage=30*std::max(size_t(1),attachments.size());
    if(uint64_t(money)+postage>sender.money)return reject("Not enough money for postage and attachment");
    out=sender;normalizeLocalInventory(out);out.money-=uint32_t(money+postage);
    mail={};mail.sender=sender.guid;mail.senderName=sender.name;mail.recipient=recipient.guid;
    mail.subject=subject;mail.body=body;mail.money=money;mail.cod=cod;
    if(!attachments.empty()&&!sameAccount)mail.deliverAt=uint32_t(std::time(nullptr))+kLocalMailDeliveryDelay; // 4.1038
    for(size_t i=0;i<attachments.size();++i){const auto& item=attachments[i];const auto index=localInventoryIndex(out,item.bag);
        auto snapshot=out.inventory[index];snapshot.count=item.count;snapshot.bagSlot=255;mail.items[i]=snapshot;out.inventory[index].count-=item.count;}
    std::erase_if(out.inventory,[](const auto& item){return !item.count;});return true;
}
inline bool giveLocalMailItem(LocalRealmPlayer& player,const LocalItemStack& item,const LocalWorldContent& content) {
    if(!item.itemId || !item.count || !validLocalItemInstance(item))return false;
    return addLocalInventoryStack(player,item,content);
}
} // namespace wowee::game
