// Raise Dead's Risen Ghoul (spell_dk_raise_dead, npc_pet_dk_ghoul),
// included inside LocalGameplay::Impl beside the totem runtime.
//
// The guardian's own state: SPELL_RISEN_GHOUL_SELF_STUN while it rises,
// its energy (Creature::Regenerate(POWER_ENERGY): 20 every CREATURE_REGEN_
// INTERVAL), Huddle's self channel, and CombatAI's EventMap over its
// creature_template_spell - each AICOND_COMBAT spell scheduled on engaging at
// cooldown + rand() % cooldown (UnitAI::FillAISpellInfo: the spell's
// RecoveryTime, at least AI_DEFAULT_COOLDOWN 5 s), cast at its AI target
// (Claw and Gnaw the victim, Huddle itself) and rescheduled alike; an update
// that executes an event does not swing.
struct GhoulState {
    uint64_t guid=0;
    uint32_t stunMs=0, energy=0, regenMs=0, channelMs=0, clawMs=0, huddleMs=0, gnawMs=0;
    uint8_t strengthPct=0;
    bool engaged=false, castThisUpdate=false;
};
std::vector<GhoulState> ghouls;
GhoulState* ghoulState(uint64_t guid) {
    const auto it=std::find_if(ghouls.begin(),ghouls.end(),[&](const GhoulState& s){return s.guid==guid;});
    return it==ghouls.end()?nullptr:&*it;
}
const GhoulState* ghoulState(uint64_t guid) const {
    const auto it=std::find_if(ghouls.begin(),ghouls.end(),[&](const GhoulState& s){return s.guid==guid;});
    return it==ghouls.end()?nullptr:&*it;
}
/// Rising (stunned), huddling (channelling) or having cast this update: no swing.
bool ghoulHoldsSwing(uint64_t guid) const {
    const auto* s=ghoulState(guid);
    return s&&(s->stunMs||s->channelMs||s->castThisUpdate);
}
/// The rising stun holds it in place (UNIT_STATE_STUNNED).
bool ghoulRooted(uint64_t guid) const {
    const auto* s=ghoulState(guid);
    return s&&(s->stunMs||s->channelMs);
}
/// Huddle's MOD_DAMAGE_PERCENT_TAKEN (-50 %, every school) while it channels.
uint32_t ghoulDamageTaken(uint64_t guid,uint32_t damage) const {
    const auto* s=ghoulState(guid);
    return s&&s->channelMs?damage/2:damage;
}
/// RaiseDeadCheck over TARGET_UNIT_DEST_AREA_ENTRY around the caster: a dead
/// humanoid that is an honor or experience target of the caster, its native
/// display (no corpse here is ever transformed), within the radius plus its
/// reach and in sight; one at random (SelectRandomContainerElement).
LocalRealmNpc* raiseDeadCorpse(const LocalRealmPlayer& p,const LocalSpellDefinition& d) {
    std::vector<LocalRealmNpc*> found;
    for(auto& n:npcs) {
        if(!n.dead||n.mapId!=p.mapId||n.instanceId!=p.instanceId||n.npcUnsummoned||n.npcDespawned)continue;
        if(localNpcCreatureType(n.entry)!=7||!localNpcExperienceTargetEligible(n.entry,p.level,n.level)||corpseExploded(n))continue;
        const float reach=localCreatureCombatReach(content->npc(n.entry));
        const float range=d.raiseDeadRadius+reach;
        const float dist=distance2(p.x,p.y,p.z,n.x,n.y,n.z);
        if(!std::isfinite(dist)||dist>range*range)continue;
        if(!localLineOfSightReady(&collision,p.mapId,p.x,p.y,p.z,n.x,n.y,n.z,reach))continue;
        found.push_back(&n);
    }
    if(found.empty())return nullptr;
    return found[meleeRoll(uint32_t(found.size()-1))];
}
/// spell_dk_raise_dead::HandleRaiseDead: 46585 at the corpse, or at the
/// caster (the DUMMY's hit unit) when none was found, TARGET_DEST_DEST_RANDOM
/// within its 0.5 yd; the summon properties' slot takes the owner's previous
/// ghoul first (TempSummon::InitStats). The ghoul remembers the owner's
/// victim (npc_pet_dk_ghoul::IsSummonedBy) and goes for it once risen.
bool raiseDeadGhoul(LocalRealmPlayer& owner,const LocalSpellDefinition& d,uint64_t corpseGuid,const std::vector<LocalRealmPlayer*>& players) {
    const auto* tmpl=localPetTemplate(d.raiseDeadGhoulEntry);
    const auto* def=content->npc(d.raiseDeadGhoulEntry);
    if(!tmpl&&!def)return false;
    // spell_dk_raise_dead with Master of Ghouls (52143): 52150 - the ghoul as the knight's controlled pet
    // (SUMMON_PET, no duration), taking the pet slot.
    bool master=false;
    if(validLocalTalents(owner))for(auto [tid,rank]:owner.talents)if(const auto* s=localTalentSpell(*content,tid,rank);s&&s->passive&&
        s->unsupportedReason.empty()&&s->passiveMasterOfGhouls&&localTalentPrerequisitesReady(owner,*content,*s)){master=true;break;}
    std::vector<uint64_t> previous;
    for(const auto& v:pets)if(v.ownerGuid==owner.guid&&((v.kind==LocalPetKind::Guardian&&v.summonSpellId==d.id)||(master&&v.kind==LocalPetKind::Controlled)))previous.push_back(v.guid);
    for(const auto guid:previous)retirePet(guid,"replaced",players);
    if(pets.size()-localTotemCount(pets)>=kLocalMaxPets)return false;
    if(!master&&size_t(std::count_if(pets.begin(),pets.end(),[&](const LocalRealmPet& v){return v.ownerGuid==owner.guid&&v.kind==LocalPetKind::Guardian;}))>=kLocalMaxGuardiansPerOwner)return false;
    const auto* corpse=corpseGuid?npc(corpseGuid):nullptr;
    LocalRealmPet summon;
    summon.guid=allocatePetGuid(owner.instanceId);
    summon.ownerGuid=owner.guid;summon.summonEpoch=allocateSummonEpoch();
    summon.entry=d.raiseDeadGhoulEntry;summon.displayId=tmpl?tmpl->displayId:def->displayId;
    summon.mapId=owner.mapId;summon.instanceId=owner.instanceId;
    summon.summonSpellId=d.id;summon.kind=master?LocalPetKind::Controlled:LocalPetKind::Guardian;
    if(master)summon.petType=0; // SUMMON_PET
    summon.resourceType=255;
    applyPetLevelStats(summon,owner.level);
    // spell_dk_pet_scaling: 70 % / 30 % of the owner's strength / stamina,
    // Glyph of the Ghoul's amount added to both; Guardian::UpdateMaxHealth's
    // ten health per stamina point above the base.
    int32_t glyph=0;
    forEachLocalGlyphPassive(owner,*content,[&](const LocalSpellDefinition& g){if(g.id==kLocalGlyphOfTheGhoulSpell)glyph=g.glyphDummyAmount;});
    const auto stats=localMeleeStats(owner,*content);
    const int32_t staminaPct=std::clamp<int32_t>(int32_t(kLocalGhoulStaminaPct)+glyph,0,255);
    const auto stamina=uint32_t(std::max(0,stats.attributes[2]))*uint32_t(staminaPct)/100u;
    summon.maxHealth=uint32_t(std::min<uint64_t>(10000000,uint64_t(summon.maxHealth)+uint64_t(stamina)*10u));
    summon.health=summon.maxHealth;
    summon.remainingMs=master?0:d.raiseDeadDurationMs;
    summon.name=tmpl&&tmpl->name?tmpl->name:def?def->name:"";
    const float baseX=corpse?corpse->x:owner.x,baseY=corpse?corpse->y:owner.y,baseZ=corpse?corpse->z:owner.z;
    const float angle=float(meleeRoll(6283))/1000.f,distance=0.5f*float(meleeRoll(1000))/1000.f;
    summon.x=baseX+std::cos(angle)*distance;summon.y=baseY+std::sin(angle)*distance;summon.z=baseZ;
    summon.orientation=owner.orientation;
    if(auto* chosen=npc(owner.attackTarget);chosen&&!chosen->dead&&chosen->health&&chosen->mapId==owner.mapId&&chosen->instanceId==owner.instanceId)
        summon.targetGuid=chosen->guid;
    if(!validLocalPet(summon))return false;
    pets.push_back(std::move(summon));
    GhoulState state;state.guid=pets.back().guid;state.stunMs=kLocalGhoulSelfStunMs;state.energy=kLocalGhoulMaxEnergy;
    state.regenMs=kLocalGhoulRegenMs;state.strengthPct=uint8_t(std::clamp<int32_t>(int32_t(kLocalGhoulStrengthPct)+glyph,0,255));
    ghouls.push_back(state);
    LOG_INFO("[LOCAL_PET] owner=",owner.guid," pet=",pets.back().guid," entry=",pets.back().entry," action=raise-dead corpse=",corpseGuid,
        " health=",pets.back().maxHealth," durationMs=",d.raiseDeadDurationMs);
    return true;
}
/// 4.1110 Raise Ally (spell_dk_raise_ally): the dead ally's 46619 summons the Risen Ally at its body, which it
/// possesses (SummonProperties' POSSESSED control: its CharmInfo answers the ally's pet commands, its view is
/// the ally's) for the summon's duration. spell_dk_raise_ally's stats: pet_levelstats of the ghoul at the
/// knight's level, the knight's 70 % / 30 % strength / stamina (Glyph of the Ghoul's amount added), ten health
/// per stamina point. spell_dk_raise_ally_trigger: the aura's removal (its duration, the ally's release or
/// resurrection) unsummons it, as does its death.
std::unordered_map<uint64_t,uint32_t> raiseAllies; // the ghoul and its remaining duration
LocalRealmPet* raiseAllyGhoulOf(uint64_t allyGuid) {
    for(auto& v:pets)if(v.ownerGuid==allyGuid&&raiseAllies.contains(v.guid))return &v;
    return nullptr;
}
/// The ghoul stays with its dead (unreleased) owner on the owner's map, which no living pet may.
bool raiseAllyHeld(const LocalRealmPet& summon,const LocalRealmPlayer* owner) const {
    return owner&&raiseAllies.contains(summon.guid)&&owner->dead&&!owner->ghost&&owner->mapId==summon.mapId&&
        owner->instanceId==summon.instanceId&&!owner->flight.active;
}
bool raiseAllyGhoul(LocalRealmPlayer& knight,LocalRealmPlayer& ally,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
    if(!d.raiseAllyEntry||!d.raiseAllyDurationMs||raiseAllyGhoulOf(ally.guid))return false;
    const auto* tmpl=localPetTemplate(d.raiseAllyEntry);
    const auto* def=content->npc(d.raiseAllyEntry);
    if(!tmpl&&!def)return false;
    std::vector<uint64_t> previous;
    for(const auto& v:pets)if(v.ownerGuid==ally.guid&&v.kind==LocalPetKind::Controlled)previous.push_back(v.guid);
    for(const auto guid:previous)retirePet(guid,"replaced",players);
    if(pets.size()-localTotemCount(pets)>=kLocalMaxPets)return false;
    LocalRealmPet summon;
    summon.guid=allocatePetGuid(ally.instanceId);
    summon.ownerGuid=ally.guid;summon.summonEpoch=allocateSummonEpoch();
    summon.entry=d.raiseAllyEntry;summon.displayId=tmpl?tmpl->displayId:def->displayId;
    summon.mapId=ally.mapId;summon.instanceId=ally.instanceId;
    summon.summonSpellId=d.id;summon.kind=LocalPetKind::Controlled;summon.petType=4;summon.resourceType=255;
    applyPetLevelStats(summon,knight.level);
    int32_t glyph=0;
    forEachLocalGlyphPassive(knight,*content,[&](const LocalSpellDefinition& g){if(g.id==kLocalGlyphOfTheGhoulSpell)glyph=g.glyphDummyAmount;});
    const auto stats=localMeleeStats(knight,*content);
    const int32_t staminaPct=std::clamp<int32_t>(int32_t(kLocalGhoulStaminaPct)+glyph,0,255);
    const auto stamina=uint32_t(std::max(0,stats.attributes[2]))*uint32_t(staminaPct)/100u;
    summon.maxHealth=uint32_t(std::min<uint64_t>(10000000,uint64_t(summon.maxHealth)+uint64_t(stamina)*10u));
    summon.health=summon.maxHealth;
    summon.name=tmpl&&tmpl->name?tmpl->name:def?def->name:"";
    summon.x=ally.x;summon.y=ally.y;summon.z=ally.z;summon.orientation=ally.orientation;
    // Possessed: it holds where its master steers it (LocalAction::PossessMove), never following the body.
    summon.command=LocalPetCommand::Stay;summon.stayX=summon.x;summon.stayY=summon.y;summon.stayZ=summon.z;
    if(!validLocalPet(summon))return false;
    pets.push_back(std::move(summon));
    GhoulState state;state.guid=pets.back().guid;state.energy=kLocalGhoulMaxEnergy;state.regenMs=kLocalGhoulRegenMs;
    state.strengthPct=uint8_t(std::clamp<int32_t>(int32_t(kLocalGhoulStrengthPct)+glyph,0,255));
    ghouls.push_back(state);
    raiseAllies[pets.back().guid]=d.raiseAllyDurationMs;
    LOG_INFO("[LOCAL_PET] owner=",ally.guid," pet=",pets.back().guid," entry=",pets.back().entry," action=raise-ally knight=",knight.guid,
        " health=",pets.back().maxHealth," durationMs=",d.raiseAllyDurationMs);
    return true;
}
/// The ghoul's duration, and its owner's release or return to life.
void tickRaiseAllies(uint32_t elapsedMs,std::vector<uint64_t>& retiring,const std::vector<LocalRealmPlayer*>& players) {
    for(auto it=raiseAllies.begin();it!=raiseAllies.end();) {
        const auto* summon=pet(it->first);
        if(!summon){it=raiseAllies.erase(it);continue;}
        if(it->second<=elapsedMs||!raiseAllyHeld(*summon,localPetOwner(*summon,players))){retiring.push_back(it->first);it->second=0;++it;continue;}
        it->second-=elapsedMs;++it;
    }
}

/// Guardian::UpdateAttackPowerAndDamage for the ghoul: 589 + strength +
/// agility, its strength the row's plus the scaling aura's share of the
/// owner's; Guardian::UpdateDamagePhysical adds AP / 14 x the attack time
/// to its weapon damage.
uint32_t ghoulWeaponBonus(const LocalRealmPet& summon,const LocalRealmPlayer& owner) const {
    const auto* s=ghoulState(summon.guid);
    const auto* row=localPetLevelStats(summon.entry,summon.level);
    if(!s||!row)return 0;
    const int32_t ownerStrength=std::max(0,localMeleeStats(owner,*content).attributes[0]);
    const float ap=float(kLocalGhoulBaseAttackPower)+float(row->stat(0))+float(ownerStrength)*float(s->strengthPct)/100.f+float(row->stat(1));
    return uint32_t(std::clamp(ap/14.f*float(summon.attackPeriodMs)/1000.f,0.f,1000000.f));
}
/// A ghoul strike (Spell::EffectWeaponDmg of a MELEE-class spell): the
/// weapon roll x the percentage, one melee hit roll.
void ghoulStrike(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmNpc& target,uint32_t spellId,uint32_t percent,
                 const std::vector<LocalRealmPlayer*>& players,bool stun) {
    auto weapon=petWeaponDamage(summon);
    const auto bonus=ghoulWeaponBonus(summon,owner);weapon.first+=bonus;weapon.second+=bonus;
    const auto outcome=localRollPetMelee(summon,target,meleeRoll());
    const float scale=outcome==LocalMeleeOutcome::Critical?2.0f:1.0f;
    const float roll=float(meleeRoll())/9999.0f;
    const auto raw=uint32_t(std::clamp((float(weapon.first)+(float(weapon.second)-float(weapon.first))*roll)*float(percent)/100.f*scale,0.f,1000000.f));
    const auto landed=outcome==LocalMeleeOutcome::Crushing?LocalMeleeOutcome::Hit:outcome;
    damageNpcByPet(target,summon,owner,raw,players,landed,landed==LocalMeleeOutcome::Block?localCreatureBlockValue(target):0,spellId);
    if(stun&&!target.dead&&!localOutcomeNullifiesDamage(landed)&&!localMeleeAvoided(landed))ghoulGnawStun(target,summon,players);
}
/// Gnaw's MECHANIC_STUN aura (3 s) at the victim: DIMINISHING_CONTROLLED_STUN.
void ghoulGnawStun(LocalRealmNpc& n,const LocalRealmPet& summon,const std::vector<LocalRealmPlayer*>& players) {
    const auto* def=content->npc(n.entry);
    if(!def||n.transportEntry||((def->immuneMechanicsMask>>12)&1u))return;
    LocalSpellDefinition gnaw;gnaw.id=kLocalGhoulGnawSpell;gnaw.controlProfile=1;gnaw.durationMs=3000;
    const auto group=localDiminishingGroupForSpell(gnaw,false);
    const auto level=localDiminishingRead(n,group,authorityClockMs);
    if(group!=LocalDiminishingGroup::None&&localDiminishingGroupType(group)==LocalDiminishingType::All)localDiminishingIncrement(n,group,authorityClockMs);
    const auto durationMs=uint32_t(3000.f*localDiminishingMultiplier(group,level,false,false));
    if(!durationMs)return;
    auto held=std::find_if(n.controls.begin(),n.controls.end(),[&](const LocalNpcControl& a){return a.spellId==gnaw.id&&a.casterGuid==summon.guid;});
    if(held==n.controls.end()&&n.controls.size()>=kLocalMaxNpcControls)return;
    LocalNpcControl a{gnaw.id,durationMs,summon.guid,0,uint8_t(LocalNpcControlKind::Stun)};
    if(held!=n.controls.end())*held=a;else n.controls.push_back(a);
    localDiminishingApply(n,group,true,authorityClockMs);
    localResetNpcSpellState(n);
    (void)players;
}
void ghoulTick(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmNpc* victim,uint32_t elapsedMs,
               const std::vector<LocalRealmPlayer*>& players) {
    auto* s=ghoulState(summon.guid);
    if(!s)return;
    s->castThisUpdate=false;
    if(s->regenMs>elapsedMs)s->regenMs-=elapsedMs;
    else{s->regenMs=kLocalGhoulRegenMs;s->energy=std::min(kLocalGhoulMaxEnergy,s->energy+kLocalGhoulEnergyPerTick);}
    if(s->stunMs){s->stunMs-=std::min(s->stunMs,elapsedMs);return;}
    if(s->channelMs)s->channelMs-=std::min(s->channelMs,elapsedMs);
    if(!victim){s->engaged=false;return;}
    if(!s->engaged) {
        s->engaged=true;
        s->clawMs=5000+meleeRoll(4999);s->huddleMs=45000+meleeRoll(44999);s->gnawMs=60000+meleeRoll(59999);
    }
    s->clawMs-=std::min(s->clawMs,elapsedMs);s->huddleMs-=std::min(s->huddleMs,elapsedMs);s->gnawMs-=std::min(s->gnawMs,elapsedMs);
    if(s->channelMs)return; // Unit::IsActionPreventedByCasting
    const auto* petTemplate=localPetTemplate(summon.entry);
    const float squared=distance2(summon.x,summon.y,summon.z,victim->x,victim->y,victim->z);
    const bool inReach=localWithinCombatRange(squared,5.f,petTemplate?petTemplate->combatReach:kLocalWorldObjectSize,
                                              localCreatureCombatReach(content->npc(victim->entry)));
    const auto emitCast=[&](uint32_t spellId,uint64_t target) {
        LocalCombatEvent cast{0,summon.guid,target,spellId,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        cast.attackType=LocalCombatAttackType::Melee;cast.spellTypeMask=7;cast.schoolMask=1;emitCombatEvent(cast,players);
    };
    // EventMap::ExecuteEvent: one due event an update, the earliest scheduled first.
    if(!s->clawMs) {
        s->clawMs=5000+meleeRoll(4999);s->castThisUpdate=true;
        // the Risen Ally's own Claw (62225: the same 150 % strike; its 62218 is a DUMMY aura nothing reads).
        const uint32_t claw=summon.entry==kLocalRaiseAllyGhoulEntry?kLocalRaiseAllyClawSpell:kLocalGhoulClawSpell;
        if(s->energy>=40&&inReach){s->energy-=40;emitCast(claw,victim->guid);ghoulStrike(summon,owner,*victim,claw,150,players,false);}
    } else if(!s->huddleMs) {
        s->huddleMs=45000+meleeRoll(44999);s->castThisUpdate=true;
        if(s->energy>=10){s->energy-=10;s->channelMs=10000;emitCast(kLocalGhoulHuddleSpell,summon.guid);}
    } else if(!s->gnawMs) {
        s->gnawMs=60000+meleeRoll(59999);s->castThisUpdate=true;
        if(s->energy>=30&&inReach){s->energy-=30;emitCast(kLocalGhoulGnawSpell,victim->guid);ghoulStrike(summon,owner,*victim,kLocalGhoulGnawSpell,12,players,true);}
    }
}
/// Unit::SetMinion(false) -> Player::SendCooldownEvent(46585): its category
/// cooldown starts when the ghoul goes - unless a new ghoul replaced it, whose
/// own infinite cooldown the script lifts from Raise Dead again.
void raiseDeadCooldownEvent(const LocalRealmPet& summon,const char* reason,const std::vector<LocalRealmPlayer*>& players) {
    std::erase_if(ghouls,[&](const GhoulState& s){return s.guid==summon.guid;});
    const auto* d=content->spell(summon.summonSpellId);
    if(!d||!d->raiseDeadGhoulEntry||std::string_view(reason)=="replaced")return;
    auto* owner=localPetOwner(summon,players);
    if(!owner)return;
    const auto categoryCooldown=localSpellRecoveryDuration(*owner,*content,*d,true);
    if(!categoryCooldown||!d->cooldownCategory)return;
    for(auto& old:owner->cooldowns)
        if(const auto* other=content->spell(old.spellId);other&&other->cooldownCategory==d->cooldownCategory&&other->spellFamily==d->spellFamily) {
            old.remainingMs=old.maxDurationMs=categoryCooldown;old.sourceCategory=d->cooldownCategory;old.sourceFamily=d->spellFamily;old.infinite=false;
        }
    const LocalCategoryCooldown a{d->cooldownCategory,d->spellFamily,categoryCooldown,d->id};
    auto slot=std::find_if(owner->categoryCooldowns.begin(),owner->categoryCooldowns.end(),[&](const LocalCategoryCooldown& x){
        return x.category==d->cooldownCategory&&x.family==d->spellFamily;});
    if(slot==owner->categoryCooldowns.end())slot=std::find_if(owner->categoryCooldowns.begin(),owner->categoryCooldowns.end(),[](const LocalCategoryCooldown& x){
        return !x.remainingMs&&!x.infinite;});
    if(slot!=owner->categoryCooldowns.end())*slot=a;
    else if(owner->categoryCooldowns.size()<kLocalMaxCategoryCooldowns)owner->categoryCooldowns.push_back(a);
    LOG_INFO("[LOCAL_PET] owner=",owner->guid," raise-dead cooldown=",categoryCooldown);
}
/// 4.118 Army of the Dead's trigger (42651): Spell::SummonGuardian of one Army
/// of the Dead Ghoul at TARGET_DEST_CASTER_RANDOM (a random point within the
/// radius around the caster) for the child's duration; the summon properties
/// carry no slot, so the ghouls add up. npc_pet_dk_army_of_the_dead's
/// AggressorAI: it attacks what its owner attacks or what fights its owner.
bool summonArmyGhoul(LocalRealmPlayer& owner,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
    if(owner.dead||!d.armyGhoulEntry||pets.size()-localTotemCount(pets)>=kLocalMaxPets)return false;
    if(size_t(std::count_if(pets.begin(),pets.end(),[&](const LocalRealmPet& v){return v.ownerGuid==owner.guid&&v.kind==LocalPetKind::Guardian;}))>=kLocalMaxGuardiansPerOwner)return false;
    LocalRealmPet summon;
    summon.guid=allocatePetGuid(owner.instanceId);
    summon.ownerGuid=owner.guid;summon.summonEpoch=allocateSummonEpoch();
    summon.entry=d.armyGhoulEntry;summon.displayId=kLocalArmyGhoulDisplayId;
    summon.mapId=owner.mapId;summon.instanceId=owner.instanceId;
    summon.summonSpellId=d.id;summon.kind=LocalPetKind::Guardian;summon.resourceType=255;
    summon.level=owner.level;summon.attackPeriodMs=2000;
    // CreatureBaseStats x HealthModifier, then spell_dk_army_of_the_dead_passive's
    // MOD_INCREASE_HEALTH of 20 % of the owner's maximum health.
    summon.maxHealth=uint32_t(std::min<uint64_t>(10000000,uint64_t(localArmyGhoulBaseHealth(owner.level))+uint64_t(owner.maxHealth)/5));
    summon.health=summon.maxHealth;
    summon.remainingMs=d.armyDurationMs;
    summon.name="Army of the Dead Ghoul";
    const float angle=float(meleeRoll(6283))/1000.f,distance=d.armyRadius*std::sqrt(float(meleeRoll(1000))/1000.f);
    summon.x=owner.x+std::cos(angle)*distance;summon.y=owner.y+std::sin(angle)*distance;summon.z=owner.z;
    summon.orientation=owner.orientation;
    if(auto* chosen=npc(owner.attackTarget);chosen&&!chosen->dead&&chosen->health&&chosen->mapId==owner.mapId&&chosen->instanceId==owner.instanceId)
        summon.targetGuid=chosen->guid;
    if(!validLocalPet(summon))return false;
    pets.push_back(std::move(summon));
    GuardianTaunt taunt;taunt.guid=pets.back().guid;taunt.radius=kLocalArmyGhoulTauntRadius;taunt.threat=kLocalArmyGhoulTauntThreat;
    taunt.intervalMs=kLocalArmyGhoulTauntIntervalMs;taunt.timerMs=kLocalArmyGhoulTauntIntervalMs;taunt.spellId=kLocalArmyGhoulTauntSpell;
    guardianTaunts.push_back(taunt);
    LOG_INFO("[LOCAL_PET] owner=",owner.guid," pet=",pets.back().guid," entry=",pets.back().entry," action=army-ghoul health=",pets.back().maxHealth);
    (void)players;
    return true;
}
/// Guardian::UpdateAttackPowerAndDamage's default arm (2 x strength - 20 of the
/// fake create stats) plus the passive's 6.5 % of the owner's attack power;
/// AP / 14 x the attack time on the weapon damage.
uint32_t armyGhoulWeaponBonus(const LocalRealmPet& summon,const LocalRealmPlayer& owner) const {
    const float ownerAp=std::max(0.f,localMeleeStats(owner,*content).attackPower);
    const float ap=2.f*float(kLocalArmyGhoulCreateStrength)-20.f+ownerAp*0.065f;
    return uint32_t(std::clamp(ap/14.f*float(summon.attackPeriodMs)/1000.f,0.f,1000000.f));
}
/// 4.121 the corpses Corpse Explosion set its look on (51270: their display is
/// no longer the native one), until the creature respawns (a new epoch).
std::vector<std::pair<uint64_t,uint64_t>> explodedCorpses;
bool corpseExploded(const LocalRealmNpc& n) const {
    return std::find(explodedCorpses.begin(),explodedCorpses.end(),std::make_pair(n.guid,n.combatEpoch))!=explodedCorpses.end();
}
/// CorpseExplosionCheck: a dead unit, not mechanical or elemental, its native
/// display; or (the explicit target alone) the caster's own living Risen Ghoul.
bool corpseExplosionCorpse(const LocalRealmNpc& n,const LocalRealmPlayer& p) const {
    if(!n.dead||n.mapId!=p.mapId||n.instanceId!=p.instanceId||n.npcUnsummoned||n.npcDespawned||corpseExploded(n))return false;
    const auto type=localNpcCreatureType(n.entry);
    return type!=4&&type!=9;
}
uint64_t corpseExplosionTarget(const LocalRealmPlayer& p,const LocalSpellDefinition& d,uint64_t explicitGuid) {
    float cx=0,cy=0,cz=0;
    if(const auto* v=pet(explicitGuid)) {
        if(v->ownerGuid==p.guid&&v->entry==kLocalRisenGhoulEntry&&!v->dead&&v->health&&v->mapId==p.mapId&&v->instanceId==p.instanceId)return v->guid;
        cx=v->x;cy=v->y;cz=v->z;
    } else if(const auto* n=npc(explicitGuid)) {
        if(n->mapId!=p.mapId||n->instanceId!=p.instanceId)return 0;
        if(corpseExplosionCorpse(*n,p))return n->guid;
        cx=n->x;cy=n->y;cz=n->z;
    } else return 0;
    // the spell's range (TARGET_DEST_TARGET_ANY at the explicit target)
    if(distance2(p.x,p.y,p.z,cx,cy,cz)>40.f*40.f)return 0;
    std::vector<const LocalRealmNpc*> found;
    for(const auto& n:npcs) {
        if(!corpseExplosionCorpse(n,p))continue;
        // Glyph of Corpse Explosion: SPELLMOD_RADIUS +5 yd on 49158's search.
        const float range=d.corpseExplosionSearchRadius+(localGlyphAuraActive(p,*content,59307)?5.f:0.f)+localCreatureCombatReach(content->npc(n.entry));
        if(distance2(cx,cy,cz,n.x,n.y,n.z)<=range*range)found.push_back(&n);
    }
    if(found.empty())return 0;
    return found[meleeRoll(uint32_t(found.size()-1))]->guid;
}
/// 50444 / 47496: shadow damage of a class NONE family spell (never a miss, no
/// critical) at the enemies within the radius of the point, in sight of it.
void corpseExplosionDamage(LocalRealmPlayer& p,uint32_t spellId,uint32_t amount,float x,float y,float z,float radius,
                           const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay) {
    LocalSpellDefinition spell;spell.id=spellId;spell.schoolMask=32;spell.sourceDamageClass=0;spell.spellFamily=15;spell.areaKind=1;spell.sourceAlwaysHit=true;
    std::vector<LocalRealmNpc*> targets;
    for(auto& n:npcs) {
        if(n.dead||!n.health||n.mapId!=p.mapId||n.instanceId!=p.instanceId||!gameplay.canAttack(p,n))continue;
        const auto* def=content->npc(n.entry);
        if(def&&def->immuneAoE)continue;
        const float reach=localCreatureCombatReach(def);
        const float range=radius+reach;
        if(distance2(x,y,z,n.x,n.y,n.z)>range*range)continue;
        if(!localLineOfSightReady(&collision,p.mapId,x,y,z,n.x,n.y,n.z,reach))continue;
        targets.push_back(&n);
    }
    for(auto* n:targets) {
        const auto* def=content->npc(n->entry);
        if(def&&localNpcImmuneToSpell(*def,*n,spell,false)){damageNpc(*n,p,0,players,false,spellId,false,0,nullptr,LocalMeleeOutcome::Immune);continue;}
        damageNpc(*n,p,amount,players,false,spellId);
    }
}
void corpseExplosion(LocalRealmPlayer& p,const LocalSpellDefinition& d,uint64_t target,const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay) {
    if(auto* v=pet(target);v&&v->entry==kLocalRisenGhoulEntry&&v->ownerGuid==p.guid&&!v->dead) {
        const uint32_t amount=uint32_t(uint64_t(v->maxHealth)*kLocalGhoulExplodeHealthPct/100);
        const float x=v->x,y=v->y,z=v->z;
        LOG_INFO("[LOCAL_CORPSE_EXPLOSION] ghoul player=",p.guid," pet=",v->guid," damage=",amount);
        retirePet(v->guid,"exploded",players);
        corpseExplosionDamage(p,kLocalGhoulExplodeSpell,amount,x,y,z,kLocalGhoulExplodeRadius,players,gameplay);
        return;
    }
    auto* n=npc(target);
    if(!n||!n->dead)return;
    explodedCorpses.emplace_back(n->guid,n->combatEpoch);
    if(explodedCorpses.size()>256)explodedCorpses.erase(explodedCorpses.begin());
    LOG_INFO("[LOCAL_CORPSE_EXPLOSION] corpse player=",p.guid," npc=",n->guid," damage=",d.corpseExplosionDamage);
    corpseExplosionDamage(p,d.corpseExplosionSpell,d.corpseExplosionDamage,n->x,n->y,n->z,d.corpseExplosionDamageRadius,players,gameplay);
}

/// 4.340 npc_pet_dk_ebon_gargoyle's timers (pet_dk.cpp:54-260): the despawn
/// countdown, the initial 2 s before the first cast, the 400 ms decision and
/// the Gargoyle Strike in progress.
struct GargoyleState { uint64_t guid=0,castTarget=0; uint32_t lifeMs=kLocalGargoyleLifeMs,initialMs=0,castMs=0; int32_t decisionMs=0; };
std::vector<GargoyleState> gargoyles;
/// UpdateAI: while more than 4 s are left it keeps a victim (the explicit
/// enemy, else the owner's selection - MySelectNextTarget), chases to 40 yd
/// and, on a decision at an 80 % chance once 2 s have passed and no cast runs,
/// casts Gargoyle Strike at it (2 s, then Spell::EffectSchoolDMG: 51-69, 3 a
/// level above 60, plus 0.453 x its spell power - 75 % of the owner's attack
/// power); in the last 4 s it flies off, untouchable and idle.
void gargoyleTick(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmNpc* victim,uint32_t elapsedMs,float dt,
                  const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay,LocalRealmPlayer* human=nullptr) {
    auto it=std::find_if(gargoyles.begin(),gargoyles.end(),[&](const GargoyleState& s){return s.guid==summon.guid;});
    if(it==gargoyles.end()){GargoyleState s;s.guid=summon.guid;s.lifeMs=std::min<uint32_t>(kLocalGargoyleLifeMs,summon.remainingMs);gargoyles.push_back(s);it=gargoyles.end()-1;}
    auto& s=*it;
    s.lifeMs-=std::min(s.lifeMs,elapsedMs);
    if(s.lifeMs<=kLocalGargoyleFlyAwayMs){summon.targetGuid=0;s.castMs=0;return;} // FlyAway
    const auto valid=[&](LocalRealmNpc* n){return n&&!n->dead&&n->health&&!n->transportEntry&&n->mapId==summon.mapId&&n->instanceId==summon.instanceId&&gameplay.canAttack(owner,*n);};
    // P4 pet PvP `human`: a character for the victim (petHumanVictim); MySelectNextTarget takes the owner's selected character too.
    if(human)victim=nullptr;
    else if(!valid(victim)) {
        victim=nullptr;summon.targetGuid=0;
        if(auto* chosen=npc(owner.attackTarget);valid(chosen)){victim=chosen;summon.targetGuid=chosen->guid;}
        else if(auto* character=petHumanVictim(summon,owner,owner.attackTarget,players)){human=character;summon.targetGuid=character->guid;}
    }
    if(!victim&&!human){s.castMs=0;return;}
    s.initialMs+=elapsedMs;
    const float vx=human?human->x:victim->x,vy=human?human->y:victim->y,vz=human?human->z:victim->z;
    const float reach=human?kLocalDefaultCombatReach:localCreatureCombatReach(content->npc(victim->entry));
    const float squared=distance2(summon.x,summon.y,summon.z,vx,vy,vz);
    const bool inRange=localWithinCombatRange(squared,kLocalGargoyleStrikeRange,kLocalGargoyleCombatReach,reach)&&
        (human?localLineOfSightReadyPlayers(&collision,summon.mapId,summon.x,summon.y,summon.z,vx,vy,vz):
               localLineOfSightReady(&collision,summon.mapId,summon.x,summon.y,summon.z,vx,vy,vz,reach));
    if(s.castMs) {
        if(s.castMs>elapsedMs){s.castMs-=elapsedMs;return;}
        s.castMs=0;
        auto* target=npc(s.castTarget);
        auto* character=valid(target)?nullptr:petHumanVictim(summon,owner,s.castTarget,players);
        if(valid(target)||character) {
            uint32_t base=kLocalGargoyleStrikeMin+meleeRoll(kLocalGargoyleStrikeMax-kLocalGargoyleStrikeMin);
            if(summon.level>=60)base+=uint32_t(summon.level-60)*3u;
            const float power=std::max(0.f,localMeleeStats(owner,*content).attackPower)*float(kLocalGargoyleApSpellPowerPct)/100.f;
            base+=uint32_t(std::clamp(power*kLocalGargoyleStrikeCoefficient,0.f,1000000.f));
            if(character)guardianSpellDamageHuman(summon,owner,*character,kLocalGargoyleStrikeSpell,8u,base,0.f,false,players);
            else guardianSpellDamage(summon,owner,*target,kLocalGargoyleStrikeSpell,8u,base,0.f,false,players);
        }
        return;
    }
    if(!inRange) { // MoveChase(victim, 40)
        const float dist=std::sqrt(std::max(0.f,squared));
        const float step=std::min(dt*7.0f,std::max(0.f,dist-kLocalGargoyleStrikeRange+1.f));
        if(dist>0.f&&step>0.f){summon.x+=(vx-summon.x)/dist*step;summon.y+=(vy-summon.y)/dist*step;summon.z+=(vz-summon.z)/dist*step;}
    }
    s.decisionMs-=int32_t(elapsedMs);
    if(s.decisionMs>0)return;
    s.decisionMs+=int32_t(kLocalGargoyleDecisionMs);
    if(s.initialMs<kLocalGargoyleInitialCastMs||meleeRoll(9999)<2000||!inRange)return;
    const uint64_t castTarget=human?human->guid:victim->guid;
    s.castMs=kLocalGargoyleStrikeCastMs;s.castTarget=castTarget;
    LocalCombatEvent cast{0,summon.guid,castTarget,kLocalGargoyleStrikeSpell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    cast.attackType=LocalCombatAttackType::Magic;cast.spellTypeMask=7;cast.schoolMask=8;emitCombatEvent(cast,players);
}
/// 4.348 spell_rog_killing_spree: the enemies of the cast's DEST_AREA_ENEMY
/// (around the rogue, within the radius plus their reach and in sight) are the
/// aura script's list; each PERIODIC_DUMMY tick (one at the application:
/// SPELL_ATTR5_EXTRA_INITIAL_PERIOD) takes a random one still a valid attack
/// target, teleports the rogue behind it (57840, NearTeleportTo) and casts the
/// main-hand strike 57841, whose TRIGGER_SPELL 57842 strikes with the off hand
/// at the unit it hit.
struct KillingSpreeState { uint64_t owner=0; uint32_t spell=0,nextMs=0; std::vector<uint64_t> targets; };
std::vector<KillingSpreeState> killingSprees;
std::vector<uint64_t> killingSpreeTargets(const LocalRealmPlayer& p,const LocalSpellDefinition& d) {
    std::vector<uint64_t> out;
    for(auto& n:npcs) {
        if(n.dead||n.mapId!=p.mapId||n.instanceId!=p.instanceId||n.npcUnsummoned||n.npcDespawned||!npcAttackableBy(p,n))continue;
        const float reach=localCreatureCombatReach(content->npc(n.entry));
        const float range=d.killingSpreeRadius+reach;
        const float dist=distance2(p.x,p.y,p.z,n.x,n.y,n.z);
        if(!std::isfinite(dist)||dist>range*range)continue;
        if(!localLineOfSightReady(&collision,p.mapId,p.x,p.y,p.z,n.x,n.y,n.z,reach))continue;
        out.push_back(n.guid);
    }
    return out;
}
void startKillingSpree(LocalRealmPlayer& p,const LocalSpellDefinition& d,std::vector<uint64_t> targets,const std::vector<LocalRealmPlayer*>& players) {
    std::erase_if(killingSprees,[&](const KillingSpreeState& s){return s.owner==p.guid;});
    killingSprees.push_back({p.guid,d.id,0,std::move(targets)});
    tickKillingSprees(0,players);
}
void killingSpreeStrike(LocalRealmPlayer& p,LocalRealmNpc& n,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
    if(!p.flight.active&&!p.transportEntry) {
        const float angle=n.orientation+3.14159265358979f;
        float distance=d.killingSpreeBehindDistance+localCreatureCombatReach(content->npc(n.entry));
        if(!collision.empty()) {
            const float hit=collision.firstHitDistance(n.mapId,n.x,n.y,n.z+2.f,n.x+distance*std::cos(angle),n.y+distance*std::sin(angle),n.z+2.f,false);
            if(std::isfinite(hit)&&hit<distance)distance=std::max(0.f,hit-0.5f);
        }
        p.x=n.x+distance*std::cos(angle);p.y=n.y+distance*std::sin(angle);p.z=n.z;p.orientation=n.orientation;
        ++p.positionRevision;regionTimer=1;
    }
    bool landed=false;
    for(const uint32_t childId:{d.killingSpreeStrikeSpell,d.killingSpreeOffStrikeSpell}) {
        if(n.dead||p.dead)break;
        const bool off=childId==d.killingSpreeOffStrikeSpell;
        if(off&&!landed)break; // the trigger rides the main strike's hit
        const auto* child=content->spell(childId);
        if(!child||!child->unsupportedReason.empty()||!child->triggeredOnly)break;
        if(off&&!localMeleeStats(p,*content).offHand)break;
        const auto* threatRow=localSpellThreatRow(*child);
        const float initial=localSpellInitialThreat(*child,threatRow&&threatRow->apPctMod!=0.f?localMeleeStats(p,*content).attackPower:0.f);
        if(initial>0.f&&std::isfinite(initial)){addThreat(n,p.guid,uint64_t(std::min(1.0e9,double(initial)*1000.0)));selectThreatTarget(n,players);}
        landed=castScriptMeleeChild(p,n,*child,spellAmount(p,*child,false),players,off,100.f);
    }
    LOG_INFO("[LOCAL_KILLING_SPREE] player=",p.guid," npc=",n.guid," to=",p.x,",",p.y);
}
void tickKillingSprees(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(auto& s:killingSprees) {
        auto* p=player(s.owner,players);
        const auto* d=content->spell(s.spell);
        const bool held=p&&!p->dead&&p->health&&d&&d->killingSpreeIntervalMs&&std::any_of(p->statAuras.begin(),p->statAuras.end(),[&](const LocalStatAura& a){
            return a.spellId==s.spell&&a.remainingMs&&a.mapId==p->mapId&&a.instanceId==p->instanceId;});
        if(!held){s.owner=0;continue;}
        if(s.nextMs>elapsedMs){s.nextMs-=elapsedMs;continue;}
        const uint32_t over=elapsedMs-s.nextMs;
        s.nextMs=d->killingSpreeIntervalMs-std::min<uint32_t>(over,d->killingSpreeIntervalMs-1);
        while(!s.targets.empty()) {
            const size_t i=meleeRoll(uint32_t(s.targets.size()-1));
            auto* n=npc(s.targets[i]);
            if(!n||n->dead||n->mapId!=p->mapId||n->instanceId!=p->instanceId||n->npcDespawned||!npcAttackableBy(*p,*n)) {
                s.targets.erase(s.targets.begin()+std::ptrdiff_t(i));continue;
            }
            killingSpreeStrike(*p,*n,*d,players);
            break;
        }
    }
    std::erase_if(killingSprees,[](const KillingSpreeState& s){return !s.owner;});
}
/// 4.351 Ghoul Frenzy at the knight's ghoul (TARGET_UNIT_PET: the Risen Ghoul she
/// owns): MOD_MELEE_HASTE on its swing period and OBS_MOD_HEALTH, the % of its
/// maximum health every amplitude, for the aura's duration; a recast refreshes.
struct GhoulFrenzyState { uint64_t pet=0; uint32_t spell=0,remainingMs=0,tickMs=0,intervalMs=0; uint8_t healPct=0,hastePct=0; };
std::vector<GhoulFrenzyState> ghoulFrenzies;
LocalRealmPet* ownedGhoul(const LocalRealmPlayer& p) {
    for(auto& v:pets)if(v.ownerGuid==p.guid&&!v.dead&&v.health&&v.mapId==p.mapId&&v.instanceId==p.instanceId&&ghoulState(v.guid))return &v;
    return nullptr;
}
void startGhoulFrenzy(LocalRealmPlayer& p,const LocalSpellDefinition& d,uint32_t durationMs) {
    auto* ghoul=ownedGhoul(p);
    if(!ghoul||!durationMs)return;
    std::erase_if(ghoulFrenzies,[&](const GhoulFrenzyState& s){return s.pet==ghoul->guid;});
    ghoulFrenzies.push_back({ghoul->guid,d.id,durationMs,d.ghoulFrenzyIntervalMs,d.ghoulFrenzyIntervalMs,d.ghoulFrenzyHealPct,d.ghoulFrenzyHastePct});
    LOG_INFO("[LOCAL_GHOUL] frenzy owner=",p.guid," ghoul=",ghoul->guid," ms=",durationMs);
}
uint32_t ghoulFrenzyPeriod(uint64_t pet,uint32_t periodMs) const {
    for(const auto& s:ghoulFrenzies)if(s.pet==pet&&s.remainingMs&&s.hastePct)return std::max<uint32_t>(1,uint32_t(uint64_t(periodMs)*100/(100u+s.hastePct)));
    return periodMs;
}
void tickGhoulFrenzies(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(auto& s:ghoulFrenzies) {
        auto* ghoul=pet(s.pet);
        if(!ghoul||ghoul->dead||!ghoul->health){s.remainingMs=0;continue;}
        uint32_t left=elapsedMs;
        while(s.intervalMs&&s.healPct&&left>=s.tickMs&&s.remainingMs>=s.tickMs) {
            left-=s.tickMs;s.remainingMs-=s.tickMs;s.tickMs=s.intervalMs;
            const uint32_t gain=uint32_t(uint64_t(ghoul->maxHealth)*s.healPct/100);
            const auto before=ghoul->health;
            ghoul->health=uint32_t(std::min<uint64_t>(ghoul->maxHealth,uint64_t(ghoul->health)+gain));
            emitCombatEvent({0,ghoul->ownerGuid,ghoul->guid,s.spell,ghoul->mapId,ghoul->instanceId,gain,ghoul->health-before,0,
                LocalCombatEventKind::PeriodicHeal,false,0,LocalMeleeOutcome::Hit},players);
        }
        if(s.healPct&&s.intervalMs)s.tickMs-=std::min(s.tickMs,left);
        s.remainingMs-=std::min(s.remainingMs,left);
    }
    std::erase_if(ghoulFrenzies,[](const GhoulFrenzyState& s){return !s.remainingMs;});
}
/// 4.358 spell_warl_demonic_empowerment by the demon's family (its summon spell):
/// the Voidwalker's MOD_INCREASE_HEALTH of CountPctFromMaxHealth (maximum and
/// current health), the Felguard's MELEE_SLOW haste on its swing period, the
/// Imp's MOD_SPELL_CRIT_CHANCE on Firebolt. A recast refreshes the demon's aura.
/// Not modelled: Succubus 54435 (invisibility), Felhunter 54509 (self dispel of
/// pet debuffs the realm does not keep), Voidwalker MOD_THREAT and the Felguard's
/// stun immunity (owned demons take no stun here).
struct DemonicEmpowermentState { uint64_t pet=0; uint32_t spell=0,remainingMs=0,healthBonus=0; uint8_t kind=0,pct=0; };
std::vector<DemonicEmpowermentState> demonicEmpowerments;
void endDemonicEmpowerment(const DemonicEmpowermentState& s) {
    if(auto* demon=pet(s.pet);demon&&s.healthBonus) {
        demon->maxHealth=demon->maxHealth>s.healthBonus?demon->maxHealth-s.healthBonus:1u;
        demon->health=std::min(demon->health,demon->maxHealth);
    }
}
void startDemonicEmpowerment(LocalRealmPlayer& p,const LocalSpellDefinition& d) {
    auto* demon=controlledPetOf(p.guid);
    if(!demon||demon->dead||!demon->health)return;
    const int k=demon->summonSpellId==697u?0:demon->summonSpellId==30146u?1:demon->summonSpellId==688u?2:-1;
    if(k<0||!d.demonicEmpowermentPct[k]||!d.demonicEmpowermentMs[k])return;
    for(const auto& s:demonicEmpowerments)if(s.pet==demon->guid)endDemonicEmpowerment(s);
    std::erase_if(demonicEmpowerments,[&](const DemonicEmpowermentState& s){return s.pet==demon->guid;});
    DemonicEmpowermentState state{demon->guid,d.id,d.demonicEmpowermentMs[k],0,uint8_t(k),d.demonicEmpowermentPct[k]};
    if(k==0) {
        state.healthBonus=uint32_t(uint64_t(demon->maxHealth)*state.pct/100);
        demon->maxHealth=uint32_t(std::min<uint64_t>(10000000,uint64_t(demon->maxHealth)+state.healthBonus));
        demon->health=uint32_t(std::min<uint64_t>(demon->maxHealth,uint64_t(demon->health)+state.healthBonus));
    }
    demonicEmpowerments.push_back(state);
    LOG_INFO("[LOCAL_PET] demonic empowerment owner=",p.guid," demon=",demon->guid," kind=",k," ms=",state.remainingMs);
}
uint32_t demonicEmpowermentPeriod(uint64_t demon,uint32_t periodMs) const {
    for(const auto& s:demonicEmpowerments)if(s.pet==demon&&s.kind==1&&s.remainingMs)return std::max<uint32_t>(1,uint32_t(uint64_t(periodMs)*100/(100u+s.pct)));
    return periodMs;
}
int demonicEmpowermentCrit(uint64_t demon) const {
    for(const auto& s:demonicEmpowerments)if(s.pet==demon&&s.kind==2&&s.remainingMs)return s.pct;
    return 0;
}
void tickDemonicEmpowerments(uint32_t elapsedMs) {
    for(auto& s:demonicEmpowerments) {
        auto* demon=pet(s.pet);
        if(!demon||demon->dead||!demon->health||s.remainingMs<=elapsedMs){endDemonicEmpowerment(s);s.remainingMs=0;continue;}
        s.remainingMs-=elapsedMs;
    }
    std::erase_if(demonicEmpowerments,[](const DemonicEmpowermentState& s){return !s.remainingMs;});
}
/// 4.354 npc_pet_mage_mirror_image's CasterAI (CombatAI.cpp:110-173): a victim -
/// the explicit one, else the owner's selection or a creature fighting the owner
/// (REACT_DEFENSIVE) - chased to 30 yd (the shortest maxRange of its spells); on
/// engaging one of its two spells at random is cast and each is scheduled at its
/// realCooldown (+ the cast's own time), every executed event recast after
/// (cast time or 500 ms) + realCooldown: Frostbolt (3 s cast, cooldown 0) and
/// Fire Blast (instant, 6 s). Damage: the row's dice + spell_bonus_data's
/// coefficient x its spell power (spell_mage_pet_scaling: 33 % of the mage's
/// frost spell power). It never swings; the first 1.2 s it holds (_delayAttack).
struct MirrorImageState { uint64_t guid=0,castTarget=0; uint32_t castMs=0,castSpell=0,delayMs=1200; int32_t frostboltMs=0,fireBlastMs=0; bool engaged=false; };
std::vector<MirrorImageState> mirrorImages;
void mirrorImageHit(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmNpc* target,LocalRealmPlayer* human,uint32_t spell,const std::vector<LocalRealmPlayer*>& players,
                    const LocalGameplay& gameplay) {
    const bool frost=spell==kLocalMirrorImageFrostbolt,water=spell==kLocalWaterboltSpell;
    // Waterbolt: 256-328 + spell_bonus_data's 0.83 x the elemental's spell
    // power (spell_mage_pet_scaling: 33 % of the mage's frost spell power).
    const uint32_t base=water?256u+meleeRoll(72):frost?163u+meleeRoll(6):88u+meleeRoll(10);
    const float power=std::max(0.f,float(localPlayerSpellPower(owner,*content,false,16u)))*0.33f;
    const uint32_t amount=base+uint32_t(std::clamp(power*(water?0.83f:frost?0.3f:0.15f),0.f,1000000.f));
    if(human)guardianSpellDamageHuman(summon,owner,*human,spell,frost||water?16u:4u,amount,0.f,false,players); // P4 pet PvP
    else if(target)guardianSpellDamage(summon,owner,*target,spell,frost||water?16u:4u,amount,0.f,false,players);
    (void)gameplay;
}
// P4 pet PvP `human`: a character for the victim (the outer acquisition's petHumanVictim): the same chase, casts and timers.
void mirrorImageTick(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmNpc* victim,uint32_t elapsedMs,float dt,
                     const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay,LocalRealmPlayer* human=nullptr) {
    auto it=std::find_if(mirrorImages.begin(),mirrorImages.end(),[&](const MirrorImageState& s){return s.guid==summon.guid;});
    if(it==mirrorImages.end()){MirrorImageState s;s.guid=summon.guid;if(summon.entry==kLocalWaterElementalEntry)s.delayMs=0;mirrorImages.push_back(s);it=mirrorImages.end()-1;}
    auto& s=*it;
    s.delayMs-=std::min(s.delayMs,elapsedMs);
    const auto valid=[&](LocalRealmNpc* n){return n&&!n->dead&&n->health&&!n->transportEntry&&n->mapId==summon.mapId&&n->instanceId==summon.instanceId&&gameplay.canAttack(owner,*n);};
    if(human)victim=nullptr;
    else if(!valid(victim)) {
        victim=nullptr;summon.targetGuid=0;
        if(auto* chosen=npc(owner.attackTarget);valid(chosen))victim=chosen;
        else for(auto& n:npcs)if(!n.dead&&n.targetGuid==owner.guid&&valid(&n)){victim=&n;break;}
        if(victim)summon.targetGuid=victim->guid;
    }
    if(s.castMs) { // the cast in progress lands on its target
        if(s.castMs>elapsedMs){s.castMs-=elapsedMs;}
        else {
            s.castMs=0;
            if(auto* target=npc(s.castTarget);valid(target))mirrorImageHit(summon,owner,target,nullptr,s.castSpell,players,gameplay);
            else if(auto* character=petHumanVictim(summon,owner,s.castTarget,players))mirrorImageHit(summon,owner,nullptr,character,s.castSpell,players,gameplay);
        }
    }
    if((!victim&&!human)||s.delayMs){s.castMs=0;return;}
    const uint64_t victimGuid=human?human->guid:victim->guid;
    const float vx=human?human->x:victim->x,vy=human?human->y:victim->y,vz=human?human->z:victim->z;
    const float reach=human?kLocalDefaultCombatReach:localCreatureCombatReach(content->npc(victim->entry));
    const float squared=distance2(summon.x,summon.y,summon.z,vx,vy,vz);
    // the Water Elemental (PetAI with Waterbolt on autocast): 45 yd, a 2.5 s
    // cast recast as soon as the last one lands; it neither swings nor Freezes here.
    const bool water=summon.entry==kLocalWaterElementalEntry;
    const float maxRange=water?45.f:30.f;
    const bool inRange=localWithinCombatRange(squared,maxRange,1.5f,reach)&&
        (human?localLineOfSightReadyPlayers(&collision,summon.mapId,summon.x,summon.y,summon.z,vx,vy,vz):
               localLineOfSightReady(&collision,summon.mapId,summon.x,summon.y,summon.z,vx,vy,vz,reach));
    if(!inRange) { // MoveChase(victim, m_attackDist)
        const float dist=std::sqrt(std::max(0.f,squared));
        const float step=std::min(dt*7.0f,std::max(0.f,dist-maxRange+1.f));
        if(dist>0.f&&step>0.f){summon.x+=(vx-summon.x)/dist*step;summon.y+=(vy-summon.y)/dist*step;summon.z+=(vz-summon.z)/dist*step;}
    }
    const auto cast=[&](uint32_t spell) {
        if(!inRange)return false;
        LocalCombatEvent started{0,summon.guid,victimGuid,spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        started.attackType=LocalCombatAttackType::Magic;started.spellTypeMask=1;started.schoolMask=spell==kLocalMirrorImageFireBlast?4u:16u;emitCombatEvent(started,players);
        if(spell==kLocalMirrorImageFrostbolt||spell==kLocalWaterboltSpell){s.castMs=spell==kLocalWaterboltSpell?2500:3000;s.castSpell=spell;s.castTarget=victimGuid;}
        else mirrorImageHit(summon,owner,victim,human,spell,players,gameplay);
        return true;
    };
    if(water) {
        s.engaged=true;
        if(!s.castMs)cast(kLocalWaterboltSpell);
        return;
    }
    if(!s.engaged) { // JustEngagedWith
        s.engaged=true;
        const bool frostFirst=meleeRoll(1)==0;
        s.frostboltMs=0;s.fireBlastMs=6000;
        if(frostFirst){if(cast(kLocalMirrorImageFrostbolt))s.frostboltMs+=3000;}
        else cast(kLocalMirrorImageFireBlast);
        return;
    }
    s.frostboltMs-=int32_t(elapsedMs);s.fireBlastMs-=int32_t(elapsedMs);
    if(s.castMs)return; // IsActionPreventedByCasting
    // EventMap::ExecuteEvent: the earliest due event.
    const bool frostDue=s.frostboltMs<=0,fireDue=s.fireBlastMs<=0;
    if(!frostDue&&!fireDue)return;
    const bool frost=frostDue&&(!fireDue||s.frostboltMs<=s.fireBlastMs);
    if(!cast(frost?kLocalMirrorImageFrostbolt:kLocalMirrorImageFireBlast))return;
    if(frost)s.frostboltMs=3000;else s.fireBlastMs=6500;
}
/// 4.355 Spell::SummonGuardian of 57879 at the trap (TARGET_DEST_CASTER_SUMMON: a
/// random point of the radius): the vipers and the venomous snakes for the
/// spell's duration, owned by the hunter; npc_pet_hunter_snake_trap's
/// InitializeAI: 107 x (level - 40) x 0.025 health, the swing delayed by a few
/// milliseconds each, its first victim a creature fighting the owner (here the
/// one that set the trap off).
struct SnakeState { uint64_t guid=0; uint32_t spellMs=0; };
std::vector<SnakeState> snakes;
void summonSnakeTrap(LocalRealmPlayer& owner,const LocalSpellDefinition& d,float x,float y,float z,LocalRealmNpc* victim) {
    for(unsigned kind=0;kind<2;++kind)for(unsigned i=0;i<d.snakeTrapCounts[kind];++i) {
        if(pets.size()-localTotemCount(pets)+1>kLocalMaxPets)return;
        if(size_t(std::count_if(pets.begin(),pets.end(),[&](const LocalRealmPet& v){return v.ownerGuid==owner.guid&&v.kind==LocalPetKind::Guardian;}))>=kLocalMaxGuardiansPerOwner)return;
        const uint32_t entry=kind?kLocalVenomousSnakeEntry:kLocalViperEntry;
        const auto* def=content->npc(entry);
        if(!def)return;
        LocalRealmPet summon;
        summon.guid=allocatePetGuid(owner.instanceId);summon.ownerGuid=owner.guid;summon.summonEpoch=allocateSummonEpoch();
        summon.entry=entry;summon.displayId=def->displayId;summon.mapId=owner.mapId;summon.instanceId=owner.instanceId;
        summon.summonSpellId=d.id;summon.kind=LocalPetKind::Guardian;summon.resourceType=0;
        applyPetLevelStats(summon,owner.level);
        summon.maxHealth=std::max<uint32_t>(1,uint32_t(107.f*float(std::max(0,int(summon.level)-40))*0.025f));summon.health=summon.maxHealth;
        summon.attackPeriodMs+=meleeRoll(6);
        const float angle=float(meleeRoll(6283))/1000.f,distance=d.snakeTrapRadius*std::sqrt(float(meleeRoll(1000))/1000.f);
        summon.x=x+std::cos(angle)*distance;summon.y=y+std::sin(angle)*distance;summon.z=z;summon.orientation=angle;
        summon.remainingMs=d.snakeTrapDurationMs;summon.name=def->name;
        if(victim&&!victim->dead)summon.targetGuid=victim->guid;
        if(!validLocalPet(summon))return;
        pets.push_back(std::move(summon));
        snakes.push_back({pets.back().guid,3000});
        LOG_INFO("[LOCAL_PET] owner=",owner.guid," pet=",pets.back().guid," entry=",entry," action=snake_trap spell=",d.id);
    }
}
/// The venomous snake's Deadly Poison Passive (PROC_FLAG_DONE_MELEE_AUTO_ATTACK,
/// 50 %) on a landed swing and the viper's UpdateAI timer: every 3 s, at 33 %,
/// Mind-numbing or Crippling Poison at its victim. Mind-numbing's MOD_CASTING_SPEED
/// is not carried (a deviation); Crippling is the creature snare -50 % for 12 s.
void snakeSwingLanded(const LocalRealmPet& summon,LocalRealmNpc& target) {
    if(summon.entry!=kLocalVenomousSnakeEntry||target.dead||meleeRoll(99)>=50)return;
    std::erase_if(petDots,[&](const PetDot& d){return d.pet==summon.guid&&d.target==target.guid&&d.spell==kLocalSnakeDeadlyPoisonSpell;});
    petDots.push_back({summon.guid,target.guid,target.combatEpoch,kLocalSnakeDeadlyPoisonSpell,15u,2000u,2000u,8000u,8u});
}
void snakeTick(const LocalRealmPet& summon,const LocalRealmPlayer& owner,LocalRealmNpc* victim,uint32_t elapsedMs) {
    if(summon.entry!=kLocalViperEntry)return;
    auto it=std::find_if(snakes.begin(),snakes.end(),[&](const SnakeState& s){return s.guid==summon.guid;});
    if(it==snakes.end())return;
    if(it->spellMs>elapsedMs){it->spellMs-=elapsedMs;return;}
    it->spellMs=3000;
    if(!victim||victim->dead||meleeRoll(2)!=0||meleeRoll(1)==0)return; // 33 %, then Mind-numbing (not carried) or Crippling
    LocalSpellDefinition crippling;crippling.id=kLocalSnakeCripplingSpell;crippling.snarePercent=50;crippling.schoolMask=8;crippling.durationMs=12000;
    if(const auto* def=content->npc(victim->entry);def&&!localNpcImmuneToSpell(*def,*victim,crippling,false))applyCharacterSnare(owner,*victim,crippling,12000);
}

// Eye of Kilrogg (126): Spell::EffectSummonType's SUMMON_CATEGORY_PUPPET of
// creature 4277 at the caster, which the warlock possesses for the channel. It
// carries no AI here (the caster steers it, LocalAction::PossessMove), is passive
// and goes with the channel.
uint64_t summonPossessEye(LocalRealmPlayer& p,const LocalSpellDefinition& d,uint32_t durationMs) {
    const auto* def=content->npc(d.possessEyeEntry);
    if(!def||!durationMs||pets.size()-localTotemCount(pets)>=kLocalMaxPets)return 0;
    LocalRealmPet eye;
    eye.guid=allocatePetGuid(p.instanceId);eye.ownerGuid=p.guid;eye.summonEpoch=allocateSummonEpoch();
    eye.entry=d.possessEyeEntry;eye.displayId=def->displayId;eye.mapId=p.mapId;eye.instanceId=p.instanceId;
    eye.summonSpellId=d.id;eye.kind=LocalPetKind::Guardian;eye.resourceType=0;
    applyPetLevelStats(eye,p.level);
    eye.react=LocalPetReact::Passive;eye.remainingMs=durationMs;eye.name=def->name;
    eye.x=p.x+std::cos(p.orientation);eye.y=p.y+std::sin(p.orientation);eye.z=p.z;eye.orientation=p.orientation;
    if(!validLocalPet(eye))return 0;
    pets.push_back(std::move(eye));
    return pets.back().guid;
}

// Dancing Rune Weapon: the DK whose hits the rune weapon repeats, and the
// proc aura's remaining duration.
std::unordered_map<uint64_t,uint32_t> dancingRuneWeapons;
