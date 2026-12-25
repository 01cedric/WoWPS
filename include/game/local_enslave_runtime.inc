// Enslave Demon (SPELL_AURA_MOD_CHARM by a player): Unit::SetCharmedBy
// makes the demon the warlock's charmed minion for the aura's duration
// (CHARM_TYPE_CHARM - its own level, health and damage, the pet bar), with
// the spell's MOD_MELEE_HASTE / MOD_CASTING_SPEED penalties; when the aura
// ends (its duration, the warlock dismissing it, death, a map change)
// Unit::RemoveCharmedBy gives the creature back to its faction, and it
// attacks its former master. Included inside LocalGameplay::Impl.
struct EnslavedDemon { uint64_t pet=0,npc=0; uint32_t remainingMs=0; bool smartCharm=false; /* P14 R5 F8 */ };
std::vector<EnslavedDemon> enslavedDemons;
const EnslavedDemon* enslavedDemon(uint64_t petGuid)const {
    for(const auto& e:enslavedDemons)if(e.pet==petGuid)return &e;
    return nullptr;
}
/// Spell::CheckCast's MOD_CHARM arm and the target filter: empty when allowed.
std::string enslaveDemonFailure(const LocalRealmPlayer& p,const LocalRealmNpc& n,const LocalSpellDefinition& d) {
    if(n.dead||!n.health)return "Invalid target";
    if(n.npcSummonType||n.transportEntry)return "Target can't be charmed";
    // P4 the spell's TargetCreatureType (Spell::CheckTarget: SPELL_FAILED_BAD_TARGETS - Critter Bites a critter alone).
    if(!localSpellCreatureTypeAllowed(d,localNpcCreatureType(n.entry)))return "Invalid target";
    // MOD_POSSESS: CalculateSpellDamage's level term (the caster's levels above the spell level).
    const int32_t cap=int32_t(d.enslaveMaxLevel)+(d.channelProfile==20?int32_t(d.possessLevelPerLevel)*std::max(0,int32_t(p.level)-int32_t(d.spellLevel)):0);
    if(int32_t(n.level)>cap)return "Target is too high level";
    // P4 Spell::CheckCast's charm arm asks ALREADY_HAVE_CHARM only of MOD_CHARM and MOD_POSSESS, never of AOE_CHARM (charmConvert).
    if(!d.charmConvert&&std::any_of(enslavedDemons.begin(),enslavedDemons.end(),[&](const auto& e){const auto* v=pet(e.pet);return v&&v->ownerGuid==p.guid;}))
        return "You already control a charmed creature";
    // P4 a character another possesses, or that is charmed, charms nothing (SPELL_FAILED_CHARMED); one that possesses a character
    // holds a charm (ALREADY_HAVE_CHARM) for MOD_CHARM / MOD_POSSESS.
    if(characterPossessionOf(p.guid)||playerCharmer(p))return "Can't do that while charmed";
    if(!d.charmConvert&&characterPossessing(p.guid))return "You already control a charmed creature";
    return {};
}
bool enslaveDemon(LocalRealmPlayer& p,LocalRealmNpc& n,const LocalSpellDefinition& d,uint32_t durationMs,const std::vector<LocalRealmPlayer*>& players) {
    if(!enslaveDemonFailure(p,n,d).empty()||n.mapId!=p.mapId||n.instanceId!=p.instanceId||!durationMs)return false;
    if(!content->npc(n.entry))return false;
    // P14 R5 F8 Unit::SetCharmedBy -> SmartAI::OnCharmed(true) on the creature before it serves (Servant of Drakuru 28802: a 180 s timed event,
    // UPDATE_TEMPLATE 28805, health 100 %); the pet below is built from the creature as that left it.
    const bool smartCharm=!d.charmConvert&&localNpcHasSmartCharmEvent(n.entry);
    if(smartCharm)smartFireEvents(n,kLocalSmartEventCharmed,0,players,1);
    const auto* def=content->npc(n.entry);
    if(!def)return false;
    // SPELL_ATTR1_DISMISS_PET_FIRST: the current pet goes before the charm (P4 not for AOE_CHARM: Critter Bites, 26740 keep it).
    if(!d.charmConvert)if(auto* current=controlledPetOf(p.guid))retirePet(current->guid,"dismissed",players);
    if(pets.size()-localTotemCount(pets)>=kLocalMaxPets)return false;
    LocalRealmPet summon;
    summon.guid=allocatePetGuid(p.instanceId);summon.ownerGuid=p.guid;summon.summonEpoch=allocateSummonEpoch();
    summon.entry=n.entry;summon.displayId=n.displayId;summon.mapId=p.mapId;summon.instanceId=p.instanceId;
    summon.summonSpellId=d.id;summon.kind=LocalPetKind::Controlled;summon.petType=4;
    summon.command=kLocalPetDefaultCommand;summon.react=kLocalPetDefaultReact;
    // P4 CHARM_TYPE_CONVERT (AOE_CHARM): no CharmSpellInitialize - no pet bar, nothing to command - and SetReactState(REACT_DEFENSIVE);
    // SmartAI::OnCharmed / PetAI follow the charmer. A guardian of the charm's duration here. Its MOD_PACIFY (Critter Bites) keeps it
    // from every swing: it holds REACT_PASSIVE's behaviour.
    if(d.charmConvert){summon.kind=LocalPetKind::Guardian;summon.petType=0;summon.remainingMs=std::clamp<uint32_t>(durationMs,1,3600000);
        summon.react=d.charmConvertPacify?LocalPetReact::Passive:LocalPetReact::Defensive;}
    summon.level=std::clamp<uint8_t>(n.level,1,80);
    summon.maxHealth=std::max(1u,n.maxHealth);summon.health=std::min(n.health,summon.maxHealth);
    // Unit::ApplyAttackTimePercentMod of a negative MOD_MELEE_HASTE: the
    // attack time grows by the percentage.
    // P13 Unit::IsImmunedToSpellEffect: a creature immune to the penalty's MECHANIC_SLOW_ATTACK (8) drops that effect
    // (Unit.cpp:10141) and keeps its own swing; the charm itself still lands.
    const bool hasteStripped=d.enslaveMeleeHasteSlot<3&&(localNpcStrippedEffects(localNpcImmunitySet(*def,n),d)>>d.enslaveMeleeHasteSlot&1u);
    const uint32_t base=2000u; // the realm's creature swing (n.attackTimer)
    summon.attackPeriodMs=std::clamp<uint32_t>(base*uint32_t(100-(hasteStripped?0:std::min<int32_t>(0,d.enslaveMeleeHastePct)))/100u,200u,10000u);
    summon.name=def->name;
    summon.displayId=n.displayId;
    summon.x=n.x;summon.y=n.y;summon.z=n.z;summon.orientation=n.orientation;
    if(!validLocalPet(summon))return false;
    pets.push_back(std::move(summon));
    // The creature leaves its own AI; it is held out of the world (no respawn)
    // while it serves.
    npcCancelChannelOrCast(n);n.targetGuid=0;n.threat={};
    for(auto* other:players)if(other) {
        if(other->attackTarget==n.guid)other->attackTarget=0;
        if(other->rangedTarget==n.guid)localStopRangedAuto(*other);
    }
    n.npcDespawned=true;n.dead=true;n.health=0;n.lootable=false;n.lootOwner=0;
    n.respawnTimer=1.0e9f;respawnAt[n.guid]=now+1.0e9;
    enslavedDemons.push_back({pets.back().guid,n.guid,durationMs});
    enslavedDemons.back().smartCharm=smartCharm;
    LOG_INFO("[LOCAL_PET] owner=",p.guid," pet=",pets.back().guid," entry=",n.entry," action=enslave npc=",n.guid," durationMs=",durationMs);
    return true;
}
/// Unit::RemoveCharmedBy: the creature returns where its minion stood, at its
/// health, to its own side - and attacks the warlock. A dead minion stays dead
/// and its spawn respawns normally.
void releaseEnslavedDemon(const LocalRealmPet& summon,const std::vector<LocalRealmPlayer*>& players) {
    const auto it=std::find_if(enslavedDemons.begin(),enslavedDemons.end(),[&](const auto& e){return e.pet==summon.guid;});
    if(it==enslavedDemons.end())return;
    const uint64_t npcGuid=it->npc;enslavedDemons.erase(it);
    auto* n=npc(npcGuid);
    if(!n)return;
    const auto* def=content->npc(n->entry);
    if(summon.dead||!summon.health) {
        const uint32_t respawn=def?uint32_t(npcRespawnDelay(*n,def)):300u;
        n->respawnTimer=float(respawn);respawnAt[n->guid]=now+respawn;
        return;
    }
    // P14 R5 F8 RemoveCharmedBy -> SmartAI::OnCharmed(false).
    const bool smartCharmed=localNpcHasSmartCharmEvent(n->entry);
    respawnAt.erase(n->guid);n->respawnTimer=0;
    n->npcDespawned=false;n->dead=false;n->health=std::min(summon.health,n->maxHealth);
    n->x=summon.x;n->y=summon.y;n->z=summon.z;n->orientation=summon.orientation;n->combatEpoch=allocateNpcEpoch();
    // Unit::RemoveCharmedBy: Attack(charmer) unless the charmer IsFriendlyTo the creature (P4 a converted critter's own faction).
    if(auto* owner=player(summon.ownerGuid,players);owner&&!owner->dead&&owner->mapId==n->mapId&&owner->instanceId==n->instanceId&&
       (!canAttackFn||canAttackFn(*owner,*n))) {
        addThreat(*n,owner->guid,1000);selectThreatTarget(*n,players);
    }
    if(smartCharmed)smartFireEvents(*n,kLocalSmartEventCharmed,0,players,0);
    LOG_INFO("[LOCAL_PET] owner=",summon.ownerGuid," pet=",summon.guid," action=release npc=",n->guid," health=",n->health);
}
/// The charm aura's duration.
void tickEnslavedDemons(uint32_t elapsedMs,std::vector<uint64_t>& retiring,const std::vector<LocalRealmPlayer*>& players) {
    for(auto& e:enslavedDemons) {
        e.remainingMs-=std::min(e.remainingMs,elapsedMs);
        // P14 R5 F8 the held creature's SmartAI stored timed events run on (Servant of Drakuru's 180 s: UPDATE_TEMPLATE back to 28802); the
        // pet takes the creature's entry, model, name and health after. GERATEN: the held creature is not ticked by the world loop while
        // enslaved, so the timers run here; dead/despawned is lifted for the call (Creature::UpdateEntry refuses a dead creature).
        if(e.smartCharm)if(auto* held=npc(e.npc);held&&!held->smartTimedEvents.empty()) {
            const bool wasDead=held->dead;const uint32_t before=held->entry;held->dead=false;
            smartUpdateStoredEvents(*held,elapsedMs,players,false,false);
            held->dead=wasDead;
            if(held->entry!=before)if(auto* v=pet(e.pet)){v->entry=held->entry;v->displayId=held->displayId;v->name=held->name;v->maxHealth=std::max(1u,held->maxHealth);v->health=std::clamp<uint32_t>(held->health,1u,v->maxHealth);}
        }
        // Mind Control's MOD_POSSESS goes with the caster's channel
        // (Spell::finish / an interrupt removes the channel's auras).
        bool channelGone=false;
        if(const auto* v=pet(e.pet))if(const auto* d=content->spell(v->summonSpellId);d&&d->channelProfile==20) {
            const auto* owner=player(v->ownerGuid,players);
            channelGone=!owner||owner->castingSpellId!=d->id||!owner->castChanneling||owner->castTarget!=e.pet;
        }
        if(!e.remainingMs||channelGone)retiring.push_back(e.pet);
    }
}
