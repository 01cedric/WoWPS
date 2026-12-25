// Included inside Impl after the shared real-character aura container.
// Plain magic DoTs only. Mixed direct/control/area/leech/trigger/script effects
// remain fail-closed; a human target is never represented as a creature.
bool humanPeriodicSpellProfile(const LocalSpellDefinition& d) const {
    if(humanSeedChild(d)) { // P4 Seed of Corruption: its PERIODIC_DAMAGE and the DUMMY's buffer (applyHumanPeriodic, playerSeedDamageTaken)
        auto plain=d;plain.seedBuffer=plain.seedExplosionSpell=0;plain.sourceProjectileSpeed=0.f;
        return humanPeriodicSpellProfile(plain);
    }
    if(!localHasPeriodicDamage(d)||d.damage||d.controlProfile||!d.durationMs||d.durationMs>600000||
       !d.periodicIntervalMs||d.periodicIntervalMs>d.durationMs||d.indefiniteDuration||
       d.sourceExtraInitialPeriod||(d.sourceLimitN&&!d.leechPermille)||(d.schoolMask&1u)||(d.leechPermille&&d.channelProfile)||(localHasCharacterDebuff(d)&&!humanDebuffFields(d))||
       d.seedBuffer||d.seedExplosionSpell||d.periodicCastSpell||d.periodicDispelSpell||
       d.npcPeriodicPct||d.npcPeriodicLeech||d.npcPeriodicManaLeech||d.npcPeriodicTriggerSpellId||
       d.npcRemovedAtFullHealth||d.controlRemovalSpell||d.npcRemovalSpellId)return false;
    auto shape=d;shape.damage=1;shape.periodicDamage=shape.periodicDamageMax=shape.periodicIntervalMs=0;
    shape.periodicDamagePerLevel=0;
    // P4 spell_warl_curse_of_agony (-980) at a character: its only hook is the tick ramp humanPeriodicTick applies.
    if(localSpellScript(d)==LocalSpellScript::CurseOfAgony)shape.id=shape.firstRankSpell=0;
    shape.leechPermille=0;humanClearDebuffFields(shape); // P4 Devouring Plague's PERIODIC_LEECH, Insect Swarm's MOD_HIT_CHANCE (humanDebuffFields)
    return humanDirectSpellProfile(shape);
}
/// P4 spell_warl_seed_of_corruption_dummy's detonation (27285 ..): a triggered MAGIC class area of school damage at the holder's place
/// (TARGET_UNIT_DEST_AREA_ENEMY), which castGroundChannelChild / castHumanAreaChild land.
const LocalSpellDefinition* humanSeedChild(const LocalSpellDefinition& d) const {
    const auto* child=d.seedBuffer&&d.seedExplosionSpell?content->spell(d.seedExplosionSpell):nullptr;
    if(!child||!child->triggeredOnly||!child->unsupportedReason.empty()||!child->damage||child->sourceDamageClass!=1||child->areaKind!=1||
       !child->areaAtTarget||!(child->areaRadius>0.f)||child->areaRadius>30.f||localHasPeriodicDamage(*child)||child->controlProfile||
       !std::isfinite(d.sourceProjectileSpeed)||d.sourceProjectileSpeed<0.f)return nullptr;
    return child;
}
/// P4 a pure periodic aura with a missile's travel time at the character (Seed of Corruption's SpellInfo::Speed): the hit rolled at
/// the cast, the aura landing after TargetInfo::timeDelay (humanMissiles: landHumanMagicRiders at the impact).
LocalMeleeOutcome hitHumanPeriodic(LocalRealmPlayer& source,LocalRealmPlayer& target,const LocalSpellDefinition& d,uint32_t duration,
                                   LocalMeleeOutcome outcome,const std::vector<LocalRealmPlayer*>& players) {
    const bool flies=d.sourceProjectileSpeed>0.f&&(!localOutcomeNullifiesDamage(outcome)||outcome==LocalMeleeOutcome::Reflect);
    if(!flies)return applyHumanPeriodic(source,target,d,duration,outcome,players);
    if(humanMissiles.size()<MaxNpcs*4)humanMissiles.push_back({source.guid,target.guid,d.id,0,std::max(1u,humanMissileDelay(source,target,d)),duration,target.mapId,target.instanceId,outcome});
    return outcome;
}
bool humanPeriodicRoom(const LocalRealmPlayer& source,const LocalRealmPlayer& target,const LocalSpellDefinition& d) const {
    size_t retained=0;bool replaces=false;
    for(const auto& a:npcPeriodic)if(a.remaining&&a.target==target.guid){
        const auto* old=content->spell(a.spell);
        if((a.spell==d.id&&a.caster==source.guid)||(old&&!localAuraCanStackWith(*content,d,source.guid,*old,a.caster))){replaces=true;continue;}
        ++retained;
    }
    return retained<MaxNpcPeriodicPerTarget&&(replaces||npcPeriodic.size()<MaxNpcs*8);
}
uint64_t nextHumanPeriodicGeneration=0;
/// AuraEffect::CalculateAmount of a character's PERIODIC_DAMAGE (the DOT bonus, Serpent Sting under Hunter's Mark), the hasted
/// amplitude, the tick's critical chance after the resilience, and the tick identity tickHumanPeriodic follows.
void fillHumanPeriodic(const LocalRealmPlayer& source,const LocalRealmPlayer& target,const LocalSpellDefinition& d,NpcPeriodic& aura,uint32_t presetAmount=0) {
    const auto& c=*content;
    aura.interval=aura.next=localPlayerHastedPeriodic(source,c,d,d.periodicIntervalMs);
    aura.amount=presetAmount?presetAmount:localSpellAmountAfterTalents(source,c,d,localSpellAmountWithBonus(source,c,d,
        localSpellEffectAmountAfterTalents(source,c,d,
            scaledSpellAmount(source,d,d.periodicDamage,d.periodicDamageMax,d.periodicDamagePerLevel),true,0),true,false,
        localRangedWeaponSpell(d)&&d.sourceDamageClass!=2?humanRangedAttackerAp(target):0),true); // P4 Serpent Sting under Hunter's Mark
    // P4 Unit::SpellDamageBonusDone's DoneTotalMod for Drain Soul (warlock flags[0] 0x4000): x4 at a character not above 25 % health.
    if(d.spellFamily==5&&(d.spellFamilyFlags[0]&0x4000u)&&d.channelProfile==8&&float(target.health)<=float(target.maxHealth)*25.f/100.f)
        aura.amount=uint32_t(std::min<uint64_t>(1000000,uint64_t(aura.amount)*4));
    const auto crit=localPeriodicCritChanceBasisPoints(&source,c,d);
    const auto resilience=humanResilienceBonus(target,2);
    if(crit&&resilience)aura.humanPeriodicCritBasisPoints=uint16_t(std::clamp(
        int(float(crit)-100.f*(localIncomingCritReductionPct(target,c)+*resilience)),0,10000));
    if(!++nextHumanPeriodicGeneration)++nextHumanPeriodicGeneration;
    aura.humanPeriodicGeneration=nextHumanPeriodicGeneration;aura.humanTicks=0;
}
// P4 `presetAmount`: a MELEE / RANGED class bleed's tick computed by executeCastSpell's producer (the combo points' share,
// spell_warr_rend's weapon bonus, the physical talents) - AuraEffect::CalculateAmount as for a creature victim.
LocalMeleeOutcome applyHumanPeriodic(LocalRealmPlayer& source,LocalRealmPlayer& explicitTarget,const LocalSpellDefinition& d,
                                    uint32_t duration,LocalMeleeOutcome outcome,const std::vector<LocalRealmPlayer*>& players,uint32_t presetAmount=0){
    LocalRealmPlayer* target=&explicitTarget;uint64_t reflector=0;
    if(outcome==LocalMeleeOutcome::Reflect){
        LocalCombatEvent event{0,source.guid,target->guid,d.id,source.mapId,source.instanceId,1,0,0,LocalCombatEventKind::SpellHit};
        event.outcome=outcome;event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=4;
        event.reflectionOnly=true;event.reflectionSource=target->guid;emitCombatEvent(event,players);
        reflector=target->guid;target=&source;outcome=humanMagicHit(source,source,d);
    }
    if(!localOutcomeNullifiesDamage(outcome)){
        int32_t mod=0;
        if(d.dispelType)for(const auto& a:target->statAuras)
            if(a.remainingMs&&a.mapId==target->mapId&&a.instanceId==target->instanceId)
                if(const auto* buff=content->spell(a.spellId);buff&&buff->buffDispelDurationType==d.dispelType)mod+=buff->buffDispelDurationPct;
        if(mod)duration=uint32_t(std::max<int64_t>(0,int64_t(duration)+int64_t(duration)*std::max(-100,mod)/100));
        if(!duration)outcome=LocalMeleeOutcome::Immune;
    }
    if(!localOutcomeNullifiesDamage(outcome)){
        const auto& c=*content;
        breakStealth(*target); // P4 Stealth / Prowl's proc charge: a hostile periodic aura that hit (PROC_SPELL_TYPE_NO_DMG_HEAL)
        NpcPeriodic aura;aura.caster=source.guid;aura.target=target->guid;aura.spell=d.id;
        aura.mapId=target->mapId;aura.instanceId=target->instanceId;aura.casterLevel=source.level;
        aura.durationMs=aura.remaining=duration;
        fillHumanPeriodic(source,*target,d,aura,presetAmount);
        const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& row){return row.id==target->instanceId;});
        aura.humanMatch=world!=pvpInstances.end()?world->match:0;aura.humanReflector=reflector; // 4.850 a duel holds no match
        if(localHasCharacterDebuff(d)&&humanDebuffFields(d))fillHumanDebuff(source,d,aura); // P4 a DoT's stat aura (Insect Swarm's MOD_HIT_CHANCE)
        // P4 spell_warl_seed_of_corruption_dummy::CalculateBuffer: EFFECT_1's amount through SpellDamageBonusDone (SPELL_DIRECT_DAMAGE).
        if(humanSeedChild(d)){aura.seedRemaining=std::max(1u,localSpellAmountWithBonus(source,c,d,d.seedBuffer,false,false));aura.seedDetonation=d.seedExplosionSpell;}
        size_t slot=npcPeriodic.size();
        for(size_t i=0;i<npcPeriodic.size();++i){const auto& a=npcPeriodic[i];const auto* old=c.spell(a.spell);
            if(a.remaining&&a.target==target->guid&&((a.spell==d.id&&a.caster==source.guid)||
               (old&&!localAuraCanStackWith(c,d,source.guid,*old,a.caster)))){slot=i;break;}}
        if(slot!=npcPeriodic.size()){
            const auto previous=npcPeriodic[slot];
            if(previous.humanPeriodicGeneration&&previous.caster==source.guid){
                aura.next=previous.next; // Reapplying a DoT preserves its next tick timer.
                aura.stacks=nextLocalAuraStack(previous.spell,previous.stacks,d);
            }
            npcControlEnded(previous,target);npcAuraRemoved(previous);
        }
        for(size_t i=0;i<npcPeriodic.size();++i)if(i!=slot){auto& a=npcPeriodic[i];const auto* old=c.spell(a.spell);
            if(a.remaining&&a.target==target->guid&&((a.spell==d.id&&a.caster==source.guid)||
               (old&&!localAuraCanStackWith(c,d,source.guid,*old,a.caster)))){
                npcControlEnded(a,target);npcAuraRemoved(a);a.remaining=0;a.control=0;}}
        if(slot==npcPeriodic.size())npcPeriodic.push_back(aura);else npcPeriodic[slot]=aura;
        refreshHealingViews(players);
    }
    LocalCombatEvent event{0,source.guid,target->guid,d.id,target->mapId,target->instanceId,0,0,0,LocalCombatEventKind::SpellHit};
    event.outcome=outcome;event.attackType=d.sourceDamageClass>=2?localProcSpellAttackType(d.sourceDamageClass):LocalCombatAttackType::Magic;event.spellTypeMask=4; // P4 a MELEE / RANGED bleed's class
    event.schoolMask=d.schoolMask;event.reflectionSource=reflector;emitCombatEvent(event,players);return outcome;
}
/// P4 `ground`: a persistent area aura's tick at a character (playerGroundTick: Consecration) - no profile of its own to read, and
/// HandlePeriodicDamageAurasTick's CalculateAOEDamageReduction of a PERSISTENT_AREA_AURA after the critical.
void humanPeriodicTick(const NpcPeriodic& a,LocalRealmPlayer& target,const std::vector<LocalRealmPlayer*>& players,bool ground=false){
    const auto* d=content->spell(a.spell);const auto resilience=humanResilienceBonus(target,2);
    // P4 a bleed, or a strike's triggered periodic child (a disease, Pounce Bleed: humanTriggeredPeriodicChild).
    const bool melee=d&&!humanPeriodicSpellProfile(*d)&&(humanMeleeSpellProfile(*d)||humanTriggeredPeriodicChild(*d))&&localHasPeriodicDamage(*d);
    const bool channelLeech=d&&humanChannelPeriodic(*d)&&humanChannelProfile(*d); // P4 Drain Life, Drain Soul at a character
    if(!d||!(ground||humanPeriodicSpellProfile(*d)||melee||humanMagicRiderProfile(*d)||channelLeech||humanControlPeriodicProfile(*d))||!resilience)return; // P4 Entangling Roots // P4 Fireball's DoT (a rider)
    const bool leech=d->leechPermille&&!ground; // P4 and Devouring Plague's PERIODIC_LEECH outside a channel
    uint32_t attempted=0,resisted=0,absorbed=0,damage=0;bool critical=false;
    // P4 spell_warl_drain_soul HandleTick (OnEffectPeriodic, before the tick's damage): at a character the warlock may gain honor
    // from (Player::isHonorOrXPTarget: above the gray level), 20 % to cast Create Soulshard 43836 (one 6265); Glyph of Drain Soul
    // (58070, MiscValue 12) a further chance of another.
    if(d->channelProfile==8)if(const auto* owner=player(a.caster,players);owner&&target.level>localProcGrayLevel(owner->level)&&meleeRoll(99)<20) {
        if(pendingDeathItems.size()<MaxNpcs)pendingDeathItems.push_back({owner->guid,kLocalCreateSoulshardSpell,kLocalSoulShardItem,1});
        if(localGlyphAuraActive(*owner,*content,kLocalGlyphOfDrainSoulAura)&&meleeRoll(99)<kLocalGlyphOfDrainSoulPct&&pendingDeathItems.size()<MaxNpcs)
            pendingDeathItems.push_back({owner->guid,kLocalCreateSoulshardSpell,kLocalSoulShardItem,1});
    }
    const bool immune=!d->sourceNoImmunities&&!d->sourceNoSchoolImmunities&&playerImmuneToSchool(target,d->schoolMask);
    if(!immune){
        auto stacked=localStackedAuraAmount(a.amount,a.stacks);
        // P4 spell_warl_curse_of_agony's OnEffectUpdatePeriodic ramp over the applied amount (tick 1 .. 4 half, 9 .. 12 x 1.5, 13+ x 2).
        if(localSpellScript(*d)==LocalSpellScript::CurseOfAgony)stacked=localCurseOfAgonyTickAmount(stacked,a.humanTicks);
        auto amount=localFormDamage(target,humanFromCasterTaken(target,a.caster,*d,playerSpellDamageTaken(target,stacked,
                                   d->schoolMask,d,true,false,a.stacks)),true); // P4 Haunt
        // P4 HandlePeriodicDamageAurasTick: Unit::IsDamageReducedByArmor - a physical tick that is no MECHANIC_BLEED (Rend,
        // Garrote, Rupture, Rake and Rip are bleeds and ignore the armor).
        if(melee&&(d->schoolMask&1u)&&!(localSpellMechanicMask(*d)&(1u<<15)))if(const auto* caster=player(a.caster,players))
            amount=localArmorReducedDamage(amount,localArmorAfterPenetration(localMeleeArmor(target,*content),target.level,
                float(localFormArmorPenetrationPct(*caster,*content))+localArmorPenetrationRatingPct(*caster,*content)),a.casterLevel);
        critical=a.humanPeriodicCritBasisPoints&&meleeRoll()<a.humanPeriodicCritBasisPoints;
        attempted=critical?localMagicCriticalAmount(amount):amount;
        if(ground)if(const float factor=playerAoeAvoidanceFactor(target);factor!=1.f)attempted=uint32_t(std::max(0.f,float(attempted)*factor));
        const auto reduced=localHumanResilienceDamage(attempted,*resilience,critical);
        resisted=playerPartialResist(target,a.casterLevel,reduced,d->schoolMask,d);
        damage=absorbPlayerDamage(target,reduced-resisted,d->schoolMask);absorbed=reduced-resisted-damage;
        npcBreakControlsOnDamage(target,d,damage,true);stats(target,*content,false); // 4.1769 a periodic tick
    }
    duelLethal(a.caster,target,damage); // 4.850
    const auto effective=std::min(damage,target.health);
    if(auto* source=player(a.caster,players))engageHumanCombat(*source,target);
    if(damage&&damage>=target.health){
        emitCombatEvent(localKillProcEvent(a.caster,target.guid,target.mapId,target.instanceId,true,
                         a.casterLevel,target.level>localProcGrayLevel(a.casterLevel)),players);
        killPlayerByScript(target,players,a.caster,damage);humanCombatUntil.erase(target.guid);
    }else{
        target.health-=damage;recordPvpDamage(a.caster,target,damage);if(damage+absorbed)localRewardRage(target,damage+absorbed,0,false);
    }
    // P4 HandlePeriodicHealthLeechAuraTick at a character (Drain Life): the caster heals the damage dealt (up to the character's
    // health) x EffectMultipleValue with its SpellHealingBonusDone (DOT) and taken.
    if(leech&&effective)if(auto* owner=player(a.caster,players);owner&&!owner->dead&&owner->health) {
        const uint32_t heal=localPlayerHealingTaken(*owner,*content,localSpellAmountWithBonus(*owner,*content,*d,uint32_t(uint64_t(effective)*d->leechPermille/1000),true,true),*d,true);
        const auto before=owner->health;
        owner->health=uint32_t(std::min(uint64_t(owner->maxHealth),uint64_t(owner->health)+healAbsorb(*owner,heal)));
        emitCombatEvent({0,owner->guid,owner->guid,a.spell,owner->mapId,owner->instanceId,heal,owner->health-before,0,
            LocalCombatEventKind::PeriodicHeal,false,0,LocalMeleeOutcome::Hit},players);
    }
    LocalCombatEvent event{0,a.caster,target.guid,a.spell,target.mapId,target.instanceId,attempted,effective,absorbed,
                          LocalCombatEventKind::PeriodicDamage,target.dead};
    event.outcome=immune?LocalMeleeOutcome::Immune:critical?LocalMeleeOutcome::Critical:LocalMeleeOutcome::Hit;
    event.attackType=d->sourceDamageClass>=2?localProcSpellAttackType(d->sourceDamageClass):LocalCombatAttackType::Magic;event.spellTypeMask=1;event.schoolMask=d->schoolMask;
    event.resisted=resisted;emitCombatEvent(event,players);
    if(!target.dead)playerSeedDamageTaken(target,damage,players);
}
bool tickHumanPeriodic(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players){
    bool changed=tickHumanMissiles(elapsedMs,players); // P4 the missiles in flight at characters
    std::vector<uint64_t> generations;generations.reserve(npcPeriodic.size());
    for(const auto& a:npcPeriodic)if(a.remaining&&a.humanPeriodicGeneration)generations.push_back(a.humanPeriodicGeneration);
    for(const auto generation:generations){
        const auto find=[&](){return std::find_if(npcPeriodic.begin(),npcPeriodic.end(),[&](const auto& a){return a.humanPeriodicGeneration==generation;});};
        auto it=find();if(it==npcPeriodic.end()||!it->remaining)continue;
        auto* target=player(it->target,players);
        if(!target||target->dead||target->ghost||!target->health||target->mapId!=it->mapId||target->instanceId!=it->instanceId||
           !humanControlLeaseReady(*it,players)||!humanResilienceBonus(*target,2)){
            it->remaining=0;changed=true;continue;
        }
        auto budget=std::min(elapsedMs,it->remaining);
        while(budget){
            it=find();if(it==npcPeriodic.end()||!it->remaining)break;
            // A previous tick callback may remove a player or change its world
            // or match lease. Re-admit before every committed tick, not just
            // once for the entire frame's catch-up budget.
            target=player(it->target,players);
            if(!target||target->dead||target->ghost||!target->health||target->mapId!=it->mapId||target->instanceId!=it->instanceId||
               !humanControlLeaseReady(*it,players)||!humanResilienceBonus(*target,2)){
                it->remaining=0;changed=true;break;
            }
            const auto step=std::min(budget,it->next);it->remaining-=step;it->next-=step;budget-=step;changed=true;
            if(!it->remaining&&it->control){npcControlEnded(*it,target);it->control=0;} // P4 a rooting DoT's control expires with it
            if(!it->next){
                it->next=it->interval;if(it->humanTicks<0xffffffffu)++it->humanTicks;const auto committed=*it;
                // Commit timer changes before any proc callback. Never retain a vector
                // reference across a callback that can insert/remove/reapply an aura.
                humanPeriodicTick(committed,*target,players);
                it=find();if(it==npcPeriodic.end())break;
                // No player/vector references are dereferenced after a callback.
                // The next iteration resolves the current admitted target again.
            }
        }
    }
    return changed;
}
