// creature spell runtime mechanisms, second part (included into LocalGameplay::Impl after
// local_npc_spell_mechanisms.inc).
//
// Engine paths of AzerothCore a creature's own spells reach that the first part does not carry:
//   npcPeriodicTriggerSelfHit  a creature's own periodic trigger aura whose triggered spell needs an explicit unit
//                              target: the creature casts it at itself and its school or weapon damage hits it.
//   npcAbsorbSpentCasts        mechanism kind 4: an absorb aura whose absorbed sum reaching a threshold makes its caster
//                              cast a spell (spell_shield_of_bones_aura).

/// 4.1461 AuraEffect::HandlePeriodicTriggerSpellAuraTick on the creature's own aura (caster and target the creature):
/// SpellInfo::NeedsToBeTriggeredByCaster (the triggered spell needs an explicit unit target) picks the aura's caster,
/// SpellCastTargets::SetUnitTarget the aura's target - the creature itself. Spell::CheckCast skips CheckExplicitTarget for
/// a spell triggered by an aura at its own caster with TARGET_FLAG_UNIT_ENEMY ("do not check explicit target for
/// triggered spell casted on self with targetflag enemy"), TARGET_UNIT_TARGET_ENEMY selects that target, and
/// Spell::EffectSchoolDMG deals the damage to the creature: armor for a physical school, Unit::DealDamage on itself (a
/// lethal hit is its own kill). The generator admits one SCHOOL_DAMAGE effect alone (the Firewalker's 19636 -> 19637) or
/// one WEAPON_PERCENT_DAMAGE (Spell::EffectWeaponDmg: the creature's weapon roll times the percentage, armor).
/// Returns whether the tick was this case (then nothing else is cast).
bool npcPeriodicTriggerSelfHit(LocalRealmNpc& n,const LocalNpcBuff& b,const LocalSpellDefinition& t,const std::vector<LocalRealmPlayer*>& players) {
    if(t.npcTargetShape!=0||t.npcNearbyEnemy||t.npcPositive||!(t.damage||t.npcWeaponPercent)||t.npcWeaponEffect||(b.casterGuid&&b.casterGuid!=n.guid))return false;
    const uint32_t auraSpell=b.spellId; // (the buff list may change under the events below)
    if(n.dead||!n.health)return true;
    const auto* def=content->npc(n.entry);
    // Spell::EffectWeaponDmg: the creature's own weapon roll times the percentage (Unit::CalculateDamage), else the
    // school damage's CalcValue.
    uint64_t raw=t.npcWeaponPercent?(def?uint64_t(npcWeaponRoll(n,*def))*t.npcWeaponPercent/100u:0u):uint64_t(npcSpellRawDamage(n,t));
    uint32_t amount=uint32_t(std::min<uint64_t>(raw,1000000u));
    const bool physical=t.npcWeaponPercent||t.schoolMask==1;
    if(physical&&!t.directIgnoresArmor)amount=localArmorReducedDamage(amount,def?def->armor:0,n.level);
    emitCombatEvent(localNpcSpellPhase(n,t,LocalCombatEventKind::SpellCast,n.guid),players);
    if(amount) {
        const bool lethal=amount>=n.health;
        const auto effective=std::min(amount,n.health);
        if(!lethal)n.health-=amount;
        LocalCombatEvent event{0,n.guid,n.guid,t.id,n.mapId,n.instanceId,amount,effective,0,LocalCombatEventKind::SpellDamage,lethal};
        event.schoolMask=physical?1u:t.schoolMask;event.attackType=t.npcWeaponPercent?LocalCombatAttackType::Melee:LocalCombatAttackType::Magic;emitCombatEvent(event,players);
        LOG_INFO("[LOCAL_NPC_MECHANISM] periodic self hit npc=",n.guid," aura=",auraSpell," spell=",t.id," damage=",amount," lethal=",lethal?1:0);
        if(!lethal)smartFireEvents(n,kLocalSmartEventDamaged,n.guid,players,amount);
        else killNpcByNpc(n,n,players);
    }
    if(!n.dead)emitCombatEvent(localNpcSpellPhase(n,t,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
    return true;
}

/// 4.1461 mechanism kind 4 (spell_shield_of_bones_aura): AfterEffectAbsorb adds each absorbed amount; at EFFECT_0's
/// BasePoints + 1 the aura's caster casts the spell at itself, triggered (Caster->CastSpell(caster, spell, true)) - the
/// Soulguard Bonecaster's Shield of Bones 69069 -> 69642, the school damage around it. Queued by npcAbsorbDamage and
/// cast once the hit is dealt.
struct NpcAbsorbSpentCast { uint64_t caster=0;uint32_t spell=0; };
std::vector<NpcAbsorbSpentCast> npcAbsorbSpentCasts;
void npcAbsorbSpentCastsFlush(const std::vector<LocalRealmPlayer*>& players) {
    if(npcAbsorbSpentCasts.empty())return;
    const auto pending=std::move(npcAbsorbSpentCasts);npcAbsorbSpentCasts.clear();
    for(const auto& c:pending) {
        auto* caster=npc(c.caster);const auto* d=content->spell(c.spell);
        if(!caster||caster->dead||!caster->health||caster->npcDespawned||!d||!npcSpellUsable(d,1))continue;
        LOG_INFO("[LOCAL_NPC_MECHANISM] absorb spent npc=",caster->guid," spell=",d->id);
        emitCombatEvent(localNpcSpellPhase(*caster,*d,LocalCombatEventKind::SpellCast,caster->guid),players);
        npcSpellEffects(*caster,*d,caster->guid,players,false,false,0,1);
        emitCombatEvent(localNpcSpellPhase(*caster,*d,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
    }
}

/// P14 Unit::CalcAbsorbResist's SPELL_AURA_SPLIT_DAMAGE_PCT loop (Unit.cpp:2599-2660): the share npcAbsorbDamage took from
/// the holder's hit goes to the aura's caster as the same attacker's damage - IsImmunedToDamageOrSchool absorbs all of it,
/// else CalcAbsorbResist(Splited = true): the partial resist of a spell school (the hit's own spell decides binary / no cast
/// log) and the caster's absorbs, but no further split; ProcSkillsAndReactives (no aura procs); SendSpellNonMeleeDamageLog
/// with the split aura's spell; DealDamage (DIRECT_DAMAGE: SmartAI's DAMAGED rows, the invincibility floor, threat, the
/// kill). Shared Bonds 41363: the Dreghood Drudge / the Sister of Pain takes half of what its bonded ally takes.
struct NpcSplitDamage { uint64_t attacker=0,caster=0;uint32_t auraSpell=0,sourceSpell=0,damage=0;uint8_t school=0; };
std::vector<NpcSplitDamage> npcSplitDamages;
bool npcSplitDealing=false;
void npcSplitDamageFlush(const std::vector<LocalRealmPlayer*>& players) {
    if(npcSplitDamages.empty()||npcSplitDealing)return;
    const auto pending=std::move(npcSplitDamages);npcSplitDamages.clear();
    for(const auto& s:pending) {
        auto* byPlayer=player(s.attacker,players);
        auto* byNpc=byPlayer?nullptr:npc(s.attacker);
        if(byNpc&&byNpc->dead)byNpc=nullptr;
        auto* caster=npc(s.caster);
        if(!caster){if(auto* bound=player(s.caster,players))npcSplitDamagePlayer(*bound,s,byPlayer,byNpc,players);continue;}
        const auto* def=content->npc(caster->entry);
        if(!def||caster->dead||!caster->health||caster->npcDespawned)continue;
        const uint8_t level=byPlayer?byPlayer->level:byNpc?byNpc->level:caster->level;
        uint32_t damage=s.damage,absorbed=0,resisted=0;
        const auto set=localNpcImmunitySet(*def,*caster);
        const uint32_t immune=(set.schoolMask|set.damageSchoolMask)&127u;
        if(s.school&&(immune&s.school)==s.school){absorbed=damage;damage=0;}
        else {
            const auto* sd=s.sourceSpell?content->spell(s.sourceSpell):nullptr;
            if(localPartialResistApplies(s.school,true,sd&&sd->sourceNoCastLog,sd&&sd->sourceBinary)) {
                uint32_t resistance=uint32_t(std::max<int64_t>(0,int64_t(localResistanceForMask(def->resistances,s.school))+npcBuffResistance(*caster,s.school)));
                if(byPlayer)resistance=localResistanceAfterPenetration(*byPlayer,resistance,s.school,content.get());
                resisted=localResistedAmount(damage,localPartialResistBucket(localAverageResist(resistance,level,caster->level,false),float(meleeRoll())/10000.f));
                damage-=resisted;
            }
            npcSplitDealing=true;
            damage=npcAbsorbDamage(*caster,damage,s.school,absorbed);
            npcSplitDealing=false;
            npcAbsorbSpentCastsFlush(players);
            if(caster->dead||!caster->health)continue;
        }
        const uint64_t source=byPlayer?byPlayer->guid:byNpc?byNpc->guid:0;
        if(byPlayer){if(damage&&!caster->lootOwner)caster->lootOwner=byPlayer->guid;npcLowerPlayerDamageReq(*caster,damage,true);}
        else npcLowerPlayerDamageReq(*caster,damage,false);
        if(damage&&source)smartFireEvents(*caster,kLocalSmartEventDamaged,source,players,damage);
        if(caster->dead)continue;
        if(source)creatureAIDamageTaken(*caster,source,damage,players);
        if(caster->dead)continue;
        if(caster->npcInvincibleHp&&caster->health>caster->npcInvincibleHp&&damage>=caster->health-caster->npcInvincibleHp)damage=caster->health-caster->npcInvincibleHp;
        if(source&&source!=caster->guid){addThreat(*caster,source,std::max<uint64_t>(1,uint64_t(damage)*1000));if(!caster->targetGuid)selectThreatTarget(*caster,players);}
        const bool lethal=damage&&damage>=caster->health;
        const auto effective=std::min(damage,caster->health);
        LOG_INFO("[LOCAL_NPC_MECHANISM] split damage holder-aura=",s.auraSpell," caster=",caster->guid," attacker=",source," damage=",damage," absorbed=",absorbed," resisted=",resisted);
        LocalCombatEvent event{0,source,caster->guid,s.auraSpell,caster->mapId,caster->instanceId,damage+absorbed+resisted,effective,absorbed,LocalCombatEventKind::SpellDamage,lethal};
        event.schoolMask=s.school;event.resisted=resisted;event.spellTypeMask=1;event.attackType=LocalCombatAttackType::Magic;
        if(!lethal)caster->health-=damage;
        emitCombatEvent(event,players);
        if(!lethal)continue;
        if(byPlayer)kill(*caster,*byPlayer,players,0,0,damage);
        else killNpcByNpc(*caster,byNpc?*byNpc:*caster,players);
    }
}

/// P14 the same share at a character caster (Soulbind 36141: the bound character, usually the attacker itself): Unit::
/// CalcAbsorbResist(Splited) against the character - IsImmunedToDamageOrSchool (its SCHOOL / DAMAGE immunities) absorbs it
/// all, else the partial resist of a spell school with the attacker's level, then its absorbs - and DealDamage (the death).
void npcSplitDamagePlayer(LocalRealmPlayer& p,const NpcSplitDamage& s,LocalRealmPlayer* byPlayer,LocalRealmNpc* byNpc,const std::vector<LocalRealmPlayer*>& players) {
    if(p.dead||!p.health)return;
    const uint64_t source=byPlayer?byPlayer->guid:byNpc?byNpc->guid:0;
    const uint8_t level=byPlayer?byPlayer->level:byNpc?byNpc->level:p.level;
    uint32_t damage=s.damage,absorbed=0,resisted=0;
    const auto view=localPlayerViewSpellEffects(p,*content);
    const uint32_t immune=(uint32_t(view.schoolImmunity)|uint32_t(view.damageImmunity))&127u;
    if(s.school&&(immune&s.school)==s.school){absorbed=damage;damage=0;}
    else {
        resisted=playerPartialResist(p,level,damage,s.school,s.sourceSpell?content->spell(s.sourceSpell):nullptr);
        damage-=resisted;
        const uint32_t before=damage;
        damage=localAbsorbDamage(p,*content,damage,s.school,localFrostWardingChance(p,*content)?meleeRoll(99):100u,npcHealThrough());
        absorbed=before-damage;
        stats(p,*content,false);
    }
    const uint32_t effective=std::min(damage,p.health);
    LOG_INFO("[LOCAL_NPC_MECHANISM] split damage holder-aura=",s.auraSpell," player=",p.guid," attacker=",source," damage=",damage," absorbed=",absorbed," resisted=",resisted);
    LocalCombatEvent event{0,source,p.guid,s.auraSpell,p.mapId,p.instanceId,damage+absorbed+resisted,effective,absorbed,LocalCombatEventKind::SpellDamage};
    event.schoolMask=s.school;event.resisted=resisted;event.spellTypeMask=1;event.attackType=LocalCombatAttackType::Magic;event.actorIsPlayer=byPlayer!=nullptr;
    emitCombatEvent(event,players);
    if(!damage)return;
    npcBreakControlsOnDamage(p,nullptr,damage);
    if(damage>=p.health) {
        emitCombatEvent(localDeathProcEvent(p.guid,p.mapId,p.instanceId,true,p.level),players);
        if(!spiritOfRedemption(p,players)) {
            p.health=0;localStopRangedAuto(p);leaveLocalForm(p);clearLocalCombo(p);
            p.dead=true;recordPvpDeath(p,source,damage);p.mountSpellId=0;p.deadTimer=0;p.attackTarget=0;clearCast(p,LocalCastStatus::Interrupted);
            observePvpLifecycle(p);
        }
    } else p.health-=damage;
}
