// 2.40: creature gossip on the authority (Player::PrepareGossipMenu /
// SendPreparedGossip / OnGossipSelect, ConditionMgr for the gossip
// conditions, SmartAI's GOSSIP_HELLO / GOSSIP_SELECT and the gossip actions).
// Included inside LocalGameplay::Impl after local_npc_smart_motion.inc.
// ------------------------------------------------------------- gossip tables
struct GossipMenuEntry { bool found=false; LocalGossipMenu menu; };
std::map<uint32_t,std::shared_ptr<const GossipMenuEntry>> gossipMenuCache;
std::map<uint32_t,std::shared_ptr<const LocalGossipText>> gossipTextCache;
/// The game events the realm reports active (CONDITION_ACTIVE_EVENT).
std::vector<uint32_t> activeWorldEvents;
std::vector<std::pair<uint64_t,uint32_t>> lfgDungeons; // 4.1821 (character, its LFG group dungeon), sorted
/// 4.1677 Map::_toggledSpawnGroupIds of the SPAWNGROUP_FLAG_MANUAL_SPAWN groups: the groups SMART_ACTION_SPAWN_SPAWNGROUP
/// made active (DESPAWN_SPAWNGROUP clears them again); runtime state only, as the reference's.
std::set<uint32_t> activeSpawnGroups;
// 2.68: world event transitions not yet delivered to SmartAI
// (GameEventMgr::RunSmartAIScripts: sOnGameEvent(activate, id)); the first
// state after start-up delivers nothing.
std::vector<std::pair<uint32_t,bool>> pendingWorldEventChanges;
bool worldEventsKnown=false;
uint32_t gossipRevision=0;
/// A gossip menu by id: the content's own table (tests), else the catalog;
/// an unknown id caches as absent so the disk is asked once.
const LocalGossipMenu* gossipMenu(uint32_t menuId) {
    auto it=gossipMenuCache.find(menuId);
    if(it!=gossipMenuCache.end())return it->second->found?&it->second->menu:nullptr;
    if(gossipMenuCache.size()>=512)gossipMenuCache.clear();
    GossipMenuEntry entry;
    if(content) {
        const auto own=content->gossipMenus.find(menuId);
        if(own!=content->gossipMenus.end()){entry.menu=own->second;entry.found=true;}
        else if(content->catalog){std::string error;entry.found=content->catalog->gossipMenu(menuId,entry.menu,error);if(!entry.found&&!error.empty())LOG_WARNING("[LOCAL_GOSSIP] menu ",menuId,": ",error);}
    }
    if(!entry.found)entry.menu={};
    entry.menu.id=menuId;
    auto stored=std::make_shared<const GossipMenuEntry>(std::move(entry));
    gossipMenuCache.emplace(menuId,stored);
    return stored->found?&stored->menu:nullptr;
}
const LocalGossipText* gossipText(uint32_t textId) {
    if(!textId||textId==kLocalGossipDefaultText)return nullptr;
    auto it=gossipTextCache.find(textId);
    if(it!=gossipTextCache.end())return it->second->id?it->second.get():nullptr;
    if(gossipTextCache.size()>=512)gossipTextCache.clear();
    LocalGossipText text;bool found=false;
    if(content) {
        const auto own=content->gossipTexts.find(textId);
        if(own!=content->gossipTexts.end()){text=own->second;found=true;}
        else if(content->catalog){std::string error;found=content->catalog->gossipText(textId,text,error);if(!found&&!error.empty())LOG_WARNING("[LOCAL_GOSSIP] text ",textId,": ",error);}
    }
    if(!found)text={};else text.id=textId;
    auto stored=std::make_shared<const LocalGossipText>(std::move(text));
    gossipTextCache.emplace(textId,stored);
    return found?stored.get():nullptr;
}
bool gossipOwner(uint32_t entry,LocalGossipOwner& out) const {
    out={};
    if(!content)return false;
    const auto own=content->gossipOwners.find(entry);
    if(own!=content->gossipOwners.end()){out=own->second;return true;}
    return content->catalog&&content->catalog->gossipOwner(entry,out);
}
/// creature_template.npcflag as the reference reads it: the gossip table's
/// full flags when it carries the creature, else the service transcription.
uint32_t npcBaseFlags(const LocalNpcDefinition& d) const {
    LocalGossipOwner owner;
    if(gossipOwner(d.id,owner)&&owner.npcFlags)return owner.npcFlags;
    return localEffectiveNpcFlags(d);
}
/// Creature::GetGossipMenuId: the script's override, else the template's.
uint32_t npcGossipMenuId(const LocalRealmNpc& n) const {
    if(n.npcGossipMenuOverridden)return n.npcGossipMenuOverride;
    LocalGossipOwner owner;return gossipOwner(n.entry,owner)?owner.menuId:0u;
}
// ------------------------------------------------------------- conditions
static bool gossipCompare(uint32_t value,uint32_t reference,uint32_t comparison) {
    switch(comparison){case 0:return value==reference;case 1:return value>reference;case 2:return value<reference;case 3:return value>=reference;case 4:return value<=reference;default:return false;}
}
// the SPELL_AURA_DUMMY equip and set spells the realm holds as worn-item markers (Player::ApplyEquipSpell /
// the ItemSet.dbc bonus at its threshold): the Twilight Trappings set (492, three pieces) 24746, the Twilight Cultist
// Medallion of Station (20422) 24748 and Ring of Lordship (20451) 24782 - the Wind Stones' gossip conditions.
struct LocalWornMarkerAura { uint32_t spell, item, set, threshold; };
// and the Argent Dawn Commission (12846, on-equip 17670: a permanent self SPELL_AURA_DUMMY) - the loot condition of the
// Scourgestones and the Argent Dawn Valor Tokens (conditions CONDITION_AURA 17670 on creature_loot_template).
static constexpr LocalWornMarkerAura kLocalWornMarkerAuras[]={{24746,0,492,3},{24748,20422,0,1},{24782,20451,0,1},{17670,12846,0,1}};
static bool localWornMarkerAura(const LocalRealmPlayer& p,uint32_t spellId) {
    for(const auto& m:kLocalWornMarkerAuras) {
        if(m.spell!=spellId)continue;
        uint32_t worn=0;
        for(const auto id:p.equipment) {
            if(!id)continue;
            if(m.item&&id==m.item)++worn;
            else if(m.set)for(const auto& row:kLocalItemSetItems)if(row.item==id&&row.set==m.set){++worn;break;}
        }
        return worn>=m.threshold;
    }
    return false;
}
static bool localPlayerHasAura(const LocalRealmPlayer& p,uint32_t spellId) {
    if(!spellId)return false;
    if(localWornMarkerAura(p,spellId))return true; // 4.1408
    for(const auto& a:p.statAuras)if(a.spellId==spellId)return true;
    for(const auto& a:p.harmfulAuras)if(a.spellId==spellId)return true;
    for(const auto& a:p.healingAuras)if(a.spellId==spellId)return true;
    for(const auto& a:p.areaAuras)if(a.spellId==spellId)return true;
    // 2.79: the Tricked or Treated marker.
    if(spellId==kLocalTrickedOrTreatedSpell&&p.trickedOrTreatedMs)return true;
    return p.formSpellId==spellId||p.mountSpellId==spellId;
}
static uint32_t localPlayerItemCount(const LocalRealmPlayer& p,uint32_t itemId,bool bank) {
    uint64_t count=0;
    for(const auto& s:p.inventory)if(s.itemId==itemId)count+=s.count;
    if(bank)localForEachBankStack(p,[&](const LocalItemStack& s){if(s.itemId==itemId)count+=s.count;}); // 4.1006
    return uint32_t(std::min<uint64_t>(count,UINT32_MAX));
}
/// 4.1253 the Argent Tournament's player auras: Lance Equipped (62853: an Argent, Alliance, Horde or Ebon Cavalry lance
/// worn - the item's on-equip aura), On Tournament Mount (63034: riding a mount of the tournament charger kit, Vehicle 349 -
/// its creature_template_spell aura on the rider) and the Bested auras a duelist's victory leaves (64805-64816).
bool tournamentPlayerAura(const LocalRealmPlayer& p,uint32_t spell) const {
    if(spell==62853)return std::any_of(p.equipment.begin(),p.equipment.end(),[](uint32_t i){return i==45765||i==46069||i==46070||i==46106;});
    if(spell==63034)return p.vehicleGuid&&p.vehicleId==349;
    if(spell>=64805&&spell<=64816)return tournamentAura(p.guid,spell);
    return false;
}
/// 4.1443 SPELL_EFFECT_APPLY_AREA_AURA_PET: the share of a creature's aura its owner holds (UnitAura::FillTargetMap pushes
/// GetCharmerOrOwner within the effect's radius) - a living creature the character summoned (TempSummon's summoner, the
/// realm's owner) holding the aura within that radius on the same map.
bool ownerAreaAuraHeld(const LocalRealmPlayer& p,uint32_t spell) const {
    if(!spell||!content)return false;
    const auto* d=content->spell(spell);
    if(!d||d->npcOwnerAreaAuraRadius<=0.f)return false;
    for(const auto& n:npcs) {
        if(n.npcSummoner!=p.guid||n.dead||n.npcDespawned||n.npcUnsummoned||n.mapId!=p.mapId||n.instanceId!=p.instanceId)continue;
        if(distance2(p.x,p.y,p.z,n.x,n.y,n.z)>d->npcOwnerAreaAuraRadius*d->npcOwnerAreaAuraRadius)continue;
        for(const auto& b:n.npcBuffs)if(b.spellId==spell&&(b.remainingMs||b.indefinite))return true;
    }
    return false;
}
/// ConditionMgr::IsPlayerMeetingCondition for the types the catalog carries.
bool gossipConditionHolds(const LocalRealmPlayer& p,const LocalRealmNpc& n,const LocalGossipCondition& c) const {
    (void)n;return gossipConditionHolds(p,c);
}
/// 3.07: the player conditions alone (an object row's invoker).
bool gossipConditionHolds(const LocalRealmPlayer& p,const LocalGossipCondition& c) const {
    bool result=false;
    const auto* progress=localQuestProgress(p,c.value1);
    const bool rewarded=std::binary_search(p.completedQuestIds.begin(),p.completedQuestIds.end(),c.value1)||(progress&&progress->status==LocalQuestStatus::Rewarded);
    switch(c.type) {
        case 1:result=localPlayerHasAura(p,c.value1)||wintergraspHasRank(p,c.value1)||tournamentPlayerAura(p,c.value1)||ownerAreaAuraHeld(p,c.value1)||brewfestAuraHeld(p,c.value1);break; // 4.1549 the Brewfest ram and relay debuff; // 4.953 the war's rank; 4.1443
        case 2:result=localPlayerItemCount(p,c.value1,c.value3!=0)>=std::max<uint32_t>(1,c.value2);break;
        case 3:result=std::find(p.equipment.begin(),p.equipment.end(),c.value1)!=p.equipment.end()&&c.value1;break;
        case 5:result=(c.value2&(1u<<localReputationRank(p,c.value1)))!=0;break;
        case 6:{const bool alliance=p.race==1||p.race==3||p.race==4||p.race==7||p.race==11;result=c.value1==469?alliance:c.value1==67?!alliance:false;break;}
        case 7:result=std::any_of(p.professions.begin(),p.professions.end(),[&](const auto& s){return s.skillId==c.value1&&s.current>=c.value2;});break;
        case 8:result=rewarded;break;
        case 9:result=progress&&progress->status==LocalQuestStatus::Active;break;
        case 12:result=std::find(activeWorldEvents.begin(),activeWorldEvents.end(),c.value1)!=activeWorldEvents.end();break;
        case 14:result=!progress&&!rewarded;break;
        case 15:result=p.classId>=1&&p.classId<=32&&(c.value1&(1u<<(p.classId-1)));break;
        case 16:result=p.race>=1&&p.race<=32&&(c.value1&(1u<<(p.race-1)));break;
        case 20:result=p.gender==c.value1;break;
        case 25:result=std::find(p.knownSpells.begin(),p.knownSpells.end(),c.value1)!=p.knownSpells.end();break;
        case 27:result=gossipCompare(p.level,c.value1,c.value2);break;
        case 28:result=progress&&progress->status==LocalQuestStatus::Complete;break;
        // CONDITION_OBJECT_ENTRY_GUID of a player (TYPEID_PLAYER, any entry and guid).
        case 31:result=c.value1==4&&!c.value2&&!c.value3;break;
        case 29:{const float range=float(std::min<uint32_t>(c.value2,1000));const bool alive=c.value3==0;
            result=std::any_of(npcs.begin(),npcs.end(),[&](const auto& m){return m.entry==c.value1&&m.mapId==p.mapId&&m.instanceId==p.instanceId&&m.dead!=alive&&!m.npcUnsummoned&&distance2(p,m)<=range*range;});break;}
        // CONDITION_INSTANCE_INFO with INSTANCE_INFO_BOSS_STATE (value3 2): the player's instance's boss value1 in state
        // value2 (InstanceScript::GetBossState) - the Karazhan / Black Temple teleport options after their bosses.
        // P16 or INSTANCE_INFO_DATA (value3 0): InstanceScript::GetData(value1) == value2 for a type the realm tracks (instanceDataValue).
        case 13:result=p.instanceId&&(c.value3==2?bossState(p.instanceId,c.value1)==c.value2:
            c.value3==0&&localInstanceDataType(p.mapId,c.value1)&&instanceDataValue(p.instanceId,p.mapId,c.value1)==c.value2);break;
        // CONDITION_NEAR_GAMEOBJECT (30): GetClosestGameObjectWithEntry(object, value1, value2) - a placed object of that
        // entry within value2 yd on the character's map; value3 1 needs it GO_STATE_READY, 2 any other state. Only the objects
        // the realm summons are searched (transientObjects: an item use's or a script's object - the Ectoplasmic Distiller
        // 181057 of Hunting for Ectoplasm), not the catalog's static spawns (deviation; no loot condition names one).
        case 30:{const float range=float(std::min<uint32_t>(c.value2,1000));
            result=std::any_of(transientObjects.begin(),transientObjects.end(),[&](const LocalTransientObject& o){
                if(o.entry!=c.value1||o.mapId!=p.mapId||o.instanceId!=p.instanceId)return false;
                const float dx=o.x-p.x,dy=o.y-p.y,dz=o.z-p.z;if(dx*dx+dy*dy+dz*dz>range*range)return false;
                const uint8_t state=o.goState==255?1:o.goState; // GO_STATE_READY 1 unless a script set another
                return c.value3==0||(c.value3==1&&state==1)||(c.value3==2&&state!=1);});break;}
        // CONDITION_MAPID (22): WorldObject::GetMapId == value1 (the generator admits it on a script spell focus's invoker).
        case 22:result=p.mapId==c.value1;break;
        // CONDITION_ZONEID (4) / CONDITION_AREAID (23) of a player: Player::GetZoneId / GetAreaId - the zone and area the
        // character's client reports (setPlayerArea, CMSG_ZONEUPDATE); not reported yet: not met.
        case 4:case 23:{const auto at=playerAreas.find(p.guid);
            result=at!=playerAreas.end()&&(c.type==4?at->second.first:at->second.second)==c.value1&&c.value1;break;}
        case 47:{uint32_t state=0;
            if(rewarded)state|=64;else if(!progress)state|=1;else if(progress->status==LocalQuestStatus::Complete)state|=2;else state|=8;
            result=(c.value2&state)!=0;break;}
        default:result=false;break;
    }
    return c.negative?!result:result;
}
/// ConditionMgr::IsObjectMeetToConditions: the conditions of one else group
/// must all hold; any else group holding satisfies the list; an empty list holds.
bool gossipConditionsHold(const LocalRealmPlayer& p,const LocalRealmNpc& n,const std::vector<LocalGossipCondition>& list) const {
    if(list.empty())return true;
    std::array<uint8_t,256> seen{},failed{};
    for(const auto& c:list){seen[c.elseGroup]=1;if(!gossipConditionHolds(p,n,c))failed[c.elseGroup]=1;}
    for(size_t g=0;g<seen.size();++g)if(seen[g]&&!failed[g])return true;
    return false;
}
// ------------------------------------------------------------- the page
void gossipTouch(LocalRealmPlayer& p){p.gossip.revision=++gossipRevision;}
/// 2.89 GOSSIP_OPTION_LEARNDUALSPEC / DUALSPEC_INFO (PlayerGossip.cpp): shown
/// while the character has one specialization, the creature can reset its
/// talents (Creature::CanResetTalents: its class trainer, level 10) and the
/// level reaches CONFIG_MIN_DUALSPEC_LEVEL; only with the client's own 63680 /
/// 63624 rows imported.
bool gossipDualSpecOffered(const LocalRealmPlayer& p,const LocalRealmNpc& n) const {
    return content&&content->dualSpec.ready&&p.talentGroupCount==1&&n.classTrainer&&n.trainerClass==p.classId&&
        p.level>=10&&p.level>=content->dualSpec.minimumLevel;
}
void gossipClose(LocalRealmPlayer& p) {
    if(!p.gossip.open()&&p.gossip.options.empty()&&!p.gossip.offeredQuestId)return;
    p.gossip=LocalGossipState{};gossipTouch(p);
}
/// Player::PrepareGossipMenu(source, menuId, showQuests): the options of the
/// menu (menu 0's when the creature's own default menu has none) that pass
/// their conditions, the creature's npcflag and the type's own rule; the
/// quest list flag when asked and the creature gives quests.
void gossipPrepare(LocalRealmPlayer& p,const LocalRealmNpc& n,uint32_t menuId,bool showQuests) {
    p.gossip.npcGuid=n.guid;p.gossip.menuId=menuId;p.gossip.options.clear();p.gossip.offeredQuestId=0;p.gossip.questMenu=false;
    const uint32_t npcflags=npcEffectiveFlags(n);
    const LocalGossipMenu* menu=gossipMenu(menuId);
    if((!menu||menu->options.empty())&&menuId==npcGossipMenuId(n))menu=gossipMenu(0);
    if(showQuests&&n.questGiver)p.gossip.questMenu=true;
    if(!menu)return;
    for(const auto& o:menu->options) {
        if(p.gossip.options.size()>=kLocalMaxGossipOptions)break;
        if(!gossipConditionsHold(p,n,o.conditions))continue;
        if(!(o.npcFlag&npcflags))continue;
        bool canTalk=true;
        switch(o.type) {
            case 1:break;                                                   // GOSSIP
            case 2:canTalk=false;break;                                     // QUESTGIVER: the quest list, never an option
            case 3:canTalk=n.vendor;break;                                  // VENDOR: an empty stock shows nothing
            case 4:canTalk=n.flightMaster;break;                            // TAXIVENDOR
            case 5:canTalk=(n.classTrainer&&n.trainerClass)||(n.professionTrainer&&n.trainerSkill);break; // TRAINER
            case 8:canTalk=n.innkeeper;break;                               // INNKEEPER
            case 9:canTalk=n.banker;break;                                  // BANKER
            case 10:canTalk=n.petitioner;break;                             // PETITIONER (4.962)
            case 13:canTalk=n.auctioneer;break;                             // AUCTIONEER
            case 14:canTalk=p.classId==3;break;                             // STABLEPET: hunters
            case 16:canTalk=n.classTrainer&&n.trainerClass==p.classId;break;// UNLEARNTALENTS: CanResetTalents
            case 18:                                                        // LEARNDUALSPEC
            case 20:canTalk=gossipDualSpecOffered(p,n);break;               // DUALSPEC_INFO
            case 19:canTalk=outdoorGossipOffered(p,n);break;                // OUTDOORPVP (4.929 OutdoorPvP::CanTalkTo)
            default:canTalk=false;break;
        }
        if(!canTalk)continue;
        LocalGossipShownOption shown;shown.id=o.id;shown.icon=o.icon;shown.type=o.type;shown.actionMenuId=o.actionMenuId;shown.boxMoney=o.boxMoney;shown.text=o.text;shown.boxText=o.boxText;
        p.gossip.options.push_back(std::move(shown));
    }
}
/// Player::GetGossipTextId(menuId): the last gossip_menu text whose
/// conditions hold, else DEFAULT_GOSSIP_MESSAGE.
uint32_t gossipTextId(const LocalRealmPlayer& p,const LocalRealmNpc& n,uint32_t menuId) {
    uint32_t textId=kLocalGossipDefaultText;
    if(!menuId)return textId;
    const auto* menu=gossipMenu(menuId);if(!menu)return textId;
    for(const auto& t:menu->texts)if(gossipConditionsHold(p,n,t.conditions))textId=t.textId;
    return textId;
}
/// Player::SendPreparedGossip: a creature without UNIT_NPC_FLAG_GOSSIP whose
/// quest list is not empty shows the quest list; otherwise the menu's text.
void gossipSend(LocalRealmPlayer& p,const LocalRealmNpc& n) {
    const uint32_t npcflags=npcEffectiveFlags(n);
    if(!(npcflags&0x1u)&&p.gossip.questMenu){p.gossip.options.clear();p.gossip.textId=kLocalGossipDefaultText;gossipTouch(p);return;}
    p.gossip.textId=gossipTextId(p,n,p.gossip.menuId);
    if(!(npcflags&0x1u))p.gossip.questMenu=false;
    gossipTouch(p);
}
/// WorldSession::HandleGossipHelloOpcode: the default menu with the quests,
/// sent, then SmartAI's GOSSIP_HELLO rows (SEND_GOSSIP_MENU replaces the
/// page, CLOSE_GOSSIP ends it).
/// 4.1796 npc_innkeeper's OnGossipHello (local_innkeeper_script.hpp): its own page, the event option first.
void innkeeperGossipHello(LocalRealmPlayer& p,const LocalRealmNpc& n) {
    p.gossip.npcGuid=n.guid;p.gossip.menuId=kLocalInnkeeperMenu;p.gossip.options.clear();p.gossip.offeredQuestId=0;
    const auto add=[&](uint32_t menu,uint16_t id){
        if(const auto* m=gossipMenu(menu))for(const auto& o:m->options)if(o.id==id) {
            LocalGossipShownOption shown;shown.id=o.id;shown.icon=o.icon;shown.type=o.type;shown.text=o.text;
            p.gossip.options.push_back(std::move(shown));
        }
    };
    if(std::binary_search(activeWorldEvents.begin(),activeWorldEvents.end(),kLocalInnkeeperHallowsEndEvent)&&
       !p.trickedOrTreatedMs)add(kLocalInnkeeperEventMenu,0);                // !HasAura(SPELL_TRICKED_OR_TREATED)
    const uint32_t flags=npcEffectiveFlags(n);
    p.gossip.questMenu=n.questGiver;                                   // PrepareQuestMenu
    if(flags&0x80u)add(kLocalInnkeeperMenu,2);                         // IsVendor: GOSSIP_ACTION_TRADE
    if(flags&kLocalNpcFlagInnkeeper)add(kLocalInnkeeperMenu,1);        // IsInnkeeper: GOSSIP_ACTION_INN
    p.gossip.textId=gossipTextId(p,n,npcGossipMenuId(n));              // Player::GetGossipTextId(creature)
    gossipTouch(p);
}
/// 4.1796 npc_innkeeper's OnGossipSelect of "Trick or Treat!": Tricked or Treated on the character, then Trick or Treat.
void innkeeperTrickOrTreat(LocalRealmPlayer& p,const LocalRealmNpc& n) {
    if(!std::binary_search(activeWorldEvents.begin(),activeWorldEvents.end(),kLocalInnkeeperHallowsEndEvent)||p.trickedOrTreatedMs)return;
    trickOrTreat(p,kLocalTrickOrTreatSpell);
    LOG_INFO("[LOCAL_GOSSIP] npc_innkeeper trick or treat player=",p.guid," npc=",n.guid);
}
void gossipHello(LocalRealmPlayer& p,LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
    if(localInnkeeperScript(n.entry)){innkeeperGossipHello(p,n);return;} // 4.1796 npc_innkeeper
    if(creatureAIGossipHello(n,p.guid,players)) { // 4.1267 CreatureScript::OnGossipHello
        LOG_INFO("[LOCAL_GOSSIP] hello player=",p.guid," npc=",n.guid," entry=",n.entry," script menu=",p.gossip.menuId," text=",p.gossip.textId," options=",p.gossip.options.size());
        return;
    }
    gossipPrepare(p,n,npcGossipMenuId(n),true);
    gossipSend(p,n);
    LOG_INFO("[LOCAL_GOSSIP] hello player=",p.guid," npc=",n.guid," entry=",n.entry," menu=",p.gossip.menuId," text=",p.gossip.textId," options=",p.gossip.options.size()," quests=",p.gossip.questMenu);
    smartFireEvents(n,kLocalSmartEventGossipHello,p.guid,players);
}
/// HandleGossipSelectOptionOpcode: SmartAI's GOSSIP_SELECT rows first
/// (sGossipSelect), then Player::OnGossipSelect unless the rows closed or
/// replaced the page: the action menu, the quest list, the box price.
bool gossipSelect(LocalRealmPlayer& p,LocalRealmNpc& n,uint32_t menuId,uint32_t optionId,
                  const std::vector<LocalRealmPlayer*>& players,std::string& error,
                  const LocalGameObject* gameObject=nullptr,uint32_t instanceId=0) {
    if(!p.gossip.open()||p.gossip.npcGuid!=n.guid){error="No conversation with this character";return false;}
    if(p.gossip.menuId!=menuId){error="That menu is no longer shown";return false;}
    const auto it=std::find_if(p.gossip.options.begin(),p.gossip.options.end(),[&](const auto& o){return o.id==optionId;});
    if(it==p.gossip.options.end()){error="That option is not offered";return false;}
    const LocalGossipShownOption option=*it;
    if(p.money<option.boxMoney){error="Not enough money";gossipClose(p);return false;}
    if(option.type==18) {
        if(!gossipDualSpecOffered(p,n)){error="Dual Talent Specialization is not available";return false;}
        const auto missing=std::count_if(content->dualSpec.taughtSpells.begin(),content->dualSpec.taughtSpells.end(),[&](uint32_t id){
            return std::find(p.knownSpells.begin(),p.knownSpells.end(),id)==p.knownSpells.end();});
        if(p.knownSpells.size()+size_t(missing)>LocalGameplay::MaxSpells){error="Your spellbook is full";return false;}
    }
    // npc_innkeeper's OnGossipSelect: CloseGossipMenuFor, then its event option's casts; the goods and the inn
    // open as their option types do.
    if(!gameObject&&localInnkeeperScript(n.entry)&&menuId==kLocalInnkeeperMenu) {
        if(option.type==1&&option.id==0){gossipClose(p);innkeeperTrickOrTreat(p,n);return true;}
        if(option.type!=3&&option.type!=8){gossipClose(p);return true;}
        return true;
    }
    const uint32_t revisionBefore=p.gossip.revision;
    if(gameObject)goSmartGossipSelect(instanceId,*gameObject,p,menuId,optionId,players,n.guid);
    else {
        smartFireEvents(n,kLocalSmartEventGossipSelect,p.guid,players,menuId,optionId);
        if(auto* again=npc(n.guid))creatureAIGossipSelect(*again,p.guid,menuId,optionId,players); // 4.1181 CreatureAI::sGossipSelect
    }
    LOG_INFO("[LOCAL_GOSSIP] select player=",p.guid," npc=",n.guid," menu=",menuId," option=",optionId," type=",int(option.type));
    // P15 npc_stable_master::sGossipSelect (local_stable_master_script.hpp), after the SmartAI's rows: an option of the lost
    // companion menu - the character's Teach spell (LEARN_SPELL of the companion's summon spell; one already known or a full
    // book keeps nothing, Player::learnSpell) - then SendCloseGossip.
    if(!gameObject&&localStableMasterScript(n.entry)&&menuId==kLocalStableMasterLostMenu&&optionId<std::size(kLocalStableMasterCompanions)) {
        const uint32_t companion=kLocalStableMasterCompanions[optionId];
        if(std::find(p.knownSpells.begin(),p.knownSpells.end(),companion)==p.knownSpells.end()&&p.knownSpells.size()<LocalGameplay::MaxSpells&&
           content->spell(companion)) {
            p.knownSpells.push_back(companion);
            LOG_INFO("[LOCAL_GOSSIP] npc_stable_master teaches player=",p.guid," spell=",companion);
        }
        gossipClose(p);
        return true;
    }
    // OnGossipSelect: "if not same, then something funky is going on".
    if(p.gossip.open()&&p.gossip.npcGuid==n.guid&&p.gossip.menuId==menuId&&p.gossip.revision==revisionBefore) {
        switch(option.type) {
            case 1:                                                         // GOSSIP: the action menu
                // npc_wg_demolisher_engineer::OnGossipSelect: CloseGossipMenuFor, then the build.
                if(wintergraspEngineer(n)) {
                    gossipClose(p);std::string why;
                    if(!wintergraspEngineerSelect(p,n,option.id,why))LOG_INFO("[LOCAL_WG] build refused player=",p.guid," ",why);
                    break;
                }
                if(option.actionMenuId){gossipPrepare(p,n,option.actionMenuId,false);gossipSend(p,n);}
                break;
            case 2:p.gossip.questMenu=true;p.gossip.options.clear();gossipTouch(p);break; // QUESTGIVER: the quest list
            case 10:gossipClose(p);break;                                   // PETITIONER: SendCloseGossip + SendPetitionShowList
            case 16:gossipClose(p);break;                                   // UNLEARNTALENTS: SendCloseGossip + the confirm
            case 18:                                                        // LEARNDUALSPEC: cast 63680 and 63624
                for(const auto id:content->dualSpec.taughtSpells)
                    if(std::find(p.knownSpells.begin(),p.knownSpells.end(),id)==p.knownSpells.end())p.knownSpells.push_back(id);
                // Player::UpdateSpecCount: the second group starts empty.
                p.talentGroupCount=content->dualSpec.specCount;p.inactiveTalents.clear();p.inactiveTalentSpells.clear();p.inactiveGlyphs={};
                LOG_INFO("[LOCAL_TALENTS] player=",p.guid," learned Dual Talent Specialization groups=",int(p.talentGroupCount));
                if(option.actionMenuId){gossipPrepare(p,n,option.actionMenuId,false);gossipSend(p,n);}
                break;
            case 19:outdoorGossipSelect(p,n);gossipClose(p);break;          // OUTDOORPVP (4.929 HandleGossipOption)
            case 20:                                                        // DUALSPEC_INFO: as GOSSIP
                if(option.actionMenuId){gossipPrepare(p,n,option.actionMenuId,false);gossipSend(p,n);}
                break;
            default:break;                                                  // the services open on the client
        }
        // Player::OnGossipSelect ends with ModifyMoney(-cost); a page the
        // SmartAI rows replaced never reaches it.
        if(option.boxMoney){p.money-=option.boxMoney;LOG_INFO("[LOCAL_GOSSIP] box price player=",p.guid," copper=",option.boxMoney);}
    }
    return true;
}
/// The page ends when the creature is no longer there to talk to.
void gossipTick(LocalRealmPlayer& p) {
    if(!p.gossip.open())return;
    if(const auto id=localGameObjectIdOfGuid(p.gossip.npcGuid);id) {
        const auto* object=content?content->gameObject(id):nullptr;
        if(!object||object->kind!=LocalGameObjectKind::QuestGiver||!object->gossipMenuId||
           !content||!localGameObjectUsable(*object,p,*content,objectPhaseMask(p.instanceId,*object))||!goGossipObjectPresent(*object))gossipClose(p);
        return;
    }
    const auto* n=npc(p.gossip.npcGuid);
    if(!n||n->dead||n->npcUnsummoned||n->npcDespawned||n->npcHidden||n->scriptActorRetired||npcInvisible(*n)||npcInvisibleTo(p,*n)||!localNpcInTalkRange(p,*n)||
       !localPhaseVisible(p.phaseMask,n->requiredPhaseMask,n->excludedPhaseMask))gossipClose(p);
}
/// SMART_ACTION_SEND_GOSSIP_MENU (menuId, npcTextId) at a player target.
void gossipSendMenu(LocalRealmPlayer& p,const LocalRealmNpc& n,uint32_t menuId,uint32_t textId) {
    if(menuId)gossipPrepare(p,n,menuId,true);
    else {p.gossip.npcGuid=n.guid;p.gossip.menuId=0;p.gossip.options.clear();p.gossip.questMenu=false;p.gossip.offeredQuestId=0;}
    p.gossip.textId=textId?textId:gossipTextId(p,n,menuId);
    gossipTouch(p);
    LOG_INFO("[LOCAL_GOSSIP] script menu player=",p.guid," npc=",n.guid," menu=",menuId," text=",p.gossip.textId," options=",p.gossip.options.size());
}
/// SMART_ACTION_OFFER_QUEST: directAdd puts the quest in the log at once
/// (AddQuestAndCheckCompletion), else the details page opens for this creature.
void gossipOfferQuest(LocalRealmPlayer& p,const LocalRealmNpc& n,uint32_t questId,bool directAdd) {
    const auto* def=content?content->quest(questId):nullptr;if(!def)return;
    if(localQuestProgress(p,questId)||std::binary_search(p.completedQuestIds.begin(),p.completedQuestIds.end(),questId))return;
    if(directAdd) {
        if(localQuestAcceptanceError(p,*def))return;
        LocalQuestProgress q;q.id=questId;q.progress.resize(def->objectives.size(),0);p.quests.push_back(std::move(q));
        questStatus(p,*content);
        LOG_INFO("[LOCAL_GOSSIP] quest added player=",p.guid," quest=",questId," by npc=",n.guid);
        return;
    }
    if(!p.gossip.open()||p.gossip.npcGuid!=n.guid){p.gossip=LocalGossipState{};p.gossip.npcGuid=n.guid;p.gossip.textId=kLocalGossipDefaultText;}
    p.gossip.offeredQuestId=questId;gossipTouch(p);
    LOG_INFO("[LOCAL_GOSSIP] quest offered player=",p.guid," quest=",questId," by npc=",n.guid);
}
/// SMART_ACTION_FAIL_QUEST: the quest leaves the log as a failed one does
/// (the reference keeps it as QUEST_STATUS_FAILED until abandoned; the local
/// log has no failed state, so the abandon is immediate).
void gossipFailQuest(LocalRealmPlayer& p,uint32_t questId) {
    const auto it=std::find_if(p.quests.begin(),p.quests.end(),[&](const auto& q){return q.id==questId&&q.status!=LocalQuestStatus::Rewarded;});
    if(it==p.quests.end())return;
    p.quests.erase(it);
    if(content)questStatus(p,*content);
    LOG_INFO("[LOCAL_GOSSIP] quest failed player=",p.guid," quest=",questId);
}
