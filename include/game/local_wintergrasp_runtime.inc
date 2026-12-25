// Inside LocalGameplay::Impl. 4.952 the Wintergrasp battlefield on the host (BattlefieldWG of AzerothCore
// 4e80596, run by BattlefieldMgr with the elapsed time): the rules of LocalWintergrasp; the characters in the
// zone (OnPlayerEnterZone / OnPlayerLeaveZone) and in the war (P20 LAN269 a character who accepts the war's invitation -
// the Battlefield Manager below: OnPlayerJoinWar's teleport, Recruit and the tower control stacks); the
// 32 keep and tower buildings and, in the war, the Titan Relic as objects for everyone; the factory banners'
// players; the ranks of HandleKill; the graveyards of a released ghost; the relic's click; the building damage of
// the vehicles' impacts; the zone's world states.
LocalWintergrasp wintergrasp;
OutdoorZoneMembers wintergraspMembers;
std::set<uint64_t> wintergraspWar;                       // PlayersInWar of both teams
std::array<uint64_t,kLocalWgBuildingCount> wintergraspBuildingGuids{};
std::array<uint64_t,kLocalWgTeleporters.size()> wintergraspTeleporterGuids{}; // 4.955
uint32_t wintergraspTeleporterMs=0;
uint64_t wintergraspRelicGuid=0;
uint32_t wintergraspTimerMs=0,wintergraspTenacityMs=0;
std::array<uint32_t,4> wintergraspKeepCounts{};          // 4025 / 4022 / 4024 / 4023 (sWorldState counters)
// the workshop vehicles built (Vehicles[team]; counted only when built in the war) and the Build casts'
// destinations (the Control Arms the cast found).
struct LocalWgVehicleSlot { uint64_t guid=0; LocalWgTeam team=LocalWgTeam::Neutral; bool counted=false; };
std::vector<LocalWgVehicleSlot> wintergraspVehicles;
std::unordered_map<uint64_t,std::array<float,3>> wintergraspBuildDest;
bool scriptedVehicleEnter=false; // EnterVehicle from a script's HandleSpellClick: no click range
static constexpr std::array<uint32_t,1> kLocalWgZones={kLocalWgZone};
static constexpr uint8_t kLocalWgMinLevel=75;             // CONFIG_WINTERGRASP_PLR_MIN_LVL
static constexpr LocalWgPosition kLocalWgKickPosition={5728.117f,2714.346f,697.733f,0}; // KickPosition
static LocalWgTeam localWgTeamOf(uint8_t team){return team==0?LocalWgTeam::Alliance:team==1?LocalWgTeam::Horde:LocalWgTeam::Neutral;}
// P20 LAN269 the Battlefield Manager's invitations (Battlefield.cpp / BattlefieldHandler.cpp of AzerothCore 4e80596): the
// queue before the war (InvitePlayerToQueue 15 minutes ahead, PlayerAcceptInviteToQueue, AskToLeaveQueue), the war's
// invitation (InvitePlayerToWar: TimeForAcceptInvite 20 s, MaxPlayer 120 of PlayersInWar + InvitedPlayers per team) and its
// answer (PlayerAcceptInviteToWar: SendBfEntered, OnPlayerJoinWar; a refusal in the zone KickPlayerFromBattlefield), the
// 5 s war task (an expired invitation SendBfLeaveMessage(EXITED) and the kick; InvitePlayersInZoneToWar; PlayersWillBeKick
// after 10 s - a character below level 75, a full team), and SendBfLeaveMessage of a warrior who leaves the zone. Each
// packet is a notice to its character (kLocalNoticeBf*). NOT kept: the battlefield raid groups (AddOrSetPlayerToCorrectBfGroup
// - a war member here is in no BF group), the logout grace rejoin, KickAfkPlayers (no AFK state on the authority).
static constexpr uint32_t kLocalWgBattleId=1;          // BATTLEFIELD_BATTLEID_WG
static constexpr uint32_t kLocalWgInviteSeconds=20;    // BattlefieldWG::SetupBattlefield TimeForAcceptInvite
static constexpr size_t kLocalWgMaxPlayers=120;        // Wintergrasp.PlayerMax (worldserver.conf.dist)
std::array<std::map<uint64_t,uint64_t>,2> wintergraspInvited;   // InvitedPlayers: the expiry on the authority clock
std::array<std::set<uint64_t>,2> wintergraspQueue;               // PlayersInQueue
std::array<std::map<uint64_t,uint64_t>,2> wintergraspWillKick;  // PlayersWillBeKick
uint32_t wintergraspWarTaskMs=0;
void wintergraspNotice(const LocalRealmPlayer& p,uint8_t kind,uint32_t value) {
    LocalUnitNotice n;n.kind=kind;n.subject=n.recipient=p.guid;n.item=kLocalWgBattleId;n.enchant=value;
    n.mapId=p.mapId;n.instanceId=p.instanceId;n.x=p.x;n.y=p.y;n.z=p.z;unitNoticeHistory.record(n);
}
size_t wintergraspTeamIndex(const LocalRealmPlayer& p) const {return localWgTeamOf(worldPvpTeam(p))==LocalWgTeam::Horde?1:0;}
size_t wintergraspInWarCount(size_t team,const std::vector<LocalRealmPlayer*>& players) {
    size_t count=wintergraspInvited[team].size();
    for(const auto guid:wintergraspWar)if(const auto* p=player(guid,players);p&&wintergraspTeamIndex(*p)==team)++count;
    return count;
}
// RemovePlayerFromTracking.
void wintergraspForget(uint64_t guid,bool queueToo) {
    for(size_t t=0;t<2;++t){wintergraspInvited[t].erase(guid);wintergraspWillKick[t].erase(guid);if(queueToo)wintergraspQueue[t].erase(guid);}
}
// InvitePlayerToQueue: SendBfInvitePlayerToQueue unless already queued (MinPlayer 0: every other check passes).
void wintergraspInviteToQueue(const LocalRealmPlayer& p) {
    if(wintergraspQueue[wintergraspTeamIndex(p)].count(p.guid))return;
    wintergraspNotice(p,kLocalNoticeBfQueueInvite,1); // uint8 warmup 1
}
// InvitePlayerToWar.
void wintergraspInviteToWar(LocalRealmPlayer& p) {
    if(p.flight.active)return;
    const size_t team=wintergraspTeamIndex(p);
    if(p.level<kLocalWgMinLevel){wintergraspWillKick[team].try_emplace(p.guid,authorityClockMs+10000);return;}
    if(wintergraspWar.count(p.guid)||wintergraspInvited[team].count(p.guid))return;
    wintergraspWillKick[team].erase(p.guid);
    wintergraspInvited[team][p.guid]=authorityClockMs+kLocalWgInviteSeconds*1000ull;
    wintergraspNotice(p,kLocalNoticeBfEntryInvite,kLocalWgInviteSeconds);
    LOG_INFO("[LOCAL_WG] invited player=",p.guid," team=",team);
}
// KickPlayerFromBattlefield: a character of the zone not in the war goes to KickPosition.
void wintergraspKick(LocalRealmPlayer& p) {
    if(!wintergraspMembers.players.count(p.guid)||wintergraspWar.count(p.guid))return;
    p.x=kLocalWgKickPosition.x;p.y=kLocalWgKickPosition.y;p.z=kLocalWgKickPosition.z;p.attackTarget=0;++p.positionRevision;
    finishLocalTeleport(p,*content);regionTimer=1;
    LOG_INFO("[LOCAL_WG] kicked player=",p.guid);
}
// HandlePlayerEnterZone's invitation (war: invite or, without vacancy, the queue and a kick in 10 s; before it, the queue
// once the grouping began).
void wintergraspEnterZoneInvite(LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    wintergraspForget(p.guid,true);
    if(p.flight.active)return;
    if(wintergrasp.warTime()) {
        const size_t team=wintergraspTeamIndex(p);
        if(wintergraspInWarCount(team,players)<kLocalWgMaxPlayers)wintergraspInviteToWar(p);
        else{wintergraspWillKick[team][p.guid]=authorityClockMs+10000;wintergraspInviteToQueue(p);}
    } else if(wintergrasp.grouping())wintergraspInviteToQueue(p);
}
// StartBattle's 5 s task.
void wintergraspWarTask(const std::vector<LocalRealmPlayer*>& players) {
    for(size_t t=0;t<2;++t) {
        std::vector<uint64_t> expired;
        for(const auto& [guid,at]:wintergraspInvited[t])if(at<=authorityClockMs)expired.push_back(guid);
        for(const auto guid:expired) {
            auto* p=player(guid,players);
            if(p)wintergraspNotice(*p,kLocalNoticeBfEjected,8); // BF_LEAVE_REASON_EXITED: the popup closes
            wintergraspInvited[t].erase(guid);
            if(p)wintergraspKick(*p);
        }
    }
    wintergraspInviteZoneToWar(players);
    for(size_t t=0;t<2;++t) {
        std::vector<uint64_t> due;for(const auto& [guid,at]:wintergraspWillKick[t])if(at<=authorityClockMs)due.push_back(guid);
        for(const auto guid:due)if(auto* p=player(guid,players))wintergraspKick(*p);
    }
}
// InvitePlayersInZoneToWar.
void wintergraspInviteZoneToWar(const std::vector<LocalRealmPlayer*>& players) {
    for(auto* p:players) {
        if(!p||!wintergraspMembers.players.count(p->guid))continue;
        const size_t team=wintergraspTeamIndex(*p);
        if(wintergraspWar.count(p->guid)||wintergraspInvited[team].count(p->guid))continue;
        if(wintergraspInWarCount(team,players)<kLocalWgMaxPlayers)wintergraspInviteToWar(*p);
        else wintergraspWillKick[team].try_emplace(p->guid,authorityClockMs+10000);
    }
}
// CMSG_BATTLEFIELD_MGR_QUEUE_INVITE_RESPONSE / ENTRY_INVITE_RESPONSE / EXIT_REQUEST (the battle id must be Wintergrasp's).
bool wintergraspManagerCommand(LocalRealmPlayer& p,LocalAction action,uint32_t battleId,bool accept,const std::vector<LocalRealmPlayer*>& players,std::string& result) {
    if(battleId!=kLocalWgBattleId||!wintergrasp.ready()){result="No such battlefield";return false;}
    const size_t team=wintergraspTeamIndex(p);
    if(action==LocalAction::BfQueueInviteResponse) {
        if(!accept){result="Battlefield queue declined";return true;}
        wintergraspQueue[team].insert(p.guid);
        wintergraspNotice(p,kLocalNoticeBfQueueResponse,1); // SendBfQueueInviteResponse(canQueue true, full false)
        result="Queued for Wintergrasp";return true;
    }
    if(action==LocalAction::BfExitRequest) {
        wintergraspQueue[team].erase(p.guid);
        wintergraspNotice(p,kLocalNoticeBfEjected,1); // BF_LEAVE_REASON_CLOSE
        result="Left the battlefield queue";return true;
    }
    // ENTRY_INVITE_RESPONSE
    if(!accept) {
        if(wintergraspMembers.players.count(p.guid))wintergraspKick(p);
        result="Battlefield invitation declined";return true;
    }
    const auto invite=wintergraspInvited[team].find(p.guid);
    if(!wintergrasp.warTime()||invite==wintergraspInvited[team].end()||invite->second<=authorityClockMs){result="The invitation has expired";return false;}
    wintergraspInvited[team].erase(invite);
    wintergraspNotice(p,kLocalNoticeBfEntered,0); // SendBfEntered: uint8 1, uint8 1, the AFK flag
    wintergraspJoinWar(p);
    (void)players;result="Entered the battle for Wintergrasp";return true;
}
// SetupBattlefield on the first tick with content: no war, a random defender (urand(0, 1)), NOBATTLETIME.
void wintergraspSetup() {
    if(wintergrasp.ready())return;
    // SpawnGameObject of every building: without their templates the battlefield does not start.
    for(const auto& b:kLocalWgBuildings)if(!objectTemplate(b.entry))return;
    wintergrasp.setup(std::uniform_int_distribution<int>(0,1)(objectRandom)?LocalWgTeam::Horde:LocalWgTeam::Alliance);
    for(auto& guid:wintergraspBuildingGuids)guid=nextEyeOfTheStormObjectGuid();
    for(size_t i=0;i<kLocalWgTeleporters.size();++i)
        wintergraspTeleporterGuids[i]=objectTemplate(kLocalWgTeleporters[i].entry)?nextEyeOfTheStormObjectGuid():0;
    ++transientObjectsRevision;
    LOG_INFO("[LOCAL_WG] battlefield set up defender=",int(wintergrasp.defender())," timer=",wintergrasp.timer());
}
std::vector<LocalTransientObjectView> wintergraspObjectViews() const {
    std::vector<LocalTransientObjectView> out;
    if(!wintergrasp.ready())return out;
    for(size_t i=0;i<kLocalWgBuildingCount;++i) {
        if(!wintergraspBuildingGuids[i])continue;
        const auto& t=kLocalWgBuildings[i];const auto& b=wintergrasp.buildings()[i];
        LocalTransientObjectView v{wintergraspBuildingGuids[i],t.entry,kLocalWgMap,0,t.at.x,t.at.y,t.at.z,t.at.orientation};
        v.flags=b.destroyed?kLocalGoFlagDestroyed:b.damaged?kLocalGoFlagDamaged:0u;
        out.push_back(v);
    }
    // the defenders' portals and vehicle teleporters (SpawnGameObject in SetupBattlefield).
    for(size_t i=0;i<kLocalWgTeleporters.size();++i) {
        if(!wintergraspTeleporterGuids[i])continue;
        const auto& t=kLocalWgTeleporters[i];
        out.push_back(LocalTransientObjectView{wintergraspTeleporterGuids[i],t.entry,kLocalWgMap,0,t.at.x,t.at.y,t.at.z,t.at.orientation});
    }
    if(wintergrasp.warTime()&&wintergraspRelicGuid) {
        LocalTransientObjectView relic{wintergraspRelicGuid,kLocalWgTitanRelicEntry,kLocalWgMap,0,
            kLocalWgTitanRelic.x,kLocalWgTitanRelic.y,kLocalWgTitanRelic.z,kLocalWgTitanRelic.orientation};
        relic.flags=wintergrasp.relicInteractable()?0u:kLocalGoFlagNotSelectable;
        out.push_back(relic);
    }
    return out;
}
// RemoveAurasFromPlayer.
void wintergraspRemoveAuras(LocalRealmPlayer& p) {
    for(const uint32_t spell:{kLocalWgSpellRecruit,kLocalWgSpellCorporal,kLocalWgSpellLieutenant,kLocalWgSpellTowerControl,
        kLocalWgSpellSpiritualImmunity,kLocalWgSpellTenacity,kLocalWgSpellEssence,kLocalWgSpellRestrictedFlight})outdoorRemoveAura(p,spell);
}
// The rank's aura (the stacks stay with the rules).
void wintergraspRankAura(LocalRealmPlayer& p) {
    const auto* s=wintergrasp.playerState(p.guid);if(!s)return;
    for(const uint32_t spell:{kLocalWgSpellRecruit,kLocalWgSpellCorporal,kLocalWgSpellLieutenant})outdoorRemoveAura(p,spell);
    outdoorCastAura(p,s->rank==LocalWgRank::Lieutenant?kLocalWgSpellLieutenant:s->rank==LocalWgRank::Corporal?kLocalWgSpellCorporal:kLocalWgSpellRecruit);
}
// OnPlayerJoinWar: the defenders into the keep, the attackers to their team's camp.
void wintergraspJoinWar(LocalRealmPlayer& p) {
    const auto team=localWgTeamOf(worldPvpTeam(p));
    if(team==LocalWgTeam::Neutral||!wintergraspWar.insert(p.guid).second)return;
    wintergraspRemoveAuras(p);
    (void)wintergrasp.joinWar(p.guid,team);
    wintergraspRankAura(p);
    const auto& to=team==wintergrasp.defender()?kLocalWgDefenderEntrance:kLocalWgAttackerEntrances[size_t(team)];
    if(!p.dead&&!p.ghost&&!p.flight.active&&!p.transportEntry&&!p.vehicleGuid) {
        p.x=to.x;p.y=to.y;p.z=to.z;p.orientation=to.orientation;p.attackTarget=0;++p.positionRevision;
        finishLocalTeleport(p,*content);regionTimer=1;
    }
    LOG_INFO("[LOCAL_WG] joined war player=",p.guid," team=",int(team));
}
void wintergraspLeaveWar(LocalRealmPlayer& p) {
    if(!wintergraspWar.erase(p.guid))return;
    wintergrasp.leaveWar(p.guid);wintergraspRemoveAuras(p);
}
// UpdatedDestroyedTowerCount's quest credits (Destroyed of a tower, door, wall or keep tower): an attackers' tower
// - Southern Tower Kill for the defenders in the war within 200 yd (2d) of it; any other structure - Vehicle
// Protected for the attackers in the war within 100 yd.
void wintergraspTowerCredits(const LocalWgEvent& e,const std::vector<LocalRealmPlayer*>& players) {
    if(e.index>=kLocalWgBuildingCount)return;
    const auto type=kLocalWgBuildings[e.index].type;
    if(type!=LocalWgBuildingType::Tower&&type!=LocalWgBuildingType::Door&&type!=LocalWgBuildingType::Wall&&type!=LocalWgBuildingType::KeepTower)return;
    const bool attackTower=e.team==wintergrasp.attacker();
    const auto side=attackTower?wintergrasp.defender():wintergrasp.attacker();
    const float range=attackTower?200.f:100.f;
    const auto& at=kLocalWgBuildings[e.index].at;
    for(auto* p:players) {
        if(!p||!wintergraspWar.count(p->guid)||localWgTeamOf(worldPvpTeam(*p))!=side||p->mapId!=kLocalWgMap)continue;
        const float dx=p->x-at.x,dy=p->y-at.y;
        if(dx*dx+dy*dy<range*range)npcKillCredit(*p,attackTower?kLocalWgCreditSouthernTowerKill:kLocalWgCreditVehicleProtected);
    }
}
// HandleKill's quest credits for the killer's team in the war within 40 yd (2d) of the killer.
void wintergraspKillCredit(const LocalRealmPlayer& killer,uint32_t credit,const std::vector<LocalRealmPlayer*>& players) {
    for(auto* p:players) {
        if(!p||!wintergraspWar.count(p->guid)||worldPvpTeam(*p)!=worldPvpTeam(killer)||p->mapId!=killer.mapId)continue;
        const float dx=p->x-killer.x,dy=p->y-killer.y;
        if(dx*dx+dy*dy<40.f*40.f)npcKillCredit(*p,credit);
    }
}
// npc_wg_quest_giver::OnGossipHello: an attackers' quest only while the giver's team attacks, a defenders' one while
// it defends; an attackers' double only while its defenders' pooled quest is the one spawned.
void wintergraspRefreshQuests() {
    if(!content)return;
    for(const auto& row:kLocalWgSideQuests) {
        const auto* q=content->quest(row.quest);if(!q)continue;
        bool idle=(row.attacker?wintergrasp.attacker():wintergrasp.defender())!=row.team;
        if(row.poolDouble){const auto* d=content->quest(row.poolDouble);idle=idle||!d||d->poolIdle;}
        q->wgIdle=idle;
    }
}
// The rules' events on the host.
void wintergraspEvents(const std::vector<LocalRealmPlayer*>& players) {
    for(const auto& e:wintergrasp.drainEvents()) {
        switch(e.kind) {
            case LocalWgEventKind::BattleStarted:
                wintergraspRelicGuid=nextEyeOfTheStormObjectGuid();wintergraspTenacityMs=20000;
                // P20 LAN269 StartBattle: PlayersInWar cleared, InvitePlayersInZoneToWar, then InvitePlayersInQueueToWar (the
                // queue emptied); the 5 s task begins.
                for(size_t t=0;t<2;++t){wintergraspInvited[t].clear();wintergraspWillKick[t].clear();}
                wintergraspInviteZoneToWar(players);
                for(size_t t=0;t<2;++t) {
                    for(const auto guid:std::vector<uint64_t>(wintergraspQueue[t].begin(),wintergraspQueue[t].end()))
                        if(auto* p=player(guid,players);p&&wintergraspInWarCount(t,players)<kLocalWgMaxPlayers)wintergraspInviteToWar(*p);
                    wintergraspQueue[t].clear();
                }
                wintergraspWarTaskMs=0;
                break;
            case LocalWgEventKind::BattleEnded: {
                const bool byRelic=e.attackerVictory;
                for(auto* p:players) {
                    if(!p||!wintergraspWar.count(p->guid))continue;
                    const auto team=localWgTeamOf(worldPvpTeam(*p));
                    wintergraspRemoveAuras(*p);
                    // OnBattleEnd: Victory in Wintergrasp (AreaExploredOrEventHappens) and Essence of Wintergrasp for the
                    // winners; the reward spells' honor and marks follow.
                    if(team==wintergrasp.defender()) {
                        const uint32_t victory=team==LocalWgTeam::Horde?kLocalWgQuestVictoryHorde:kLocalWgQuestVictoryAlliance; // 4.1265
                        pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|victory,0,1});
                        outdoorCastAura(*p,kLocalWgSpellEssence);
                    }
                }
                wintergraspWar.clear();wintergraspRelicGuid=0;
                // OnBattleEnd: every counted vehicle unsummoned (DespawnOrUnsummon), the list cleared.
                for(auto& v:wintergraspVehicles)if(v.counted)despawnStrandCreature(v.guid,players);
                std::erase_if(wintergraspVehicles,[](const auto& v){return v.counted;});
                wintergraspKeepCounts[byRelic?(wintergrasp.defender()==LocalWgTeam::Alliance?3:1):(wintergrasp.defender()==LocalWgTeam::Alliance?0:2)]+=1;
                LOG_INFO("[LOCAL_WG] war ended defender=",int(wintergrasp.defender())," relic=",byRelic);
                break;
            }
            case LocalWgEventKind::GroupingStarted: // P20 LAN269 InvitePlayersInZoneToQueue
                for(auto* p:players)if(p&&wintergraspMembers.players.count(p->guid)&&!p->flight.active)wintergraspInviteToQueue(*p);
                break;
            case LocalWgEventKind::Promoted:
                if(auto* p=player(e.player,players))wintergraspRankAura(*p);
                break;
            case LocalWgEventKind::BuildingDestroyed: wintergraspTowerCredits(e,players);break; // 4.1265
            case LocalWgEventKind::SouthTowersFallen: case LocalWgEventKind::BuildingDamaged:
            case LocalWgEventKind::RelicInteractable:
                break;
            default: break;
        }
        LOG_INFO("[LOCAL_WG] event kind=",unsigned(e.kind)," index=",unsigned(e.index)," team=",unsigned(e.team));
    }
    ++transientObjectsRevision;
    wintergraspHideSmallElementals(); // 4.1897
}
// spell_wintergrasp_hide_small_elementals_aura (52107, the creature_template_addon aura of the six small elementals,
// AzerothCore zone_wintergrasp.cpp): its periodic dummy sets the elemental's phase to 1 outside the war and 512 during it
// (SetPhaseMask(enable ? 1 : 512)), so the war's field is clear of them. Applied when the war state changes rather than
// on the aura's 10 s tick (a change up to 10 s sooner).
static constexpr std::array<uint32_t,6> kLocalWgSmallElementals={30842,30845,30846,30847,30848,30849};
void wintergraspHideSmallElementals() {
    const uint32_t mask=wintergrasp.warTime()?512u:1u;
    for(auto& n:npcs) {
        if(n.mapId!=kLocalWgMap||n.instanceId||n.requiredPhaseMask==mask)continue;
        if(std::find(kLocalWgSmallElementals.begin(),kLocalWgSmallElementals.end(),n.entry)==kLocalWgSmallElementals.end())continue;
        n.requiredPhaseMask=mask;n.excludedPhaseMask=0;
    }
}
// HandleKill of a character: the killer's team in the war within 40 yd of the killer is promoted.
void wintergraspPlayerKilled(const LocalRealmPlayer& killer,const LocalRealmPlayer& victim,const std::vector<LocalRealmPlayer*>& players) {
    if(!wintergrasp.warTime()||&killer==&victim||!wintergraspWar.count(killer.guid)||worldPvpTeam(killer)==worldPvpTeam(victim))return;
    // Quest - Wintergrasp - PvP Kill - Horde/Alliance: a Lieutenant's death.
    if(const auto* s=wintergrasp.playerState(victim.guid);s&&s->rank==LocalWgRank::Lieutenant)
        wintergraspKillCredit(killer,worldPvpTeam(killer)==1?kLocalWgCreditPvpKillAlliance:kLocalWgCreditPvpKillHorde,players);
    wintergraspPromoteNear(killer,players);
}
// HandleKill of a keep creature (IsKeepNpc) or a tower cannon (xinef: they also grant rank).
void wintergraspCreatureKilled(const LocalRealmNpc& victim,const LocalRealmPlayer& killer,const std::vector<LocalRealmPlayer*>& players) {
    if(!wintergrasp.warTime()||!wintergraspWar.count(killer.guid)||victim.mapId!=kLocalWgMap||victim.instanceId)return;
    // Quest - Wintergrasp - PvP Kill - Vehicle: a vehicle of the other side.
    if(!localWgKeepNpc(victim.entry)&&victim.entry!=kLocalWgTowerCannonEntry) {
        const auto it=std::find_if(wintergraspVehicles.begin(),wintergraspVehicles.end(),[&](const auto& v){return v.guid==victim.guid;});
        if(it!=wintergraspVehicles.end()&&it->team!=localWgTeamOf(worldPvpTeam(killer)))wintergraspKillCredit(killer,kLocalWgCreditPvpKillVehicle,players);
        return;
    }
    wintergraspPromoteNear(killer,players);
}
void wintergraspPromoteNear(const LocalRealmPlayer& killer,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<uint64_t> nearby;
    for(auto* p:players) {
        if(!p||!wintergraspWar.count(p->guid)||worldPvpTeam(*p)!=worldPvpTeam(killer)||p->mapId!=killer.mapId)continue;
        const float dx=p->x-killer.x,dy=p->y-killer.y;
        if(dx*dx+dy*dy<40.f*40.f)nearby.push_back(p->guid); // GetDistance2d(killer) < 40
    }
    wintergrasp.handleKill(nearby);
    wintergraspEvents(players);
}
// Spell::EffectGameObjectDamage at the Wintergrasp buildings within the impact's radius (GameObject::IsInRange3d
// with the display box), by the shooter's team.
struct LocalWgBuildingDamage { uint32_t spellId, damage; float radius; };
// The vehicles' building damage (the middle of BasePoints + 1 .. + DieSides): the catapult's Plague Barrel
// 57606 -> Plague Slime 57607 (665..735, 10 yd), the demolisher's Hurl Boulder 50896 -> Boulder 50999
// (900..1100, 3 yd), the siege engine turret's Fire Cannon 57609 -> Cannon 57610 (1300, 10 yd).
// and the Rams' WMO_DAMAGE at their front point (local_vehicle_scenes.inc): the demolisher's 54107 (1500, 3 yd),
// the siege engine's 54109 (2000, 5 yd).
static constexpr std::array<LocalWgBuildingDamage,8> kLocalWgBuildingDamage={{
    {57606,700,10.f},{57607,700,10.f},{50896,1000,3.f},{50999,1000,3.f},{57609,1300,10.f},{57610,1300,10.f},{54107,1500,3.f},{54109,2000,5.f}}};
static const LocalWgBuildingDamage* localWgBuildingDamage(uint32_t spell) {
    for(const auto& row:kLocalWgBuildingDamage)if(row.spellId==spell)return &row;
    return nullptr;
}
bool damageWintergraspBuildings(LocalRealmPlayer& source,uint32_t spellId,float x,float y,float z,const std::vector<LocalRealmPlayer*>& players) {
    const auto* spec=localWgBuildingDamage(spellId);
    if(!spec||!wintergrasp.warTime()||source.mapId!=kLocalWgMap||source.instanceId||!wintergraspWar.count(source.guid))return false;
    const auto team=localWgTeamOf(worldPvpTeam(source));
    bool changed=false;
    for(size_t i=0;i<kLocalWgBuildingCount;++i) {
        const auto* t=objectTemplate(kLocalWgBuildings[i].entry);if(!t)continue;
        const auto* bounds=localFindGameObjectDisplayBounds(gameObjectBounds,t->displayId);
        const auto& at=kLocalWgBuildings[i].at;
        if(!localSaGameObjectInRange3d(bounds!=nullptr,bounds?bounds->minimum:std::array<float,3>{},bounds?bounds->maximum:std::array<float,3>{},
                                       t->size,LocalSaPosition{at.x,at.y,at.z,at.orientation},x,y,z,spec->radius))continue;
        changed=wintergrasp.damageBuilding(i,spec->damage,team)||changed;
    }
    if(changed)wintergraspEvents(players);
    return changed;
}
// ProcessEvent on the Titan Relic: an attacker in the war within reach once the last door fell.
bool wintergraspUseRelic(LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players,std::string& result) {
    if(!wintergraspRelicGuid||!wintergrasp.warTime()){result="Object is unavailable";return false;}
    if(p.dead||p.ghost||!p.health||p.mapId!=kLocalWgMap||p.instanceId||
       distance2(p.x,p.y,p.z,kLocalWgTitanRelic.x,kLocalWgTitanRelic.y,kLocalWgTitanRelic.z)>10.f*10.f){result="Move within reach of the object";return false;}
    if(!wintergraspWar.count(p.guid)||!wintergrasp.useRelic(localWgTeamOf(worldPvpTeam(p)))){result="You can't use that now";return false;}
    wintergraspEvents(players);
    result="Wintergrasp Fortress taken";return true;
}
// The graveyard of a released ghost in the zone: GetClosestGraveyard over the graveyards its team holds.
uint32_t wintergraspGraveyard(const LocalRealmPlayer& p,float x,float y,float z) const {
    if(!wintergrasp.ready())return 0;
    const int at=wintergrasp.closestGraveyard(localWgTeamOf(worldPvpTeam(p)),x,y,z);
    return at<0?0:kLocalWgGraveyards[size_t(at)].id;
}
// SpellArea::IsFitToRequirements for the Wintergrasp phase spells: the Essence; a factory phase where the area's
// workshop belongs to its team (GetData(newArea)); the keep's control phase of the defenders, which
// OnPlayerEnterZone gives and OnPlayerLeaveZone / OnBattleEnd take. -1: not a Wintergrasp phase spell.
int wintergraspPhaseFits(const LocalRealmPlayer& p,uint32_t spell,uint32_t zone,uint32_t area) const {
    // Essence of Wintergrasp (57940 outside, 58045 inside): between wars, for the defenders only
    // (Wintergrasp.EssenceBothFactions = 0).
    if(spell==57940||spell==58045)
        return wintergrasp.ready()&&!wintergrasp.warTime()&&localWgTeamOf(worldPvpTeam(p))==wintergrasp.defender()?1:0;
    const bool factory=spell==kLocalWgSpellHordeFactoryPhase||spell==kLocalWgSpellAllianceFactoryPhase;
    const bool control=spell==kLocalWgSpellHordeControlPhase||spell==kLocalWgSpellAllianceControlPhase;
    if(!factory&&!control)return -1;
    if(!wintergrasp.ready()||zone!=kLocalWgZone)return 0;
    const auto team=factory?wintergrasp.areaControl(area):wintergrasp.defender();
    const bool horde=spell==kLocalWgSpellHordeFactoryPhase||spell==kLocalWgSpellHordeControlPhase;
    return team==(horde?LocalWgTeam::Horde:LocalWgTeam::Alliance)?1:0;
}
// The control phases are cast by the script, not by spell_area's autocast.
static bool wintergraspScriptPhase(uint32_t spell) {
    return spell==kLocalWgSpellHordeControlPhase||spell==kLocalWgSpellAllianceControlPhase;
}
// The rank auras (Recruit, Corporal, First Lieutenant) as the rules hold them for a character in the war: the
// war's rank stands for its aura where the client spell carries no aura this build applies.
bool wintergraspHasRank(const LocalRealmPlayer& p,uint32_t spell) const {
    if(spell!=kLocalWgSpellRecruit&&spell!=kLocalWgSpellCorporal&&spell!=kLocalWgSpellLieutenant)return false;
    const auto* s=wintergrasp.ready()?wintergrasp.playerState(p.guid):nullptr;
    if(!s)return false;
    return spell==(s->rank==LocalWgRank::Lieutenant?kLocalWgSpellLieutenant:s->rank==LocalWgRank::Corporal?kLocalWgSpellCorporal:
                   s->rank==LocalWgRank::Recruit?kLocalWgSpellRecruit:0u);
}
bool wintergraspEngineer(const LocalRealmNpc& n) const {
    return (n.entry==kLocalWgGoblinMechanic||n.entry==kLocalWgGnomishEngineer)&&n.mapId==kLocalWgMap&&!n.instanceId;
}
// npc_wg_demolisher_engineer::OnGossipSelect: canBuild (the engineer's team below its vehicle cap), then the Force
// spell: the player casts the option's Build spell (Unit::CastSpell, not triggered).
bool wintergraspEngineerSelect(LocalRealmPlayer& p,const LocalRealmNpc& n,uint32_t option,std::string& error) {
    if(!wintergrasp.ready()||!wintergraspEngineer(n)){error="You can't do that right now";return false;}
    const auto team=localWgTeamOf(worldPvpTeam(p));
    const uint32_t spell=team==LocalWgTeam::Neutral?0:localWgBuildSpellFor(option,team);
    if(!spell){error="You can't do that right now";return false;}
    if(!wintergrasp.canBuildVehicle(n.entry==kLocalWgGoblinMechanic?LocalWgTeam::Horde:LocalWgTeam::Alliance)) {
        error="You cannot build any more siege vehicles"; // SPELL_CUSTOM_ERROR_CANT_BUILD_MORE_VEHICLES
        return false;
    }
    return wintergraspStartBuild(p,spell,error);
}
// Spell::prepare of a Build spell: its destination is the nearest Wintergrasp Control Arms within 12 yd.
bool wintergraspStartBuild(LocalRealmPlayer& p,uint32_t spell,std::string& error) {
    if(!localWgBuildSpell(spell)){error="Unknown spell";return false;}
    if(p.dead||p.ghost||!p.health||p.castingSpellId||p.vehicleGuid||p.flight.active||p.transportEntry||
       p.mapId!=kLocalWgMap||p.instanceId){error="You can't do that right now";return false;}
    int best=-1;float bestDistance=0;
    for(size_t i=0;i<kLocalWgControlArms.size();++i) {
        const auto& a=kLocalWgControlArms[i];
        const float d=distance2(p.x,p.y,p.z,a[0],a[1],a[2]);
        if(d<=kLocalWgBuildRadius*kLocalWgBuildRadius&&(best<0||d<bestDistance)){best=int(i);bestDistance=d;}
    }
    if(best<0){error="No target in range";return false;}
    p.castingSpellId=spell;p.castTarget=p.guid;p.castRemainingMs=p.castTotalMs=kLocalWgBuildCastMs;p.castChanneling=false;
    if(!++p.castSequence)++p.castSequence;
    p.castPushbackMs=0;p.castPushbackCount=0;
    p.castOriginX=p.x;p.castOriginY=p.y;p.castOriginZ=p.z;p.castOriginMap=p.mapId;p.castOriginInstance=p.instanceId;
    p.castStatus=LocalCastStatus::Casting;
    wintergraspBuildDest[p.guid]=kLocalWgControlArms[size_t(best)];
    LOG_INFO("[LOCAL_WG] build cast player=",p.guid," spell=",spell," arms=",best);
    return true;
}
// spell_wintergrasp_create_vehicle at the end of the cast: the vehicle at the destination in the caster's
// faction (TempSummon::InitStats of a vehicle), OnCreatureCreate's count in the war (unsummoned at the cap).
// The caller boards the caster (HandleSpellClick). Returns the vehicle.
uint64_t wintergraspFinishBuild(LocalRealmPlayer& p) {
    const auto* b=localWgBuildSpell(p.castingSpellId);
    const auto dest=wintergraspBuildDest.find(p.guid);
    if(!b||dest==wintergraspBuildDest.end()||!wintergrasp.ready())return 0;
    const auto at=dest->second;wintergraspBuildDest.erase(dest);
    const auto team=localWgTeamOf(worldPvpTeam(p));
    bool counted=false;
    if(wintergrasp.warTime()) {
        if(!wintergrasp.vehicleBuilt(team)){LOG_INFO("[LOCAL_WG] vehicle over the cap player=",p.guid);return 0;}
        counted=true;
    }
    LocalPvpInstance world;world.mapId=kLocalWgMap;
    const uint32_t faction=p.race<raceFactions.size()?raceFactions[p.race]:0u;
    const auto guid=spawnStrandCreature(world,b->vehicle,LocalSaPosition{at[0],at[1],at[2],p.orientation},faction,0);
    if(!guid){if(counted)wintergrasp.vehicleLost(team);return 0;}
    wintergraspVehicles.push_back({guid,team,counted});
    LOG_INFO("[LOCAL_WG] vehicle built player=",p.guid," entry=",b->vehicle," counted=",counted);
    return guid;
}
// go_wg_vehicle_teleporter, each second: a Wintergrasp vehicle within 3 yd whose driver is of the
// teleporter's team (the defenders) goes to 60 yd west of it, 1 yd up (SPELL_VEHICLE_TELEPORT at the summoned
// trigger), with its riders.
bool wintergraspTeleportVehicles(const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    for(size_t i=0;i<kLocalWgTeleporters.size();++i) {
        const auto& t=kLocalWgTeleporters[i];
        if(t.entry!=kLocalWgVehicleTeleporterEntry||!wintergraspTeleporterGuids[i])continue;
        for(const auto& slot:wintergraspVehicles) {
            auto* v=npc(slot.guid);
            if(!v||v->dead||v->mapId!=kLocalWgMap||v->instanceId||distance2(v->x,v->y,v->z,t.at.x,t.at.y,t.at.z)>3.f*3.f)continue;
            LocalRealmPlayer* driver=nullptr;
            for(auto* p:players)if(p&&p->vehicleGuid==v->guid&&p->vehicleSeat==0)driver=p;
            if(!driver||localWgTeamOf(worldPvpTeam(*driver))!=wintergrasp.defender())continue;
            v->x=t.at.x-60.f;v->y=t.at.y;v->z=t.at.z+1.f;v->homeX=v->x;v->homeY=v->y;v->homeZ=v->z;
            for(auto* p:players)if(p&&p->vehicleGuid==v->guid){
                const auto seat=localVehicleSeatPosition(*v,p->vehicleSeat);p->x=seat[0];p->y=seat[1];p->z=seat[2];++p->positionRevision;}
            LOG_INFO("[LOCAL_WG] vehicle teleported entry=",v->entry," teleporter=",i);
            changed=true;
        }
    }
    return changed;
}
// OnUnitDeath (FindAndRemoveVehicleFromList) and npc_wg_siege_machine's check each second: a driver without
// the rank leaves the vehicle.
bool wintergraspVehicleTick(const std::vector<LocalRealmPlayer*>& players) {
    bool changed=wintergraspTeleportVehicles(players);
    for(auto it=wintergraspVehicles.begin();it!=wintergraspVehicles.end();) {
        const auto* v=npc(it->guid);
        if(v&&!v->dead){++it;continue;}
        if(it->counted&&wintergrasp.warTime()){wintergrasp.vehicleLost(it->team);changed=true;}
        it=wintergraspVehicles.erase(it);
    }
    const auto has=[&](const LocalRealmPlayer& p,uint32_t spell){
        return wintergraspHasRank(p,spell)||std::any_of(p.statAuras.begin(),p.statAuras.end(),[&](const auto& a){return a.spellId==spell&&a.remainingMs;});};
    for(auto* p:players) {
        if(!p||!p->vehicleGuid||!p->vehicleControl)continue;
        const auto* v=npc(p->vehicleGuid);
        if(!v||!localWgVehicleEntry(v->entry)||std::none_of(wintergraspVehicles.begin(),wintergraspVehicles.end(),[&](const auto& s){return s.guid==v->guid;}))continue;
        if(localWgCanControl(v->entry,has(*p,kLocalWgSpellCorporal),has(*p,kLocalWgSpellLieutenant)))continue;
        p->vehicleGuid=0;p->vehicleId=0;p->vehicleSeat=0;p->vehicleControl=false;p->vehicleMoveAllowance=0;++p->positionRevision;
        LOG_INFO("[LOCAL_WG] driver without rank left player=",p->guid," vehicle=",v->entry);
        changed=true;
    }
    return changed;
}
// the battlefield's creatures as BattlefieldWG shows them: the defenders' keep creatures, the attackers'
// camp creatures and southern tower guards (UpdateCreatureAndGo) in their team's BattlefieldFactions, and in the
// war the keep's turrets (the defenders') and the towers' cannons (UpdateTurretAttack) in WintergraspFaction.
// HideNpc / ShowNpc: a change of defender or of war removes them all and brings the shown ones back alive.
struct LocalWgCreatureWant { uint32_t entry; LocalSaPosition at; uint32_t faction; };
std::vector<uint64_t> wintergraspCreatureGuids;
uint32_t wintergraspCreatureKey=0;
std::vector<LocalWgCreatureWant> wintergraspWantedCreatures() const {
    std::vector<LocalWgCreatureWant> out;
    if(!wintergrasp.ready())return out;
    const auto defender=wintergrasp.defender(),attacker=wintergrasp.attacker();
    const auto pick=[](LocalWgTeam t,uint32_t horde,uint32_t alliance){return t==LocalWgTeam::Horde?horde:alliance;};
    const auto bf=[](LocalWgTeam t){return kLocalWgBattlefieldFactions[t==LocalWgTeam::Horde?1:0];};
    for(const auto& c:kLocalWgKeepCreatures)if(const auto e=pick(defender,c.horde,c.alliance))out.push_back({e,{c.x,c.y,c.z,c.orientation},bf(defender)});
    for(const auto& c:kLocalWgOutsideCreatures)if(const auto e=pick(attacker,c.horde,c.alliance))out.push_back({e,{c.x,c.y,c.z,c.orientation},bf(attacker)});
    for(const auto& c:kLocalWgTowerGuards)if(const auto e=pick(attacker,c.horde,c.alliance))out.push_back({e,{c.x,c.y,c.z,c.orientation},bf(attacker)});
    if(wintergrasp.warTime()) {
        const auto wf=[](LocalWgTeam t){return kLocalWgFactions[size_t(t)];};
        for(const auto& t:kLocalWgTurrets)out.push_back({kLocalWgTowerCannonEntry,{t.x,t.y,t.z,t.orientation},wf(defender)});
        for(const auto& c:kLocalWgTowerCannons)
            out.push_back({kLocalWgTowerCannonEntry,{c.x,c.y,c.z,c.orientation},wf(localWgKeepTower(c.tower)?defender:attacker)});
    }
    return out;
}
bool wintergraspCreatureTick(const std::vector<LocalRealmPlayer*>& players) {
    const uint32_t key=!wintergrasp.ready()?0u:1u|(wintergrasp.defender()==LocalWgTeam::Horde?2u:0u)|(wintergrasp.warTime()?4u:0u);
    if(key==wintergraspCreatureKey)return false;
    wintergraspCreatureKey=key;
    for(auto& guid:wintergraspCreatureGuids)despawnStrandCreature(guid,players);
    wintergraspCreatureGuids.clear();
    LocalPvpInstance world;world.mapId=kLocalWgMap;
    for(const auto& w:wintergraspWantedCreatures())if(const auto guid=spawnStrandCreature(world,w.entry,w.at,w.faction,0))wintergraspCreatureGuids.push_back(guid);
    LOG_INFO("[LOCAL_WG] creatures defender=",int(wintergrasp.defender())," war=",wintergrasp.warTime()," spawned=",wintergraspCreatureGuids.size());
    return true;
}
bool tickWintergrasp(float seconds,const std::vector<LocalRealmPlayer*>& players) {
    if(!content||!std::isfinite(seconds)||seconds<=0)return false;
    wintergraspSetup();
    if(!wintergrasp.ready())return false;
    bool changed=outdoorZoneMembership(wintergraspMembers,kLocalWgZones,players,
        [&](LocalRealmPlayer& p) { // OnPlayerEnterZone
            if(!wintergrasp.warTime())wintergraspRemoveAuras(p);
            if(wintergrasp.warTime()&&localWgTeamOf(worldPvpTeam(p))==wintergrasp.attacker()&&
               p.x>5400.f&&p.x<5490.f&&p.y>2803.f&&p.y<2878.f) { // an attacker hidden in the relic room
                p.x=kLocalWgKickPosition.x;p.y=kLocalWgKickPosition.y;p.z=kLocalWgKickPosition.z;++p.positionRevision;
                finishLocalTeleport(p,*content);regionTimer=1;return;
            }
            wintergraspEnterZoneInvite(p,players); // P20 LAN269 HandlePlayerEnterZone: the invitation, no longer an instant join
        },
        [&](LocalRealmPlayer& p) { // OnPlayerLeaveZone / OnPlayerLeaveWar
            // P20 LAN269 HandlePlayerLeaveZone: a warrior's SendBfLeaveMessage(EXITED); RemovePlayerFromTracking (the queue kept).
            if(wintergrasp.warTime()&&wintergraspWar.count(p.guid))wintergraspNotice(p,kLocalNoticeBfEjected,8);
            wintergraspForget(p.guid,false);
            wintergraspLeaveWar(p);
            if(!wintergrasp.warTime())wintergraspRemoveAuras(p);
        });
    wintergraspTimerMs+=uint32_t(seconds*1000.f);
    if(wintergrasp.warTime()){wintergraspWarTaskMs+=uint32_t(seconds*1000.f);if(wintergraspWarTaskMs>=5000){wintergraspWarTaskMs=0;wintergraspWarTask(players);}} // P20 LAN269
    if(wintergraspTimerMs<kLocalOpvpUpdateMs)return changed;
    const uint32_t diff=wintergraspTimerMs;wintergraspTimerMs=0;
    // The factory banners' active characters (alive, PvP, not flying, within the banner's radius).
    std::array<std::array<uint32_t,2>,kLocalWgCapturableWorkshops> at{};
    for(auto* p:players) {
        if(!p||!wintergraspWar.count(p->guid)||!outdoorPvpActive(*p)||p->mapId!=kLocalWgMap||p->instanceId)continue;
        const auto team=worldPvpTeam(*p);if(team>1)continue;
        for(size_t i=0;i<kLocalWgCapturableWorkshops;++i) {
            const auto& b=kLocalWgWorkshops[i].banner;
            const float r=float(kLocalWgFactoryBanner.radius);
            if(distance2(p->x,p->y,p->z,b.x,b.y,b.z)<=r*r)++at[i][team];
        }
    }
    if(wintergraspVehicleTick(players))changed=true;
    if(wintergraspCreatureTick(players))changed=true;
    const auto before=wintergrasp.workshops();const bool war=wintergrasp.warTime();
    if(wintergrasp.advance(diff,at))changed=true;
    if(wintergrasp.warTime()) {
        if(wintergraspTenacityMs<=diff) {
            wintergraspTenacityMs=10000;
            if(wintergrasp.tenacityPassDue())changed=wintergrasp.updateTenacity()||changed;
        } else wintergraspTenacityMs-=diff;
    }
    if(changed||war!=wintergrasp.warTime()||before!=wintergrasp.workshops())wintergraspEvents(players);
    wintergraspRefreshQuests(); // 4.1265
    return changed;
}
// The zone's world states for one character (FillInitialWorldStates; the clocks at the game time).
std::vector<std::pair<uint32_t,uint32_t>> wintergraspWorldStates(uint64_t guid) const {
    if(!wintergraspMembers.players.count(guid))return {};
    const auto seconds=uint32_t(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
    return wintergrasp.worldStates(seconds,wintergraspKeepCounts);
}
