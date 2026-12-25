// 2.85 Save46: the daily / weekly quest records of a saved character.
// Narrow production codec regression; no full save/UDP/hardware acceptance.
#include "game/local_bots.hpp"
#include <chrono>
#include <random>
#define private public
#include "game/local_realm.hpp"
#undef private
#include "../../src/game/local_realm.cpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main(){
    static_assert(SaveVersion>=46);
    LocalRealmPlayer p;p.timedQuestRewards={{11945,1,20000},{24870,2,2857},{24889,3,671}}; // 4.1726 kind 3 monthly
    Writer w;writeTimedQuests(w,p);
    LocalRealmPlayer q;Reader r(w.bytes.data(),w.bytes.size());
    assert(readTimedQuests(r,q)&&r.done()&&q.timedQuestRewards==p.timedQuestRewards);
    for(size_t n=0;n<w.bytes.size();++n){LocalRealmPlayer t;Reader cut(w.bytes.data(),n);assert(!readTimedQuests(cut,t)||!cut.done());}
    const auto rejects=[&](std::vector<LocalTimedQuestReward> rows){
        LocalRealmPlayer bad;bad.timedQuestRewards=std::move(rows);Writer out;writeTimedQuests(out,bad);
        LocalRealmPlayer t;Reader in(out.bytes.data(),out.bytes.size());return !readTimedQuests(in,t);
    };
    assert(rejects({{11945,4,1}}));            // unknown period kind (1 daily, 2 weekly, 3 monthly since 4.1726)
    assert(rejects({{11945,0,1}}));
    assert(rejects({{0,1,1}}));                // no quest
    assert(rejects({{11945,1,1},{11945,2,1}})); // duplicate quest
    std::cout<<"PASS Save"<<int(SaveVersion)<<" daily/weekly quest records round-trip; unknown kind, empty or duplicate "
               "quest and every truncated payload rejected; no full save/LAN/PS4 acceptance claimed\n";
    {
        // P15 Save108: the repeatable quests rewarded at least once (m_RewardedQuests of a repeatable).
        static_assert(SaveVersion>=108);
        LocalRealmPlayer rp;rp.rewardedRepeatableQuests={3629,7846,11023,13197};
        Writer rw;writeRewardedRepeatableQuests(rw,rp);
        LocalRealmPlayer rq;Reader rr(rw.bytes.data(),rw.bytes.size());
        assert(readRewardedRepeatableQuests(rr,rq,SaveVersion)&&rr.done()&&rq.rewardedRepeatableQuests==rp.rewardedRepeatableQuests);
        for(size_t n=0;n<rw.bytes.size();++n){LocalRealmPlayer t;Reader cut(rw.bytes.data(),n);assert(!readRewardedRepeatableQuests(cut,t,SaveVersion)||!cut.done());}
        LocalRealmPlayer old;old.rewardedRepeatableQuests={1};Reader none(rw.bytes.data(),rw.bytes.size()); // a Save107 player block has none
        assert(readRewardedRepeatableQuests(none,old,107)&&old.rewardedRepeatableQuests.empty()&&none.offset==0);
        const auto rejectsSet=[&](std::vector<uint32_t> ids){
            LocalRealmPlayer bad;bad.rewardedRepeatableQuests=std::move(ids);Writer out;writeRewardedRepeatableQuests(out,bad);
            LocalRealmPlayer t;Reader in(out.bytes.data(),out.bytes.size());return !readRewardedRepeatableQuests(in,t,SaveVersion);};
        assert(rejectsSet({0})&&rejectsSet({7846,3629})&&rejectsSet({3629,3629}));
        std::cout<<"PASS Save"<<int(SaveVersion)<<" rewarded repeatable quests round-trip; a Save107 block loads none; zero, unsorted, "
                   "duplicate and truncated sets rejected\n";
    }
    // 2.87 quest reward letters: a system letter from the ender, $N for the
    // recipient, 160 characters of text, the items; an unknown recipient
    // drops the letter, a full mailbox keeps it waiting.
    LocalRealm::Impl realm;
    LocalRealmPlayer mia;mia.guid=41;mia.name="Mia";realm.saved.push_back({{41,41},mia});
    LocalPendingQuestMail letter;letter.recipient=41;letter.questId=8646;letter.sender="Hammershout the Elder";
    letter.subject="";letter.body="Thank you for visiting me, $N. It makes me happy to know we are not forgotten. "+std::string(200,'x');
    letter.items={{21746,1}};
    LocalPendingQuestMail stray=letter;stray.recipient=99;
    realm.waitingQuestMails={letter,stray};
    assert(realm.deliverQuestMails()&&realm.waitingQuestMails.empty()&&realm.mailbox.messages.size()==1);
    const auto& got=realm.mailbox.messages[0];
    assert(got.system&&got.recipient==41&&got.senderName.size()<=16&&got.senderName=="Hammershout..."&&
           got.body.rfind("Thank you for visiting me, Mia.",0)==0&&got.body.size()<=160&&got.items[0].itemId==21746&&realm.mailbox.valid());
    while(realm.mailbox.room(41)){LocalMail filler;filler.recipient=41;filler.system=true;filler.senderName="x";assert(realm.mailbox.append(filler));}
    realm.waitingQuestMails={letter};assert(!realm.deliverQuestMails()&&realm.waitingQuestMails.size()==1);
    std::cout<<"PASS quest reward letter: system mail from the ender with $N, bounded text and its items; "
               "unknown recipient dropped, full mailbox keeps it waiting\n";
}
