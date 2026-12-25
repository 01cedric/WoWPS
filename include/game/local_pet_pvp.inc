// Inside LocalGameplay::Impl. P4 pet PvP an owned creature (pet or guardian) against a character.
// Unit::IsValidAttackTarget for a player-controlled attacker reads its controlling player
// (GetCharmerOrOwnerPlayerOrPlayerItself): a pet may attack the characters its owner may - the owner's duel
// opponent, an enemy of its battleground or arena, a world-PvP enemy (humanCanAttack with the owner as source).
LocalRealmPlayer* petHumanVictim(const LocalRealmPet& summon,const LocalRealmPlayer& owner,uint64_t guid,const std::vector<LocalRealmPlayer*>& players) {
    if(!guid||localPetGuid(guid))return nullptr;
    auto* v=player(guid,players);
    if(!v||v==&owner||v->transportEntry||v->mapId!=summon.mapId||v->instanceId!=summon.instanceId||!humanCanAttack(owner,*v))return nullptr;
    return v;
}
// PetAI::AttackedBy / OwnerAttackedBy for a character: one whose victim is the pet or its owner.
LocalRealmPlayer* petHumanAttacker(const LocalRealmPet& summon,const LocalRealmPlayer& owner,const std::vector<LocalRealmPlayer*>& players) {
    for(auto* o:players)if(o&&o!=&owner&&o->attackTarget&&(o->attackTarget==summon.guid||o->attackTarget==owner.guid))
        if(auto* v=petHumanVictim(summon,owner,o->guid,players))return v;
    return nullptr;
}
// PetAI::SelectNextTarget's allowAutoSelect arm (Creature::SelectNearestTargetInAttackDistance, MAX_AGGRO_RADIUS 45):
// the nearest character the pet may attack, squared distance returned through `best`.
LocalRealmPlayer* petNearestHuman(const LocalRealmPet& summon,const LocalRealmPlayer& owner,const std::vector<LocalRealmPlayer*>& players,float& best) {
    LocalRealmPlayer* nearest=nullptr;
    for(auto* o:players)if(auto* v=o?petHumanVictim(summon,owner,o->guid,players):nullptr) {
        const float d=distance2(summon.x,summon.y,summon.z,v->x,v->y,v->z);
        if(d>kLocalPetAutoAcquireRange*kLocalPetAutoAcquireRange||(nearest&&d>=best))continue;
        nearest=v;best=d;
    }
    return nearest;
}
// Bloodworms' Health Leech (50453 -> 50454, 150 % at the owner) and 4.339 Spirit Hunt (58879, 150 % at the owner
// and the wolf): PROC_FLAG_DONE_MELEE_AUTO_ATTACK of a swing that dealt damage, whatever the victim.
void petSwingOwnerLeech(LocalRealmPet& summon,LocalRealmPlayer& owner,uint32_t damage,uint32_t spellId,const std::vector<LocalRealmPlayer*>& players) {
    if(spellId||!damage)return;
    if(summon.entry==kLocalBloodwormEntry&&summon.kind==LocalPetKind::Guardian&&!owner.dead&&owner.health) {
        const uint32_t amount=localPlayerHealingTaken(owner,*content,uint32_t(std::min<uint64_t>(1000000,uint64_t(damage)*3/2)));
        const auto before=owner.health;
        owner.health=uint32_t(std::min<uint64_t>(owner.maxHealth,uint64_t(owner.health)+healAbsorb(owner,amount)));
        LocalCombatEvent heal{0,summon.guid,owner.guid,50454,owner.mapId,owner.instanceId,amount,owner.health-before,0,
            LocalCombatEventKind::DirectHeal,false,0,LocalMeleeOutcome::Hit};
        heal.positiveSpell=true;emitCombatEvent(heal,players);
    }
    if(summon.entry==kLocalSpiritWolfEntry) {
        const uint32_t bp=uint32_t(std::min<uint64_t>(1000000,uint64_t(damage)*kLocalSpiritHuntPct/100));
        if(!owner.dead&&owner.health) {
            const uint32_t amount=localPlayerHealingTaken(owner,*content,bp);
            const auto before=owner.health;
            owner.health=uint32_t(std::min<uint64_t>(owner.maxHealth,uint64_t(owner.health)+healAbsorb(owner,amount)));
            LocalCombatEvent heal{0,summon.guid,owner.guid,kLocalSpiritHuntHealSpell,owner.mapId,owner.instanceId,amount,owner.health-before,0,
                LocalCombatEventKind::DirectHeal,false,0,LocalMeleeOutcome::Hit};
            heal.positiveSpell=true;emitCombatEvent(heal,players);
        }
        if(!summon.dead&&summon.health)summon.health=uint32_t(std::min<uint64_t>(summon.maxHealth,uint64_t(summon.health)+bp));
    }
}
// Unit::CalculateMeleeDamage + DealMeleeDamage of a pet's white swing at a character: the victim's damage-taken
// modifiers, armor at the pet's level (a creature has no armor penetration), the critical's double, the partial
// block, then ApplyResilience (CanApplyResilience: Minion::m_applyResilience = owner.IsPlayer()), absorbs.
// Unit::DealDamage's duel rule names the controlling player (duel->Opponent == attacker->GetControllingPlayer()),
// and the kill, honor and battleground damage go to the owner (GetCharmerOrOwnerPlayerOrPlayerItself).
// P4 a melee-class family ability (`spellId`, its school): Unit::CalculateSpellDamageTaken's SPELL_DAMAGE_CLASS_MELEE arm -
// armor only on a physical school (IsDamageReducedByArmor), the critical's double, the block (isSpellBlocked: physical),
// ApplyResilience(CR_CRIT_TAKEN_MELEE); no parry haste (Unit::DealMeleeDamage's, a white swing's alone).
uint32_t damageHumanByPet(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmPlayer& target,uint32_t raw,
                          LocalMeleeOutcome outcome,const std::vector<LocalRealmPlayer*>& players,uint32_t spellId=0,uint32_t schoolMask=1) {
    const auto resilience=humanResilienceBonus(target,0);
    if(summon.dead||!humanCanAttack(owner,target)||!resilience)return 0;
    engageHumanCombat(owner,target);
    const auto& c=*content;
    if(playerImmuneToSchool(target,schoolMask))outcome=LocalMeleeOutcome::Immune;
    if(!(schoolMask&1u)&&outcome==LocalMeleeOutcome::Block)outcome=LocalMeleeOutcome::Hit;
    const auto armor=localMeleeArmor(target,c);
    const auto beforeArmor=std::min(1000000u,localFormDamage(target,npcDamageTakenByPlayer(target,localIncomingDamageAfterTalents(target,c,std::min(raw,1000000u)),schoolMask),true));
    const auto victimStats=localMeleeStats(target,c);
    const auto amount=localHumanMeleeAfterArmor(beforeArmor,(schoolMask&1u)?localArmorReducedDamage(beforeArmor,armor,summon.level):beforeArmor,outcome,victimStats.blockValue,*resilience);
    localPlayerReactiveDefense(target,outcome,false);
    uint32_t damage=absorbPlayerDamage(target,amount.beforeAbsorb,schoolMask);const uint32_t absorbed=amount.beforeAbsorb-damage;
    if(outcome==LocalMeleeOutcome::Parry&&!spellId) {
        const float period=localMeleeSpeed(target,c),minimum=period*.2f;
        if(target.attackTimer>minimum)target.attackTimer=std::max(minimum,target.attackTimer-period*.4f);
    }
    stats(target,c,false);
    if(!localOutcomeNullifiesDamage(outcome))npcBreakControlsOnDamage(target,nullptr,damage);
    duelLethal(owner.guid,target,damage);
    const auto effective=std::min(damage,target.health);
    if(damage&&damage>=target.health) {
        emitCombatEvent(localKillProcEvent(summon.guid,target.guid,target.mapId,target.instanceId,true,
                         summon.level,target.level>localProcGrayLevel(summon.level)),players);
        killPlayerByScript(target,players,owner.guid,damage);
        humanCombatUntil.erase(target.guid);
    } else {
        target.health-=damage;
        recordPvpDamage(owner.guid,target,damage);
        if(!localOutcomeNullifiesDamage(outcome))humanTakeDirectHit(target,damage);
        if(damage+absorbed)localRewardRage(target,damage+absorbed,0,false);
    }
    LocalCombatEvent event{0,summon.guid,target.guid,spellId,target.mapId,target.instanceId,amount.beforeBlock,effective,absorbed,
                          spellId?LocalCombatEventKind::SpellDamage:LocalCombatEventKind::PetMelee,target.dead,0,outcome,amount.blocked};
    event.schoolMask=schoolMask;event.attackType=LocalCombatAttackType::Melee;
    if(spellId)event.spellTypeMask=localOutcomeNullifiesDamage(outcome)||localMeleeAvoided(outcome)?4:1;else event.weaponPeriodMs=summon.attackPeriodMs;
    emitCombatEvent(event,players);
    petSwingOwnerLeech(summon,owner,damage,spellId,players);
    return damage;
}
// PetAI::UpdateAI -> _doMeleeAttack -> Unit::AttackerStateUpdate with a character for its victim. `weapon` is the
// pet's weapon range with its owner-given attack power (the same producer its swing at a creature uses).
void petHumanSwing(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmPlayer& target,std::pair<uint32_t,uint32_t> weapon,
                   const std::vector<LocalRealmPlayer*>& players) {
    const auto resilience=humanResilienceBonus(target,0);if(!resilience)return;
    if(!petHiddens.empty())interruptPetHidden(summon.guid,kLocalAuraInterruptMeleeAttack); // 4.842
    interruptPetFeeding(summon.guid); // 4.123
    auto outcome=localRollPetMeleeAgainstPlayer(summon,target,localMeleeStats(target,*content),meleeRoll(),
        hunterOwnerPetCrit(summon.guid)+ownerPetMeleeCrit(summon.guid),*resilience);
    // Unit::CalculateMeleeDamage: a sitting or sleeping victim takes every swing that does not miss as a critical.
    if(outcome!=LocalMeleeOutcome::Miss&&(localSitState(target.standState)||target.standState==kLocalStandStateSleep))outcome=LocalMeleeOutcome::Critical;
    const float roll=float(meleeRoll())/9999.0f;
    uint32_t raw=uint32_t(std::clamp(float(weapon.first)+(float(weapon.second)-float(weapon.first))*roll,0.0f,1000000.0f));
    if(!petWraths.empty())raw=petDamageDoneAfterWrath(summon.guid,raw); // 4.127 Bestial Wrath
    raw=petTalentDamageDone(summon,target,raw); // 4.383 Spiked Collar et al. (MOD_DAMAGE_PERCENT_DONE, whatever the victim)
    if(outcome==LocalMeleeOutcome::Critical)petFrenzyCrit(summon,target.guid); // 4.800, 4.898
    damageHumanByPet(summon,owner,target,raw,outcome,players);
    const bool landed=outcome!=LocalMeleeOutcome::Miss&&outcome!=LocalMeleeOutcome::Dodge&&outcome!=LocalMeleeOutcome::Parry&&
                      outcome!=LocalMeleeOutcome::Immune&&outcome!=LocalMeleeOutcome::Deflect;
    // P4 the pet's PROC_FLAG_DONE_MELEE_AUTO_ATTACK procs whatever the victim, as on a creature: 4.839 Demonic Frenzy, 4.386 Rabid,
    // Charge / Swoop's charge, 4.388 Bloodthirsty, and 4.127 Intimidation's stun (petIntimidationHitHuman).
    if(summon.entry==17252&&!localOutcomeNullifiesDamage(outcome)&&!localMeleeAvoided(outcome))demonicFrenzyHit(summon);
    if(!petTalentAuras.empty()&&landed)petRabidSwing(summon.guid);
    if(!petTalentAuras.empty())petChargeSwing(summon.guid);
    if(landed&&localHunterPet(summon))petBloodthirsty(summon);
    if(landed&&!petIntimidations.empty())petIntimidationHitHuman(summon,owner,target,players);
    // Mana Leech (28305) on PROC_FLAG_DONE_MELEE_AUTO_ATTACK, the default hit mask (a normal or critical hit):
    // 34650 at the owner, ENERGIZE_PCT 5 of its mana - whatever the victim (Unit::ProcDamageAndSpell).
    if(summon.kind==LocalPetKind::Guardian&&summon.entry==kLocalShadowfiendEntry&&!owner.dead&&owner.maxMana&&landed) {
        const auto before=owner.mana;
        owner.mana=uint32_t(std::min<uint64_t>(owner.maxMana,uint64_t(owner.mana)+uint64_t(owner.maxMana)*kLocalShadowfiendManaLeechPct/100));
        energizeLog(summon.guid,owner,34650,uint32_t(uint64_t(owner.maxMana)*kLocalShadowfiendManaLeechPct/100),owner.mana-before,true,players); // P20 LAN272 SMSG_SPELLENERGIZELOG (the fiend casts 34650 at its owner)
        if(owner.mana>before)forwardThreatForAssisting(owner.guid,summon.guid,uint64_t(owner.mana-before)*1000/2,owner.mapId,owner.instanceId,players);
    }
}
// The Imp's Firebolt at a character (PetAI's autocast and HandlePetActionHelper's cast at the owner's victim): the
// cast and missile of startPetSpell / tickPetSpells, the target a character its owner may attack.
bool petHumanSpellTargetReady(const LocalRealmPet& summon,const LocalRealmPlayer& target,const LocalSpellDefinition& spell,const LocalRealmPlayer& owner,bool completion=false) const {
    if(summon.dead||!summon.health||target.dead||!target.health||target.mapId!=summon.mapId||target.instanceId!=summon.instanceId)return false;
    float range=localSpellMaximumRange(owner,*content,spell);
    if(completion)range+=std::min(3.f,range*.1f);
    const auto* petTemplate=localPetTemplate(summon.entry);
    const float casterReach=petTemplate?petTemplate->combatReach:kLocalWorldObjectSize;
    return localWithinCombatRange(distance2(summon.x,summon.y,summon.z,target.x,target.y,target.z),range,casterReach,kLocalDefaultCombatReach)&&
        localLineOfSightReadyPlayers(&collision,summon.mapId,summon.x,summon.y,summon.z,target.x,target.y,target.z);
}
bool startPetSpellAtHuman(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmPlayer& target,uint32_t spellId,const std::vector<LocalRealmPlayer*>& players,std::string& why) {
    if(!localPetOwnerEligible(summon,&owner)){why="Your summon cannot act while its owner is unavailable";return false;}
    const auto* spell=content->spell(spellId);
    if(!summon.spellBook.hasSpell(spellId)||spellId!=localPetFireboltSpell(summon.entry,summon.level)||!spell||!spell->npcOnly||!spell->unsupportedReason.empty())
        {why="Your summon does not know that spell";return false;}
    if(petCasts.contains(summon.guid)){why="Your summon is already casting";return false;}
    if(petHeldSilenced(summon.guid,spellId)){why="Your summon is silenced";return false;} // P4 a reflected Spell Lock's 24259
    if(petMissiles.size()>=256){why="Too many spells in flight";return false;}
    if(petHumanVictim(summon,owner,target.guid,players)!=&target||!petHumanSpellTargetReady(summon,target,*spell,owner)){why="Your summon cannot see or reach that target";return false;}
    const auto cost=localSpellBaseResourceCost(owner,*content,*spell);
    if(summon.resourceType!=0||summon.power<cost){why="Your summon needs more mana";return false;}
    PetCast cast{summon.summonEpoch,target.guid,0,spellId,petHeldSlowed(summon.guid,4,localSpellCastTime(owner,*content,*spell)),cost,summon.x,summon.y,summon.z};cast.human=true;
    petCasts[summon.guid]=cast;
    summon.orientation=std::atan2(target.y-summon.y,target.x-summon.x);
    why="Your summon is casting "+spell->name;
    if(!petHiddens.empty())interruptPetHidden(summon.guid,kLocalAuraInterruptSpellAttack); // 4.842
    return true;
}
// Unit::MagicSpellHitResult of a pet's or guardian's spell at a character: its immunity, the miss chance of the level gap
// at MISS_CHANCE_MULTIPLIER 7 (RATE_MISS_CHANCE_MULTIPLIER_TARGET_PLAYER), the victim's MOD_ATTACKER_SPELL_HIT_CHANCE and,
// `ownerHit`, the owner's inherited spell hit and talents (the Imp's Firebolt, a guardian's spell as at a creature).
LocalMeleeOutcome petHumanMagicHit(const LocalRealmPet& summon,const LocalRealmPlayer& owner,const LocalRealmPlayer& target,const LocalSpellDefinition& spell,bool ownerHit) {
    if(humanSpellImmune(target,spell))return LocalMeleeOutcome::Immune;
    const int difference=int(target.level)-int(summon.level);
    int hit=(difference<3?96-difference:94-(difference-2)*7)+localPlayerAttackerSpellHit(target,*content,spell.schoolMask);
    if(ownerHit)hit+=int(localSpellHitRatingPercent(owner,*content))+localTalentCastModifier(owner,*content,spell,16,false);
    return meleeRoll()+1<uint32_t(10000-std::clamp(hit*100,100,10000))?LocalMeleeOutcome::Miss:LocalMeleeOutcome::Hit;
}
// Spell::DoAllEffectOnTarget at the character for a pet's or guardian's magic spell: its damage-taken modifiers (`area`: an
// area effect's CalculateAOEDamageReduction), ApplyResilience on the amount (Minion::m_applyResilience: the owner a player),
// the partial resist at the caster's level, absorbs; the duel and the kill the owner's (GetCharmerOrOwnerPlayerOrPlayerItself).
// `periodic`: AuraEffect::HandlePeriodicDamageAurasTick (no direct-hit reaction; a bleed ignores armor). The outcome dealt
// is left in petHumanOutcome.
LocalMeleeOutcome petHumanOutcome=LocalMeleeOutcome::Hit;
uint32_t petSpellDamageHuman(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmPlayer& target,const LocalSpellDefinition& spell,uint32_t amount,
                             LocalMeleeOutcome outcome,const std::vector<LocalRealmPlayer*>& players,bool area=false,bool periodic=false) {
    petHumanOutcome=outcome;
    const auto resilience=humanResilienceBonus(target,2);if(!resilience||target.dead||!target.health)return 0;
    engageHumanCombat(owner,target);
    if(!localOutcomeNullifiesDamage(outcome)&&humanSpellImmune(target,spell))outcome=LocalMeleeOutcome::Immune;
    uint32_t attempted=0,resisted=0,absorbed=0,damage=0;
    if(!localOutcomeNullifiesDamage(outcome)) {
        uint32_t raw=std::min(amount,1000000u);
        if(area)if(const float factor=playerAoeAvoidanceFactor(target);factor!=1.f)raw=uint32_t(std::max(0.f,float(raw)*factor));
        attempted=localFormDamage(target,playerSpellDamageTaken(target,raw,spell.schoolMask,&spell,periodic,true),true);
        const auto reduced=localHumanResilienceDamage(attempted,*resilience,outcome==LocalMeleeOutcome::Critical);
        resisted=playerPartialResist(target,summon.level,reduced,spell.schoolMask,&spell);
        damage=absorbPlayerDamage(target,reduced-resisted,spell.schoolMask);absorbed=reduced-resisted-damage;
        npcBreakControlsOnDamage(target,&spell,damage,periodic);stats(target,*content,false);
    }
    duelLethal(owner.guid,target,damage);
    const auto effective=std::min(damage,target.health);
    if(damage&&damage>=target.health) {
        emitCombatEvent(localKillProcEvent(summon.guid,target.guid,target.mapId,target.instanceId,true,
                         summon.level,target.level>localProcGrayLevel(summon.level)),players);
        killPlayerByScript(target,players,owner.guid,damage);humanCombatUntil.erase(target.guid);
    } else if(!localOutcomeNullifiesDamage(outcome)) {
        target.health-=damage;if(!periodic)humanTakeDirectHit(target,damage);recordPvpDamage(owner.guid,target,damage);
        if(damage+absorbed)localRewardRage(target,damage+absorbed,0,false);
    }
    LocalCombatEvent event{0,summon.guid,target.guid,spell.id,target.mapId,target.instanceId,attempted,effective,absorbed,
        periodic?LocalCombatEventKind::PeriodicDamage:LocalCombatEventKind::SpellDamage,target.dead};
    event.outcome=outcome;event.resisted=resisted;event.attackType=LocalCombatAttackType::Magic;event.schoolMask=spell.schoolMask;
    event.spellTypeMask=localOutcomeNullifiesDamage(outcome)?4:1;emitCombatEvent(event,players);
    petHumanOutcome=outcome;
    return damage;
}
// Spell::DoAllEffectOnTarget's SPELL_MISS_REFLECT: the character's REFLECT_SPELLS turns the pet's own spell back at it -
// SpellHitResult of the caster at itself (no second roll, no second reflection), the damage its own, its pet taken modifiers
// and resistances (damagePetFrom). Spell Reflection 23920 at the Imp's Firebolt.
void petReflectedSpell(LocalRealmPet& summon,const LocalRealmPlayer& reflector,const LocalSpellDefinition& spell,uint32_t damage,bool critical,
                       const std::vector<LocalRealmPlayer*>& players) {
    LocalCombatEvent reflect{0,summon.guid,reflector.guid,spell.id,summon.mapId,summon.instanceId,1,0,0,LocalCombatEventKind::SpellHit};
    reflect.outcome=LocalMeleeOutcome::Reflect;reflect.attackType=LocalCombatAttackType::Magic;
    reflect.spellTypeMask=4;reflect.reflectionOnly=true;reflect.reflectionSource=reflector.guid;emitCombatEvent(reflect,players);
    if(summon.dead||!summon.health||!damage)return;
    damagePetFrom(summon,summon.guid,summon.level,nullptr,damage,players,critical?LocalMeleeOutcome::Critical:LocalMeleeOutcome::Hit,spell.id,spell.schoolMask,true);
}
// P4 Spell::m_canReflect of a pet's own ability at a character (Spell.cpp:680; the ability row's canReflect: DmgClass MAGIC, not
// SPELL_ATTR0_IS_ABILITY / PASSIVE / NO_IMMUNITIES, not SPELL_ATTR1_NO_REFLECTION - Shadow Bite 54049, Lash of Pain 7814 and Sonic
// Blast are abilities, Suffering is NO_REFLECTION: never reflected). The import has no row of most of them, so the roll reads a
// probe of the ability's school.
static bool petReflectKind(uint32_t kind) {
    switch(kind){case 1:case 2:case 3:case 4:case 5:case 7:case 11:case 22:case 25:case 26:case 30:case 31:case 33:return true;default:return false;}
}
static LocalSpellDefinition petReflectProbe(const LocalHunterPetAbility& a,const LocalSpellDefinition& spell) {
    auto r=spell;r.id=a.spell;r.clientSpell=true;r.unsupportedReason.clear();r.sourceDamageClass=1;r.sourceCantReflect=false;r.passive=false;
    if(!r.schoolMask)r.schoolMask=a.schoolMask;
    return r;
}
// Unit::SpellHitResult (canReflect): the immunity first, then the victim's REFLECT_SPELLS roll - spellReflectsFrom, the charge going
// with the spell - before the hit roll.
bool petAbilityReflects(const LocalRealmPet& summon,LocalRealmPlayer& target,const LocalHunterPetAbility& a,const LocalSpellDefinition& spell,
                        const std::vector<LocalRealmPlayer*>& players) {
    if(!a.canReflect||!petReflectKind(a.kind)||target.dead||!target.health)return false;
    const auto probe=petReflectProbe(a,spell);
    return !humanSpellImmune(target,probe)&&spellReflectsFrom(summon.guid,target,probe,players);
}
// One of the pet's own auras from its reflected spell (the creature-side petControls: 1 stun, 2 root, 3 fear, 4 confuse, 0 a
// slow), caster the pet itself; Lionhearted's MECHANIC_DURATION_MOD as on a creature's (applyPetControl).
void holdPetOwnControl(LocalRealmPet& summon,const LocalSpellDefinition& d,uint8_t kind,uint8_t slowPct) {
    if(summon.dead||!d.durationMs||kind>4||(!kind&&!slowPct))return;
    uint32_t mask=d.mechanic&&d.mechanic<32?(1u<<d.mechanic):0u;
    for(const auto m:d.effectMechanic)if(m&&m<32)mask|=1u<<m;
    if(!mask)mask=kind==1?(1u<<12):kind==3?(1u<<5):kind==2?(1u<<7):kind==4?(1u<<2):(1u<<11);
    const int32_t pct=std::max(-100,petMechanicDurationPct(summon,mask));
    const uint32_t duration=uint32_t(std::clamp(int64_t(d.durationMs)*(100+pct)/100,int64_t(0),int64_t(600000)));
    if(!duration)return;
    for(auto& c:petControls)if(c.pet==summon.guid&&c.caster==summon.guid&&c.spell==d.id&&c.kind==kind){c.remainingMs=duration;c.slowPct=slowPct;return;}
    if(petControls.size()>=1024)return;
    petControls.push_back({summon.guid,summon.guid,d.id,duration,kind,false,slowPct});
    if(kind==1||kind==3||kind==4)petCasts.erase(summon.guid);
}
// SPELL_MISS_REFLECT with reflectResult NONE (SpellHitResult of the caster at itself): every effect of the ability on the pet - its
// damage (petReflectedSpell: the pet's taken modifiers, the 5 % critical), a kind-30 hit's stun, root and snare (holdPetOwnControl),
// Spell Lock's and Nether Shock's interrupt of its own cast, and the auras the pet then holds (holdPetReflectedAura,
// local_pet_held_auras.inc): the PERIODIC_DAMAGE (Fire Breath, Spirit Strike, Poison Spit, Venom Web Spray) with the amount it would
// have had at the character, Spell Lock's 24259 silence, Acid Spit's armour, Lava Breath's and Poison Spit's cast speed, Soothing
// Kiss's MOD_MELEE_HASTE; Devour Magic at the pet itself takes one of its harmful magic auras and heals it on success
// (petDispelOwnMagic, 19658). Growl's, Torment's and Taunt's threat has no list to land in.
void petAbilityReflectedAtHuman(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmPlayer& target,const LocalHunterPetAbility& a,
                                const LocalSpellDefinition& spell,const std::vector<LocalRealmPlayer*>& players) {
    petCastEventAtHuman(summon,target.guid,a.spell,players);
    uint32_t damage=0;bool critical=false;
    if(a.high>0&&(a.kind==1||a.kind==3||a.kind==4||a.kind==30||a.kind==31||a.kind==33)) {
        const auto [ap,spellPower]=petAbilityPower(summon,owner,a);
        damage=uint32_t(std::clamp(petAbilityRoll(owner,a,ap,spellPower,false),0.f,1000000.f));
        if(!petWraths.empty())damage=petDamageDoneAfterWrath(summon.guid,damage);
        if((critical=meleeRoll()<500))damage=localMagicCriticalAmount(damage);
    }
    petReflectedSpell(summon,target,petReflectProbe(a,spell),damage,critical,players);
    if(summon.dead||!summon.health)return;
    if(a.kind==7||a.kind==31)petCasts.erase(summon.guid); // EffectInterruptCast at the pet
    // The PERIODIC_DAMAGE: the amount it would have at the character (useHunterPetAbilityAtHuman's tick), the pet its caster.
    if((a.kind==4||a.kind==5||a.kind==30)&&a.dotIntervalMs&&a.durationMs) {
        const auto [ap,spellPower]=petAbilityPower(summon,owner,a);
        float tick=float(std::max(0,a.dotAmount))+ap*float(a.dotApMicro)/1e6f+spellPower*float(a.dotSpMicro)/1e6f;
        if(a.kind==30&&a.threat>1)tick+=float(meleeRoll(uint32_t(a.threat-1)));
        holdPetReflectedAura(summon,a.spell,2,int32_t(std::clamp(tick,0.f,100000.f)),a.durationMs,1,a.dotIntervalMs,a.schoolMask,uint8_t(a.dispelType));
    }
    if(a.kind==7&&a.childSpell&&a.childMs)holdPetReflectedAura(summon,a.childSpell,1,0,a.childMs); // 24259 MOD_SILENCE
    if(a.kind==25&&a.threat<0&&a.durationMs)holdPetReflectedAura(summon,a.spell,5,a.threat,a.durationMs,1,0,1,uint8_t(a.dispelType)); // 27275 MOD_MELEE_HASTE -10 %
    if(a.kind==26&&petDispelOwnMagic(summon,a.spell)&&a.low>0) { // EffectDispel's 19658 at the felhunter (Glyph of Felhunter: its master too)
        summon.health=uint32_t(std::min<uint64_t>(summon.maxHealth,uint64_t(summon.health)+uint64_t(a.low)));
        bool glyph=false;forEachLocalGlyphPassive(owner,*content,[&](const LocalSpellDefinition& g){if(g.id==kLocalGlyphOfFelhunterSpell)glyph=true;});
        if(glyph&&!owner.dead&&owner.health)owner.health=uint32_t(std::min<uint64_t>(owner.maxHealth,uint64_t(owner.health)+healAbsorb(owner,uint32_t(a.low))));
    }
    // Poison Spit's MOD_CASTING_SPEED_NOT_STACK: the generator's takenPct of a kind 4 / 5 row (the import keeps no row of it).
    if((a.kind==4||a.kind==5)&&a.takenPct<0&&a.durationMs)holdPetReflectedAura(summon,a.spell,4,a.takenPct,a.durationMs,1,0,1,uint8_t(a.dispelType));
    if(a.kind==30)if(const auto* found=content->spell(a.spell);found&&found->unsupportedReason.empty()) {
        const auto hit=petHitAura(*found,a);
        const uint8_t kind=hit.controlProfile==1?1:hit.controlProfile==4?2:hit.controlProfile==5?3:hit.controlProfile==6?4:0;
        if(kind)holdPetOwnControl(summon,hit,kind,0);
        if(hit.snarePercent&&hit.snarePercent<100)holdPetOwnControl(summon,hit,0,hit.snarePercent);
        if(hit.debuffArmorPct<0&&hit.durationMs) // Acid Spit's MOD_RESISTANCE_PCT, its StackAmount
            holdPetReflectedAura(summon,a.spell,3,hit.debuffArmorPct,hit.durationMs,std::max<uint8_t>(1,hit.maxAuraStacks));
        if(hit.debuffCastSpeedPct<0)holdPetReflectedAura(summon,a.spell,4,hit.debuffCastSpeedPct,hit.durationMs?hit.durationMs:a.durationMs); // Lava Breath
    }
}
// One pass of a cast at a character; false when it ends (finished into a missile, or broken off).
bool petHumanCastTick(std::unordered_map<uint64_t,PetCast>::iterator it,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    auto* summon=pet(it->first);auto& cast=it->second;
    auto* owner=summon?localPetOwner(*summon,players):nullptr;
    const auto* spell=content->spell(cast.spell);
    auto* target=summon&&owner?petHumanVictim(*summon,*owner,cast.target,players):nullptr;
    if(!summon||!owner||!spell||!target||summon->summonEpoch!=cast.epoch||!localPetOwnerEligible(*summon,owner)||
       distance2(summon->x,summon->y,summon->z,cast.x,cast.y,cast.z)>.01f||!petHumanSpellTargetReady(*summon,*target,*spell,*owner,true))return false;
    cast.remaining-=std::min(cast.remaining,elapsedMs);
    if(cast.remaining)return true;
    if(summon->power<cast.cost)return false;
    summon->power-=cast.cost;petLastManaUse[summon->guid]=now;
    // Unit::SpellHitResult: the immunity, then the character's REFLECT_SPELLS (Spell Reflection's charge goes with the
    // spell, spellReflectsFrom), then MagicSpellHitResult (petHumanMagicHit).
    LocalMeleeOutcome outcome=humanSpellImmune(*target,*spell)?LocalMeleeOutcome::Immune:
        spellReflectsFrom(summon->guid,*target,*spell,players)?LocalMeleeOutcome::Reflect:petHumanMagicHit(*summon,*owner,*target,*spell,true);
    uint32_t damage=petFireboltAmount(*summon,*owner,*spell);
    // ApplyResilience(CR_CRIT_TAKEN_SPELL) lowers the critical chance at a character (not at the Imp a reflection hits).
    const bool reflected=outcome==LocalMeleeOutcome::Reflect;
    const float critical=float(petFireboltCrit(*summon,*owner,*spell))-(reflected?0.f:humanResilienceBonus(*target,2).value_or(0.f));
    bool reflectedCrit=false;
    if((outcome==LocalMeleeOutcome::Hit||reflected)&&critical>0&&meleeRoll()<uint32_t(std::clamp(critical,0.f,100.f)*100)) {
        damage=localMagicCriticalAmount(damage);
        if(reflected)reflectedCrit=true;else outcome=LocalMeleeOutcome::Critical;
    }
    LocalCombatEvent event{0,summon->guid,target->guid,spell->id,summon->mapId,summon->instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=7;emitCombatEvent(event,players);
    const auto travel=uint32_t(std::max(5.f,std::sqrt(distance2(summon->x,summon->y,summon->z,target->x,target->y,target->z)))*1000.f/spell->sourceProjectileSpeed);
    PetMissile missile{summon->guid,summon->summonEpoch,target->guid,0,spell->id,travel,summon->mapId,summon->instanceId,damage,outcome};
    missile.human=true;missile.reflectedCrit=reflectedCrit;
    petMissiles.push_back(missile);
    return false;
}
// The missile at the character (petSpellDamageHuman), or turned back at the Imp by its reflection (petReflectedSpell).
void petHumanSpellImpact(const PetMissile& missile,const std::vector<LocalRealmPlayer*>& players) {
    auto* summon=pet(missile.source);const auto* spell=content->spell(missile.spell);
    auto* owner=summon?localPetOwner(*summon,players):nullptr;
    auto* target=summon&&owner?petHumanVictim(*summon,*owner,missile.target,players):nullptr;
    if(!summon||!owner||!target||!spell||summon->summonEpoch!=missile.epoch||target->mapId!=missile.map||target->instanceId!=missile.instance)return;
    auto outcome=missile.outcome;
    if(outcome==LocalMeleeOutcome::Reflect)petReflectedSpell(*summon,*target,*spell,missile.damage,missile.reflectedCrit,players);
    else {
        if(!humanResilienceBonus(*target,2))return;
        petSpellDamageHuman(*summon,*owner,*target,*spell,missile.damage,outcome,players);outcome=petHumanOutcome;
        empoweredImpProc(*summon,*owner,outcome); // 4.796
    }
    LocalCombatEvent event{0,summon->guid,0,spell->id,target->mapId,target->instanceId,0,0,0,LocalCombatEventKind::SpellFinish,target->dead};
    event.outcome=outcome;event.attackType=LocalCombatAttackType::Magic;event.schoolMask=spell->schoolMask;
    event.spellTypeMask=7;emitCombatEvent(event,players);
}
// PetAI::UpdateAI (PetAI.cpp:161-168): a victim holding a crowd control that damage breaks (Unit::
// HasBreakableByDamageCrowdControlAura: MOD_CONFUSE / FEAR / STUN / ROOT / TRANSFORM with AURA_INTERRUPT_FLAG_TAKE_DAMAGE)
// makes the pet InterruptNonMeleeSpells and do nothing else that update - it neither swings nor casts, and stays engaged.
// `excludeAura`: the spell the pet channels (excludeCasterChannel: its own Seduction does not hold it back).
bool humanHeldByBreakableControl(const LocalRealmPlayer& target,uint32_t excludeAura=0) const {
    for(const auto& a:npcPeriodic)if(a.target==target.guid&&a.remaining&&a.control&&(a.breakOnDamage||a.procBreaks)&&(!excludeAura||a.spell!=excludeAura))return true;
    return false;
}

// P4 pet PvP the family abilities a character may take (Pet::HandlePetActionHelper's cast at the owner's victim, PetAI's
// autocast): kind 1 the basic attacks (Claw, Bite, Smack) and 3 a family special (Lightning Breath, Gore, Shadow Bite, Lash of
// Pain) - one SCHOOL_DAMAGE; 4 a SCHOOL_DAMAGE beside a PERIODIC_DAMAGE (Fire Breath, Rake, Savage Rend, Spirit Strike), 5
// the PERIODIC_DAMAGE alone (Poison Spit, Scorpid Poison), 9 Felguard Cleave; kind 2 Growl / Torment and 11 Taunt are cast and
// paid, but Spell::EffectThreat / EffectTaunt return at !CanHaveThreatList (a character has none) - Silverback (spell_pet_
// silverback, its proc on Growl's hit) still heals. 7 Spell Lock, 22 Seduction, 25 Soothing Kiss, 26 Devour Magic, 28 Intercept,
// 30 a special whose hit carries an aura, 31 Pummel / Nether Shock, 33 Monstrous Bite, 37 Warp, 39 Spore Cloud, 40 Wolverine
// Bite and 43 Charge / Swoop take their effects at the character (applyHumanControl, interruptHumanCast, dispelHumanBuffs).
// P4 the pet's own and area abilities (petSelfOrAreaKind: 6, 8, 10, 12-17, 32, 34-36, 42, 44) and Prowl 38 are cast whatever the
// victim (Pet::HandlePetActionHelper's spell at the pet itself or around it): usePetSelfAbility / usePetAreaAbility, castPetHide.
// The party and self-channel auras (23, 24, 29, 41) name no enemy and are cast before a victim is looked for.
static bool petAbilityAtHuman(const LocalHunterPetAbility& a) {
    switch(a.kind){case 1:case 2:case 3:case 4:case 5:case 7:case 9:case 11:case 22:case 25:case 26:case 28:case 30:case 31:case 33:case 37:case 39:
                   case 38:case 40:case 43:return true;default:return petSelfOrAreaKind(a.kind);}
}
struct PetHumanDot { uint64_t pet=0,epoch=0,target=0; uint32_t spell=0,amount=0,interval=0,tickMs=0,remainingMs=0,school=1; };
std::vector<PetHumanDot> petHumanDots;
// Unit::SpellHitResult of a pet's spell at a character by its DmgClass: MAGIC MagicSpellHitResult (petHumanMagicHit), MELEE the
// melee table against a character (no glancing or crushing), NONE no roll - each after the immunity.
LocalMeleeOutcome petSpellHitAtHuman(const LocalRealmPet& summon,const LocalRealmPlayer& owner,const LocalRealmPlayer& target,const LocalSpellDefinition& d) {
    if(humanSpellImmune(target,d))return LocalMeleeOutcome::Immune;
    if(d.sourceDamageClass==1)return petHumanMagicHit(summon,owner,target,d,false);
    if(d.sourceDamageClass!=2&&d.sourceDamageClass!=3)return LocalMeleeOutcome::Hit;
    auto outcome=localRollPetMeleeAgainstPlayer(summon,target,localMeleeStats(target,*content),meleeRoll(),0,humanResilienceBonus(target,0).value_or(0.f));
    if(outcome==LocalMeleeOutcome::Glancing||outcome==LocalMeleeOutcome::Crushing||outcome==LocalMeleeOutcome::Critical)outcome=LocalMeleeOutcome::Hit;
    return outcome;
}
// P4 pet PvP Spell::EffectApplyAura of a pet ability's hostile aura at a character: its control (MOD_STUN / ROOT / SILENCE / FEAR),
// snare and the stat auras applyHumanControl holds - the duration, Unit::ApplyDiminishingToDuration of the controlling player
// (GetCharmerOrOwnerPlayerOrPlayerItself: the owner is the source, its PvP limit) and the immunity. A hostile stat aura the
// character's views do not carry (humanDebuffFields) is left out; the damage is the ability's own.
// The import names no control for a pet ability's own aura (its controlProfile is the player-cast decoder's): the control is the
// spell's first APPLY_AURA of MOD_STUN (12), MOD_ROOT (26), MOD_SILENCE (27), MOD_FEAR (7) or MOD_CONFUSE (5), and
// AURA_INTERRUPT_FLAG_TAKE_DAMAGE (Seduction) makes any damage end it.
static void petControlShape(LocalSpellDefinition& aura) {
    if(aura.controlProfile||aura.snarePercent)return;
    for(unsigned k=0;k<3;++k)if(aura.sourceEffect[k]==6) {
        const auto t=aura.effectAura[k];
        const uint8_t profile=t==12?1:t==26?4:t==27?2:t==7?5:t==5?6:0;
        if(profile){aura.controlProfile=profile;aura.controlEffectSlot=uint8_t(k);break;}
    }
}
// A child aura of a pet ability the import carries no row for: its Spell.dbc shape - Intimidation's 24394 (GENERIC, MAGIC class,
// MECHANIC_STUN, MOD_STUN) and Charge / Swoop's 53148 (HUNTER, MAGIC class, MECHANIC_STUN, MOD_ROOT).
static std::optional<LocalSpellDefinition> petChildFallback(uint32_t spell,uint32_t durationMs) {
    if(spell!=24394&&spell!=53148)return std::nullopt;
    LocalSpellDefinition d;d.id=spell;d.clientSpell=true;d.schoolMask=1;d.sourceDamageClass=1;d.mechanic=12;d.durationMs=durationMs;
    d.spellFamily=spell==53148?9:0;d.sourceEffect[spell==53148?0:1]=6;d.effectAura[spell==53148?0:1]=uint16_t(spell==53148?26:12);
    d.name=spell==53148?"Charge":"Intimidation";
    return d;
}
// P4 a kind-30 hit's aura as it lands (Spell::EffectApplyAura of its APPLY_AURA effects), at a character or a creature: a first
// rank creatures cast as well (Tendon Rip 50271, Pin 50245) is the npc import's row, which carries neither its control nor its
// snare - the control is read from its APPLY_AURA (petControlShape), the snare from the MOD_DECREASE_SPEED amount the generator
// keeps in the ability row's `takenPct` (-50: Tendon Rip, Froststorm Breath), in the slot of that aura.
static LocalSpellDefinition petHitAura(const LocalSpellDefinition& d,const LocalHunterPetAbility& a) {
    auto aura=d;petControlShape(aura);
    if(!aura.snarePercent&&a.kind==30&&a.takenPct<0&&a.takenPct>-100)
        for(uint8_t k=0;k<3;++k)if(aura.sourceEffect[k]==6&&aura.effectAura[k]==33){aura.snarePercent=uint8_t(-a.takenPct);aura.snareSlot=k;break;}
    return aura;
}
// P4 a kind-30 hit's MOD_RESISTANCE_PCT armour at a character (Acid Spit 55749: StackAmount 2; Sting 56626): its own aura of the
// pet's master stacks and refreshes, spell_group_stack_rules exclude (holdHumanArmorDebuff); the amount is the spell's (the pet
// carries no spell modifiers of it). No diminishing returns, no PvP limit.
static bool petArmorDebuff(const LocalSpellDefinition& d) {
    auto rest=d;rest.debuffArmorPct=0;
    return d.debuffArmorPct<0&&d.debuffArmorSlot<3&&!localHasCharacterDebuff(rest)&&!d.controlProfile&&!d.snarePercent&&d.durationMs&&d.durationMs<=600000;
}
bool petArmorDebuffAtHuman(LocalRealmPlayer& owner,LocalRealmPlayer& target,const LocalSpellDefinition& d,LocalMeleeOutcome outcome,
                           const std::vector<LocalRealmPlayer*>& players) {
    if(target.dead||!target.health||localOutcomeNullifiesDamage(outcome)||humanSpellImmune(target,d))return false;
    if(!d.sourceSuppressTargetProcs)breakStealth(target);
    const bool held=holdHumanArmorDebuff(owner,target,d,d.durationMs,d.debuffArmorPct);
    refreshHealingViews(players);stats(target,*content,false);
    return held;
}
bool petAuraAtHuman(LocalRealmPlayer& owner,LocalRealmPlayer& target,const LocalSpellDefinition& d,uint32_t durationMs,LocalMeleeOutcome outcome,
                    const std::vector<LocalRealmPlayer*>& players,bool triggered=false) {
    if(!d.unsupportedReason.empty()||target.dead||!target.health||!durationMs||durationMs>600000)return false;
    auto aura=d;aura.damage=0;aura.periodicDamage=aura.periodicDamageMax=aura.periodicIntervalMs=0;aura.periodicDamagePerLevel=0;aura.durationMs=durationMs;
    petControlShape(aura);
    if(!humanDebuffFields(aura))humanClearDebuffFields(aura);
    if(!aura.controlProfile&&!aura.snarePercent&&!localHasCharacterDebuff(aura))return false;
    if(aura.snarePercent>99||!humanControlRoom(owner,target,aura))return false;
    if(!localOutcomeNullifiesDamage(outcome)&&humanSpellImmune(target,aura))outcome=LocalMeleeOutcome::Immune;
    if(localOutcomeNullifiesDamage(applyHumanControl(owner,target,aura,durationMs,outcome,players,false,triggered)))return false;
    if(aura.auraInterruptFlags&kLocalAuraInterruptTakeDamage)
        for(auto& a:npcPeriodic)if(a.target==target.guid&&a.spell==aura.id&&a.caster==owner.guid&&a.remaining)a.breakOnDamage=true;
    return true;
}
bool petWolverineReadyAt(const LocalRealmPet& summon,uint64_t victim)const {
    const auto it=petWolverineWindow.find(summon.guid);
    return it!=petWolverineWindow.end()&&it->second.first==victim&&it->second.second>uint64_t(now*1000.0);
}
static LocalSpellDefinition petDevourMagic(uint32_t spell){LocalSpellDefinition d;d.id=spell;d.dispelTypes[0]=1;d.dispelCounts[0]=1;return d;}
bool hunterPetAbilityReadyAtHuman(const LocalRealmPet& summon,const LocalHunterPetAbility& a,const LocalRealmPlayer& target) {
    if(petHeldSilenced(summon.guid,a.spell,a.damageClass))return false; // P4 a reflected Spell Lock's 24259 (SPELL_FAILED_SILENCED)
    if(a.kind==38)return petHideReady(summon,a); // 4.867 Prowl on itself
    if(petSelfOrAreaKind(a.kind)) { // P4 as at a creature (petSelfAbilityReady); Thunderstomp reaches the character
        if(!petSelfAbilityReady(summon,a)||target.dead||!target.health)return false;
        return a.kind!=12||localWithinMeleeRange(distance2(summon.x,summon.y,summon.z,target.x,target.y,target.z),kLocalDefaultCombatReach,kLocalDefaultCombatReach);
    }
    if(!petAbilityAtHuman(a)||summon.dead||!summon.spellBook.hasSpell(a.spell)||summon.power<petAbilityCost(summon,a)||target.dead||!target.health)return false;
    if(a.gcdMs)if(auto it=hunterPetGcdMs.find(summon.guid);it!=hunterPetGcdMs.end()&&it->second)return false;
    if(auto it=hunterPetCooldowns.find(summon.guid);it!=hunterPetCooldowns.end()&&it->second.contains(a.spell))return false;
    // Seduction: not while the succubus casts or channels; SpellInfo::CheckTargetCreatureType - a character is humanoid
    // unless its shapeshift form names another type (Unit::GetCreatureType).
    if(a.kind==22||a.kind==28)if(petAbilityBusy(summon.guid))return false;
    if(a.kind==22)if(const auto* d=content->spell(a.spell);!d||!localSpellCreatureTypeAllowed(*d,localFormCreatureType(localActiveForm(target)?localActiveForm(target)->form:0),true))return false;
    if(a.kind==31&&a.high<=0&&!target.castingSpellId)return false; // 4.844 Pummel: only at a cast to interrupt
    if(a.kind==26&&!humanDispellableBuffCount(target,petDevourMagic(a.spell)))return false; // SPELL_FAILED_NOTHING_TO_DISPEL
    if(a.kind==40&&!petWolverineReadyAt(summon,target.guid))return false; // 4.898 the combo point of a critical hit on it
    const float squared=distance2(summon.x,summon.y,summon.z,target.x,target.y,target.z);
    // Intercept / 4.922 Charge: SpellRange 95 (8-25 yd) with both reaches, in sight.
    if(a.kind==28||a.kind==43) {
        const float minimum=float(a.radiusCm)/100.f,maximum=float(a.rangeCm)/100.f;
        return localWithinCombatRange(squared,maximum,kLocalDefaultCombatReach,kLocalDefaultCombatReach)&&
            !localWithinCombatRange(squared,minimum,kLocalDefaultCombatReach,kLocalDefaultCombatReach)&&
            localLineOfSightReadyPlayers(&collision,summon.mapId,summon.x,summon.y,summon.z,target.x,target.y,target.z);
    }
    // a ranged special reaches its range plus both combat reaches, in sight; the rest melee.
    if(a.rangeCm>500)return localWithinCombatRange(squared,float(a.rangeCm)/100.f,kLocalDefaultCombatReach,kLocalDefaultCombatReach)&&
        localLineOfSightReadyPlayers(&collision,summon.mapId,summon.x,summon.y,summon.z,target.x,target.y,target.z);
    return localWithinMeleeRange(squared,kLocalDefaultCombatReach,kLocalDefaultCombatReach);
}
void petCastEventAtHuman(const LocalRealmPet& summon,uint64_t target,uint32_t spell,const std::vector<LocalRealmPlayer*>& players) {
    LocalCombatEvent event{0,summon.guid,target,spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    event.spellTypeMask=7;emitCombatEvent(event,players);
}
// A spell of no damage that missed the character: its SpellHit with the outcome (SMSG_SPELLLOGMISS).
void petMissEventAtHuman(const LocalRealmPet& summon,const LocalRealmPlayer& target,uint32_t spell,LocalMeleeOutcome outcome,const std::vector<LocalRealmPlayer*>& players) {
    LocalCombatEvent event{0,summon.guid,target.guid,spell,target.mapId,target.instanceId,0,0,0,LocalCombatEventKind::SpellHit};
    event.outcome=outcome;event.spellTypeMask=4;emitCombatEvent(event,players);
}
// Spell::EffectCharge to a character: the pet stands at its combat reach on the line between them, facing it.
void petChargeToHuman(LocalRealmPet& summon,const LocalRealmPlayer& target) {
    const float angle=std::atan2(summon.y-target.y,summon.x-target.x);
    summon.x=target.x+std::cos(angle)*kLocalDefaultCombatReach;summon.y=target.y+std::sin(angle)*kLocalDefaultCombatReach;summon.z=target.z;
    summon.orientation=std::atan2(target.y-summon.y,target.x-summon.x);summon.targetGuid=target.guid;
}
// Seduction at a character: Spell::prepare's cast (the GCD at once, the cast time through the master's SPELLMOD_CASTING_TIME),
// its mana and the MOD_STUN at completion (tickPetAbilityCasts), then the channel.
void startPetAbilityCastAtHuman(LocalRealmPet& summon,const LocalRealmPlayer& owner,const LocalRealmPlayer& target,const LocalHunterPetAbility& a) {
    const auto* d=content->spell(a.spell);
    if(!d||petAbilityCasts.size()>=256)return;
    if(a.gcdMs)hunterPetGcdMs[summon.guid]=a.gcdMs;
    const int64_t flat=std::max<int64_t>(0,int64_t(a.childMs)+localTalentCastModifier(owner,*content,*d,10,false));
    const auto castMs=petHeldSlowed(summon.guid,4,uint32_t(std::max<int64_t>(0,flat*(100+localTalentCastModifier(owner,*content,*d,10,true))/100))); // P4
    std::erase_if(petAbilityCasts,[&](const PetAbilityCast& c){return c.pet==summon.guid;});
    PetAbilityCast cast{summon.guid,summon.summonEpoch,target.guid,0,a.spell,castMs,summon.x,summon.y,summon.z};cast.human=true;
    petAbilityCasts.push_back(cast);
    summon.orientation=std::atan2(target.y-summon.y,target.x-summon.x);
}
// The completed Seduction at the character: CheckCast's range and sight again, the mana and cooldown, the MagicSpellHitResult, the
// MOD_STUN (DIMINISHING_FEAR, its PvP limit: petAuraAtHuman), Glyph of Succubus (spell_warl_seduction: the character's
// PERIODIC_DAMAGE / _PERCENT / LEECH auras but Shadow Word: Death's 32409 go), then the channel the succubus holds.
void finishPetAbilityCastAtHuman(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmPlayer& target,const LocalHunterPetAbility& a,
                                 const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
    if(!localWithinCombatRange(distance2(summon.x,summon.y,summon.z,target.x,target.y,target.z),float(a.rangeCm)/100.f,kLocalDefaultCombatReach,kLocalDefaultCombatReach)||
       !localLineOfSightReadyPlayers(&collision,summon.mapId,summon.x,summon.y,summon.z,target.x,target.y,target.z))return;
    // P4 Spell::AddUnitTarget's succubus arm: a reflected spell of a succubus pet but Soothing Kiss (icon 694) is cancel()led there -
    // Spell::_cast's SelectSpellTargets, before TakePower and the cooldown: no mana, no cooldown, no effect; no proc spends the
    // reflecting charge. SpellHitResult's order: the immunity, then the REFLECT_SPELLS roll.
    if(a.canReflect)if(const auto probe=petReflectProbe(a,d);!humanSpellImmune(target,probe))
        if(const auto chance=localWardIncomingReflectChanceBasisPoints(target,*content,probe,summon.guid);chance&&meleeRoll()<chance) {
            LOG_INFO("[LOCAL_PET_PVP] reflected seduction cancelled pet=",summon.guid," target=",target.guid," spell=",d.id);
            return;
        }
    const uint32_t cost=petAbilityCost(summon,a);
    if(summon.power<cost)return;
    summon.power-=cost;
    if(a.cooldownMs)hunterPetCooldowns[summon.guid][a.spell]=petAbilityCooldownMs(owner,a);
    engageHumanCombat(owner,target);
    LocalCombatEvent event{0,summon.guid,target.guid,d.id,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=7;emitCombatEvent(event,players);
    const auto outcome=petSpellHitAtHuman(summon,owner,target,d);
    if(!petAuraAtHuman(owner,target,d,a.durationMs?a.durationMs:d.durationMs,outcome,players))return;
    if(localGlyphAuraActive(owner,*content,56250)) {
        bool removed=false;
        for(auto& dot:npcPeriodic)if(dot.target==target.guid&&dot.remaining&&!dot.control&&dot.spell!=32409&&dot.interval&&(dot.amount||dot.leech)) {
            npcAuraRemoved(dot);dot.remaining=0;removed=true;
        }
        std::erase_if(petHumanDots,[&](const PetHumanDot& dot){return dot.target==target.guid;});
        if(removed)refreshHealingViews(players);
    }
    uint32_t held=0;
    for(const auto& aura:npcPeriodic)if(aura.target==target.guid&&aura.spell==d.id&&aura.caster==owner.guid&&aura.remaining)held=aura.remaining;
    if(held&&petChannels.size()<256) {
        PetChannel channel{summon.guid,summon.summonEpoch,owner.guid,target.guid,0,d.id,held,summon.x,summon.y,summon.z};channel.human=true;
        petChannels.push_back(channel);
    }
}
// The channel's character aura: held while it is (endPetChannel ends it with the channel).
bool petChannelHeldAtHuman(const PetChannel& ch)const {
    return std::any_of(npcPeriodic.begin(),npcPeriodic.end(),[&](const NpcPeriodic& a){return a.target==ch.target&&a.spell==ch.spell&&a.caster==ch.owner&&a.remaining;});
}
void endPetChannelAtHuman(const PetChannel& ch,const std::vector<LocalRealmPlayer*>* players) {
    for(auto& a:npcPeriodic)if(a.target==ch.target&&a.spell==ch.spell&&a.caster==ch.owner&&a.remaining) {
        npcControlEnded(a,players?player(a.target,*players):nullptr);npcAuraRemoved(a);a.remaining=0;a.control=0;
        if(players)refreshHealingViews(*players);
        break;
    }
}
// The spell of the channel the pet holds (Unit::HasBreakableByDamageCrowdControlAura's excludeCasterChannel), 0 without one.
uint32_t petChannelSpell(uint64_t guid)const {
    for(const auto& ch:petChannels)if(ch.pet==guid)return ch.spell;
    return 0;
}
// Intimidation's charge at a character: 24394 cast by the proc (triggered by the aura: DIMINISHING_STUN), its own
// MagicSpellHitResult; its THREAT returns at a character (!CanHaveThreatList), the MOD_STUN holds it.
void petIntimidationHitHuman(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmPlayer& target,const std::vector<LocalRealmPlayer*>& players) {
    const auto it=std::find_if(petIntimidations.begin(),petIntimidations.end(),[&](const PetTimedEffect& e){return e.pet==summon.guid;});
    if(it==petIntimidations.end()||target.dead)return;
    const auto effect=*it;petIntimidations.erase(it);
    const auto fallback=content->spell(effect.spell)?std::nullopt:petChildFallback(effect.spell,effect.effectMs);
    const auto* d=fallback?&*fallback:content->spell(effect.spell);if(!d)return;
    const auto outcome=petSpellHitAtHuman(summon,owner,target,*d);
    if(petAuraAtHuman(owner,target,*d,effect.effectMs,outcome,players,true))return;
    if(localOutcomeNullifiesDamage(outcome))petMissEventAtHuman(summon,target,effect.spell,outcome,players);
}
// Felguard Cleave's chain: SelectImplicitChainTargets' jump (5 yd of the victim) takes the nearest other enemies of the
// owner up to the chain's count. From a character (`human`) the creatures it may attack and the characters; P4 from a creature
// (`creature`) the creatures fighting the pet or its master as before and the characters its master may attack (petHumanVictim:
// a duel opponent, a battleground enemy beside the creature).
void felguardCleave(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmPlayer* human,LocalRealmNpc* creature,const LocalHunterPetAbility& a,
                    const std::vector<LocalRealmPlayer*>& players) {
    const auto& c=*content;
    if(!human&&!creature)return;
    const float tx=human?human->x:creature->x,ty=human?human->y:creature->y,tz=human?human->z:creature->z;
    const uint32_t map=human?human->mapId:creature->mapId,instance=human?human->instanceId:creature->instanceId;
    std::vector<std::pair<float,LocalRealmPlayer*>> humans;std::vector<std::pair<float,LocalRealmNpc*>> creatures;
    for(auto* o:players)if(o&&o!=human)if(auto* v=petHumanVictim(summon,owner,o->guid,players);v&&!v->dead&&v->health&&v->mapId==map&&v->instanceId==instance)
        if(const float d=distance2(tx,ty,tz,v->x,v->y,v->z);d<=25.f)humans.push_back({d,v});
    for(auto& n:npcs)if(&n!=creature&&!n.dead&&n.health&&n.mapId==map&&n.instanceId==instance&&(creature?
        std::any_of(n.threat.begin(),n.threat.end(),[&](const auto& e){return e.guid==summon.guid||e.guid==owner.guid;}):(!n.transportEntry&&npcAttackableBy(owner,n))))
        if(const float d=distance2(tx,ty,tz,n.x,n.y,n.z);d<=25.f)creatures.push_back({d,&n});
    std::sort(humans.begin(),humans.end(),[](const auto& x,const auto& y){return x.first<y.first||(x.first==y.first&&x.second->guid<y.second->guid);});
    std::sort(creatures.begin(),creatures.end(),[](const auto& x,const auto& y){return x.first<y.first||(x.first==y.first&&x.second->guid<y.second->guid);});
    std::vector<LocalRealmPlayer*> hitHumans;std::vector<LocalRealmNpc*> hitCreatures;
    if(human)hitHumans.push_back(human);else hitCreatures.push_back(creature);
    for(size_t h=0,n=0;hitHumans.size()+hitCreatures.size()<size_t(std::max(1,a.threat))&&(h<humans.size()||n<creatures.size());) {
        if(n>=creatures.size()||(h<humans.size()&&humans[h].first<=creatures[n].first))hitHumans.push_back(humans[h++].second);
        else hitCreatures.push_back(creatures[n++].second);
    }
    const auto* row=localPetLevelStats(summon.entry,summon.level);
    const float ap=row?std::max(0.f,2.f*float(row->stat(0))-20.f):0.f;
    const auto roll=[&]{auto weapon=petWeaponDamage(summon);const auto demon=demonWeaponBonus(summon,owner);weapon.first+=demon;weapon.second+=demon; // 4.839
        return float(weapon.first+meleeRoll(weapon.second>weapon.first?weapon.second-weapon.first:0))+float(a.low)+ap*float(a.apBonusMicro)/1e6f;};
    for(auto* victim:hitHumans) {
        const auto resilience=humanResilienceBonus(*victim,0);if(!resilience)continue;
        auto outcome=localRollPetMeleeAgainstPlayer(summon,*victim,localMeleeStats(*victim,c),meleeRoll(),hunterOwnerPetCrit(summon.guid),*resilience);
        if(outcome==LocalMeleeOutcome::Glancing||outcome==LocalMeleeOutcome::Crushing)outcome=LocalMeleeOutcome::Hit;
        uint32_t raw=localOutcomeNullifiesDamage(outcome)?0:uint32_t(std::clamp(roll(),0.f,1000000.f));
        if(!petWraths.empty())raw=petDamageDoneAfterWrath(summon.guid,raw);
        raw=petTalentDamageDone(summon,*victim,raw); // 4.383
        damageHumanByPet(summon,owner,*victim,raw,outcome,players,a.spell,1);
        if(!localOutcomeNullifiesDamage(outcome))demonicFrenzyHit(summon); // 4.839
    }
    for(auto* victim:hitCreatures) { // the creature-side roll of useHunterPetAbility's kind 9
        auto outcome=localRollPetMelee(summon,*victim,meleeRoll(),hunterOwnerPetCrit(summon.guid));
        if(outcome==LocalMeleeOutcome::Glancing||outcome==LocalMeleeOutcome::Crushing)outcome=LocalMeleeOutcome::Hit;
        float damage=roll();
        if(outcome==LocalMeleeOutcome::Critical)damage*=2.f;
        uint32_t raw=localOutcomeNullifiesDamage(outcome)?0:uint32_t(std::clamp(damage,0.f,1000000.f));
        if(!petWraths.empty())raw=petDamageDoneAfterWrath(summon.guid,raw);
        raw=petTalentDamageDone(summon,*victim,raw);
        damageNpcByPet(*victim,summon,owner,raw,players,outcome,outcome==LocalMeleeOutcome::Block?localCreatureBlockValue(*victim):0,a.spell);
        if(!localOutcomeNullifiesDamage(outcome)&&!localMeleeAvoided(outcome))demonicFrenzyHit(summon);
    }
}
// The ability at the character: the melee-class roll against a character (localRollPetMeleeAgainstPlayer, resilience on the
// critical) and damageHumanByPet, or the magic-class hit (petHumanMagicHit, a 5 % critical x1.5) and petSpellDamageHuman; the
// focus, cooldown, GCD, Kill Command's stacks and the pet's DONE procs as at a creature (useHunterPetAbility).
void useHunterPetAbilityAtHuman(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmPlayer& target,const LocalHunterPetAbility& a,
                                const std::vector<LocalRealmPlayer*>& players) {
    if(a.kind==22){startPetAbilityCastAtHuman(summon,owner,target,a);return;} // 4.837 its power is taken when the cast completes
    if(a.kind==38){castPetHide(summon,owner,a,players);return;} // P4 Prowl on itself, as at a creature
    if(!petHiddens.empty())interruptPetHidden(summon.guid,kLocalAuraInterruptSpellAttack); // 4.842
    if(a.kind==40)petWolverineWindow.erase(summon.guid); // 4.898 the finishing move spends the combo point
    summon.power-=std::min(summon.power,petAbilityCost(summon,a));
    petOwlsFocus.erase(summon.guid); // 4.388
    if(const uint32_t owl=summon.spellBook.hasSpell(53516)?30:summon.spellBook.hasSpell(53514)?15:0;owl&&meleeRoll(99)<owl)petOwlsFocus.insert(summon.guid);
    if(a.gcdMs)hunterPetGcdMs[summon.guid]=a.gcdMs;
    if(a.cooldownMs)hunterPetCooldowns[summon.guid][a.spell]=petAbilityCooldownMs(owner,a); // 4.794
    summon.orientation=std::atan2(target.y-summon.y,target.x-summon.x);
    // P4 the pet's own abilities name no enemy (no combat with the character); the area ones engage each one they hit.
    if(usePetSelfAbility(summon,owner,a,players))return;
    if(a.kind==8||a.kind==12||a.kind==36){usePetAreaAbility(summon,owner,a,nullptr,players,&target);return;} // P4 Thunderstomp around the character
    engageHumanCombat(owner,target);
    LocalSpellDefinition fallback;fallback.id=a.spell;fallback.schoolMask=a.schoolMask;fallback.sourceDamageClass=uint8_t(a.damageClass);
    const auto* found=content->spell(a.spell);const auto& spell=found?*found:fallback;
    // P4 Spell::m_canReflect: the character's REFLECT_SPELLS turns the ability back at the pet (petAbilityReflects).
    if(petAbilityReflects(summon,target,a,spell,players)){petAbilityReflectedAtHuman(summon,owner,target,a,spell,players);return;}
    if(a.kind==2||a.kind==11) {
        if(a.kind==2) { // 4.387 Silverback 62764 / 62765: 1 / 2 % of the pet's maximum health
            const uint32_t healPct=summon.spellBook.hasSpell(62765)?2:summon.spellBook.hasSpell(62764)?1:0;
            if(healPct&&!summon.dead)summon.health=uint32_t(std::min<uint64_t>(summon.maxHealth,summon.health+uint64_t(summon.maxHealth)*healPct/100));
        }
        LocalCombatEvent event{0,summon.guid,target.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        event.attackType=LocalCombatAttackType::Melee;event.spellTypeMask=7;emitCombatEvent(event,players);
        return;
    }
    // Spell Lock: its MagicSpellHitResult, then Spell::EffectInterruptCast (a cast in progress stops and its school is locked
    // for the spell's duration: interruptHumanCast) and the TRIGGER_SPELL 24259 - a NONE class MOD_SILENCE (DIMINISHING_SILENCE),
    // its immunity alone.
    if(a.kind==7) {
        petCastEventAtHuman(summon,target.guid,a.spell,players);
        const auto outcome=petSpellHitAtHuman(summon,owner,target,spell);
        if(localOutcomeNullifiesDamage(outcome)){petMissEventAtHuman(summon,target,a.spell,outcome,players);return;}
        auto lock=spell;lock.durationMs=a.durationMs;interruptHumanCast(target,lock);
        if(const auto* child=content->spell(a.childSpell))petAuraAtHuman(owner,target,*child,a.childMs,petSpellHitAtHuman(summon,owner,target,*child),players);
        return;
    }
    // Soothing Kiss: EffectThreat returns at a character; rank 5's MOD_MELEE_HASTE (dispel magic) holds it for the duration.
    if(a.kind==25) {
        petCastEventAtHuman(summon,target.guid,a.spell,players);
        const auto outcome=petSpellHitAtHuman(summon,owner,target,spell);
        if(localOutcomeNullifiesDamage(outcome)){petMissEventAtHuman(summon,target,a.spell,outcome,players);return;}
        if(a.threat&&a.durationMs) {
            auto aura=spell;humanClearDebuffFields(aura);aura.controlProfile=0;aura.snarePercent=0;
            aura.debuffMeleeHastePct=a.threat;aura.debuffHasteSlot=1;aura.durationMs=a.durationMs;
            petAuraAtHuman(owner,target,aura,a.durationMs,outcome,players);
        }
        return;
    }
    // Devour Magic: its MagicSpellHitResult, Spell::EffectDispel of one magic aura of the character's helpful ones
    // (dispelHumanBuffs), then on success 19658 at the felhunter with EFFECT_1's value (with Glyph of Felhunter, at its master).
    if(a.kind==26) {
        petCastEventAtHuman(summon,target.guid,a.spell,players);
        const auto outcome=petSpellHitAtHuman(summon,owner,target,spell);
        if(localOutcomeNullifiesDamage(outcome)){petMissEventAtHuman(summon,target,a.spell,outcome,players);return;}
        auto devour=petDevourMagic(a.spell);if(found){devour.name=found->name;devour.schoolMask=found->schoolMask;}
        const auto before=humanDispellableBuffCount(target,devour);
        dispelHumanBuffs(owner,target,devour,players);
        if(humanDispellableBuffCount(target,devour)<before&&a.low>0) {
            summon.health=uint32_t(std::min<uint64_t>(summon.maxHealth,uint64_t(summon.health)+uint64_t(a.low)));
            bool glyph=false;forEachLocalGlyphPassive(owner,*content,[&](const LocalSpellDefinition& g){if(g.id==kLocalGlyphOfFelhunterSpell)glyph=true;});
            if(glyph&&!owner.dead&&owner.health)owner.health=uint32_t(std::min<uint64_t>(owner.maxHealth,uint64_t(owner.health)+healAbsorb(owner,uint32_t(a.low))));
        }
        return;
    }
    // Intercept: Spell::EffectCharge to the character, then its TRIGGER_SPELL (30153 ..: MAGIC class, one hit result) -
    // SCHOOL_DAMAGE of its value and the MOD_STUN (SpellVisual 2816 / icon 15: DIMINISHING_CONTROLLED_STUN).
    // Charge / Swoop: EffectCharge, the pet's MOD_ATTACK_POWER_PCT whose one charge its next melee attack spends, and
    // 53148's MOD_ROOT at the character.
    if(a.kind==28||a.kind==43) {
        petChargeToHuman(summon,target);
        petCastEventAtHuman(summon,target.guid,a.spell,players);
        if(a.kind==43) {
            std::erase_if(petTalentAuras,[&](const PetTalentAura& t){return t.pet==summon.guid&&t.kind==43;});
            petTalentAuras.push_back({summon.guid,owner.guid,a.spell,a.kind,uint32_t(std::max(0,a.low)),a.durationMs,0,0,0});
        }
        const auto fallback=content->spell(a.childSpell)?std::nullopt:petChildFallback(a.childSpell,a.childMs);
        const auto* child=fallback?&*fallback:content->spell(a.childSpell);
        if(!child||!child->unsupportedReason.empty()||target.dead)return;
        auto outcome=petSpellHitAtHuman(summon,owner,target,*child);
        if(a.kind==28) {
            uint32_t raw=localOutcomeNullifiesDamage(outcome)?0:uint32_t(std::max(0,a.low));
            if(outcome==LocalMeleeOutcome::Hit&&child->sourceDamageClass==1) // MagicSpellHitResult's critical, less resilience
                if(const float critical=5.f-humanResilienceBonus(target,2).value_or(0.f);critical>0&&meleeRoll()<uint32_t(critical*100)){outcome=LocalMeleeOutcome::Critical;raw=localMagicCriticalAmount(raw);}
            raw=petTalentDamageDone(summon,target,raw);
            if(child->sourceDamageClass==1){petSpellDamageHuman(summon,owner,target,*child,raw,outcome,players);outcome=petHumanOutcome;}
            else damageHumanByPet(summon,owner,target,raw,outcome,players,child->id,child->schoolMask?child->schoolMask:1u);
        }
        if(!target.dead&&!localOutcomeNullifiesDamage(outcome)&&!localMeleeAvoided(outcome))petAuraAtHuman(owner,target,*child,a.childMs?a.childMs:child->durationMs,outcome,players);
        else if(a.kind==43&&localOutcomeNullifiesDamage(outcome))petMissEventAtHuman(summon,target,child->id,outcome,players);
        return;
    }
    // Warp: THREAT returns at a character; 35779's TELEPORT_UNITS behind it (its radius behind its facing), and 4 s of
    // MOD_ATTACKER_MELEE_HIT_CHANCE on the pet.
    if(a.kind==37) {
        const float dist=float(a.radiusCm)/100.f,angle=target.orientation+3.14159265f;
        const float x=target.x+std::cos(angle)*dist,y=target.y+std::sin(angle)*dist;
        if(std::isfinite(x)&&std::isfinite(y)){summon.x=x;summon.y=y;summon.z=target.z;}
        summon.orientation=std::atan2(target.y-summon.y,target.x-summon.x);
        std::erase_if(petTalentAuras,[&](const PetTalentAura& t){return t.pet==summon.guid&&t.kind==37;});
        petTalentAuras.push_back({summon.guid,owner.guid,a.spell,37,uint32_t(std::max(0,-a.low)),a.durationMs,0,0,0});
        petCastEventAtHuman(summon,target.guid,a.spell,players);
        return;
    }
    // Spore Cloud: its PERSISTENT_AREA_AURA at the character's position (pulsePetCloud takes characters too).
    if(a.kind==39) {
        if(petClouds.size()<256)petClouds.push_back({summon.guid,owner.guid,a.spell,summon.summonEpoch,summon.mapId,summon.instanceId,target.x,target.y,target.z,
            float(a.radiusCm)/100.f,a.durationMs,0});
        if(!petClouds.empty())pulsePetCloud(petClouds.back(),players,false);
        petCastEventAtHuman(summon,target.guid,a.spell,players);
        return;
    }
    interruptPetFeeding(summon.guid); // 4.123
    const auto& c=*content;
    if(a.kind==9){felguardCleave(summon,owner,&target,nullptr,a,players);return;} // 4.131
    const bool magic=a.damageClass==1;
    const auto resilience=humanResilienceBonus(target,magic?2:0);if(!resilience)return;
    LocalMeleeOutcome outcome;
    if(magic) {
        outcome=petHumanMagicHit(summon,owner,target,spell,false);
        const float critical=5.f+float(std::max(0,petSpecialCrit(summon.guid)))-*resilience; // 4.793 Ferocity (4.805 Cobra Strikes)
        if(outcome==LocalMeleeOutcome::Hit&&critical>0&&meleeRoll()<uint32_t(std::clamp(critical,0.f,100.f)*100))outcome=LocalMeleeOutcome::Critical;
    } else {
        outcome=localRollPetMeleeAgainstPlayer(summon,target,localMeleeStats(target,c),meleeRoll(),petSpecialCrit(summon.guid),*resilience);
        if(outcome==LocalMeleeOutcome::Glancing||outcome==LocalMeleeOutcome::Crushing)outcome=LocalMeleeOutcome::Hit;
        if(playerImmuneToSchool(target,a.schoolMask))outcome=LocalMeleeOutcome::Immune;
    }
    const bool lands=!localOutcomeNullifiesDamage(outcome);
    const auto [ap,spellPower]=petAbilityPower(summon,owner,a);
    float damage=petAbilityRoll(owner,a,ap,spellPower,lands);
    if(a.kind==5)damage=0; // 4.126 the aura alone
    if(magic&&outcome==LocalMeleeOutcome::Critical)damage*=1.5f; // a melee-class critical doubles in damageHumanByPet
    uint32_t raw=lands?uint32_t(std::clamp(damage,0.f,1000000.f)):0;
    if(!petWraths.empty())raw=petDamageDoneAfterWrath(summon.guid,raw); // 4.127
    raw=petTalentDamageDone(summon,target,raw); // 4.383
    // the periodic aura with a hit: its amount and spell_bonus_data's per-tick coefficients; a recast refreshes it
    // (4.843 kind 30's die rolled at the application).
    if((a.kind==4||a.kind==5||a.kind==30)&&lands&&a.dotIntervalMs&&a.durationMs) {
        float tick=float(std::max(0,a.dotAmount))+ap*float(a.dotApMicro)/1e6f+spellPower*float(a.dotSpMicro)/1e6f;
        if(a.kind==30&&a.threat>1)tick+=float(meleeRoll(uint32_t(a.threat-1)));
        std::erase_if(petHumanDots,[&](const PetHumanDot& d){return d.pet==summon.guid&&d.target==target.guid&&d.spell==a.spell;});
        if(petHumanDots.size()<256)petHumanDots.push_back({summon.guid,summon.summonEpoch,target.guid,a.spell,uint32_t(std::clamp(tick,0.f,100000.f)),
                                                           a.dotIntervalMs,a.dotIntervalMs,a.durationMs,a.schoolMask});
        if(a.kind==5) {
            LocalCombatEvent event{0,summon.guid,target.guid,a.spell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
            event.spellTypeMask=7;emitCombatEvent(event,players);
            return;
        }
    }
    if(a.kind==5)return;
    // Monstrous Strength on the pet, one stack more up to its StackAmount, refreshed.
    if(a.kind==33&&a.childMs) {
        auto it=std::find_if(petTalentAuras.begin(),petTalentAuras.end(),[&](const PetTalentAura& t){return t.pet==summon.guid&&t.kind==33;});
        if(it==petTalentAuras.end())petTalentAuras.push_back({summon.guid,owner.guid,a.childSpell,33,uint32_t(std::max(0,a.takenPct)),a.childMs,0,0,1});
        else{it->remainingMs=a.childMs;it->amount=uint32_t(std::max(0,a.takenPct));it->stacks=std::min<uint32_t>(std::max<uint32_t>(1,uint32_t(a.threat)),it->stacks+1);}
    }
    if((a.kind==30||a.kind==31)&&a.high<=0) { // no SCHOOL_DAMAGE: the cast, and a miss reported
        petCastEventAtHuman(summon,target.guid,a.spell,players);
        if(!lands)petMissEventAtHuman(summon,target,a.spell,outcome,players);
    } else if(magic){petSpellDamageHuman(summon,owner,target,spell,raw,outcome,players);outcome=petHumanOutcome;}
    else damageHumanByPet(summon,owner,target,raw,outcome,players,a.spell,a.schoolMask);
    const bool landed=!localOutcomeNullifiesDamage(outcome)&&!localMeleeAvoided(outcome);
    // Pummel / Nether Shock: Spell::EffectInterruptCast at the hit character, its school locked for the spell's duration.
    if(a.kind==31&&landed&&!target.dead) {
        const auto* interrupt=content->spell(a.childSpell?a.childSpell:a.spell);
        auto lock=interrupt?*interrupt:spell;lock.durationMs=a.durationMs;interruptHumanCast(target,lock);
    }
    // the hit's aura at the character (Demoralizing Screech's at every enemy around the pet, characters and creatures).
    if(a.kind==30&&landed&&!target.dead&&found&&found->unsupportedReason.empty()) {
        const auto hit=petHitAura(*found,a);
        if(petArmorDebuff(hit))petArmorDebuffAtHuman(owner,target,hit,outcome,players); // Acid Spit's stacks, Sting
        else if(found->debuffAttackPower&&a.radiusCm) {
            const float radius=float(a.radiusCm)/100.f;
            for(auto* o:players)if(auto* v=o?petHumanVictim(summon,owner,o->guid,players):nullptr;v&&!v->dead&&
                distance2(summon.x,summon.y,summon.z,v->x,v->y,v->z)<=radius*radius)petAuraAtHuman(owner,*v,*found,found->durationMs,v==&target?outcome:LocalMeleeOutcome::Hit,players);
            for(auto& n:npcs)if(!n.dead&&n.health&&n.mapId==summon.mapId&&n.instanceId==summon.instanceId&&npcAttackableBy(owner,n)&&
                distance2(summon.x,summon.y,summon.z,n.x,n.y,n.z)<=radius*radius&&
                std::any_of(n.threat.begin(),n.threat.end(),[&](const auto& e){return e.guid==summon.guid||e.guid==owner.guid;}))
                if(const auto* def=content->npc(n.entry);!def||!localNpcImmuneToSpell(*def,n,*found,false))applyCharacterDebuff(owner,n,*found,0,found->durationMs);
        } else petAuraAtHuman(owner,target,hit,hit.durationMs,outcome,players);
    }
    if(outcome==LocalMeleeOutcome::Critical&&raw){petFrenzyCrit(summon,target.guid);petInvigoration(summon,owner);petCobraStrikesDrop(summon.guid);} // 4.800, 4.804, 4.805
    if(!localOutcomeNullifiesDamage(outcome)) { // 4.388
        if(a.kind==1&&outcome==LocalMeleeOutcome::Critical)petCullingTheHerd(summon,owner,players);
        petBloodthirsty(summon);
        if(a.firstRank==54049&&summon.resourceType==0&&summon.maxPower)if(const auto pct=ownerShadowBiteManaPct(owner))
            {const auto before=summon.power;summon.power=std::min(summon.maxPower,summon.power+uint32_t(uint64_t(summon.maxPower)*pct/100)); // 4.794 Improved Felhunter
             energizeLog(summon.guid,summon,54425,uint32_t(uint64_t(summon.maxPower)*pct/100),summon.power-before,true,players);} // P20 LAN272 SMSG_SPELLENERGIZELOG
    }
    // Intimidation's PROC_FLAG_DONE_SPELL_MELEE_DMG_CLASS on a landed melee-class ability.
    if(landed&&!petIntimidations.empty()&&a.damageClass==2)petIntimidationHitHuman(summon,owner,target,players);
}
// PetAI::UpdateAI's autocast at a character victim: the target-free autocasts first, then the first ready ability (4.130 Spell Lock
// only at a cast in progress).
bool hunterPetAutocastAtHuman(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmPlayer& target,const std::vector<LocalRealmPlayer*>& players) {
    if(castPetAllyTalent(summon,owner,players))return true; // 4.922
    if(petFriendlyAuraAutocast(summon,owner,players))return true; // 4.1902
    for(const auto spell:summon.spellBook.autocast)
        if(const auto* a=localHunterPetAbility(spell);a&&(a->kind!=7||target.castingSpellId)&&hunterPetAbilityReadyAtHuman(summon,*a,target)) {
            useHunterPetAbilityAtHuman(summon,owner,target,*a,players);return true;
        }
    return false;
}
// The periodic ticks at characters: AuraEffect::HandlePeriodicDamageAurasTick - no hit roll and no critical here (as at a
// creature), the victim's taken modifiers, resilience, resist and absorbs (petSpellDamageHuman's periodic arm).
void tickPetHumanDots(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<PetHumanDot> due;
    for(auto& dot:petHumanDots)
        for(uint32_t rest=std::min(elapsedMs,dot.remainingMs);rest;) {
            const auto step=std::min(rest,dot.tickMs);rest-=step;dot.tickMs-=step;dot.remainingMs-=step;
            if(!dot.tickMs){due.push_back(dot);dot.tickMs=dot.interval;}
        }
    std::erase_if(petHumanDots,[](const PetHumanDot& d){return !d.remainingMs;});
    for(const auto& tick:due) {
        auto* summon=pet(tick.pet);auto* owner=summon?localPetOwner(*summon,players):nullptr;
        auto* target=summon&&owner&&summon->summonEpoch==tick.epoch?petHumanVictim(*summon,*owner,tick.target,players):nullptr;
        if(!target||target->dead)continue;
        LocalSpellDefinition fallback;fallback.id=tick.spell;fallback.schoolMask=tick.school;fallback.sourceDamageClass=1;
        const auto* found=content->spell(tick.spell);
        petSpellDamageHuman(*summon,*owner,*target,found?*found:fallback,tick.amount,LocalMeleeOutcome::Hit,players,false,true);
    }
}

// P4 pet PvP a guardian's own spell at a character (Mirror Image, Water Elemental, Ebon Gargoyle, the Fire Elemental): the
// creature-side guardianSpellDamage's roll at a character - the immunity, (single-target) the reflection, the magic hit with
// the owner's spell hit, the 5 % critical less resilience, then petSpellDamageHuman. `base` already holds the spell power.
uint32_t guardianSpellDamageHuman(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmPlayer& target,uint32_t spellId,uint32_t schoolMask,
                                  uint32_t base,float coefficient,bool area,const std::vector<LocalRealmPlayer*>& players) {
    if(target.dead||!target.health)return 0;
    LocalSpellDefinition fallback;fallback.id=spellId;fallback.schoolMask=schoolMask;fallback.sourceDamageClass=1;fallback.areaKind=area?1:0;
    const auto* found=content->spell(spellId);const auto& spell=found&&found->schoolMask==schoolMask?*found:fallback;
    const int32_t power=std::max<int32_t>(0,localPlayerSpellPower(owner,*content,false,4u));
    uint32_t damage=uint32_t(std::clamp(double(base)+double(power)*coefficient,0.0,1000000.0));
    auto outcome=humanSpellImmune(target,spell)?LocalMeleeOutcome::Immune:LocalMeleeOutcome::Hit;
    // P4 Spell::m_canReflect (Spell.cpp:680): MAGIC class, not SPELL_ATTR0_IS_ABILITY, not SPELL_ATTR1_NO_REFLECTION. The guardians'
    // single-target spells are reflected (Fire Blast 57984, Frostbolt 59638, Fire Blast 59637, Waterbolt 31707 / 72898, Gargoyle
    // Strike 51963, Smite 71841 - none of those attributes, read through a probe when the import has no row); Fire Nova 12470 and
    // Fire Shield 13376 carry SPELL_ATTR1_NO_REFLECTION (AttributesEx 0x88) and never are.
    auto probe=spell;
    if(&spell==&fallback){probe.clientSpell=true;probe.sourceDamageClass=1;}
    probe.sourceCantReflect=probe.sourceCantReflect||spellId==kLocalFireElementalNovaSpell||spellId==kLocalFireElementalShieldSpell;
    if(outcome==LocalMeleeOutcome::Hit&&spellReflectsFrom(summon.guid,target,probe,players)) {
        const bool critical=meleeRoll()<500;
        petReflectedSpell(summon,target,spell,critical?localMagicCriticalAmount(damage):damage,critical,players);
        return 0;
    }
    if(outcome==LocalMeleeOutcome::Hit)outcome=petHumanMagicHit(summon,owner,target,spell,true);
    const float critical=5.f-humanResilienceBonus(target,2).value_or(0.f);
    if(outcome==LocalMeleeOutcome::Hit&&critical>0&&meleeRoll()<uint32_t(critical*100)){outcome=LocalMeleeOutcome::Critical;damage=localMagicCriticalAmount(damage);}
    return petSpellDamageHuman(summon,owner,target,spell,localOutcomeNullifiesDamage(outcome)?0:damage,outcome,players,area);
}
// P4 pet PvP npc_pet_gen_valkyr_guardian::UpdateAI with a character for its victim (valkyrGuardianTick's): chase to melee, and on
// each ready attack timer DoSpellAttackIfReady's Smite inside its range and in sight (guardianSpellDamageHuman: the immunity, the
// reflection, the magic hit, the critical less resilience); spell_pet_gen_valkyr_guardian_smite heals the Val'kyr for its share
// of the damage dealt. It never swings.
void valkyrGuardianTickHuman(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmPlayer& victim,const LocalSpellDefinition& d,float dt,
                             const std::vector<LocalRealmPlayer*>& players) {
    summon.attackTimer=std::max(0.f,summon.attackTimer-dt);
    const float reach=kLocalDefaultCombatReach,squared=distance2(summon.x,summon.y,summon.z,victim.x,victim.y,victim.z);
    summon.orientation=std::atan2(victim.y-summon.y,victim.x-summon.x);
    if(!localWithinMeleeRange(squared,kLocalWorldObjectSize,reach)) { // MoveChase
        const float dist=std::sqrt(std::max(0.f,squared)),step=std::min(dt*7.0f,std::max(0.f,dist-reach));
        if(dist>0.f&&step>0.f){summon.x+=(victim.x-summon.x)/dist*step;summon.y+=(victim.y-summon.y)/dist*step;summon.z+=(victim.z-summon.z)/dist*step;}
    }
    if(summon.attackTimer>0.f)return;
    if(!localWithinCombatRange(distance2(summon.x,summon.y,summon.z,victim.x,victim.y,victim.z),d.guardianBlastRange,kLocalWorldObjectSize,reach)||
       !localLineOfSightReadyPlayers(&collision,summon.mapId,summon.x,summon.y,summon.z,victim.x,victim.y,victim.z))return;
    LocalCombatEvent cast{0,summon.guid,victim.guid,d.guardianSmiteSpell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    cast.attackType=LocalCombatAttackType::Magic;cast.spellTypeMask=1;cast.schoolMask=d.guardianSmiteSchool;emitCombatEvent(cast,players);
    summon.attackTimer=2.0f; // resetAttackTimer: the creature's BaseAttackTime
    const uint32_t dealt=guardianSpellDamageHuman(summon,owner,victim,d.guardianSmiteSpell,d.guardianSmiteSchool,
        d.guardianBlastMin+meleeRoll(d.guardianBlastMax-d.guardianBlastMin),0.f,false,players);
    if(dealt&&!summon.dead&&summon.health)
        summon.health=uint32_t(std::min<uint64_t>(summon.maxHealth,uint64_t(summon.health)+uint64_t(dealt)*d.guardianSmiteHealPct/100u));
}
// TARGET_UNIT_SRC_AREA_ENEMY's characters around a guardian: the ones its owner may attack, within the radius plus their
// reach, in sight; in guid order.
std::vector<LocalRealmPlayer*> guardianAreaHumans(const LocalRealmPet& summon,const LocalRealmPlayer& owner,float radius,const std::vector<LocalRealmPlayer*>& players,
                                                  const std::array<float,3>* centre=nullptr) { // P4 a destination area's centre (Thunderstomp's target)
    std::vector<LocalRealmPlayer*> out;
    const float range=radius+kLocalDefaultCombatReach;
    const float cx=centre?(*centre)[0]:summon.x,cy=centre?(*centre)[1]:summon.y,cz=centre?(*centre)[2]:summon.z;
    for(auto* o:players)if(auto* v=o?petHumanVictim(summon,owner,o->guid,players):nullptr;v&&!v->dead&&v->health&&
        distance2(cx,cy,cz,v->x,v->y,v->z)<=range*range&&
        localLineOfSightReadyPlayers(&collision,summon.mapId,cx,cy,cz,v->x,v->y,v->z))out.push_back(v);
    std::sort(out.begin(),out.end(),[](const auto* a,const auto* b){return a->guid<b->guid;});
    return out;
}
