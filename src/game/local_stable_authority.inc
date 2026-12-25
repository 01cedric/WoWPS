// Included in LocalRealm::Impl; handleHost/Client authenticate the session.
void clearStableTracking() {
    stableQuery={};stableIncoming.clear();stablePartsReceived.clear();stableCollectingRevision=0;
    stableLastQuery=stableLocalRefresh=-1;
    if(localStableOwner!=LocalStableOwnerView{}){localStableOwner={};++stableUiRevision;}
}
void commitStableOwner(LocalStableOwnerView view) {
    if(view==localStableOwner)return;
    localStableOwner=std::move(view);++stableUiRevision;
}
bool buildStableSubscriptionView(const LocalStableOwnerView& query,LocalStableOwnerView& out) {
    if(!authoritative()||!query.owner||!query.requestId||stableOwnerViewSerial==UINT64_MAX)return false;
    auto* player=socialPlayer(query.owner);
    if(player&&query.master&&player->mapId==query.map&&player->instanceId==query.instance&&
       player->positionRevision==query.positionRevision&&
       projectStableOwnerFor(*player,query.master,query.requestId,out))return true;
    LocalStableOwnerView closed;closed.owner=query.owner;closed.requestId=query.requestId;
    closed.revision=++stableOwnerViewSerial;out=std::move(closed);return true;
}
bool refreshStableSubscription(Peer& peer) {
    if(!peer.stable.query.requestId)return false;
    LocalStableOwnerView next;
    if(!buildStableSubscriptionView(peer.stable.query,next)){peer.stable.bytes.clear();return false;}
    const auto revision=next.revision;next.revision=peer.stable.view.revision;
    if(next==peer.stable.view)return true;
    next.revision=revision;Writer w;if(!writeLocalStableOwnerView(w,next))return false;
    if(!next.master)peer.stable.query.master=0; // Revocation never auto-reopens on returning to range.
    peer.stable.view=std::move(next);peer.stable.bytes=std::move(w.bytes);
    peer.stable.cursor=0;peer.stable.acknowledged=0;return true;
}
void receiveStableQuery(Peer& peer,Reader& r) {
    LocalStableOwnerView query;query.owner=peer.guid;
    query.requestId=r.u32();query.master=r.u64();query.map=r.u32();
    query.instance=r.u32();query.positionRevision=r.u32();
    if(!r.done()||!query.requestId||peer.loading)return;
    auto* player=socialPlayer(peer.guid);if(!player||query.map!=player->mapId||
        query.instance!=player->instanceId||query.positionRevision!=player->positionRevision)return;
    if(query.requestId==peer.stable.query.requestId) {
        if(query==peer.stable.query)peer.lastSeen=now;
        return; // Retry cannot reset a large snapshot or its ACK.
    }
    if(query.requestId<peer.stable.query.requestId||
       (peer.stable.lastQuery>=0&&now-peer.stable.lastQuery<0.1))return;
    peer.stable=StableSubscription{};peer.stable.query=query;
    peer.stable.lastQuery=peer.stable.lastRefresh=now;refreshStableSubscription(peer);peer.lastSeen=now;
}
void receiveStableAck(Peer& peer,Reader& r) {
    const auto request=r.u32();const auto revision=r.u64();
    if(!r.done()||!request||request!=peer.stable.query.requestId||
       revision!=peer.stable.view.revision)return;
    peer.stable.acknowledged=revision;peer.lastSeen=now;
}
Writer stableChunk(const StableSubscription& sub,size_t part) const {
    Writer w;const auto count=(sub.bytes.size()+StableChunkBytes-1)/StableChunkBytes;
    if(sub.bytes.empty()||sub.bytes.size()>kLocalStableOwnerMaxBytes||part>=count)return w;
    const auto begin=part*StableChunkBytes,length=std::min(StableChunkBytes,sub.bytes.size()-begin);
    w.u64(sub.view.owner);w.u32(sub.view.requestId);w.u64(sub.view.revision);
    w.u32(uint32_t(sub.bytes.size()));w.u16(uint16_t(part));w.u16(uint16_t(count));w.u16(uint16_t(length));
    w.bytes.insert(w.bytes.end(),sub.bytes.begin()+begin,sub.bytes.begin()+begin+length);return w;
}
void acknowledgeStableOwner(uint32_t request,uint64_t revision) {
    Writer w;w.u32(request);w.u64(revision);send(Message::StableAck,session,w,host);
}
void receiveStableState(Reader& r) {
    const auto owner=r.u64();const auto request=r.u32();const auto revision=r.u64();
    const auto total=r.u32();const auto part=r.u16(),parts=r.u16(),length=r.u16();
    if(!r.valid||r.offset>r.size||owner!=self.guid||!request||request!=stableQuery.requestId||
       !revision||worldLoading||stableQuery.map!=self.mapId||stableQuery.instance!=self.instanceId||
       stableQuery.positionRevision!=self.positionRevision||!total||total>kLocalStableOwnerMaxBytes||
       !parts||parts>MaxStableChunks||parts!=(total+StableChunkBytes-1)/StableChunkBytes||part>=parts||
       length!=std::min(StableChunkBytes,size_t(total)-part*StableChunkBytes)||r.size-r.offset!=length)return;
    if(revision<localStableOwner.revision)return;
    if(revision==localStableOwner.revision) {
        if(localStableOwner.owner==owner&&localStableOwner.requestId==request)acknowledgeStableOwner(request,revision);
        return;
    }
    if(revision<stableCollectingRevision)return;
    if(revision!=stableCollectingRevision) {
        stableIncoming.assign(total,0);stablePartsReceived.assign(parts,false);stableCollectingRevision=revision;
    }
    if(stableIncoming.size()!=total||stablePartsReceived.size()!=parts)return;
    const auto begin=part*StableChunkBytes;
    if(stablePartsReceived[part]&&!std::equal(r.data+r.offset,r.data+r.size,stableIncoming.begin()+begin))return;
    std::copy(r.data+r.offset,r.data+r.size,stableIncoming.begin()+begin);stablePartsReceived[part]=true;
    if(!std::all_of(stablePartsReceived.begin(),stablePartsReceived.end(),[](bool got){return got;}))return;
    Reader complete(stableIncoming.data(),stableIncoming.size());LocalStableOwnerView view;
    if(!readLocalStableOwnerView(complete,view)||view.revision!=revision||
       !localStableViewCurrent(view,self.guid,stableQuery.master,self.mapId,self.instanceId,
           self.positionRevision,request,localStableOwner.revision+1,worldLoading))return;
    if(!view.master)stableQuery.master=0;
    commitStableOwner(std::move(view));acknowledgeStableOwner(request,revision);lastSeen=now;
    stableIncoming.clear();stablePartsReceived.clear();
}
void sendStableQuery() {
    if(state!=LocalRealmState::Connected||worldLoading||!stableQuery.requestId||
       stableQuery.map!=self.mapId||stableQuery.instance!=self.instanceId||
       stableQuery.positionRevision!=self.positionRevision)return;
    Writer w;w.u32(stableQuery.requestId);w.u64(stableQuery.master);w.u32(stableQuery.map);
    w.u32(stableQuery.instance);w.u32(stableQuery.positionRevision);
    send(Message::StableQuery,session,w,host);stableLastQuery=now;
}
bool requestStableOwner(uint64_t master) {
    if((!authoritative()&&state!=LocalRealmState::Connected)||worldLoading||!self.guid||
       stableRequestSerial==UINT32_MAX)return false;
    LocalStableOwnerView query;query.owner=self.guid;query.master=master;
    query.requestId=++stableRequestSerial;query.map=self.mapId;query.instance=self.instanceId;
    query.positionRevision=self.positionRevision;
    clearStableTracking();stableQuery=query;
    if(authoritative()) {
        LocalStableOwnerView view;if(!buildStableSubscriptionView(query,view)){clearStableTracking();return false;}
        if(!view.master)stableQuery.master=0;
        commitStableOwner(std::move(view));stableLocalRefresh=now;
    } else sendStableQuery();
    return true;
}
void pumpStableOwners() {
    if(authoritative()) {
        if(stableQuery.requestId&&now-stableLocalRefresh>=0.5) {
            LocalStableOwnerView view;if(buildStableSubscriptionView(stableQuery,view)) {
                const auto revision=view.revision;view.revision=localStableOwner.revision;
                if(view!=localStableOwner){view.revision=revision;if(!view.master)stableQuery.master=0;commitStableOwner(std::move(view));}
            } else clearStableTracking();
            stableLocalRefresh=now;
        }
        size_t budget=16;
        for(size_t checked=0;checked<peers.size()&&budget;++checked) {
            stableSendCursor%=peers.size();auto& peer=peers[stableSendCursor++];auto& sub=peer.stable;
            if(!sub.query.requestId)continue;
            auto* player=socialPlayer(peer.guid);
            const bool unavailable=!player||player->mapId!=sub.query.map||player->instanceId!=sub.query.instance||
                player->positionRevision!=sub.query.positionRevision||player->dead||player->ghost||!player->health||
                player->flight.active||(sub.query.master&&!stableMasterReachable(*player,sub.query.master));
            if(unavailable||now-sub.lastRefresh>=0.5){refreshStableSubscription(peer);sub.lastRefresh=now;}
            if(sub.bytes.empty()||sub.acknowledged==sub.view.revision||now-sub.lastSend<0.05)continue;
            const auto parts=(sub.bytes.size()+StableChunkBytes-1)/StableChunkBytes;
            for(unsigned sent=0;sent<4&&budget;++sent) {
                const auto chunk=stableChunk(sub,sub.cursor);send(Message::StableState,peer.session,chunk,peer.address);
                --budget;sub.cursor=(sub.cursor+1)%parts;if(!sub.cursor)break;
            }
            sub.lastSend=now;
        }
    } else if(state==LocalRealmState::Connected&&stableQuery.requestId&&
              localStableOwner.requestId!=stableQuery.requestId&&now-stableLastQuery>=0.5)sendStableQuery();
}
