// Inside LocalGameplay::Impl. 4.926 the open world's PvP state of AzerothCore 4e80596 (Player::UpdateZone,
// UpdateArea, UpdatePvPState, UpdatePvP, UpdatePvPFlag, WorldSession::HandleTogglePvP, Unit::_IsValidAttackTarget's
// PvP case) on a normal (PvE) realm: only the other team's capitals and the battlegrounds are a hostile area.
std::unordered_map<uint64_t,uint32_t> worldPvpMaps; // the map each character was last seen on (a worldport)
static constexpr uint64_t kWorldPvpTimerMs=300000; // pvpInfo.EndTimer + 300 (+ 5 for the flag's own grace)
static uint8_t worldPvpTeam(const LocalRealmPlayer& p) {
    return p.race&&p.race<=32&&((1u<<(p.race-1))&kLocalRaceMaskAlliance)?0:1;
}
std::pair<uint32_t,uint32_t> worldPvpArea(const LocalRealmPlayer& p) const {
    const auto at=playerAreas.find(p.guid);
    return at==playerAreas.end()?std::pair<uint32_t,uint32_t>{0,0}:at->second;
}
// Unit::IsInSanctuary: UNIT_BYTE2_FLAG_SANCTUARY from the area (AreaTableEntry::IsSanctuary).
bool worldPvpSanctuary(const LocalRealmPlayer& p) const {return localSanctuaryArea(p.mapId,worldPvpArea(p).second);}
// pvpInfo.IsHostile: AREATEAM_ALLY / _HORDE capitals of the other team (AREA_FLAG_CAPITAL on a PvE realm) and a
// battleground (AREATEAM_NONE with InBattleground).
bool worldPvpHostileArea(const LocalRealmPlayer& p) const {
    if(pvpMap(p.mapId))return true;
    // Player::HasPvPForcingQuest: a QUEST_FLAGS_FLAGS_PVP quest in the log makes every area hostile.
    if(std::any_of(p.quests.begin(),p.quests.end(),[](const LocalQuestProgress& q){return localQuestFlags(q.id)&kLocalQuestFlagPvp;}))return true;
    const auto team=localCapitalTeam(worldPvpArea(p).first);
    return team&&team!=(worldPvpTeam(p)?4:2);
}
// Player::UpdatePvP: an override (or a clear) sets IsPvP at once without a timer; otherwise the timer restarts.
void updateWorldPvp(LocalRealmPlayer& p,bool state,bool override=false) {
    if(!state||override){p.pvpActive=state;p.pvpEndMs=0;}
    else {p.pvpActive=true;p.pvpEndMs=authorityClockMs;}
}
// Unit::_IsValidAttackTarget between two characters outside a battleground, a duel and an arena: hostile
// factions (Unit::IsHostileTo), neither in a sanctuary, and the target flagged (target->IsPvP()).
bool worldPvpEnemy(const LocalRealmPlayer& source,const LocalRealmPlayer& target) const {
    if(source.guid==target.guid||!source.guid||!target.guid||source.mapId!=target.mapId||source.instanceId!=target.instanceId)return false;
    if(pvpMap(source.mapId)||pvpRelation(source,target)!=LocalPvpRelation::Unrelated)return false;
    if(worldPvpSanctuary(source)||worldPvpSanctuary(target))return false;
    // Unit::GetReactionTo: the same raid is friendly, then both FFA hostile whatever their team.
    if(const auto party=partyOf(source.guid);party&&party==partyOf(target.guid))return false;
    if(source.ffaPvp&&target.ffaPvp)return true;
    if(worldPvpTeam(source)==worldPvpTeam(target)||friendlyPlayer(source,target,true))return false;
    return target.pvpActive;
}
// Unit::Attack / SetInCombatWith: a character engaging another outside a duel - Player::UpdatePvP(true).
void worldPvpEngaged(LocalRealmPlayer& source,const LocalRealmPlayer& target) {
    // AURA_INTERRUPT_FLAG_ENTER_PVP_COMBAT: Idle and Inactive leave the attacker.
    if(!duelPair(source.guid,target.guid)&&source.guid!=target.guid){source.afkIdleMs=0;source.afkInactiveMs=0;}
    if(duelPair(source.guid,target.guid)||pvpMap(source.mapId))return;
    updateWorldPvp(source,true);
    // Unit::SetContestedPvP: with a contested guard (FACTION_TEMPLATE_FLAG_ATTACK_PVP_ACTIVE_PLAYERS) alive within
    // MAX_AGGRO_RADIUS (45 yards), PLAYER_FLAGS_CONTESTED_PVP for 30 s.
    if(source.guid!=target.guid)for(const auto& g:npcs){
        if(g.dead||!g.health||g.mapId!=source.mapId||g.instanceId!=source.instanceId||g.npcHidden||g.npcDespawned)continue;
        const auto* t=definition(factions,npcFaction(g));
        if(!t||!(t->flags&0x1000u)||distance2(g.x,g.y,g.z,source.x,source.y,source.z)>45.f*45.f)continue;
        source.contestedPvpMs=30000;break;
    }
}
// Spell::DoSpellHitOnUnit: a spell landing on a flagged character flags its caster (Player::UpdatePvP(true)).
void worldPvpAssisted(LocalRealmPlayer& caster,const LocalRealmPlayer& target) {
    if(caster.guid==target.guid||!target.pvpActive||pvpMap(caster.mapId)||duelPair(caster.guid,target.guid))return;
    updateWorldPvp(caster,true);
}
// WorldSession::HandleTogglePvP: one byte sets PLAYER_FLAGS_IN_PVP, none toggles it; the wish flags at once,
// its loss outside a hostile area starts the five minutes.
void toggleWorldPvp(LocalRealmPlayer& p,uint32_t mode) {
    p.pvpDesired=mode==0?!p.pvpDesired:mode==2;
    if(p.pvpDesired)updateWorldPvp(p,true,true);
    else if(!worldPvpHostileArea(p)&&p.pvpActive)updateWorldPvp(p,true,false);
    LOG_INFO("[LOCAL_PVP] toggle player=",p.guid," desired=",p.pvpDesired?1:0," active=",p.pvpActive?1:0);
}
// Each tick: the login's flag (HandlePlayerLogin: IN_PVP -> UpdatePvP(true, true)), a worldport into a friendly
// area (UpdatePvP(false, false) without the wish), UpdatePvPState and UpdatePvPFlag.
bool tickWorldPvp(const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    for(auto* p:players) {
        if(!p||!p->guid)continue;
        const bool before=p->pvpActive;const auto beforeEnd=p->pvpEndMs;
        // Player::UpdateArea / UpdateFFAPvPState: in an AREA_FLAG_ARENA area outside a sanctuary.
        const bool ffa=!pvpMap(p->mapId)&&localFfaPvpArea(worldPvpArea(*p).second)&&!worldPvpSanctuary(*p);
        if(ffa!=p->ffaPvp){p->ffaPvp=ffa;changed=true;LOG_INFO("[LOCAL_PVP] player=",p->guid," ffa=",ffa?1:0);}
        const bool hostile=worldPvpHostileArea(*p);
        const auto seen=worldPvpMaps.find(p->guid);
        if(seen==worldPvpMaps.end()&&p->pvpDesired&&!p->pvpActive)updateWorldPvp(*p,true,true); // the character's first tick: its login
        if(seen!=worldPvpMaps.end()&&seen->second!=p->mapId&&!hostile&&p->pvpActive&&!p->pvpDesired)updateWorldPvp(*p,false);
        worldPvpMaps[p->guid]=p->mapId;
        if(hostile) {
            if(!p->flight.active&&(!p->pvpActive||p->pvpEndMs))updateWorldPvp(*p,true,true);
        } else if(p->pvpActive&&!p->pvpDesired&&!p->pvpEndMs)p->pvpEndMs=authorityClockMs; // start toggle-off
        if(p->pvpActive&&p->pvpEndMs&&!hostile&&authorityClockMs>=p->pvpEndMs+kWorldPvpTimerMs+5000)updateWorldPvp(*p,false);
        if(before!=p->pvpActive||bool(beforeEnd)!=bool(p->pvpEndMs)) {
            changed=true;
            LOG_INFO("[LOCAL_PVP] player=",p->guid," active=",p->pvpActive?1:0," timer=",p->pvpEndMs?1:0);
        }
    }
    if(worldPvpMaps.size()>4096)worldPvpMaps.clear();
    return changed;
}
