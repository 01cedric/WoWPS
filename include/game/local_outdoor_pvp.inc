// Inside LocalGameplay::Impl. 4.927 OutdoorPvPMgr of AzerothCore 4e80596: every 1000 ms each capture point counts
// the active characters of either team in its radius (IsOutdoorPvPActive: alive, flagged, not flying) and moves
// its slider; a state change keeps the zone's tower counts and gives or takes the zone's buff (TeamApplyBuff).
// Hellfire Peninsula (OutdoorPvPHP), 4.928 Terokkar Forest (OutdoorPvPTF), 4.929 Zangarmarsh (OutdoorPvPZM),
// Eastern Plaguelands (OutdoorPvPEP), 4.931 Silithus (OutdoorPvPSI), 4.932 Grizzly Hills (OutdoorPvPGH),
// Nagrand's Halaa (OutdoorPvPNA).
LocalOutdoorPvpHp outdoorHp;
LocalOutdoorPvpTf outdoorTf;
LocalOutdoorPvpZm outdoorZm;
uint64_t outdoorZmBannerGuid=0;          // the Twin Spire banner (OPvPCapturePointZM_Graveyard's AddObject 0)
std::array<uint64_t,2> outdoorZmScouts{}; // the field scouts (AddCreature ZM_ALLIANCE_FIELD_SCOUT / _HORDE_)
LocalOutdoorPvpEp outdoorEp;
std::array<uint64_t,5> outdoorEpSoldiers{};  // Eastwall's support units at Northpass
uint8_t outdoorEpSoldiersTeam=2;             // m_UnitsSummonedSideId
uint64_t outdoorEpFlightMaster=0;            // Plaguewood's flight master
uint8_t outdoorEpFlightMasterTeam=2;         // m_FlightMasterSpawnedId
uint64_t outdoorEpShrineGuid=0;              // Northpass's Lordaeron Shrine
uint8_t outdoorEpShrineTeam=2;               // m_SummonedGOSideId
LocalOutdoorPvpSi outdoorSi;
std::set<uint64_t> outdoorSiCarriers;        // the characters carrying Silithyst (SI_SILITHYST_FLAG)
struct OutdoorSiMound { uint64_t guid=0; float x=0,y=0,z=0,o=0; };
std::vector<OutdoorSiMound> outdoorSiMounds; // dropped Silithyst (HandleDropFlag's mound)
LocalOutdoorPvpGh outdoorGh;
LocalOutdoorPvpNa outdoorNa;
uint8_t outdoorNaTownShown=2; // whose Halaa creatures stand (SpawnNPCsForTeam / DespawnCreatures)
std::array<uint64_t,12> outdoorNaObjects{}; // 4.934 the spawned control objects (AddObject / DelObject by type)
uint8_t outdoorEpGraveyardSide=2;           // 4.934 OPvPCapturePointEP_CGT::m_GraveyardSide
std::set<uint32_t> forcedWorldEvents;         // GameEventMgr::StartEvent of a script (Venture Bay's defense)
uint32_t outdoorTimerMs=0;
struct OutdoorZoneMembers {
    std::set<uint64_t> players;                              // OutdoorPvP::_players
    std::map<uint64_t,std::vector<bool>> inside;             // OPvPCapturePoint::_activePlayers per point
};
OutdoorZoneMembers outdoorHpMembers,outdoorTfMembers,outdoorZmMembers,outdoorEpMembers,outdoorSiMembers,outdoorGhMembers,outdoorNaMembers;
bool outdoorPvpActive(const LocalRealmPlayer& p) const {
    return !p.dead&&!p.ghost&&p.health&&p.pvpActive&&!p.flight.active&&!p.vehicleGuid;
}
template<size_t N> bool outdoorInZones(const LocalRealmPlayer& p,const std::array<uint32_t,N>& zones) const {
    const auto zone=worldPvpArea(p).first;
    return zone&&std::find(zones.begin(),zones.end(),zone)!=zones.end();
}
void outdoorRemoveAura(LocalRealmPlayer& p,uint32_t spell) {
    const auto before=p.statAuras.size();
    std::erase_if(p.statAuras,[&](const LocalStatAura& a){return a.spellId==spell;});
    if(p.statAuras.size()!=before)stats(p,*content,false);
}
void outdoorCastAura(LocalRealmPlayer& p,uint32_t spell) {
    if(std::any_of(p.statAuras.begin(),p.statAuras.end(),[&](const LocalStatAura& a){return a.spellId==spell&&a.remainingMs;}))return;
    if(const auto* d=content?content->spell(spell):nullptr;d&&d->unsupportedReason.empty())localApplyItemTriggeredAura(p,*content,*d,p.guid);
}
// HandlePlayerEnterZone / HandlePlayerLeaveZone of one zone: `entered` and `left` run its buff rules.
template<size_t N,class Enter,class Leave>
bool outdoorZoneMembership(OutdoorZoneMembers& zone,const std::array<uint32_t,N>& zones,const std::vector<LocalRealmPlayer*>& players,Enter entered,Leave left) {
    bool changed=false;
    for(auto* p:players) {
        if(!p||!p->guid)continue;
        const bool in=outdoorInZones(*p,zones),known=zone.players.count(p->guid)!=0;
        if(in&&!known){zone.players.insert(p->guid);entered(*p);changed=true;}
        else if(!in&&known){zone.players.erase(p->guid);zone.inside.erase(p->guid);left(*p);changed=true;}
    }
    std::erase_if(zone.players,[&](uint64_t guid){return std::none_of(players.begin(),players.end(),[&](const auto* p){return p&&p->guid==guid;});});
    std::erase_if(zone.inside,[&](const auto& row){return !zone.players.count(row.first);});
    return changed;
}
// OPvPCapturePoint::Update's player sets: who of the zone stands active within the point's radius.
template<size_t N>
std::array<size_t,2> outdoorCount(OutdoorZoneMembers& zone,const std::array<LocalOpvpCapturePointTemplate,N>& points,size_t t,
                                  const std::vector<LocalRealmPlayer*>& players,bool& changed) {
    const auto& at=points[t];std::array<size_t,2> counts{};
    for(auto* p:players) {
        if(!p||!zone.players.count(p->guid))continue;
        auto& inside=zone.inside[p->guid];inside.resize(N);
        const float dx=p->x-at.x,dy=p->y-at.y,dz=p->z-at.z,reach=float(at.radius)+kLocalDefaultCombatReach;
        const bool now=p->mapId==at.mapId&&!p->instanceId&&outdoorPvpActive(*p)&&dx*dx+dy*dy+dz*dz<=reach*reach;
        if(now!=inside[t]){inside[t]=now;changed=true;}
        if(now)++counts[worldPvpTeam(*p)];
    }
    return counts;
}
bool outdoorInside(const OutdoorZoneMembers& zone,uint64_t guid,size_t t) const {
    const auto row=zone.inside.find(guid);return row!=zone.inside.end()&&t<row->second.size()&&row->second[t];
}
int outdoorInsidePoint(const OutdoorZoneMembers& zone,uint64_t guid) const {
    const auto row=zone.inside.find(guid);
    if(row!=zone.inside.end())for(size_t t=0;t<row->second.size();++t)if(row->second[t])return int(t);
    return -1;
}
// OutdoorPvPHP::Update / OutdoorPvPTF::Update's TeamApplyBuff over a zone's characters.
void outdoorZoneBuffs(const OutdoorZoneMembers& zone,const std::vector<LocalRealmPlayer*>& players,uint32_t allianceSpell,uint32_t hordeSpell,bool allianceOwns,bool hordeOwns) {
    for(auto* p:players) {
        if(!p||!zone.players.count(p->guid))continue;
        const bool alliance=worldPvpTeam(*p)==0;
        if(alliance?allianceOwns:hordeOwns)outdoorCastAura(*p,alliance?allianceSpell:hordeSpell);
        else outdoorRemoveAura(*p,alliance?allianceSpell:hordeSpell);
    }
}
bool tickOutdoorHp(uint32_t diff,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false,objectiveChanged=false;
    for(size_t t=0;t<kLocalHpCapturePoints.size();++t) {
        const auto counts=outdoorCount(outdoorHpMembers,kLocalHpCapturePoints,t,players,changed);
        bool valueChanged=false,teamChanged=false;
        auto& tower=outdoorHp.towers[t];
        if(tower.update(diff,counts[0],counts[1],valueChanged,teamChanged)) {
            outdoorHp.changeState(t);objectiveChanged=true;
            // SendObjectiveComplete: the owners in the objective get the tower's credit marker.
            if(tower.state==LocalOpvpState::Alliance||tower.state==LocalOpvpState::Horde)
                for(auto* p:players)if(p&&outdoorInside(outdoorHpMembers,p->guid,t)&&worldPvpTeam(*p)==tower.team)npcKillCredit(*p,kLocalHpCreditMarkers[t]);
            LOG_INFO("[LOCAL_OPVP] Hellfire tower=",t," state=",int(tower.state)," alliance=",outdoorHp.allianceTowers," horde=",outdoorHp.hordeTowers);
        }
        changed=changed||valueChanged;
    }
    if(objectiveChanged) {
        outdoorZoneBuffs(outdoorHpMembers,players,kLocalHpAllianceBuff,kLocalHpHordeBuff,outdoorHp.allianceTowers==3,outdoorHp.hordeTowers==3);
        changed=true;
    }
    return changed;
}
bool tickOutdoorTf(uint32_t diff,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false,objectiveChanged=false;
    for(size_t t=0;t<kLocalTfCapturePoints.size();++t) {
        const auto counts=outdoorCount(outdoorTfMembers,kLocalTfCapturePoints,t,players,changed);
        if(!outdoorTf.canUpdate(counts[0],counts[1]))continue;
        bool valueChanged=false,teamChanged=false;
        auto& tower=outdoorTf.towers[t];
        if(tower.update(diff,counts[0],counts[1],valueChanged,teamChanged)) {
            outdoorTf.changeState(t);objectiveChanged=true;
            // AreaExploredOrEventHappens of the taking team's quest for its characters in the objective.
            if(tower.state==LocalOpvpState::Alliance||tower.state==LocalOpvpState::Horde) {
                const uint32_t quest=tower.state==LocalOpvpState::Alliance?kLocalTfAllianceQuest:kLocalTfHordeQuest;
                for(auto* p:players)if(p&&outdoorInside(outdoorTfMembers,p->guid,t)&&worldPvpTeam(*p)==tower.team)
                    pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|(quest&~kLocalPendingQuestEvent),0,1});
            }
            LOG_INFO("[LOCAL_OPVP] Terokkar tower=",t," state=",int(tower.state)," alliance=",outdoorTf.allianceTowers," horde=",outdoorTf.hordeTowers);
        }
        changed=changed||valueChanged;
    }
    if(objectiveChanged) {
        const bool alliance=outdoorTf.allianceTowers==kLocalTfCapturePoints.size(),horde=outdoorTf.hordeTowers==kLocalTfCapturePoints.size();
        if(alliance||horde){outdoorTf.locked=true;outdoorTf.lockMs=kLocalTfLockMs;outdoorTf.lockUpdateMs=0;outdoorTf.recalculateLockTime();}
        outdoorZoneBuffs(outdoorTfMembers,players,kLocalTfCaptureBuff,kLocalTfCaptureBuff,alliance,horde);
        changed=true;
    }
    if(outdoorTf.locked) {
        const auto hours=outdoorTf.hoursLeft,first=outdoorTf.firstDigit,second=outdoorTf.secondDigit;
        if(outdoorTf.tickLock(diff)) {
            outdoorZoneBuffs(outdoorTfMembers,players,kLocalTfCaptureBuff,kLocalTfCaptureBuff,false,false);
            LOG_INFO("[LOCAL_OPVP] Terokkar lock released");changed=true;
        } else changed=changed||hours!=outdoorTf.hoursLeft||first!=outdoorTf.firstDigit||second!=outdoorTf.secondDigit;
    }
    return changed;
}
// OPvPCapturePointZM_Graveyard::HandleDropFlag and SetBeaconState's dispel: the standard leaves its carrier.
void outdoorZmDropStandard(const std::vector<LocalRealmPlayer*>& players) {
    const auto carrier=std::exchange(outdoorZm.flagCarrier,0);
    for(auto* p:players)if(p&&p->guid==carrier){outdoorRemoveAura(*p,kLocalZmStandardAlliance);outdoorRemoveAura(*p,kLocalZmStandardHorde);}
}
bool tickOutdoorZm(uint32_t diff,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false,objectiveChanged=false;
    for(size_t t=0;t<kLocalZmCapturePoints.size();++t) {
        const auto counts=outdoorCount(outdoorZmMembers,kLocalZmCapturePoints,t,players,changed);
        bool valueChanged=false,teamChanged=false;
        auto& beacon=outdoorZm.beacons[t];
        if(beacon.update(diff,counts[0],counts[1],valueChanged,teamChanged)) {
            outdoorZm.changeState(t);objectiveChanged=true;
            LOG_INFO("[LOCAL_OPVP] Zangarmarsh beacon=",t," state=",int(beacon.state)," alliance=",outdoorZm.allianceTowers," horde=",outdoorZm.hordeTowers);
        }
        changed=changed||valueChanged;
    }
    if(objectiveChanged) { // OutdoorPvPZM::Update
        const auto n=kLocalZmCapturePoints.size();
        const uint8_t team=outdoorZm.allianceTowers==n?0:outdoorZm.hordeTowers==n?1:2;
        if(const auto carrier=outdoorZm.setBeaconState(team)){outdoorZm.flagCarrier=carrier;outdoorZmDropStandard(players);}
        changed=true;
    }
    return changed;
}
// The field scouts stand at their AddCreature rows (and come back when gone, RESPAWN_IMMEDIATELY), the banner
// object at its own; the standard falls from a carrier that died or left.
bool outdoorZmUpkeep(const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    const std::array<LocalOpvpCreatureSpawn,2> scouts{kLocalZmAllianceScout,kLocalZmHordeScout};
    for(size_t i=0;i<scouts.size();++i) {
        const auto* present=outdoorZmScouts[i]?npc(outdoorZmScouts[i]):nullptr;
        if(present&&!present->dead&&!present->npcUnsummoned)continue;
        if(!content->npc(scouts[i].entry)){outdoorZmScouts[i]=0;continue;}
        if(auto* spawned=npcSummonAt(kLocalOutlandMap,0,0,scouts[i].entry,scouts[i].x,scouts[i].y,scouts[i].z,scouts[i].o,kLocalSummonManual,0,0,players))
            {outdoorZmScouts[i]=spawned->guid;changed=true;}
    }
    if(!outdoorZmBannerGuid&&objectTemplate(kLocalZmBannerNeutral)){outdoorZmBannerGuid=nextEyeOfTheStormObjectGuid();++transientObjectsRevision;changed=true;}
    if(outdoorZm.flagCarrier) {
        const auto carrier=std::find_if(players.begin(),players.end(),[&](const auto* p){return p&&p->guid==outdoorZm.flagCarrier;});
        if(carrier==players.end()||(*carrier)->dead||!(*carrier)->health||!outdoorZmMembers.players.count(outdoorZm.flagCarrier)){outdoorZmDropStandard(players);changed=true;}
    }
    return changed;
}
// OPvPCapturePointZM_Graveyard::CanTalkTo / HandleGossipOption (GOSSIP_OPTION_OUTDOORPVP): "Give me the flag!"
bool outdoorGossipOffered(const LocalRealmPlayer& p,const LocalRealmNpc& n) const {
    for(size_t i=0;i<outdoorZmScouts.size();++i)if(outdoorZmScouts[i]&&n.guid==outdoorZmScouts[i])return outdoorZm.canTalk(uint8_t(i),worldPvpTeam(p));
    return false;
}
void outdoorGossipSelect(LocalRealmPlayer& p,const LocalRealmNpc& n) {
    for(size_t i=0;i<outdoorZmScouts.size();++i)if(outdoorZmScouts[i]&&n.guid==outdoorZmScouts[i]) {
        if(outdoorZm.flagCarrier)return;
        outdoorCastAura(p,i==0?kLocalZmStandardAlliance:kLocalZmStandardHorde); // the scout's CastSpell(player, standard)
        outdoorZm.flagCarrier=p.guid;
        LOG_INFO("[LOCAL_OPVP] Zangarmarsh standard carrier=",p.guid," team=",i);
        return;
    }
}
// OPvPCapturePointZM_Graveyard::HandleOpenGo: the carrier plants the standard; its team takes the Twin Spire
// graveyard and the buff (TeamApplyBuff), the other team loses it.
bool outdoorZmUseBanner(LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    if(!outdoorZm.flagCarrier||outdoorZm.flagCarrier!=p.guid)return false;
    const uint8_t team=worldPvpTeam(p);
    const uint8_t taken=team==0?kLocalZmGraveyardStateA:kLocalZmGraveyardStateH;
    if(outdoorZm.graveyard==taken)return false;
    outdoorZm.graveyard=taken;
    outdoorZmDropStandard(players);
    outdoorZoneBuffs(outdoorZmMembers,players,kLocalZmCaptureBuff,kLocalZmCaptureBuff,team==0,team==1);
    ++transientObjectsRevision;
    LOG_INFO("[LOCAL_OPVP] Zangarmarsh graveyard taken by=",p.guid," team=",int(team));
    return true;
}
std::vector<LocalTransientObjectView> outdoorObjectViews() const {
    std::vector<LocalTransientObjectView> out;
    if(outdoorZmBannerGuid)out.push_back({outdoorZmBannerGuid,outdoorZm.bannerEntry(),kLocalOutlandMap,0,kLocalZmBannerX,kLocalZmBannerY,kLocalZmBannerZ,kLocalZmBannerO});
    if(outdoorEpShrineGuid&&outdoorEpShrineTeam<2)
        out.push_back({outdoorEpShrineGuid,kLocalEpShrineEntry,kLocalEasternKingdomsMap,0,kLocalEpShrineX,kLocalEpShrineY,kLocalEpShrineZ,kLocalEpShrineO});
    for(const auto& m:outdoorSiMounds)out.push_back({m.guid,kLocalSiMoundEntry,kLocalKalimdorMap,0,m.x,m.y,m.z,m.o});
    if(outdoorNa.controlling<2) {
        const auto& gos=outdoorNa.controlling==0?kLocalNaAllianceControlObjects:kLocalNaHordeControlObjects;
        for(size_t i=0;i<gos.size();++i)if(outdoorNaObjects[i])out.push_back({outdoorNaObjects[i],gos[i].entry,kLocalOutlandMap,0,gos[i].x,gos[i].y,gos[i].z,gos[i].o});
    }
    return out;
}
void outdoorUnsummon(uint64_t& guid,const std::vector<LocalRealmPlayer*>& players) {
    if(auto* n=guid?npc(guid):nullptr;n&&!n->npcUnsummoned)npcUnsummon(*n,players);
    guid=0;
}
uint64_t outdoorSummon(const LocalOpvpCreatureSpawn& at,uint32_t mapId,const std::vector<LocalRealmPlayer*>& players) {
    if(!content->npc(at.entry))return 0;
    auto* n=npcSummonAt(mapId,0,0,at.entry,at.x,at.y,at.z,at.o,kLocalSummonManual,0,0,players);
    return n?n->guid:0;
}
// Each tower's own ChangeState reward: Eastwall's units (SummonSupportUnitAtNorthpassTower), Northpass's shrine
// (SummonGO / DelObject on a neutral or turned tower), Plaguewood's flight master (SummonFlightMaster /
// DelCreature); Crown Guard's graveyard link has no local graveyard to move.
void outdoorEpTowerReward(size_t tower,const std::vector<LocalRealmPlayer*>& players) {
    const auto s=outdoorEp.towers[tower].state;
    const uint8_t team=s==LocalOpvpState::Alliance?0:s==LocalOpvpState::Horde?1:2;
    const bool turned=s==LocalOpvpState::Neutral||s==LocalOpvpState::HordeAllianceChallenge||s==LocalOpvpState::AllianceHordeChallenge;
    if(tower==kLocalEpEastwall&&team<2&&outdoorEpSoldiersTeam!=team) {
        outdoorEpSoldiersTeam=team;
        const auto& rows=team==0?kLocalEpEastwallAlliance:kLocalEpEastwallHorde;
        for(size_t i=0;i<rows.size();++i){outdoorUnsummon(outdoorEpSoldiers[i],players);outdoorEpSoldiers[i]=outdoorSummon(rows[i],kLocalEasternKingdomsMap,players);}
    }
    // OPvPCapturePointEP_CGT::LinkGraveyard: a held Crown Guard links its graveyard to the zone for the team.
    if(tower==kLocalEpCrownGuard&&team<2&&outdoorEpGraveyardSide!=team){outdoorEpGraveyardSide=team;LOG_INFO("[LOCAL_OPVP] Crown Guard graveyard team=",int(team));}
    if(tower==kLocalEpNorthpass) {
        if(team<2&&outdoorEpShrineTeam!=team){
            outdoorEpShrineTeam=team;
            if(!outdoorEpShrineGuid&&objectTemplate(kLocalEpShrineEntry))outdoorEpShrineGuid=nextEyeOfTheStormObjectGuid();
            ++transientObjectsRevision;
        } else if(turned&&outdoorEpShrineTeam<2){outdoorEpShrineTeam=2;++transientObjectsRevision;}
    }
    if(tower==kLocalEpPlaguewood) {
        if(team<2&&outdoorEpFlightMasterTeam!=team){
            outdoorEpFlightMasterTeam=team;outdoorUnsummon(outdoorEpFlightMaster,players);
            outdoorEpFlightMaster=outdoorSummon(kLocalEpFlightMaster,kLocalEasternKingdomsMap,players);
        } else if(turned){outdoorEpFlightMasterTeam=2;outdoorUnsummon(outdoorEpFlightMaster,players);}
    }
}
// OutdoorPvPEP::BuffTeams: each side's members lose every rank and take the one of their tower count.
void outdoorEpBuffs(const std::vector<LocalRealmPlayer*>& players) {
    for(auto* p:players) {
        if(!p||!outdoorEpMembers.players.count(p->guid))continue;
        const uint8_t team=worldPvpTeam(*p);
        const auto& ranks=team==0?kLocalEpAllianceBuffs:kLocalEpHordeBuffs;
        const uint32_t keep=outdoorEp.buffFor(team);
        for(const auto spell:ranks)if(spell!=keep)outdoorRemoveAura(*p,spell);
        if(keep)outdoorCastAura(*p,keep);
    }
}
bool tickOutdoorEp(uint32_t diff,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false,objectiveChanged=false;
    for(size_t t=0;t<kLocalEpCapturePoints.size();++t) {
        const auto counts=outdoorCount(outdoorEpMembers,kLocalEpCapturePoints,t,players,changed);
        bool valueChanged=false,teamChanged=false;
        auto& tower=outdoorEp.towers[t];
        if(tower.update(diff,counts[0],counts[1],valueChanged,teamChanged)) {
            outdoorEp.changeState(t);outdoorEpTowerReward(t,players);objectiveChanged=true;
            if(tower.state==LocalOpvpState::Alliance||tower.state==LocalOpvpState::Horde)
                for(auto* p:players)if(p&&outdoorInside(outdoorEpMembers,p->guid,t)&&worldPvpTeam(*p)==tower.team)npcKillCredit(*p,kLocalEpCreditMarkers[t]);
            LOG_INFO("[LOCAL_OPVP] Plaguelands tower=",t," state=",int(tower.state));
        }
        changed=changed||valueChanged;
    }
    if(objectiveChanged){outdoorEp.recount();outdoorEpBuffs(players);changed=true;}
    return changed;
}
// OutdoorPvPSI::HandleCustomSpell: a geyser or mound's 29518 gives the user the carried Silithyst.
bool outdoorSiPickUp(LocalRealmPlayer& p) {
    if(p.dead||!p.health||outdoorSiCarriers.count(p.guid))return false;
    outdoorSiCarriers.insert(p.guid);outdoorCastAura(p,kLocalSiFlag);
    LOG_INFO("[LOCAL_OPVP] Silithyst carrier=",p.guid);
    return true;
}
bool outdoorSiUseMound(LocalRealmPlayer& p,uint64_t guid) {
    const auto mound=std::find_if(outdoorSiMounds.begin(),outdoorSiMounds.end(),[&](const auto& m){return m.guid==guid;});
    if(mound==outdoorSiMounds.end()||p.mapId!=kLocalKalimdorMap||p.instanceId||distance2(p.x,p.y,p.z,mound->x,mound->y,mound->z)>10.f*10.f)return false;
    if(!outdoorSiPickUp(p))return false;
    outdoorSiMounds.erase(mound);++transientObjectsRevision;return true; // the mound despawns
}
// HandleDropFlag: the Silithyst falls; away from the carrier's own turn-in point a mound stays behind.
void outdoorSiDrop(LocalRealmPlayer& p,bool mound) {
    if(!outdoorSiCarriers.erase(p.guid))return;
    outdoorRemoveAura(p,kLocalSiFlag);
    const auto& at=worldPvpTeam(p)==0?kLocalSiTurnInAlliance:kLocalSiTurnInHorde;
    const float dx=p.x-at.x,dy=p.y-at.y,dz=p.z-at.z,away=5.f+at.radius+kLocalDefaultCombatReach;
    if(mound&&p.mapId==kLocalKalimdorMap&&!p.instanceId&&dx*dx+dy*dy+dz*dz>away*away&&outdoorSiMounds.size()<32&&objectTemplate(kLocalSiMoundEntry))
        if(const auto guid=nextEyeOfTheStormObjectGuid()){outdoorSiMounds.push_back({guid,p.x,p.y,p.z,p.orientation});++transientObjectsRevision;}
}
// OutdoorPvPSI::HandleAreaTrigger: a carrier of the team at its own point turns the Silithyst in.
void outdoorSiTurnIn(LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    const uint8_t team=worldPvpTeam(p);
    outdoorSiCarriers.erase(p.guid);outdoorRemoveAura(p,kLocalSiFlag);
    if(outdoorSi.turnIn(team))outdoorZoneBuffs(outdoorSiMembers,players,kLocalSiCenarionFavor,kLocalSiCenarionFavor,team==0,team==1);
    if(p.level<70)outdoorCastAura(p,kLocalSiTraces);
    p.honorPoints=p.afkInactiveMs?p.honorPoints:localAddHonorPoints(p.honorPoints,kLocalSiTurnInHonor);           // RewardHonor(nullptr, 1, 19)
    if(!p.afkInactiveMs)localPushKillRecord(p,{0,kLocalSiTurnInHonor,0,kLocalKillPvpCredit,0,0}); // P20 LAN268 its SMSG_PVP_CREDIT
    localSetReputation(p,factionReputationBases,kLocalSiCenarionCircle,kLocalSiTurnInReputation,true,false); // +20 Cenarion Circle
    npcKillCredit(p,team==0?kLocalSiCreditAlliance:kLocalSiCreditHorde);
    LOG_INFO("[LOCAL_OPVP] Silithyst turned in by=",p.guid," alliance=",outdoorSi.gatheredA," horde=",outdoorSi.gatheredH);
}
bool tickOutdoorSi(const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    for(auto* p:players) {
        if(!p||!outdoorSiCarriers.count(p->guid))continue;
        if(p->dead||!p->health||!outdoorSiMembers.players.count(p->guid)){outdoorSiDrop(*p,p->dead||!p->health);changed=true;continue;}
        const auto& at=worldPvpTeam(*p)==0?kLocalSiTurnInAlliance:kLocalSiTurnInHorde;
        const float dx=p->x-at.x,dy=p->y-at.y,dz=p->z-at.z;
        if(p->mapId==kLocalKalimdorMap&&!p->instanceId&&dx*dx+dy*dy+dz*dz<=at.radius*at.radius){outdoorSiTurnIn(*p,players);changed=true;}
    }
    std::erase_if(outdoorSiCarriers,[&](uint64_t guid){return std::none_of(players.begin(),players.end(),[&](const auto* p){return p&&p->guid==guid;});});
    return changed;
}
/// 4.1308 SMART_ACTION_GAME_EVENT_START: GameEventMgr::StartEvent(overwrite) - Start now, End = Start + Length when the
/// event's End did not lie ahead (a sum of seconds and minutes); CheckOneGameEvent then holds it for its Length minutes or
/// until End, whichever comes first. STOP ends it at once.
std::map<uint32_t,uint64_t> scriptWorldEventRemainingMs;
void startScriptWorldEvent(uint32_t id) {
    const auto* event=content?content->worldEvent(0x70000000u|id):nullptr;if(!event)return;
    uint64_t ms=uint64_t(event->lengthMinutes)*60000u;
    if(event->clock==LocalWorldEventClock::Script)ms=uint64_t(event->lengthMinutes)*1000u; // End = Start + Length (seconds)
    else if(event->clock==LocalWorldEventClock::Interval&&event->intervalEndSeconds<=event->intervalStartSeconds)ms=uint64_t(event->lengthMinutes)*1000u;
    if(!ms)return;
    scriptWorldEventRemainingMs[id]=ms;setForcedWorldEvent(id,true);
}
void stopScriptWorldEvent(uint32_t id) {
    if(!scriptWorldEventRemainingMs.erase(id)&&!forcedWorldEvents.count(id))return;
    setForcedWorldEvent(id,false);
}
void tickScriptWorldEvents(uint32_t diff) {
    std::vector<uint32_t> ended;
    for(auto& [id,ms]:scriptWorldEventRemainingMs){if(ms<=diff)ended.push_back(id);else ms-=diff;}
    for(const auto id:ended){scriptWorldEventRemainingMs.erase(id);setForcedWorldEvent(id,false);}
}
// GameEventMgr::StartEvent / StopEvent from a script: the event joins (leaves) the active set at once.
void setForcedWorldEvent(uint32_t id,bool on) {
    if(on?!forcedWorldEvents.insert(id).second:!forcedWorldEvents.erase(id))return;
    auto& active=activeWorldEvents;const bool present=std::binary_search(active.begin(),active.end(),id);
    if(on&&!present){active.insert(std::upper_bound(active.begin(),active.end(),id),id);pendingWorldEventChanges.emplace_back(id,true);}
    if(!on&&present){active.erase(std::lower_bound(active.begin(),active.end(),id));pendingWorldEventChanges.emplace_back(id,false);}
    LOG_INFO("[LOCAL_OPVP] world event=",id," ",on?"started":"stopped");
}
bool tickOutdoorGh(uint32_t diff,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    const auto counts=outdoorCount(outdoorGhMembers,kLocalGhCapturePoints,0,players,changed);
    bool valueChanged=false,teamChanged=false;
    if(outdoorGh.point.update(diff,counts[0],counts[1],valueChanged,teamChanged)) {
        // OPvPCapturePointGH::ChangeState: the owner's defense event, the other's stopped.
        const auto s=outdoorGh.point.state;
        if(s==LocalOpvpState::Alliance||s==LocalOpvpState::Horde) {
            setForcedWorldEvent(kLocalGhAllianceEvent,false);setForcedWorldEvent(kLocalGhHordeEvent,false);
            setForcedWorldEvent(s==LocalOpvpState::Alliance?kLocalGhAllianceEvent:kLocalGhHordeEvent,true);
        }
        LOG_INFO("[LOCAL_OPVP] Venture Bay state=",int(s));changed=true;
    }
    return changed||valueChanged;
}
// OutdoorPvP::HandleKill at a character's death by another: Hellfire and Zangarmarsh mark the killer and its
// party members near the victim who stand active in one of the zone's objectives (HandleKillImpl's token);
// Grizzly Hills credits the killer's PvP quest on an honorable kill.
void outdoorPlayerKilled(uint64_t killerGuid,const LocalRealmPlayer& victim,const std::vector<LocalRealmPlayer*>& players) {
    LocalRealmPlayer* killer=nullptr;for(auto* p:players)if(p&&p->guid==killerGuid)killer=p;
    if(!killer||killer==&victim||worldPvpTeam(*killer)==worldPvpTeam(victim))return;
    wintergraspPlayerKilled(*killer,victim,players); // 4.952
    const auto tokens=[&](const OutdoorZoneMembers& zone) {
        if(!zone.players.count(killer->guid))return;
        const auto party=partyOf(killer->guid);
        for(auto* p:players) {
            if(!p||(p!=killer&&(!party||partyOf(p->guid)!=party)))continue;
            if(p!=killer&&(p->mapId!=victim.mapId||distance2(p->x,p->y,p->z,victim.x,victim.y,victim.z)>74.f*74.f))continue;
            if(!outdoorPvpActive(*p)||outdoorInsidePoint(zone,p->guid)<0)continue;
            addItem(*p,*content,worldPvpTeam(*p)==0?kLocalHellfireMarkAlliance:kLocalHellfireMarkHorde,1);
        }
    };
    tokens(outdoorHpMembers);tokens(outdoorZmMembers);
    // OutdoorPvPNA::HandleKillImpl: the credit marker and a Halaa Battle Token (33005 / 33004).
    if(outdoorNaMembers.players.count(killer->guid)) {
        const auto party=partyOf(killer->guid);
        for(auto* p:players) {
            if(!p||(p!=killer&&(!party||partyOf(p->guid)!=party)))continue;
            if(p!=killer&&(p->mapId!=victim.mapId||distance2(p->x,p->y,p->z,victim.x,victim.y,victim.z)>74.f*74.f))continue;
            if(!outdoorPvpActive(*p)||outdoorInsidePoint(outdoorNaMembers,p->guid)<0)continue;
            npcKillCredit(*p,kLocalNaCreditMarker);addItem(*p,*content,kLocalNaBattleToken,1);
        }
    }
    if(outdoorGhMembers.players.count(killer->guid)&&victim.level>localProcGrayLevel(killer->level)) {
        const uint32_t quest=worldPvpTeam(*killer)==0?kLocalGhAllianceQuest:kLocalGhHordeQuest;
        if(std::any_of(killer->quests.begin(),killer->quests.end(),[&](const auto& q){return q.id==quest&&q.status==LocalQuestStatus::Active;}))
            npcKillCredit(*killer,kLocalGhQuestBunny);
    }
}
// The Halaa creatures' side: 0 Alliance, 1 Horde, 2 none of the town.
static uint8_t outdoorNaCreatureTeam(uint32_t entry) {
    if(std::find(kLocalNaAllianceCreatures.begin(),kLocalNaAllianceCreatures.end(),entry)!=kLocalNaAllianceCreatures.end())return 0;
    if(std::find(kLocalNaHordeCreatures.begin(),kLocalNaHordeCreatures.end(),entry)!=kLocalNaHordeCreatures.end())return 1;
    return 2;
}
// SpawnNPCsForTeam / DespawnCreatures: the shown side's town creatures come back (fresh on a take-over), the
// other side's are removed from the world.
bool outdoorNaTown(bool fresh) {
    bool changed=false;
    for(auto& n:npcs) {
        if(n.mapId!=kLocalOutlandMap||n.instanceId||n.npcSummonType)continue;
        const auto team=outdoorNaCreatureTeam(n.entry);if(team==2)continue;
        if(team!=outdoorNaTownShown) {
            if(!n.npcDespawned||!n.dead){n.dead=true;n.health=0;n.npcDespawned=true;n.threat={};n.targetGuid=0;changed=true;}
            n.respawnTimer=1e9f;
        } else if(n.npcDespawned||(fresh&&n.dead)){if(n.respawnTimer>0){n.respawnTimer=0;changed=true;}}
    }
    return changed;
}
uint32_t outdoorNaGuardsAlive() const { // GetAliveGuardsCount over the shown side's creatures
    if(outdoorNaTownShown==2)return 0;
    const uint32_t guard=outdoorNaTownShown==0?kLocalNaGuardAlliance:kLocalNaGuardHorde;uint32_t count=0;
    for(const auto& n:npcs)if(n.entry==guard&&n.mapId==kLocalOutlandMap&&!n.instanceId&&!n.dead&&!n.npcDespawned)++count;
    return count;
}
// FactionTakeOver: the town, its guards and Strength of the Halaani for the team.
void outdoorNaTakeOver(uint8_t team,const std::vector<LocalRealmPlayer*>& players) {
    outdoorNa.takeOver(team);outdoorNaTownShown=team;outdoorNaTown(true);
    // DespawnGOs / SpawnGOsForTeam: the destroyed roosts only; a roost and its wagon come when one is rebuilt.
    outdoorNaObjects={};
    for(size_t i=8;i<outdoorNaObjects.size();++i)outdoorNaObjects[i]=nextEyeOfTheStormObjectGuid();
    ++transientObjectsRevision;
    outdoorZoneBuffs(outdoorNaMembers,players,kLocalNaCaptureBuff,kLocalNaCaptureBuff,team==0,team==1);
    LOG_INFO("[LOCAL_OPVP] Halaa taken by team=",int(team));
}
// OPvPCapturePointNA::HandleCustomSpell (a roost's fly spell) and HandleOpenGo (a wagon or a destroyed roost).
// The goober's faction template keeps it to one team; every use flags its user (FlagPlayerPvP).
bool outdoorNaUseObject(LocalRealmPlayer& p,uint64_t guid,std::string& result) {
    const auto at=std::find(outdoorNaObjects.begin(),outdoorNaObjects.end(),guid);
    if(!guid||at==outdoorNaObjects.end()||outdoorNa.controlling>1){result="Object is unavailable";return false;}
    const size_t i=size_t(at-outdoorNaObjects.begin());
    const auto& gos=outdoorNa.controlling==0?kLocalNaAllianceControlObjects:kLocalNaHordeControlObjects;
    const auto& go=gos[i];
    if(p.mapId!=kLocalOutlandMap||p.instanceId||p.dead||p.ghost||distance2(p.x,p.y,p.z,go.x,go.y,go.z)>10.f*10.f){result="Object is out of reach";return false;}
    if(go.faction!=(worldPvpTeam(p)==0?84:83)){result="You can't use that";return false;}
    auto flag=[&]{p.pvpDesired=true;updateWorldPvp(p,true,true);};
    if(i<4) {
        // Player::ActivateTaxiPathTo from the roost's start node to its end node, then ten Halaa Bombs.
        if(p.flight.active||p.transportEntry||p.vehicleGuid||!travel.loaded()||combatActive(p)||(localPlayerControl(p,*content)&(1u|2u))){result="You are busy";return false;}
        const auto* route=travel.directPath(kLocalNaFlightStartNodes[i],kLocalNaFlightEndNodes[i]);
        LocalFlightState flight;
        if(!route||route->cost>p.money||!travel.beginFlight(kLocalNaFlightStartNodes[i],kLocalNaFlightEndNodes[i],flight)){result="The wyvern can't fly";return false;}
        flight.originMap=p.mapId;flight.originX=p.x;flight.originY=p.y;flight.originZ=p.z;flight.originOrientation=p.orientation;
        p.mountSpellId=0;p.money-=route->cost;p.flight=flight;p.attackTarget=0;
        if(p.castingSpellId)clearCast(p,LocalCastStatus::Interrupted);
        flag();
        for(uint32_t n=kLocalNaHalaaBombCount;n&&!addItem(p,*content,kLocalNaHalaaBomb,n);--n){} // the bombs that fit
        LOG_INFO("[LOCAL_OPVP] Halaa wyvern player=",p.guid," roost=",i," path=",route->id);
        result="Wyvern";return true;
    }
    const auto team=outdoorNa.controlling;
    int del=int(i),del2=-1,add=-1,add2=-1;
    if(i<8){del2=int(i-4);add=int(i+4);outdoorNa.wyvern[i-4]=team==1?kLocalNaWyvernNeuAlliance:kLocalNaWyvernNeuHorde;}
    else {add=int(i-8);add2=int(i-4);outdoorNa.wyvern[i-8]=team==1?kLocalNaWyvernAlliance:kLocalNaWyvernHorde;}
    outdoorNaObjects[del]=0;if(del2>=0)outdoorNaObjects[del2]=0;
    outdoorNaObjects[add]=nextEyeOfTheStormObjectGuid();if(add2>=0)outdoorNaObjects[add2]=nextEyeOfTheStormObjectGuid();
    ++transientObjectsRevision;flag();
    LOG_INFO("[LOCAL_OPVP] Halaa ",i<8?"roost destroyed":"roost rebuilt"," by=",p.guid," roost=",i%4);
    result=i<8?"Roost destroyed":"Roost rebuilt";return true;
}
// GraveyardMgr links the outdoor scripts add for a team: Halaa's (FactionTakeOver), Twin Spire's
// (OPvPCapturePointZM_Graveyard::HandleOpenGo) and Crown Guard's (LinkGraveyard). 2: not linked.
uint8_t outdoorGraveyardTeam(uint32_t id) const {
    if(id==kLocalNaGraveyard)return outdoorNa.controlling;
    if(id==kLocalZmGraveyard)return outdoorZm.graveyard==kLocalZmGraveyardStateA?0:outdoorZm.graveyard==kLocalZmGraveyardStateH?1:2;
    if(id==kLocalEpGraveyard)return outdoorEpGraveyardSide;
    return 2;
}
bool tickOutdoorNa(uint32_t diff,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=outdoorNaTown(false);
    std::array<LocalOpvpCapturePointTemplate,1> point{kLocalNaCapturePoint};
    const auto counts=outdoorCount(outdoorNaMembers,point,0,players,changed);
    if(outdoorNa.guardCheckMs<diff) {
        outdoorNa.guardCheckMs=kLocalNaGuardCheckMs;
        if(const auto alive=outdoorNaGuardsAlive();alive!=outdoorNa.guardsAlive) {
            outdoorNa.guardsAlive=alive;
            if(!alive){outdoorNa.capturable=true;outdoorNa.respawnMs=kLocalNaRespawnMs;}else outdoorNa.capturable=false;
            changed=true;
        }
    } else outdoorNa.guardCheckMs-=diff;
    bool valueChanged=false;
    switch(outdoorNa.update(diff,counts[0],counts[1],valueChanged)) {
        case LocalOutdoorPvpNa::Event::TakeOver:outdoorNaTakeOver(outdoorNa.point.state==LocalOpvpState::Alliance?0:1,players);changed=true;break;
        case LocalOutdoorPvpNa::Event::Reset:outdoorNaTakeOver(outdoorNa.controlling,players);changed=true;break;
        case LocalOutdoorPvpNa::Event::LoseTown:outdoorNaTownShown=2;outdoorNaTown(false);LOG_INFO("[LOCAL_OPVP] Halaa's town falls");changed=true;break;
        case LocalOutdoorPvpNa::Event::None:break;
    }
    return changed||valueChanged;
}
// F8 WorldState::HandleExternalEvent(WORLD_STATE_CUSTOM_EVENT_ON_ADALS_SONG_OF_BATTLE) / BuffAdalsSongOfBattle / DispelAdalsSongOfBattle and
// HandlePlayerEnterZone / HandlePlayerLeaveZone for Shattrath City and the Tempest Keep dungeons: A'dal's quest reward row (SMART_ACTION_WORLD_SCRIPT
// 39953) starts a 120 minute timer once, buffs every character of those zones with Song of Battle 39953, and a character entering them later
// is buffed while the timer runs; the aura is dispelled when it ends.
// GERATEN: AC buffs by map (Outland's players of zone 3703, every player of the three dungeon maps); here every character of the four zones.
uint32_t adalSongMs=0;
OutdoorZoneMembers outdoorAdalMembers;
static constexpr std::array<uint32_t,4> kAdalSongZones={3703u,3847u,3849u,3848u};
static constexpr uint32_t kAdalSongSpell=39953u,kAdalSongMs=120u*60u*1000u;
void adalSongStart(uint32_t event,const std::vector<LocalRealmPlayer*>& players) {
    if(event!=kAdalSongSpell||adalSongMs)return;
    adalSongMs=kAdalSongMs;
    for(auto* p:players)if(p&&p->guid&&outdoorInZones(*p,kAdalSongZones))outdoorCastAura(*p,kAdalSongSpell);
    LOG_INFO("[LOCAL_WORLD] Adal's Song of Battle started");
}
bool tickAdalSong(float seconds,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=outdoorZoneMembership(outdoorAdalMembers,kAdalSongZones,players,
        [&](LocalRealmPlayer& p){if(adalSongMs)outdoorCastAura(p,kAdalSongSpell);},
        [&](LocalRealmPlayer& p){if(!adalSongMs)outdoorRemoveAura(p,kAdalSongSpell);});
    if(!adalSongMs)return changed;
    const uint32_t diff=uint32_t(std::min(seconds*1000.f,60000.f));
    if(adalSongMs>diff){adalSongMs-=diff;return changed;}
    adalSongMs=0;
    for(auto* p:players)if(p&&p->guid&&outdoorInZones(*p,kAdalSongZones))outdoorRemoveAura(*p,kAdalSongSpell);
    LOG_INFO("[LOCAL_WORLD] Adal's Song of Battle ended");
    return true;
}
bool tickOutdoorPvp(float seconds,const std::vector<LocalRealmPlayer*>& players) {
    if(!content||!std::isfinite(seconds)||seconds<=0)return false;
    if(!scriptWorldEventRemainingMs.empty())tickScriptWorldEvents(uint32_t(std::min(seconds*1000.f,60000.f))); // 4.1308
    if(!sunsReachStarted)sunsReachInitial(); // 4.1703 WorldState::Load's Sun's Reach events (local_suns_reach.inc)
    bool changed=outdoorZoneMembership(outdoorHpMembers,kLocalHpBuffZones,players,
        [&](LocalRealmPlayer& p){const bool a=worldPvpTeam(p)==0;if(a?outdoorHp.allianceTowers>=3:outdoorHp.hordeTowers>=3)outdoorCastAura(p,a?kLocalHpAllianceBuff:kLocalHpHordeBuff);},
        [&](LocalRealmPlayer& p){outdoorRemoveAura(p,worldPvpTeam(p)==0?kLocalHpAllianceBuff:kLocalHpHordeBuff);});
    changed=outdoorZoneMembership(outdoorTfMembers,kLocalTfBuffZones,players,
        [&](LocalRealmPlayer& p){const auto n=kLocalTfCapturePoints.size();if(worldPvpTeam(p)==0?outdoorTf.allianceTowers>=n:outdoorTf.hordeTowers>=n)outdoorCastAura(p,kLocalTfCaptureBuff);},
        [&](LocalRealmPlayer& p){outdoorRemoveAura(p,kLocalTfCaptureBuff);})||changed;
    changed=outdoorZoneMembership(outdoorZmMembers,kLocalZmBuffZones,players,
        [&](LocalRealmPlayer& p){if(outdoorZm.graveyard==(worldPvpTeam(p)==0?kLocalZmGraveyardStateA:kLocalZmGraveyardStateH))outdoorCastAura(p,kLocalZmCaptureBuff);},
        [&](LocalRealmPlayer& p){outdoorRemoveAura(p,kLocalZmCaptureBuff);outdoorRemoveAura(p,kLocalZmStandardAlliance);outdoorRemoveAura(p,kLocalZmStandardHorde);})||changed;
    changed=outdoorZoneMembership(outdoorEpMembers,kLocalEpBuffZones,players,
        [&](LocalRealmPlayer& p){if(const auto buff=outdoorEp.buffFor(worldPvpTeam(p)))outdoorCastAura(p,buff);},
        [&](LocalRealmPlayer& p){for(const auto spell:worldPvpTeam(p)==0?kLocalEpAllianceBuffs:kLocalEpHordeBuffs)outdoorRemoveAura(p,spell);})||changed;
    changed=outdoorZoneMembership(outdoorSiMembers,kLocalSiBuffZones,players,
        [&](LocalRealmPlayer& p){if(outdoorSi.lastController==worldPvpTeam(p))outdoorCastAura(p,kLocalSiCenarionFavor);},
        [&](LocalRealmPlayer& p){outdoorRemoveAura(p,kLocalSiCenarionFavor);})||changed;
    changed=tickOutdoorSi(players)||changed;
    changed=outdoorZoneMembership(outdoorGhMembers,kLocalGhBuffZones,players,[](LocalRealmPlayer&){},[](LocalRealmPlayer&){})||changed;
    changed=outdoorZoneMembership(outdoorNaMembers,kLocalNaBuffZones,players,
        [&](LocalRealmPlayer& p){if(worldPvpTeam(p)==outdoorNa.controlling)outdoorCastAura(p,kLocalNaCaptureBuff);},
        [&](LocalRealmPlayer& p){outdoorRemoveAura(p,kLocalNaCaptureBuff);})||changed;
    changed=outdoorZmUpkeep(players)||changed;
    changed=tickAdalSong(seconds,players)||changed; // F8
    outdoorTimerMs+=uint32_t(seconds*1000.f);
    if(outdoorTimerMs<=kLocalOpvpUpdateMs)return changed;
    const uint32_t diff=outdoorTimerMs;outdoorTimerMs=0;
    changed=tickOutdoorHp(diff,players)||changed;
    changed=tickOutdoorTf(diff,players)||changed;
    changed=tickOutdoorZm(diff,players)||changed;
    changed=tickOutdoorEp(diff,players)||changed;
    changed=tickOutdoorGh(diff,players)||changed;
    changed=tickOutdoorNa(diff,players)||changed;
    return changed;
}
// The world states a character sees: its zone's, with the slider of the point it stands in.
std::vector<std::pair<uint32_t,uint32_t>> outdoorWorldStates(uint64_t guid) const {
    if(outdoorHpMembers.players.count(guid))return outdoorHp.worldStates(outdoorInsidePoint(outdoorHpMembers,guid));
    if(outdoorTfMembers.players.count(guid))return outdoorTf.worldStates(outdoorInsidePoint(outdoorTfMembers,guid));
    if(outdoorZmMembers.players.count(guid))return outdoorZm.worldStates(outdoorInsidePoint(outdoorZmMembers,guid));
    if(outdoorEpMembers.players.count(guid))return outdoorEp.worldStates(outdoorInsidePoint(outdoorEpMembers,guid));
    if(outdoorSiMembers.players.count(guid))return outdoorSi.worldStates();
    if(outdoorGhMembers.players.count(guid))return outdoorGh.worldStates(outdoorInsidePoint(outdoorGhMembers,guid)==0);
    if(outdoorNaMembers.players.count(guid))return outdoorNa.worldStates(outdoorInsidePoint(outdoorNaMembers,guid)==0);
    return {};
}
