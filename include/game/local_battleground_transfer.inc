// Inside LocalRealm::Impl. All input identities come from host-owned matches;
// this is not a client-authorized portal or a durable dungeon binding.
LocalRealmPlayer* battlegroundPlayer(uint64_t guid) {
    if(self.guid==guid)return &self;
    if(auto* record=findSaved(guid))return &record->player;
    return nullptr;
}
static LocalPvpLocation battlegroundLocation(const LocalRealmPlayer& player) {
    return {player.mapId,player.instanceId,player.x,player.y,player.z,player.orientation};
}
bool battlegroundExit(const LocalRealmPlayer& player,LocalPvpLocation& out) const {
    const auto* map=gameplay.clientMap(player.mapId);
    if(!map || map->instanceType==3 || map->instanceType==4)return false;
    if(map->instanceType!=1 && map->instanceType!=2 && !player.instanceId) {
        out=battlegroundLocation(player);return true;
    }
    // Original dungeon entry-point policy uses an appropriate linked graveyard,
    // then home. It does not turn the dungeon's temporary return bind into the
    // normal battleground exit. Failed transfer rollback is a separate context.
    const LocalGraveyardSite* closest=nullptr;float distance=std::numeric_limits<float>::max();
    const uint32_t raceBit=player.race && player.race<=32?1u<<(player.race-1):0;
    for(const auto& site:gameplay.graveyards()) {
        const auto* destination=gameplay.clientMap(site.mapId);
        if(!player.zoneId || site.zoneId!=player.zoneId || (site.raceMask && !(site.raceMask&raceBit)) ||
           !destination || destination->instanceType)continue;
        const float dx=site.x-player.x,dy=site.y-player.y,d=dx*dx+dy*dy;
        if(std::isfinite(d) && d<distance){closest=&site;distance=d;}
    }
    if(closest){out={closest->mapId,0,closest->x,closest->y,closest->z,closest->orientation};return true;}
    if(player.hasHome) {
        const auto* home=gameplay.clientMap(player.homeMapId);
        if(home && !home->instanceType) {
            out={player.homeMapId,0,player.homeX,player.homeY,player.homeZ,player.homeOrientation};return true;
        }
    }
    return false;
}
static void resurrectBattlegroundPlayer(LocalRealmPlayer& player) {
    if(!player.dead && player.health)return;
    player.dead=false;player.ghost=false;player.corpseValid=false;player.deadTimer=0;
    player.corpseMapId=player.corpseInstanceId=player.corpseZoneId=0;
    player.corpseX=player.corpseY=player.corpseZ=player.corpseOrientation=0;
    localClearResurrectOffer(player);player.health=std::max(1u,player.maxHealth);
    player.mana=(player.resourceType==LocalResourceType::Mana || player.resourceType==LocalResourceType::Energy)?player.maxMana:0;
    player.rageTenths=0;player.runicPowerTenths=0;
}
static void resetBattlegroundPowers(LocalRealmPlayer& player) {
    // Player::ResetAllPowers: health and every active power, NOT rune timers,
    // resurrection, combat stop, pet healing, cooldowns or aura removal.
    player.health=std::max(1u,player.maxHealth);
    player.mana=(player.resourceType==LocalResourceType::Mana||player.resourceType==LocalResourceType::Energy)?player.maxMana:0;
    player.rageTenths=player.runicPowerTenths=0;
    if(player.classId==11&&player.formSpellId){player.druidMana=player.druidManaCapacity;player.druidManaRemainder=0;}
    player.resourceRegenRemainder=0;discardLocalFullRegenerationCredit(player);
}
bool battlegroundReturn(LocalRealmPlayer& player,const BattlegroundTransfer& transfer,bool rollback) {
    auto staged=player;
    const auto destination=rollback?battlegroundLocation(transfer.source):transfer.exit;
    if(!gameplay.transferFromPvp(staged,transfer.match,destination,error))return false;
    if(rollback) {
        const auto& source=transfer.source;
        staged.hasInstanceReturn=source.hasInstanceReturn;
        staged.returnMapId=source.returnMapId;staged.returnInstanceId=source.returnInstanceId;
        staged.returnX=source.returnX;staged.returnY=source.returnY;staged.returnZ=source.returnZ;
        staged.returnOrientation=source.returnOrientation;
        staged.flight=source.flight;staged.mountSpellId=source.mountSpellId;
        staged.transportEntry=source.transportEntry;
        staged.transportOffsetX=source.transportOffsetX;staged.transportOffsetY=source.transportOffsetY;staged.transportOffsetZ=source.transportOffsetZ;
        staged.transportLastYaw=source.transportLastYaw;
    } else {
        staged.hasInstanceReturn=false;staged.returnMapId=staged.returnInstanceId=0;
        staged.returnX=staged.returnY=staged.returnZ=staged.returnOrientation=0;
        resurrectBattlegroundPlayer(staged);
        staged.flight=transfer.source.flight;staged.mountSpellId=transfer.source.mountSpellId;
    }
    player=std::move(staged);return true;
}
bool projectBattlegroundSave(LocalRealmPlayer& player) {
    // This is the durable copy, never the still-playing owner's live state.
    // Canonical preparation leases cannot survive even missing source rows.
    localRemoveTemporaryPvpPreparation(player);
    const auto transfer=battlegroundTransfers.find(player.guid);
    if(transfer!=battlegroundTransfers.end()) {
        if(!battlegroundReturn(player,transfer->second,false))return false;
        if(!gameplay.validatePlayer(player,error))return false;
    } else if(const auto* map=gameplay.clientMap(player.mapId);player.instanceId && map &&
              (map->instanceType==3 || map->instanceType==4)) {
        error="Cannot save a transient PvP world without a safe return context";return false;
    }
    return true;
}
bool beginBattlegroundTransfer(const LocalBgMatch& match) {
    const auto* profile=battlegroundDirector.venue(match);
    if(!profile || !profile->pool.empty())return false;
    // a battleground whose objectives this realm does not run yet (Alterac Valley, Strand of the Ancients,
    // Isle of Conquest) is refused instead of opening an empty instance without score or finish; 4.904 Eye of the
    // Storm plays (host rules, LAN view, client world states); 4.910 Alterac Valley plays (host, LAN view, client
    // world states); its creatures (generals, captains, mines, defenders) follow.
    if(!profile->arena&&profile->map!=489&&profile->map!=kLocalArathiBasinMap&&profile->map!=kLocalEyeOfTheStormMap&&
       profile->map!=kLocalAlteracValleyMap&&profile->map!=kLocalStrandOfTheAncientsMap&&profile->map!=kLocalIsleOfConquestMap){error="This battleground is not available yet";return false;} // 4.944 SA, 4.950 IC
    std::vector<LocalPvpMember> members;members.reserve(match.players.size());
    for(const auto& participant:match.players)members.push_back({participant.guid,participant.team});
    uint32_t world=0;
    // the queued profile's bracket decides the rewards (a Random Battleground's 80); Battleground::IsRandom.
    const auto* queued=battlegroundDirector.queuedProfile(match);
    const uint8_t rewardMaxLevel=queued&&match.key.bracket<queued->brackets.size()?queued->brackets[match.key.bracket].maxLevel:0;
    const bool randomMatch=queued&&!queued->arena&&!queued->pool.empty();
    if(!gameplay.reservePvpInstance(match.id,profile->map,profile->arena,members,world,error))return false;
    if(!profile->arena&&profile->map==489&&
       (!gameplay.prepareBattlegroundSpiritGuides(match.id,error)||!gameplay.prepareBattlegroundObjectives(match.id,error)||
        !rewardMaxLevel||
        !gameplay.configureBattlegroundRewards(match.id,rewardMaxLevel,error,randomMatch))) {
        std::string ignored;gameplay.releasePvpInstance(match.id,{},ignored);return false;
    }
    if(!profile->arena&&profile->map==kLocalArathiBasinMap&&
       (!gameplay.prepareArathiBasinObjectives(match.id,error)||
        !gameplay.prepareBattlegroundSpiritGuides(match.id,error)||
        !rewardMaxLevel||
        !gameplay.configureBattlegroundRewards(match.id,rewardMaxLevel,error,randomMatch))) {
        std::string ignored;gameplay.releasePvpInstance(match.id,{},ignored);return false;
    }
    if(!profile->arena&&profile->map==kLocalEyeOfTheStormMap&& // 4.903
       (!gameplay.prepareEyeOfTheStormObjectives(match.id,error)||
        !gameplay.prepareBattlegroundSpiritGuides(match.id,error)||
        !rewardMaxLevel||
        !gameplay.configureBattlegroundRewards(match.id,rewardMaxLevel,error,randomMatch))) {
        std::string ignored;gameplay.releasePvpInstance(match.id,{},ignored);return false;
    }
    if(!profile->arena&&profile->map==kLocalAlteracValleyMap&& // 4.909
       (!gameplay.prepareAlteracValleyObjectives(match.id,error)||
        !gameplay.prepareBattlegroundSpiritGuides(match.id,error)||
        !rewardMaxLevel||
        !gameplay.configureBattlegroundRewards(match.id,rewardMaxLevel,error,randomMatch))) {
        std::string ignored;gameplay.releasePvpInstance(match.id,{},ignored);return false;
    }
    if(!profile->arena&&profile->map==kLocalStrandOfTheAncientsMap&& // 4.942, admitted 4.944
       (!gameplay.prepareStrandOfTheAncientsObjectives(match.id,error)||
        !gameplay.prepareBattlegroundSpiritGuides(match.id,error)||
        !rewardMaxLevel||
        !gameplay.configureBattlegroundRewards(match.id,rewardMaxLevel,error,randomMatch))) {
        std::string ignored;gameplay.releasePvpInstance(match.id,{},ignored);return false;
    }
    if(!profile->arena&&profile->map==kLocalIsleOfConquestMap&& // 4.949, admitted 4.950
       (!gameplay.prepareIsleOfConquestObjectives(match.id,error)||
        !gameplay.prepareBattlegroundSpiritGuides(match.id,error)||
        !rewardMaxLevel||
        !gameplay.configureBattlegroundRewards(match.id,rewardMaxLevel,error,randomMatch))) {
        std::string ignored;gameplay.releasePvpInstance(match.id,{},ignored);return false;
    }
    if(profile->arena&&!gameplay.prepareArenaObjectives(match.id,error)) { // 4.924
        std::string ignored;gameplay.releasePvpInstance(match.id,{},ignored);return false;
    }
    struct Pending {LocalRealmPlayer* target;LocalRealmPlayer player;BattlegroundTransfer transfer;};
    std::vector<Pending> staged;staged.reserve(match.players.size());
    for(const auto& participant:match.players) {
        auto* player=battlegroundPlayer(participant.guid);
        if(!player || !realPlayer(participant.guid) || !participant.accepted)break;
        BattlegroundTransfer transfer;transfer.match=match.id;transfer.world=world;transfer.source=*player;
        if(!battlegroundExit(*player,transfer.exit)) {error="No valid battleground return location";break;}
        auto moved=*player;resurrectBattlegroundPlayer(moved);
        const auto& point=profile->start[participant.team];
        LocalPvpLocation destination{point.map,world,point.x,point.y,point.z,point.facing};
        // BattlegroundSA::AddPlayer -> TeleportToEntrancePosition: the defenders in the courtyard, the attackers on
        // the beach (this realm has no SA boats).
        if(!profile->arena&&profile->map==kLocalStrandOfTheAncientsMap)
            if(const auto* sa=gameplay.strandOfTheAncientsObjectives(match.id)) {
                const auto& at=(participant.team==0?LocalSaTeam::Alliance:LocalSaTeam::Horde)==sa->attackers()?kLocalSaBeachEntrance:kLocalSaDefenderEntrance;
                destination={profile->map,world,at.x,at.y,at.z,at.orientation};
            }
        if(!gameplay.transferToPvp(moved,match.id,destination,error))break;
        // Imported content retains refused canonical rows. Never fabricate
        // preparation effects when the source is unavailable. Legacy authored
        // catalogs without these rows keep their explicit no-preparation model.
        if(gameplay.content().spell(profile->arena?32727:44521)&&
           !gameplay.applyPvpPreparation(moved,match.id,error))break;
        // Battleground::AddPlayer resets Arena powers immediately after
        // preparation. Stage it with entry: no partial healing on failure,
        // no repeated healing on Preparing reconciliation, no BG shortcut.
        if(profile->arena)resetBattlegroundPowers(moved);
        transfer.revision=moved.positionRevision;staged.push_back({player,std::move(moved),std::move(transfer)});
    }
    if(staged.size()!=match.players.size()) {
        std::string ignored;gameplay.releasePvpInstance(match.id,{},ignored);return false;
    }
    std::vector<LocalArenaScoreIdentity> identities;
    if(profile->arena||profile->map==489||profile->map==kLocalArathiBasinMap||profile->map==kLocalEyeOfTheStormMap||
       profile->map==kLocalAlteracValleyMap||profile->map==kLocalStrandOfTheAncientsMap||profile->map==kLocalIsleOfConquestMap)for(size_t i=0;i<staged.size();++i) {
        const auto& p=staged[i].player;
        LocalArenaScoreIdentity identity{p.guid,p.name,match.players[i].team,p.classId,p.race};
        if(!validLocalArenaScoreIdentity(identity)) {
            error="Invalid historical Arena score identity";std::string ignored;
            gameplay.releasePvpInstance(match.id,{},ignored);return false;
        }
        identities.push_back(std::move(identity));
    }
    std::sort(identities.begin(),identities.end(),[](const auto& a,const auto& b){return a.guid<b.guid;});
    if(profile->arena||profile->map==489||profile->map==kLocalArathiBasinMap||profile->map==kLocalEyeOfTheStormMap||
       profile->map==kLocalAlteracValleyMap||profile->map==kLocalStrandOfTheAncientsMap||profile->map==kLocalIsleOfConquestMap)
        arenaScoreIdentities[match.id]=std::move(identities);
    // Commit the complete world placement and its safe-return projections in
    // the same host-thread boundary, before any new owner snapshot or save.
    for(auto& item:staged) {
        battlegroundTransfers[item.player.guid]=std::move(item.transfer);
        *item.target=std::move(item.player);
        if(item.target->guid==self.guid)worldLoading=true;
        for(auto& peer:peers)if(peer.guid==item.target->guid){peer.loading=true;peer.loadingSince=now;}
    }
    if(profile->arena) {
        gameplay.reconcileArenaEntryPeriodicAuras(match.id,activePlayers());
        // A removed periodic modifier can change maxima. Complete the same
        // entry boundary using final pools before publishing any owner view.
        for(auto& item:staged)resetBattlegroundPowers(*item.target);
    }
    battlegroundPreparationResetAt.insert_or_assign(match.id,battlegroundNow());
    dirty=true;return true;
}
bool acknowledgeBattlegroundEntry(uint64_t guid,uint32_t map,uint32_t instance,uint32_t revision) {
    const auto transfer=battlegroundTransfers.find(guid);
    const auto* player=battlegroundPlayer(guid);
    if(transfer==battlegroundTransfers.end() || !player || map!=player->mapId || instance!=player->instanceId ||
       revision!=player->positionRevision || instance!=transfer->second.world || revision!=transfer->second.revision)return false;
    return battlegroundDirector.acknowledgeEntry(guid,transfer->second.match);
}
LocalBgOwnerView battlegroundOwnerView(uint64_t guid) const {
    auto view=localBgOwnerView(battlegroundDirector,guid,battlegroundNow());
    const auto transfer=battlegroundTransfers.find(guid);
    if(transfer!=battlegroundTransfers.end())for(auto& slot:view.slots)
        if(slot.match==transfer->second.match)slot.instanceId=transfer->second.world;
    return view;
}
bool captureArenaResults() {
    // Result journaling is deliberately separate from end-state reconciliation.
    if(!authoritative())return false;
    bool changed=false;
    for(const auto& match:battlegroundDirector.matches()) {
        if(!match.key.arenaSize||match.phase!=LocalBgPhase::Finished||
           std::any_of(arenaResultJournal.begin(),arenaResultJournal.end(),[&](const auto& row){return row.match==match.id;}))continue;
        if(arenaResultJournal.size()>=kLocalArenaResultJournalMax)continue;
        const auto identities=arenaScoreIdentities.find(match.id);
        const auto* counters=gameplay.pvpScores(match.id);
        if(identities==arenaScoreIdentities.end()||!counters||identities->second.size()!=counters->size())continue;
        const auto* profile=battlegroundDirector.venue(match);if(!profile)continue;
        LocalArenaMatchResult result;result.match=match.id;result.profile=match.key.profile;result.map=profile->map;
        result.bracket=match.key.bracket;result.arenaSize=match.key.arenaSize;result.winner=match.winner;
        if(match.key.rated) {
            result.rated=true;std::array<bool,2> captured{};bool validTeams=true;
            for(const auto& group:match.groups) {
                if(!group.key.rated||group.key.bracket!=match.key.bracket||group.key.arenaSize!=match.key.arenaSize||
                   !group.arenaTeam||group.arenaTeam>UINT32_MAX||group.members.size()!=match.key.arenaSize) {
                    validTeams=false;break;
                }
                int side=-1;
                for(const auto guid:group.members) {
                    const auto participant=std::find_if(match.players.begin(),match.players.end(),
                        [&](const auto& row){return row.guid==guid;});
                    if(participant==match.players.end()||!participant->accepted||!participant->entered||
                       (side>=0&&side!=participant->team)) {validTeams=false;break;}
                    side=participant->team;
                }
                if(!validTeams||side<0||side>1||captured[size_t(side)]) {validTeams=false;break;}
                if(group.matchmakingRating>5000){validTeams=false;break;}
                captured[size_t(side)]=true;result.teamIds[size_t(side)]=uint32_t(group.arenaTeam);
                result.matchmakingRatings[size_t(side)]=group.matchmakingRating;
            }
            if(!validTeams||!captured[0]||!captured[1]) {
                LOG_ERROR("[LOCAL_ARENA] Refusing rated result without two authoritative team identities match=",match.id);
                continue;
            }
            result.matchmakingCaptured=true;
        }
        for(const auto& identity:identities->second) {
            const auto score=std::find_if(counters->begin(),counters->end(),[&](const auto& row){return row.guid==identity.guid;});
            if(score==counters->end()){result.rows.clear();break;}
            result.rows.push_back({identity,*score});
        }
        if(!validLocalArenaMatchResult(result)) {
            LOG_ERROR("[LOCAL_ARENA] Refusing invalid finished result journal row match=",match.id);
            continue;
        }
        arenaResultJournal.push_back(std::move(result));changed=true;dirty=true;
    }
    if(changed)std::sort(arenaResultJournal.begin(),arenaResultJournal.end(),
        [](const auto& a,const auto& b){return a.match<b.match;});
    bool settled=false;
    for(auto& result:arenaResultJournal)if(result.rated&&!result.settled) {
        auto stagedTeams=arenaTeams;auto stagedResult=result;
        std::array<int32_t,2> teamRatingChanges{};
        if(!settleLocalArenaResult(stagedTeams,stagedResult,{},&teamRatingChanges)) {
            LOG_ERROR("[LOCAL_ARENA] Rated result remains unsettled; team roster/MMR or rating inputs did not validate match=",result.match);
            continue;
        }
        try { arenaScoreTeamRatingChanges.insert_or_assign(result.match,teamRatingChanges); }
        catch(const std::bad_alloc&) {
            LOG_ERROR("[LOCAL_ARENA] Rated scoreboard rating projection unavailable after settlement staging match=",result.match);
            continue;
        }
        arenaTeams=std::move(stagedTeams);result=std::move(stagedResult);settled=true;dirty=true;
    }
    return changed||settled;
}
bool battlegroundMovementBlocked(const LocalRealmPlayer& player) const {
    return localBgMovementBlocked(authoritative()?battlegroundOwnerView(player.guid):localBattleground,
        player.guid,player.mapId,player.instanceId);
}
std::vector<LocalRealmPlayer*> battlegroundStoredPlayers() {
    std::vector<LocalRealmPlayer*> result{&self};
    for(auto& record:saved)result.push_back(&record.player);
    return result;
}
void reconcileBattlegroundTransfers() {
    for(const auto& world:gameplay.pvpInstances())if(!world.arena&&world.mapId==489)
        if(const auto* objective=gameplay.battlegroundObjectives(world.match);objective&&objective->finished)
            if(battlegroundDirector.finish(world.match,objective->winner,battlegroundNow()))dirty=true;
    for(const auto& world:gameplay.pvpInstances())if(!world.arena&&world.mapId==kLocalArathiBasinMap)
        if(const auto* objective=gameplay.arathiBasinObjectives(world.match);objective&&objective->finished())
            if(battlegroundDirector.finish(world.match,uint8_t(objective->winner()),battlegroundNow()))dirty=true;
    for(const auto& world:gameplay.pvpInstances())if(!world.arena&&world.mapId==kLocalEyeOfTheStormMap) // 4.903
        if(const auto* objective=gameplay.eyeOfTheStormObjectives(world.match);objective&&objective->finished())
            if(battlegroundDirector.finish(world.match,uint8_t(objective->winner()),battlegroundNow()))dirty=true;
    for(const auto& world:gameplay.pvpInstances())if(!world.arena&&world.mapId==kLocalAlteracValleyMap) // 4.909
        if(const auto* objective=gameplay.alteracValleyObjectives(world.match);objective&&objective->finished())
            if(battlegroundDirector.finish(world.match,uint8_t(objective->winner()),battlegroundNow()))dirty=true;
    for(const auto& world:gameplay.pvpInstances())if(!world.arena&&world.mapId==kLocalStrandOfTheAncientsMap) // 4.942
        if(const auto* objective=gameplay.strandOfTheAncientsObjectives(world.match);objective&&objective->finished())
            if(battlegroundDirector.finish(world.match,uint8_t(objective->winner()),battlegroundNow()))dirty=true;
    for(const auto& world:gameplay.pvpInstances())if(!world.arena&&world.mapId==kLocalIsleOfConquestMap) // 4.950
        if(const auto* objective=gameplay.isleOfConquestObjectives(world.match);objective&&objective->finished())
            if(battlegroundDirector.finish(world.match,uint8_t(objective->winner()),battlegroundNow()))dirty=true;
    const auto matches=battlegroundDirector.matches();
    for(const auto& match:matches)if(match.phase==LocalBgPhase::Finished)
            (void)gameplay.finishBattlegroundObjectives(match.id,match.winner,activePlayers());
    for(const auto& match:matches)if(match.phase==LocalBgPhase::Preparing &&
        std::none_of(battlegroundTransfers.begin(),battlegroundTransfers.end(),[&](const auto& transfer){return transfer.second.match==match.id;})) {
        if(!beginBattlegroundTransfer(match))battlegroundDirector.cancelMatch(match.id,battlegroundActors());
    }
    // The pinned _ProcessJoin clock is shared by the match. It resets only
    // after strictly more than 5000ms and discards overshoot, not once per
    // player, not at exactly5000ms and not on every host reconciliation.
    const auto nowMs=battlegroundNow();
    for(const auto& match:matches)if(match.phase==LocalBgPhase::Preparing) {
        const auto clock=battlegroundPreparationResetAt.find(match.id);
        if(clock==battlegroundPreparationResetAt.end()||nowMs<clock->second||nowMs-clock->second<=5000)continue;
        clock->second=nowMs;
        for(const auto& member:match.players)if(!member.departed) {
            const auto transfer=battlegroundTransfers.find(member.guid);
            auto* player=battlegroundPlayer(member.guid);
            const auto* venue=battlegroundDirector.venue(match);
            if(player&&venue&&transfer!=battlegroundTransfers.end()&&transfer->second.match==match.id&&
               player->mapId==venue->map&&player->instanceId==transfer->second.world) {
                resetBattlegroundPowers(*player);dirty=true;
            }
        }
    }
    for(const auto& match:matches)if(match.phase==LocalBgPhase::Active) {
        battlegroundPreparationResetAt.erase(match.id);
        for(const auto& member:match.players)if(member.entered&&!member.departed) {
            const auto transfer=battlegroundTransfers.find(member.guid);
            auto* player=battlegroundPlayer(member.guid);
            const auto* venue=battlegroundDirector.venue(match);
            if(player&&venue&&transfer!=battlegroundTransfers.end()&&transfer->second.match==match.id&&
               player->mapId==venue->map&&player->instanceId==transfer->second.world&&!transfer->second.startPowersApplied) {
                localRemoveTemporaryPvpPreparation(*player);
                resetBattlegroundPowers(*player);transfer->second.startPowersApplied=true;dirty=true;
            }
        }
    }
    // Pinned EndBattleground + Player::ResetAllPowers: resurrect the dead,
    // heal ALL participants and reset active power pools exactly once. Stop
    // casts/pets only here, never in a lethal callback still holding references.
    for(const auto& match:matches)if(match.phase==LocalBgPhase::Finished)
        for(const auto& member:match.players)if(member.entered&&!member.departed) {
            const auto transfer=battlegroundTransfers.find(member.guid);
            auto* player=battlegroundPlayer(member.guid);
            if(player && transfer!=battlegroundTransfers.end() && transfer->second.match==match.id &&
               player->instanceId==transfer->second.world && !transfer->second.resultApplied) {
                gameplay.setPvpMatchActive(match.id,false);
                if(!gameplay.stopPvpParticipantCombat(match.id,*player))continue;
                resurrectBattlegroundPlayer(*player);
                resetBattlegroundPowers(*player);
                transfer->second.resultApplied=true;dirty=true;
            }
        }
    for(auto it=battlegroundTransfers.begin();it!=battlegroundTransfers.end();) {
        const auto* match=battlegroundDirector.match(it->first);
        if(match && match->id==it->second.match) {
            it->second.activeEver=it->second.activeEver || match->phase==LocalBgPhase::Active || match->phase==LocalBgPhase::Finished;
            ++it;continue;
        }
        auto* player=battlegroundPlayer(it->first);
        if(!player || !battlegroundReturn(*player,it->second,!it->second.activeEver)){++it;continue;}
        if(!gameplay.departPvpInstance(it->second.match,*player,error)) {
            LOG_ERROR("[LOCAL_BATTLEGROUND] membership release failed: ",error);++it;continue;
        }
        if(auto* record=findSaved(player->guid))record->player=*player;
        it=battlegroundTransfers.erase(it);dirty=true;
    }
    const auto worlds=gameplay.pvpInstances();
    for(const auto& world:worlds) {
        const auto found=std::find_if(matches.begin(),matches.end(),[&](const auto& match){return match.id==world.match;});
        gameplay.setPvpMatchActive(world.match,found!=matches.end()&&found->phase==LocalBgPhase::Active);
    }
    for(const auto& world:worlds)if(std::none_of(battlegroundTransfers.begin(),battlegroundTransfers.end(),
        [&](const auto& transfer){return transfer.second.match==world.match;})) {
        std::string ignored;gameplay.releasePvpInstance(world.match,battlegroundStoredPlayers(),ignored);
    }
    std::erase_if(battlegroundPreparationResetAt,[&](const auto& clock){
        return std::none_of(matches.begin(),matches.end(),[&](const auto& match){return match.id==clock.first&&match.phase==LocalBgPhase::Preparing;});
    });
    for(auto i=arenaScoreIdentities.begin();i!=arenaScoreIdentities.end();) {
        if(!gameplay.pvpScores(i->first)) {arenaScoreTeamRatingChanges.erase(i->first);i=arenaScoreIdentities.erase(i);}
        else ++i;
    }
}
void clearBattlegroundTransfers() {
    battlegroundPreparationResetAt.clear();
    for(auto it=battlegroundTransfers.begin();it!=battlegroundTransfers.end();) {
        auto* player=battlegroundPlayer(it->first);
        if(player && battlegroundReturn(*player,it->second,false)) {
            if(auto* record=findSaved(player->guid))record->player=*player;
            it=battlegroundTransfers.erase(it);
        } else ++it;
    }
    const auto worlds=gameplay.pvpInstances();
    for(const auto& world:worlds){std::string ignored;gameplay.releasePvpInstance(world.match,battlegroundStoredPlayers(),ignored);}
    for(auto i=arenaScoreIdentities.begin();i!=arenaScoreIdentities.end();) {
        if(!gameplay.pvpScores(i->first)) {arenaScoreTeamRatingChanges.erase(i->first);i=arenaScoreIdentities.erase(i);}
        else ++i;
    }
}
