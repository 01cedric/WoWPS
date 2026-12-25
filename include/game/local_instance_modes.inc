// the instance difficulty modes on the authority: encounter credit by the instance's own difficulty, the
// encounter-reward spells, and the spawn mask of the instance objects. Included inside LocalGameplay::Impl after
// local_npc_objects.inc.
// ------------------------------------------------------------- encounters
/// Map::UpdateEncounterState's difficulty: a shared-difficulty map (Icecrown Citadel 631, Trial of the Crusader 649, the
/// Ruby Sanctum 724) keeps 10 / 25 and their heroic modes on one save (Difficulty % 2) - Icecrown Citadel's and the Ruby
/// Sanctum's heroic lists are their normal size's for that reason.
static uint8_t encounterListDifficulty(uint32_t mapId,uint8_t difficulty) {
    return mapId==631u||mapId==649u||mapId==724u?uint8_t(difficulty%2u):difficulty;
}
/// Map::UpdateEncounterState(type, creditEntry, source): every encounter of the instance's map and difficulty with that
/// credit sets its DungeonEncounter.Bit in InstanceScript::SetCompletedEncountersMask. Returns whether one matched.
bool updateEncounterState(uint32_t instanceId,uint32_t mapId,uint32_t creditType,uint32_t creditEntry) {
    if(!instanceId)return false;
    auto inst=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==instanceId&&i.mapId==mapId;});
    if(inst==instances.end())return false;
    const uint8_t difficulty=encounterListDifficulty(mapId,inst->difficulty);
    bool matched=false;
    for(const auto& e:kLocalInstanceEncounters) {
        if(e.mapId!=mapId||e.difficulty!=difficulty||e.creditType!=creditType||e.creditEntry!=creditEntry)continue;
        matched=true;
        const uint32_t before=inst->completedEncounters;
        inst->completedEncounters|=1u<<e.bit;
        if(encounterCredits.size()<64)encounterCredits.push_back({e.id,mapId,instanceId}); // 4.917 LFGMgr::FinishDungeon
        LOG_INFO("[LOCAL_INSTANCE] encounter=",e.id," map=",mapId," instance=",instanceId," difficulty=",unsigned(inst->difficulty),
            " type=",creditType," credit=",creditEntry," bit=",e.bit," mask=",inst->completedEncounters," changed=",before!=inst->completedEncounters?1:0);
    }
    return matched;
}
/// SPELL_ATTR0_CU_ENCOUNTER_REWARD (ObjectMgr::LoadInstanceEncounters marks every creditType 1 spell): Spell::finish of
/// such a spell credits its encounter on the caster's map.
static bool encounterRewardSpell(uint32_t spellId) {
    return spellId&&std::any_of(std::begin(kLocalInstanceEncounters),std::end(kLocalInstanceEncounters),
        [&](const auto& e){return e.creditType==kLocalEncounterCreditSpell&&e.creditEntry==spellId;});
}
void encounterSpellCredit(const LocalRealmNpc& caster,uint32_t spellId) {
    if(caster.instanceId&&encounterRewardSpell(spellId))updateEncounterState(caster.instanceId,caster.mapId,kLocalEncounterCreditSpell,spellId);
    // InstanceScript::DoCastSpellOnPlayers of the credit spell: Spell::DoAllEffectOnTarget's BE_SPELL_TARGET and
    // BE_SPELL_TARGET2 for every character of the instance (the dungeon/raid achievements of an encounter credited by
    // spell - the Four Horsemen, the Assembly of Iron, the Argent Confessor ...).
    if(caster.instanceId&&encounterRewardSpell(spellId)&&auraOwnerProvider)for(auto* p:auraOwnerProvider())
        if(p&&p->gameplayInitialized&&p->mapId==caster.mapId&&p->instanceId==caster.instanceId) {
            localAchievementStartTimed(*p,6,spellId); // 4.1895 SPELL_TARGET timer first
            // DoCastSpellOnPlayers: each character casts the credit on itself, so T_AURA reads its own auras.
            const auto ownAura=[this,guid=p->guid](uint32_t s){
                if(auraOwnerProvider)for(auto* q:auraOwnerProvider())if(q&&q->guid==guid)return playerAuraPresent(*q,s);
                return false;};
            achievementEvent(*p,LocalAchievementType::BeSpellTarget,spellId,0,ownAura);
            achievementEvent(*p,LocalAchievementType::BeSpellTarget2,spellId,0,ownAura);
        }
}
// ------------------------------------------------------------- spawn modes of the instance objects
/// gameobject.spawnMask of an instance object (LocalGameObject::spawnMask, 0: every mode of its map) against the
/// instance's difficulty: Map::AddToMap only loads the spawns of the map's spawn mode (ObjectMgr's per-difficulty cell
/// lists, GetMapDifficulty bit).
bool instanceObjectInMode(uint32_t instanceId,const LocalGameObject& o) const {
    if(!o.instanceObject||!o.spawnMask||!instanceId)return true;
    for(const auto& i:instances)if(i.id==instanceId)return (o.spawnMask&(1u<<i.difficulty))!=0;
    return (o.spawnMask&1u)!=0;
}
// ------------------------------------------------------------- 4.1459 instance quest-giver objects
/// The quest a ported instance quest-giver object's OnGossipHello gives AreaExploredOrEventHappens while it is incomplete,
/// or 0: go_table_theka (go_scripts.cpp) - the Tablet of Theka (142715) of Zul'Farrak and The Spider God (2936); its menu
/// (1053) shows as any quest-giver object's.
static uint32_t instanceObjectHelloQuest(const LocalGameObject& o) {
    return o.instanceObject&&o.mapId==209u&&o.entry==142715u?2936u:0u;
}
// ------------------------------------------------------------- P16 the Nexus' Containment Spheres
/// instance_nexus SetData (instance_nexus.cpp:144-160): a Containment Sphere's SmartGameObjectAI SET_INST_DATA (its own
/// entry as the type) sets its orb (DATA_TELESTRA_ORB 5 .. DATA_ORMOROK_ORB 7) NOT_STARTED, then DONE - the orb's passage
/// door rule opens the sphere, and Keristrasza's SetData (the sphere's next row) reads the orbs.
void nexusSphereSetData(uint32_t instanceId,uint32_t type) {
    const uint32_t orb=5u+(type-188526u);
    setBossState(instanceId,orb,kLocalBossNotStarted);
    setBossState(instanceId,orb,kLocalBossDone);
}
// ------------------------------------------------------------- 4.1459 chests their encounter unlocks
/// An instance script's SetBossState override that frees its encounter's chest (RemoveGameObjectFlag at DONE):
/// instance_hellfire_ramparts - Vazruden (DATA_VAZRUDEN 2) DONE makes the Reinforced Fel Iron Chest (185168, heroic 185169)
/// selectable. Run from setBossState beside instancePortBossState.
void instanceModesBossState(uint32_t mapId,uint32_t instanceId,uint32_t bossId,uint8_t state) {
    if(!instanceId||!content||state!=kLocalBossDone)return;
    // P16 instance_nexus SetBossState (instance_nexus.cpp:162-181): Telestra, Anomalus or Ormorok (0-2) DONE removes
    // GO_FLAG_NOT_SELECTABLE from the passage doors of its orb (id + DATA_TELESTRA_ORB): its Containment Sphere.
    if(mapId==576u&&bossId<=2u)for(const auto* o:content->instanceObjectsOnMap(mapId)) {
        if(o->entry!=188526u+bossId)continue;
        auto s=instanceObjectState(instanceId,*o);
        if(!(s.flags&kLocalGoFlagNotSelectable))continue;
        s.flags&=~kLocalGoFlagNotSelectable;storeInstanceObject(s);
        LOG_INFO("[LOCAL_INSTANCE_MODES] nexus sphere selectable instance=",instanceId," object=",o->id," entry=",o->entry);
    }
    // P16 boss_talon_king_ikiss JustDied (boss_talon_king_ikiss.cpp:117-124): _JustDied (DATA_IKISS 2 DONE), then the Talon King's
    // Coffer (187372, heroic; instance_sethekk_halls' DATA_GO_TALON_KING_COFFER) loses GO_FLAG_NOT_SELECTABLE | GO_FLAG_INTERACT_COND
    // (patch_instance_catalog ENCOUNTER_FREED_CHESTS places it NOT_SELECTABLE).
    if((mapId==543u&&bossId==2u)||(mapId==556u&&bossId==2u))for(const auto* o:content->instanceObjectsOnMap(mapId)) {
        if(o->kind!=LocalGameObjectKind::Chest||(mapId==543u?(o->entry!=185168u&&o->entry!=185169u):o->entry!=187372u))continue;
        auto s=instanceObjectState(instanceId,*o);
        if(!(s.flags&kLocalGoFlagNotSelectable))continue;
        s.flags&=~kLocalGoFlagNotSelectable;storeInstanceObject(s);
        LOG_INFO("[LOCAL_INSTANCE_MODES] chest unlocked instance=",instanceId," object=",o->id," entry=",o->entry);
    }
}
