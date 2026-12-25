// Included inside LocalRealm::Impl; mail uses the same atomic realm snapshot.
    void clearMail() {
        remoteMail.clear();for(auto& rows:mailChunks)rows.clear();mailReceived.fill(false);
        mailSequence=collectingMail=0;mailParts=0;lastMailRequest=-1;++mailRevision;
        mailResultSuccess=false;++mailResultRevision;
    }
    void receiveMailQuery(Peer& peer,Reader& r) {
        const auto service=r.u64();const auto* record=findSaved(peer.guid);
        if(!r.done() || !record || !mailReach(record->player,service) || (peer.lastMailQuery>=0 && now-peer.lastMailQuery<0.5))return;
        peer.lastMailQuery=now;peer.lastSeen=now;
        const auto now=uint32_t(std::time(nullptr)); // 4.1038 an undelivered letter stays on the host
        std::vector<LocalMail> rows;for(const auto& m:mailbox.messages)if(m.recipient==peer.guid&&m.delivered(now))rows.push_back(m);
        const auto parts=std::max(size_t(1),rows.size());if(!++mailTick)++mailTick;
        for(size_t part=0;part<parts;++part){
            const auto begin=part,end=std::min(begin+1,rows.size());
            Writer w;w.u32(mailTick);w.u64(peer.guid);w.u8(uint8_t(part));w.u8(uint8_t(parts));w.u8(uint8_t(end-begin));
            for(auto i=begin;i<end;++i)writeMail(w,rows[i]);send(Message::MailState,peer.session,w,peer.address);
        }
    }
    void receiveMailState(Reader& r) {
        const auto tick=r.u32();const auto owner=r.u64();const auto part=r.u8(),parts=r.u8(),count=r.u8();
        if(!tick || owner!=self.guid || !newer(tick,mailSequence) || !parts || parts>LocalMailbox::MaxInbox ||
           part>=parts || count>1 || (parts>1 && count!=1))return;
        std::vector<LocalMail> rows;for(unsigned i=0;i<count;++i){auto m=readMail(r);if(!r.valid || m.recipient!=owner)return;rows.push_back(std::move(m));}if(!r.done())return;
        if(tick!=collectingMail){if(collectingMail && !newer(tick,collectingMail))return;collectingMail=tick;mailParts=parts;mailReceived.fill(false);}
        if(parts!=mailParts || (mailReceived[part] && mailChunks[part]!=rows))return;
        mailChunks[part]=std::move(rows);mailReceived[part]=true;
        if(!std::all_of(mailReceived.begin(),mailReceived.begin()+parts,[](bool v){return v;}))return;
        LocalMailbox candidate;candidate.nextId=UINT32_MAX;
        for(unsigned i=0;i<parts;++i)candidate.messages.insert(candidate.messages.end(),mailChunks[i].begin(),mailChunks[i].end());
        if(!candidate.valid())return;
        if(remoteMail!=candidate.messages){remoteMail=std::move(candidate.messages);++mailRevision;}
        mailSequence=tick;lastSeen=now;
    }
    bool mailReach(const LocalRealmPlayer& player,uint64_t service)const {
        if(!tradeAvailable(player))return false;
        if(nearbyLocalMailbox(gameplay.content(),player,service))return true;
        return false;
    }
    bool hasMailAssets(uint64_t guid)const {
        for(const auto& m:mailbox.messages)if((m.recipient==guid || m.sender==guid) && (m.money || m.cod || m.hasItems()))return true;
        for(const auto& d:botDirector.deliveries())if(d.recipient==guid)return true;
        for(const auto& a:botDirector.auctions())if(a.seller==guid || a.highestBidder==guid)return true;
        return false;
    }
    bool executeMail(LocalRealmPlayer& player,const LocalRealmCommand& cmd,std::string& result) {
        auto reject=[&](const char* why){result=why;return false;};
        if(!mailReach(player,cmd.serviceNpcGuid))return reject("Stand near a mailbox");
        auto candidate=mailbox;auto candidatePlayer=player;
        if(cmd.action==LocalAction::MailSend){
            const LocalRealmPlayer* recipient=nullptr;const SavedPlayer* recipientRow=nullptr;
            for(const auto& row:saved)if(localChatNameEqual(row.player.name,cmd.mailRecipient)){
                if(recipient)return reject("Recipient name is ambiguous");recipient=&row.player;recipientRow=&row;
            }
            if(!recipient)return reject("No saved character by that name in this realm");
            LocalMail letter;
            if(!candidate.room(recipient->guid))return reject("Recipient mailbox is full");
            if(!prepareLocalMail(player,*recipient,cmd.mailSubject,cmd.mailBody,cmd.bid,cmd.buyout,cmd.mailAttachments,gameplay.content(),candidatePlayer,letter,result,
                // the same account: the saved row of the sender with the recipient's identity.
                std::any_of(saved.begin(),saved.end(),[&](const auto& row){return row.player.guid==player.guid&&row.identity==recipientRow->identity;})))return false;
            if(!candidate.append(std::move(letter)))return reject("Mailbox is full");
            // HandleSendMail: GOLD_SPENT_FOR_MAIL of the postage.
            gameplay.achievementEvent(candidatePlayer,LocalAchievementType::GoldSpentForMail,uint32_t(30*std::max<size_t>(1,cmd.mailAttachments.size())));
        }else{
            auto* mail=candidate.find(player.guid,cmd.id);if(!mail)return reject("That letter is no longer in your mailbox");
            if(cmd.action==LocalAction::MailTakeMoney){
                if(candidatePlayer.money>1000000000)return reject("Invalid wallet balance");
                const auto amount=std::min(mail->money,1000000000u-candidatePlayer.money);
                if(!amount)return reject("No money to collect or wallet is full");
                candidatePlayer.money+=amount;mail->money-=amount;mail->read=true;
            }else if(cmd.action==LocalAction::MailTakeItem){
                if(cmd.target>=mail->items.size() || !giveLocalMailItem(candidatePlayer,mail->items[cmd.target],gameplay.content()))return reject("The attachment is missing or your backpack is full");
                if(mail->cod){
                    if(candidatePlayer.money<mail->cod || !findSaved(mail->sender) || !candidate.room(mail->sender))return reject("COD cannot be paid: check gold and sender mailbox capacity");
                    LocalMail payment;payment.recipient=mail->sender;payment.sender=player.guid;payment.senderName=player.name;
                    payment.subject="COD payment";payment.money=mail->cod;payment.system=true;
                    candidatePlayer.money-=mail->cod;
                    candidate.append(std::move(payment));mail=candidate.find(player.guid,cmd.id);mail->cod=0;
                }
                mail->items[cmd.target]={};mail->read=true;
            }else if(cmd.action==LocalAction::MailReturn){
                if(mail->system || mail->returned || !findSaved(mail->sender) || !candidate.room(mail->sender))return reject("This letter cannot be returned");
                const auto recipient=mail->sender;mail->sender=player.guid;mail->senderName=player.name;mail->recipient=recipient;
                mail->returned=true;mail->read=false;mail->cod=0;mail->expiresAt=uint32_t(std::time(nullptr))+30u*LocalMailbox::kDay; // 4.980
            }else if(cmd.action==LocalAction::MailDelete){
                if(mail->money || mail->hasItems())return reject("Collect or return the attachments before deleting");
                std::erase_if(candidate.messages,[&](const auto& m){return m.id==cmd.id;});
            }else if(cmd.action==LocalAction::MailRead)mail->read=true;
            else return reject("Invalid mail action");
        }
        auto previousPlayer=player;
        const auto* ownRecord=findSaved(self.guid);auto previousSelf=ownRecord?ownRecord->player:LocalRealmPlayer{};
        auto previousMail=std::move(mailbox);
        player=std::move(candidatePlayer);mailbox=std::move(candidate);
        if(!saveRealm()){
            player=std::move(previousPlayer);mailbox=std::move(previousMail);if(auto* own=findSaved(self.guid))own->player=std::move(previousSelf);
            LOG_ERROR("[LOCAL_MAIL] transaction rollback: ",error);return reject("Mail was not saved; no items or money changed");
        }
        ++mailRevision;result="Mail transaction saved";
        LOG_INFO("[LOCAL_MAIL] saved owner=",player.guid," action=",int(cmd.action)," id=",cmd.id," messages=",mailbox.messages.size());return true;
    }
    /// 4.980 ObjectMgr::ReturnOrDeleteOldMails, checked once a minute on the authority.
    double lastMailExpiry=-1;
    bool expireMail() {
        if(!authoritative() || (lastMailExpiry>=0 && now-lastMailExpiry<60))return false;
        lastMailExpiry=now;
        auto candidate=mailbox;
        if(!candidate.expire(uint32_t(std::time(nullptr)),[&](uint64_t guid){return findSaved(guid)!=nullptr;},
            [&](uint64_t guid){const auto* r=findSaved(guid);return r?r->player.name.substr(0,16):std::string("Unknown");}))return false;
        mailbox=std::move(candidate);++mailRevision;LOG_INFO("[LOCAL_MAIL] expired letters returned or deleted");return true;
    }
    /// 2.87 the quest reward letters: a system letter from the quest's
    /// ender with its items; $N reads the recipient's name. The mailbox keeps
    /// 160 characters of the text and 16 of the sender's name. A full
    /// mailbox keeps the letter waiting.
    std::vector<LocalPendingQuestMail> waitingQuestMails;
    bool deliverQuestMails() {
        auto incoming=gameplay.takePendingQuestMails();
        for(auto& mail:incoming)waitingQuestMails.push_back(std::move(mail));
        if(waitingQuestMails.empty())return false;
        auto candidate=mailbox;bool changed=false;
        for(auto it=waitingQuestMails.begin();it!=waitingQuestMails.end();) {
            const auto* recipient=findSaved(it->recipient);
            if(!recipient){it=waitingQuestMails.erase(it);continue;}
            if(!candidate.room(it->recipient)){++it;continue;}
            const auto fit=[](std::string text,size_t max){
                for(auto& c:text)if((unsigned char)c<32&&c!='\n'&&c!='\t')c=' ';
                if(text.size()<=max)return text;
                size_t cut=max-3;while(cut&&((unsigned char)text[cut]&0xc0)==0x80)--cut;
                const auto space=text.rfind(' ',cut);if(space!=std::string::npos&&space>max/2)cut=space;
                return text.substr(0,cut)+"...";
            };
            std::string body=it->body;
            for(size_t at=body.find("$N");at!=std::string::npos;at=body.find("$N",at+recipient->player.name.size()))body.replace(at,2,recipient->player.name);
            for(size_t at=body.find("$n");at!=std::string::npos;at=body.find("$n",at+recipient->player.name.size()))body.replace(at,2,recipient->player.name);
            LocalMail mail;mail.recipient=it->recipient;mail.system=true;mail.senderName=fit(it->sender.empty()?"Quest":it->sender,16);
            mail.subject=fit(it->subject,64);mail.body=fit(body,160);
            for(size_t i=0;i<it->items.size()&&i<mail.items.size();++i)mail.items[i]={it->items[i].itemId,it->items[i].count};
            if(!localMailTextValid(mail.subject,64)||!localMailTextValid(mail.body,160)||!candidate.append(std::move(mail))){++it;continue;}
            LOG_INFO("[LOCAL_MAIL] quest letter recipient=",it->recipient," quest=",it->questId);
            it=waitingQuestMails.erase(it);changed=true;
        }
        if(changed){mailbox=std::move(candidate);++mailRevision;}
        return changed;
    }
    // the stacks an older save's 24-cell backpack could keep neither in the 16 backpack cells nor in the bank:
    // system letters of twelve from "Bags", sent as the mailbox has room.
    bool deliverPendingSystemMail() {
        if(!authoritative())return false;
        auto candidate=mailbox;bool changed=false;
        for(auto& record:saved) {
            // The host's own character lives in `self`; its record is rewritten from it at the save.
            auto& pending=record.player.guid==self.guid?self.pendingSystemMail:record.player.pendingSystemMail;
            while(!pending.empty()&&candidate.room(record.player.guid)) {
                LocalMail mail;mail.recipient=record.player.guid;mail.system=true;mail.senderName="Bags";
                mail.subject="Items from your old backpack";mail.body="The backpack holds sixteen items; equip bags for more room.";
                const size_t n=std::min(pending.size(),mail.items.size());
                for(size_t i=0;i<n;++i){mail.items[i]=pending[i];mail.items[i].bagSlot=255;}
                if(!candidate.append(std::move(mail)))break;
                pending.erase(pending.begin(),pending.begin()+ptrdiff_t(n));changed=true;
                if(record.player.guid==self.guid)record.player.pendingSystemMail=pending;
                LOG_INFO("[LOCAL_MAIL] old backpack items mailed player=",record.player.guid," items=",n);
            }
        }
        if(changed){mailbox=std::move(candidate);++mailRevision;}
        return changed;
    }
    // ArenaSeasonMgr::RewardTeamsForTheSeason (`.arena season reward`): the season's reward groups over the
    // ladder of the chosen brackets (local_arena_season_rewards.hpp). Each rewarded member gets King Dond's letter
    // with the group's gold and items, and the group's achievements (CompletedAchievementForOfflinePlayer for one
    // who is away). All or nothing: a full inbox or a failed save changes nobody.
    bool rewardArenaSeason(uint8_t season,const std::vector<uint8_t>& brackets,std::string& error) {
        if(!authoritative()){error="Only the realm host rewards an arena season";return false;}
        if(!season||std::none_of(std::begin(kLocalArenaSeasonRewardGroups),std::end(kLocalArenaSeasonRewardGroups),
            [&](const auto& g){return g.season==season;})){error="That arena season has no rewards";return false;}
        for(const auto b:brackets)if(b!=2&&b!=3&&b!=5){error="Arena brackets are 2, 3 and 5";return false;}
        // CanDeleteArenaTeams: no rated arena may be running.
        if(std::any_of(battlegroundDirector.matches().begin(),battlegroundDirector.matches().end(),[](const auto& m){return m.key.rated;})){
            error="Cannot proceed. Make sure there are no active arenas and that rewards exist for the current season.";return false;}
        const auto rewards=localArenaSeasonRewards(arenaTeams.teams(),season,brackets);
        auto candidateMail=mailbox;auto candidateSaved=saved;auto candidateSelf=self;
        const auto* dond=gameplay.content().npc(kLocalArenaSeasonMailSender);
        const std::string senderName=dond&&!dond->name.empty()?dond->name:std::string("King Dond");
        const uint32_t now=uint32_t(std::time(nullptr));
        for(const auto& r:rewards) {
            auto record=std::find_if(candidateSaved.begin(),candidateSaved.end(),[&](const auto& s){return s.player.guid==r.member;});
            if(record==candidateSaved.end())continue;   // a member without a character on this realm
            auto& player=r.member==self.guid?candidateSelf:record->player;
            if(r.group->mount) { // RewardWithMail
                LocalMail mail;mail.recipient=r.member;mail.system=true;mail.senderName=senderName;
                mail.subject=kLocalArenaSeasonMailSubject;mail.body=localArenaSeasonMailBody(r.group->mount);mail.money=r.group->gold;
                if(r.group->item)mail.items[0]={r.group->item,1};
                if(!candidateMail.append(std::move(mail))){error="A rewarded character's mailbox is full";return false;}
            }
            if(const auto* achievement=localAchievement(r.group->achievement)) { // RewardWithAchievements
                LocalAchievementContext ctx;ctx.now=now;ctx.horde=localChatTeam(player.race)==2;
                std::vector<uint32_t> earned;localAchievementComplete(player,*achievement,ctx,earned,0);
            }
            if(r.member==self.guid)record->player=candidateSelf;
        }
        const auto oldMail=mailbox;const auto oldSaved=saved;const auto oldSelf=self;
        mailbox=std::move(candidateMail);saved=std::move(candidateSaved);self=candidateSelf;
        if(!saveRealm()){mailbox=oldMail;saved=oldSaved;self=oldSelf;error="The arena season rewards were not saved; nothing changed";return false;}
        ++mailRevision;
        LOG_INFO("[LOCAL_ARENA] season ",unsigned(season)," rewards=",rewards.size());
        error.clear();return true;
    }
    bool migrateAuctionMail() {
        if(botDirector.deliveries().empty())return false;
        auto remaining=botDirector.deliveries();auto candidate=mailbox;bool changed=false;
        for(auto it=remaining.begin();it!=remaining.end();){
            if(botDirector.isBot(it->recipient) || LocalBotDirector::isMarketSeller(it->recipient)){it=remaining.erase(it);changed=true;continue;}
            if(!findSaved(it->recipient) || !candidate.room(it->recipient)){++it;continue;}
            LocalMail mail;mail.recipient=it->recipient;mail.system=true;mail.senderName="Auction House";
            mail.subject="Auction delivery";mail.body="Your auction item, proceeds or refund. Collect at a mailbox.";
            mail.money=it->money;if(it->itemId){mail.items[0]={it->itemId,it->count};mail.items[0].instance=it->instance;}
            if(!candidate.append(std::move(mail))){++it;continue;}
            it=remaining.erase(it);changed=true;
        }
        if(changed){botDirector.restoreDeliveries(remaining);mailbox=std::move(candidate);++mailRevision;LOG_INFO("[LOCAL_MAIL] auction escrow migrated, pending=",remaining.size());}
        return changed;
    }
