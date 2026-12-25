// Included inside Impl after local_human_spell.inc.
// P4 a character's MELEE / RANGED class spell at a character (a duel, open-world PvP, an active battleground): the strikes,
// shots and combo moves of Spell::DoAllEffectOnTarget for a Player victim - MeleeSpellHitResult, the separate critical,
// EffectWeaponDmg / EffectSchoolDMG's amount (computed by executeCastSpell's shared producer, as for a creature), then
// Unit::CalculateSpellDamageTaken's MELEE / RANGED arm (armor, the partial block of isSpellBlocked, resilience) and
// DealSpellDamage; the spell's control, snare, bleed and interrupt land as the magic profiles' do. Every effect the
// realm does not carry at a character keeps the spell refused (mixed scripts, area strikes, chains other than a weapon strike's or a
// next swing's from the caster - Heart Strike, Cleave, Swipe (Cat), humanChainStrike - the ones from the target (Multi-Shot,
// Avenger's Shield, Hammer of the Righteous, Shadow Cleave: humanRangedChain; Revenge's: humanRevengeChain) and Glyph of Sunder
// Armor's, taunts, threat).
// The one hostile aura effect a strike may carry at a character: Mortal Strike's / Aimed Shot's / Wound Poison's
// MOD_HEALING_PCT (applyHumanControl holds it on the character's harmful auras, which its healing taken reads).
static bool humanHealingDebuffOnly(const LocalSpellDefinition& d) {
    auto rest=d;rest.debuffHealingPct=0;
    return d.debuffHealingPct<0&&!localHasCharacterDebuff(rest)&&d.durationMs&&d.durationMs<=600000&&!d.indefiniteDuration;
}
/// P4 spell_dk_death_strike (arm 4) at a character: its SPELL_DK_DEATH_STRIKE_HEAL 45470 child, DamageMultiplier percent of the
/// knight's maximum health per disease of hers on the victim (humanDiseasesByCaster).
/// P4 the stat auras applyHumanControl carries at a character (humanDebuffFields: Expose Armor's MOD_RESISTANCE_PCT, Thunder Clap's
/// MOD_MELEE_HASTE, Demoralizing Shout's MOD_ATTACK_POWER) of a timed aura.
static bool humanStatDebuffOnly(const LocalSpellDefinition& d) {
    const uint32_t longest=std::max(d.durationMs,d.durationMaxMs); // a finisher's duration by its combo points (Expose Armor)
    return humanDebuffFields(d)&&!d.debuffRangedAttackerAp&&longest&&longest<=600000&&!d.indefiniteDuration;
}
static bool humanDeathStrike(const LocalSpellDefinition& d) {
    return d.deathKnightStrikeArm==4&&d.deathStrikeHealPct&&d.scriptHealSpell==45470;
}
/// P4 Spell::EffectTriggerSpell's child cast triggered at the character a strike hit, as castTriggeredDebuff lands it on a
/// creature: a plain periodic damage aura - the death knight's diseases (Blood Plague 55078, Frost Fever 55095 with its
/// MOD_MELEE_HASTE / MOD_RANGED_HASTE pair, held as the aura's haste view) and Pounce Bleed 49804 (a rank of its own, not
/// triggered-only: EffectTriggerSpell casts whatever it names). Any other effect keeps the parent refused at a character.
bool humanTriggeredPeriodicChild(const LocalSpellDefinition& c) const {
    if(!c.unsupportedReason.empty()||!localHasPeriodicDamage(c)||c.damage||c.weaponStrike||c.controlProfile||c.snarePercent||
       c.heal||c.periodicHeal||c.areaKind||c.areaRadius||c.chainTargets>1||!c.durationMs||c.durationMs>600000||!c.periodicIntervalMs||
       c.periodicIntervalMs>c.durationMs||c.indefiniteDuration||c.sourceExtraInitialPeriod||c.sourceLimitN||c.leechPermille||c.seedBuffer||
       c.seedExplosionSpell||c.periodicCastSpell||c.periodicDispelSpell||c.npcPeriodicPct||c.npcPeriodicLeech||c.npcPeriodicManaLeech||
       c.npcPeriodicTriggerSpellId||c.npcRemovedAtFullHealth||c.controlRemovalSpell||c.npcRemovalSpellId||c.deathItem||c.triggerDebuffSpell||
       !c.schoolMask||(c.schoolMask&~127u)||localHasTimedAura(c))return false;
    auto rest=c;rest.debuffMeleeHastePct=rest.debuffRangedHastePct=0;
    return !localHasCharacterDebuff(rest)&&c.debuffMeleeHastePct<=0&&c.debuffMeleeHastePct>=-100&&
        (!c.debuffRangedHastePct||c.debuffRangedHastePct==c.debuffMeleeHastePct);
}
/// P4 Icy Touch 49909: a direct magic hit whose TRIGGER_SPELL child is such a periodic aura (Frost Fever).
bool humanDirectTriggerProfile(const LocalSpellDefinition& d) const {
    if(!d.triggerDebuffSpell)return false;
    auto shape=d;shape.triggerDebuffSpell=0;shape.triggerDebuffSlot=0;
    const auto* child=content->spell(d.triggerDebuffSpell);
    return child&&humanTriggeredPeriodicChild(*child)&&humanDirectSpellProfile(shape);
}
/// P4 a Deadly Poison (rogue flags[0] 0x10000) on a character, the given caster's if `owner` (AURA_STATE_DEADLY_POISON, Envenom).
auto* humanDeadlyPoison(const LocalRealmPlayer& target,uint64_t owner=0) {
    const auto it=std::find_if(npcPeriodic.begin(),npcPeriodic.end(),[&](const auto& a){const auto* s=a.remaining&&a.target==target.guid&&(!owner||a.caster==owner)?
        content->spell(a.spell):nullptr;return s&&s->spellFamily==8&&(s->spellFamilyFlags[0]&0x10000u);});
    return it==npcPeriodic.end()?nullptr:&*it;
}
bool humanDeadlyPoisoned(const LocalRealmPlayer& target) const {
    return std::any_of(npcPeriodic.begin(),npcPeriodic.end(),[&](const auto& a){const auto* s=a.remaining&&a.target==target.guid?content->spell(a.spell):nullptr;
        return s&&s->spellFamily==8&&(s->spellFamilyFlags[0]&0x10000u);});
}
/// The caster's diseases on a character (the npcPeriodic auras of DISPEL_DISEASE whose periodic effect is PERIODIC_DAMAGE), as
/// diseasesByCaster counts them on a creature; `consume` removes them (Obliterate).
uint32_t humanDiseasesByCaster(LocalRealmPlayer& target,uint64_t caster,bool consume) {
    uint32_t count=0;
    for(auto& a:npcPeriodic)if(a.remaining&&a.target==target.guid&&a.caster==caster)
        if(const auto* s=content->spell(a.spell);s&&s->dispelType==3&&s->periodicEffectSlot<3&&s->effectAura[s->periodicEffectSlot]==3) {
            ++count;
            if(consume){npcControlEnded(a,&target);npcAuraRemoved(a);a.remaining=0;a.control=0;}
        }
    if(consume&&count)LOG_INFO("[LOCAL_DISEASE] consumed player=",target.guid," caster=",caster," count=",count);
    return count;
}
/// Spell::EffectTriggerSpell's periodic child at the character (castTriggeredDebuff for a creature): no hit roll of its own, the
/// immunity, AuraEffect::CalculateAmount (CalcValue at the caster's level, SpellDamageBonusDone DOT, the physical talents of a
/// bleed), its own SPELL_ATTR5 haste, the periodic critical and the same caster's aura refreshed (applyHumanPeriodic); Frost
/// Fever's MOD_MELEE_HASTE / MOD_RANGED_HASTE belong to the same aura (its haste view, as a creature's Frost Fever on a character).
/// `reflector`: the character that reflected the parent (Icy Touch), the child then landing on its caster `target == p`.
void applyHumanTriggeredPeriodic(LocalRealmPlayer& p,LocalRealmPlayer& target,const LocalSpellDefinition& child,const std::vector<LocalRealmPlayer*>& players,uint64_t reflector=0) {
    if(target.dead||!target.health||!humanTriggeredPeriodicChild(child)||!humanPeriodicRoom(p,target,child))return;
    const auto& c=*content;
    const auto duration=localPlayerHastedPeriodic(p,c,child,localSpellDuration(p,c,child));
    if(!duration||duration>600000||child.periodicIntervalMs>duration)return;
    uint32_t tick=localSpellAmountAfterTalents(p,c,child,localSpellAmountWithBonus(p,c,child,localSpellEffectAmountAfterTalents(p,c,child,
        scaledSpellAmount(p,child,child.periodicDamage,child.periodicDamageMax,child.periodicDamagePerLevel),true,0),true,false),true);
    if(child.schoolMask&1u)tick=localPhysicalDamageAfterTalents(p,c,tick);
    if(!tick)return;
    const auto outcome=applyHumanPeriodic(p,target,child,duration,humanSpellImmune(target,child)?LocalMeleeOutcome::Immune:LocalMeleeOutcome::Hit,players,tick);
    if(localOutcomeNullifiesDamage(outcome)||(!child.debuffMeleeHastePct&&!reflector))return;
    for(auto& a:npcPeriodic)if(a.remaining&&a.humanPeriodicGeneration==nextHumanPeriodicGeneration&&a.spell==child.id&&a.target==target.guid) {
        if(child.debuffMeleeHastePct){a.hastePct=int16_t(child.debuffMeleeHastePct);a.hasteRanged=child.debuffRangedHastePct!=0;}
        if(reflector)a.humanReflector=reflector; // the reflecting opponent holds the lease (humanControlLeaseReady)
    }
    refreshHealingViews(players);
}
/// P4 Sunder Armor 58567 (MOD_RESISTANCE_PCT on armor, StackAmount 5, ALWAYS_HIT) as Spell::EffectTriggerSpell casts it at a
/// character - Sunder Armor 7386's TRIGGER_SPELL and Devastate's arm of EffectWeaponDmg: a triggered aura whose one effect is the
/// armor percentage. Any other effect keeps the parent refused at a character.
bool humanArmorDebuffChild(const LocalSpellDefinition& c) const {
    auto rest=c;rest.debuffArmorPct=0;
    return c.unsupportedReason.empty()&&c.triggeredOnly&&c.debuffArmorPct<0&&c.debuffArmorSlot<3&&!localHasCharacterDebuff(rest)&&!c.damage&&
        !c.weaponStrike&&!localHasPeriodicDamage(c)&&!c.controlProfile&&!c.snarePercent&&!c.areaKind&&!c.areaRadius&&c.chainTargets==1&&
        c.durationMs&&c.durationMs<=600000&&!c.indefiniteDuration&&!localHasTimedAura(c)&&!c.triggerDebuffSpell&&c.schoolMask&&!(c.schoolMask&~127u);
}
/// Sunder Armor 7386: a MELEE class spell whose only hostile effect is that TRIGGER_SPELL.
bool humanArmorTrigger(const LocalSpellDefinition& d) const {
    const auto* child=d.triggerDebuffSpell?content->spell(d.triggerDebuffSpell):nullptr;
    return child&&humanArmorDebuffChild(*child)&&d.sourceDamageClass==2;
}
/// P4 a MELEE class weapon strike whose chain starts at the caster (SPELL_ATTR2_CHAIN_FROM_CASTER: Heart Strike 55262's
/// ChainTarget 2) at a character: Spell::SearchChainTargets' jumps among the creatures and the characters the caster may attack
/// (humanChainTargets), each its own MeleeSpellHitResult and EffectWeaponDmg x DamageMultiplier per jump. P4 and a next-swing
/// attack's chain from the caster (Cleave's ChainTarget 2, Maul's ChainTarget 0 that Glyph of Maul's SPELLMOD_JUMP_TARGETS raises:
/// each jump its own roll and localNextSwingAmount), and Swipe (Cat)'s every enemy in front within the jump radius.
bool humanChainStrike(const LocalSpellDefinition& d) const {
    const bool count=(d.chainTargets>1&&d.chainTargets<=3)||(d.nextSwing&&d.chainTargets==1)||
        (d.weaponStrike&&d.chainTargets==255&&d.chainMultiplierPermille==1000);
    return (d.weaponStrike||d.nextSwing)&&d.chainFromCaster&&d.sourceDamageClass==2&&count&&
        std::isfinite(d.chainRadius)&&d.chainRadius>0&&d.chainRadius<=12.5f&&d.chainMultiplierPermille&&d.chainMultiplierPermille<=1000;
}
/// P4 a RANGED class weapon strike chained from its target (Multi-Shot's ChainTarget 3, not a bouncing missile): Spell::
/// SearchChainTargets' jumps of 7.5 yd from the explicit unit among the creatures and the characters the caster may attack, in its
/// front arc, each the nearest to the last in its line of sight; each its own ranged MeleeSpellHitResult, its weapon roll with that
/// unit's RANGED_ATTACK_POWER_ATTACKER_BONUS and the DamageMultiplier per jump, and one ammunition per target (HandleLaunchPhase).
/// P4 and the chains from the target of a SCHOOL_DAMAGE (Spell::EffectSchoolDMG at each unit, its own CalcValue roll): Avenger's
/// Shield (RANGED class, SPELL_ATTR4_BOUNCY_CHAIN_MISSILES - isBouncingFar: the search reaches 7.5 x 2 yd of the explicit unit, no
/// arc, each jump within 7.5 yd of the last - and its daze at every unit hit), Hammer of the Righteous (MELEE class, the same
/// bouncing chain of 10 yd jumps, the paladin arm's weapon term per unit) and Shadow Cleave (the Metamorphosis next swing, MELEE
/// class, 10 yd jumps in the front arc).
bool humanRangedChain(const LocalSpellDefinition& d) const {
    if(!d.rangedChain||d.chainTargets<2||d.chainTargets>3||!d.chainMultiplierPermille||d.chainMultiplierPermille>1000)return false;
    if(d.weaponStrike)return d.sourceDamageClass==3&&!d.chainBounceFar&&!d.hammerRighteousCount&&!d.nextSwing&&d.chainRadius==7.5f; // Multi-Shot
    if(!d.damage)return false;
    if(d.chainBounceFar&&!d.nextSwing)return d.hammerRighteousCount?d.sourceDamageClass==2&&d.chainRadius==10.f:d.sourceDamageClass==3&&d.chainRadius==7.5f;
    return localSchoolNextSwing(d)&&!d.hammerRighteousCount&&d.sourceDamageClass==2&&d.chainRadius==10.f;
}
/// P4 Revenge (warrior flags[0] 0x400) at a character: its MELEE class SCHOOL_DAMAGE of ChainTarget 0, and Improved Revenge's
/// SPELLMOD_JUMP_TARGETS chain from the target (10 yd jumps in the front arc, each the nearest to the last in its line of sight),
/// each jump its own MeleeSpellHitResult and EffectSchoolDMG x the DamageMultiplier through SPELLMOD_DAMAGE_MULTIPLIER.
bool humanRevengeChain(const LocalSpellDefinition& d) const {
    return d.revengeChain&&d.damage&&!d.weaponStrike&&!d.nextSwing&&!d.triggerDebuffSpell&&d.sourceDamageClass==2&&d.chainRadius==10.f&&
        d.chainMultiplierPermille==1000;
}
uint8_t humanAuraStacks(const LocalRealmPlayer& target,uint32_t spell) const {
    for(const auto& a:npcPeriodic)if(a.remaining&&a.target==target.guid&&a.spell==spell)return a.stacks;
    return 0;
}
/// The child cast triggered at the character (Unit::CastSpell(unitTarget, 58567, true)): MeleeSpellHitResult's ALWAYS_HIT leaves
/// the immunity alone; Unit::_TryStackingOrRefreshingExistingAura finds the caster's own aura of that id (58567 carries no
/// SPELL_ATTR0_CU_SINGLE_AURA_STACK) and ModStackAmount(1) refreshes it, else a new aura of one stack - Aura::CanStackWith keeps
/// no other caster's aura of the same spell (the rank chain's "same spell" arm) nor one spell_group_stack_rules exclude, so
/// another warrior's Sunder Armor leaves (Devastate's GetAura(58567) then reads the new one). `extraStacks`: Glyph of Devastate's further
/// ModStackAmount(1) on the aura that then exists. The amount is the effect's (the aura caster's modifiers) x the stacks, read by
/// the character's armor (localMeleeArmor's MOD_RESISTANCE_PCT views). No diminishing returns, no PvP limit (no control).
/// The armour aura held on the character (applyHumanArmorDebuff's; P4 a pet's kind-30 hit, petArmorDebuffAtHuman): the caster's
/// own aura of the id takes one stack more (`extraStacks` further) up to its StackAmount and its duration anew, else a new aura of
/// one stack once Aura::CanStackWith's exclusions (another caster's of the id, spell_group_stack_rules - Acid Spit 55749 in 1015
/// Major Armor Debuffs beside Sunder Armor, Sting 56626 in 1019 Minor Armor Debuffs beside Faerie Fire) took theirs off.
/// `amount` is one stack's MOD_RESISTANCE_PCT; false when the character has no room for the aura.
bool holdHumanArmorDebuff(const LocalRealmPlayer& p,LocalRealmPlayer& target,const LocalSpellDefinition& child,uint32_t duration,int32_t amount,uint8_t extraStacks=0) {
    const auto& c=*content;
    const uint8_t maxStacks=std::max<uint8_t>(1,child.maxAuraStacks);
    auto it=std::find_if(npcPeriodic.begin(),npcPeriodic.end(),[&](const auto& a){return a.remaining&&a.target==target.guid&&a.spell==child.id&&a.caster==p.guid;});
    if(it!=npcPeriodic.end()) {
        const int32_t each=it->stacks?int32_t(it->armorPercent)/int32_t(it->stacks):0;
        it->stacks=uint8_t(std::min<uint32_t>(maxStacks,uint32_t(it->stacks)+1+extraStacks));
        it->remaining=it->durationMs=duration;
        it->armorPercent=int8_t(std::clamp(each*int32_t(it->stacks),-99,each?-1:0));
        return true;
    }
    if(!humanControlRoom(p,target,child))return false;
    for(auto& a:npcPeriodic)if(a.remaining&&a.target==target.guid)if(const auto* old=c.spell(a.spell);old&&(a.spell==child.id||!localAuraCanStackWith(c,child,p.guid,*old,a.caster)))
        {npcControlEnded(a,&target);npcAuraRemoved(a);a.remaining=0;a.control=0;}
    NpcPeriodic aura;aura.caster=p.guid;aura.target=target.guid;aura.spell=child.id;aura.remaining=aura.durationMs=duration;
    aura.mapId=target.mapId;aura.instanceId=target.instanceId;aura.casterLevel=p.level;
    aura.stacks=uint8_t(std::min<uint32_t>(maxStacks,1u+extraStacks));
    const int32_t each=std::clamp(amount,-99,0);
    aura.armorPercent=int8_t(std::clamp(each*int32_t(aura.stacks),-99,each?-1:0));
    for(const auto& world:pvpInstances)if(world.id==target.instanceId)aura.humanMatch=world.match;
    npcPeriodic.push_back(aura);
    return true;
}
LocalMeleeOutcome applyHumanArmorDebuff(LocalRealmPlayer& p,LocalRealmPlayer& target,const LocalSpellDefinition& child,
                                        const std::vector<LocalRealmPlayer*>& players,uint8_t extraStacks=0) {
    if(target.dead||!target.health||!humanArmorDebuffChild(child))return LocalMeleeOutcome::Miss;
    const auto& c=*content;
    auto outcome=humanSpellImmune(target,child)?LocalMeleeOutcome::Immune:LocalMeleeOutcome::Hit;
    const uint32_t duration=std::min<uint32_t>(localSpellDuration(p,c,child),600000);
    if(!duration)outcome=LocalMeleeOutcome::Immune;
    if(outcome==LocalMeleeOutcome::Hit) {
        if(!child.sourceSuppressTargetProcs)breakStealth(target); // Stealth's proc charge: a hostile aura that hit
        if(!holdHumanArmorDebuff(p,target,child,duration,characterDebuffAmount(p,child,child.debuffArmorPct,0.f,child.debuffArmorSlot),extraStacks))
            outcome=LocalMeleeOutcome::Immune;
        refreshHealingViews(players);stats(target,c,false);
        LOG_INFO("[LOCAL_PVP_MELEE] armor debuff player=",p.guid," target=",target.guid," spell=",child.id," stacks=",unsigned(humanAuraStacks(target,child.id)));
    }
    LocalCombatEvent event{0,p.guid,target.guid,child.id,target.mapId,target.instanceId,0,0,0,LocalCombatEventKind::SpellHit};
    event.outcome=outcome;event.attackType=localProcSpellAttackType(child.sourceDamageClass);event.spellTypeMask=4;event.schoolMask=child.schoolMask;
    emitCombatEvent(event,players);
    return outcome;
}
/// P4 Mocking Blow 694 (spell_warr_mocking_blow) at a character: its weapon strike, then EffectTaunt (no threat list: nothing)
/// and the MOD_TAUNT aura applyHumanControl holds. The script zeroes the damage of a target immune to EFFECT_1 - a character's
/// immunity to the aura is the spell's own (humanSpellImmune: no hit at all).
/// P4 Scourge Strike 55090 ..: its weapon strike, then spell_dk_scourge_strike's 70890 at the character (executeCastSpell).
bool humanScourgeStrike(const LocalSpellDefinition& d) const {
    const auto* child=d.afterHitDamageSpell&&d.afterHitDiseasePct&&d.weaponStrike&&d.spellFamily==15?content->spell(d.afterHitDamageSpell):nullptr;
    return child&&child->triggeredOnly&&child->unsupportedReason.empty()&&child->sourceDamageClass==2&&!child->weaponStrike&&!child->areaKind;
}
/// P4 Chimera Shot's script children (humanChimeraShot): 53353's RANGED class damage and 53359's disarm, both triggered.
bool humanChimeraChildren() const {
    const auto* serpent=content->spell(kLocalChimeraSerpentSpell);const auto* scorpid=content->spell(kLocalChimeraScorpidSpell);
    (void)scorpid;
    return serpent&&serpent->triggeredOnly&&serpent->unsupportedReason.empty()&&serpent->sourceDamageClass==3;
}
static bool humanStrikeTaunt(const LocalSpellDefinition& d) {
    return d.tauntProfile==1&&d.weaponStrike&&!d.tauntDamageSpell&&d.durationMs&&d.durationMs<=600000&&!d.indefiniteDuration;
}
bool humanMeleeSpellProfile(const LocalSpellDefinition& d) const {
    if(!d.clientSpell||(d.sourceDamageClass!=2&&d.sourceDamageClass!=3)||d.passive||d.npcOnly||d.sourceNotOnPlayer||
       !d.unsupportedReason.empty()||d.rangedAutoProfile||!d.schoolMask||(d.schoolMask&~127u))return false;
    // What must carry a hostile effect the realm lands at a character.
    if(!(d.damage||d.weaponStrike||d.nextSwing||d.meleeSpecialProfile||d.controlProfile||d.snarePercent||d.interruptCast||
         localHasPeriodicDamage(d)||d.scriptMeleeSpell||humanArmorTrigger(d)||(localHasCharacterDebuff(d)&&humanDebuffFields(d))))return false; // P4 Sunder Armor 7386: its TRIGGER_SPELL alone; P4 a stat aura (Expose Armor)
    if(d.heal||d.periodicHeal||d.areaKind||d.areaRadius||d.groundAura||((d.chainTargets!=1||d.chainFromCaster)&&!humanChainStrike(d)&&!humanRangedChain(d))||(d.rangedChain&&!humanRangedChain(d))||
       (d.revengeChain&&!humanArmorTrigger(d)&&!humanRevengeChain(d))||d.channelProfile||d.dispelProfile||d.powerBurnPct||d.manaLeechPct||d.threatEffect||(d.tauntProfile&&!humanStrikeTaunt(d))||
       d.stormstrikeProfile||d.weaponTriggerMain||d.weaponTriggerOff||d.scriptDamageSpell||(d.scriptHealSpell&&!humanDeathStrike(d))||d.dualDamageSpell||
       d.dualHealSpell||d.castTriggeredSpell||d.linkedCastSpell||d.directLeechPermille||(d.afterHitDamageSpell&&!humanScourgeStrike(d))||d.afterHitRunicPower||
       d.chargeTarget||(d.removeTargetMechanicMask&&(d.areaKind||d.sourceDamageClass!=2))||d.formId||d.mountDisplayId||d.casterTeleport||d.summonPetEntry||d.totemSlot||
       d.areaAuraProfile||d.resurrectHealth||d.talentSpecSelect||d.judgementDebuff||(d.chimeraShot&&!humanChimeraChildren())||d.shivStrike||d.preCastDamageSpell||
       d.periodicCastSpell||d.pestilenceProfile||d.leechPermille||d.seedBuffer||
       (d.deathKnightStrikeArm&&((d.deathKnightStrikeArm>4&&!(d.deathKnightStrikeArm==5&&humanChainStrike(d)))||(d.deathKnightStrikeArm==4&&!humanDeathStrike(d))))||d.hauntHealPct||d.itemManaDrain||d.debuffChainTargets>1||(localHasCharacterDebuff(d)&&!humanHealingDebuffOnly(d)&&!humanStatDebuffOnly(d))||
       localHasTimedAura(d))return false;
    // Devastate's Sunder Armor 58567 at a character: applyHumanArmorDebuff (humanArmorDebuffChild). Envenom spends the caster's
    // Deadly Poison doses on the character (humanDeadlyPoison).
    if(d.weaponStrike&&d.spellFamily==4&&(d.spellFamilyFlags[1]&0x40u))if(const auto* sunder=content->spell(58567);!sunder||!humanArmorDebuffChild(*sunder))return false;
    if(d.meleeSpecialProfile>1)return false;
    // The script children of Execute / Slam (the warrior's castScriptMeleeChild) only.
    if(d.scriptMeleeSpell)if(const auto* child=content->spell(d.scriptMeleeSpell);!child||!child->unsupportedReason.empty()||!child->triggeredOnly||
       child->spellFamily!=4||child->areaKind||child->sealCommandUnleashed)return false;
    // The triggered child: a plain control (Garrote - Silence 1330) or a plain periodic damage aura (Pounce Bleed 49804, Plague
    // Strike's Blood Plague 55078 - humanTriggeredPeriodicChild).
    if(d.triggerDebuffSpell)if(const auto* child=content->spell(d.triggerDebuffSpell);!child||!child->unsupportedReason.empty()||(!humanTriggeredPeriodicChild(*child)&&!humanArmorDebuffChild(*child)&&
       (child->damage||localHasPeriodicDamage(*child)||!(child->controlProfile==1||child->controlProfile==2)||child->deathItem||!child->durationMs)))return false;
    // Shield Bash's TRIGGER_SPELL child (Dazed 29703, decoded with the interrupt by 3.55): a plain snare.
    if(d.interruptTriggerSpell)if(const auto* child=content->spell(d.interruptTriggerSpell);!d.interruptCast||!child||!child->unsupportedReason.empty()||
       !child->triggeredOnly||!child->snarePercent||child->damage||localHasPeriodicDamage(*child)||child->controlProfile||child->areaKind||
       !child->durationMs||child->durationMs>600000||child->indefiniteDuration)return false;
    if(d.controlProfile&&!(d.controlProfile==1||d.controlProfile==2||d.controlProfile==4||d.controlProfile==5||d.controlProfile==6))return false;
    // P4 a finisher's duration by its combo points (Kidney Shot 408: 0 ms base, 1 s a point up to 5 s - its longest).
    const uint32_t longest=d.comboFinisher?std::max(d.durationMs,d.durationMaxMs):d.durationMs;
    if((d.controlProfile||d.snarePercent)&&(d.indefiniteDuration||d.controlRemovalSpell||d.npcRemovalSpellId||!longest||longest>600000))return false;
    if(localHasPeriodicDamage(d)&&(!d.periodicIntervalMs||!d.durationMs||d.durationMs>600000||d.periodicIntervalMs>d.durationMs||
       d.indefiniteDuration||d.sourceExtraInitialPeriod||d.sourceLimitN||d.seedExplosionSpell||d.periodicDispelSpell||d.npcPeriodicPct||
       d.npcPeriodicLeech||d.npcPeriodicManaLeech||d.npcPeriodicTriggerSpellId||d.npcRemovedAtFullHealth||d.controlProfile||d.snarePercent))return false;
    const auto script=localSpellScript(d);
    return script==LocalSpellScript::None||script==LocalSpellScript::HeroicStrike||script==LocalSpellScript::Rend||
        ((script==LocalSpellScript::Execute||script==LocalSpellScript::Slam)&&d.scriptMeleeSpell); // their child at the character
}
/// deathKnightStrikePct at a character: Spell::EffectWeaponDmg's totalDamagePercentMod arms read off the character's auras
/// (npcPeriodic holds its bleeds, diseases and snares) - Rend and Tear at a bleeding victim (Shred / Maul), Glyph of Plague
/// Strike, Blood Strike's disease_amt x the caster's diseases / 2 (arm 2; Obliterate's arm 3 consumes them) and
/// Glyph of Blood Strike at a slowed victim.
float humanStrikeTotalPct(const LocalRealmPlayer& p,LocalRealmPlayer& target,const LocalSpellDefinition& d) {
    float pct=100.f;
    if(!d.weaponStrike||target.dead)return pct;
    const auto& c=*content;
    const auto held=[&](auto&& pred){return std::any_of(npcPeriodic.begin(),npcPeriodic.end(),[&](const auto& a){
        const auto* s=a.remaining&&a.target==target.guid?c.spell(a.spell):nullptr;return s&&pred(a,*s);});};
    if(d.spellFamily==7&&(d.spellFamilyFlags[0]&0x8800u))if(const auto* rt=rendAndTear(p);rt&&held([](const auto&,const auto& s){return (localSpellMechanicMask(s)&(1u<<15))!=0;}))
        pct+=pct*float(rt->passiveRendAndTearPct)/100.f; // 4.609
    if(d.spellFamily==15&&(d.spellFamilyFlags[0]&0x1u)&&localGlyphAuraActive(p,c,kLocalGlyphOfPlagueStrike))pct+=pct*20.f/100.f; // 4.187
    if(d.deathKnightStrikeArm!=2&&d.deathKnightStrikeArm!=3&&d.deathKnightStrikeArm!=5)return pct;
    // Obliterate (arm 3) counts in mode 1, which removes them, unless Annihilation's roll keeps them (4.688).
    bool consume=d.deathKnightStrikeArm==3;
    if(consume&&validLocalTalents(p))for(auto [tid,rank]:p.talents)if(const auto* s=localTalentSpell(c,tid,rank);s&&s->passive&&
        s->unsupportedReason.empty()&&s->passiveAnnihilationChance&&localTalentPrerequisitesReady(p,c,*s)){if(meleeRoll(99)<s->passiveAnnihilationChance)consume=false;break;}
    const auto diseases=humanDiseasesByCaster(target,p.guid,consume);
    // P4 Heart Strike (arm 5): AddPct(totalDamagePercentMod, disease_amt x diseases) - no halving.
    pct+=pct*(float(d.strikeDiseaseAmount)*float(diseases)/(d.deathKnightStrikeArm==5?1.f:2.f))/100.f;
    if(d.spellFamily==15&&(d.spellFamilyFlags[0]&0x400000u)&&localGlyphAuraActive(p,c,kLocalGlyphOfBloodStrike)&&
       held([](const auto& a,const auto&){return a.slowPercent!=0;}))pct+=pct*20.f/100.f; // 4.187
    return pct;
}
/// The attacker / victim inputs of localRollHumanMeleeSpell: the RANGED class's RANGED_ATTACK (the ranged hit and critical for a
/// ranged weapon spell; a non-weapon RANGED spell - Hammer of Wrath - rolls level x 5 skill and the melee critical).
LocalHumanMeleeSpellRules humanMeleeRules(const LocalRealmPlayer& source,const LocalRealmPlayer& target,const LocalSpellDefinition& d,bool offHand) const {
    const auto& c=*content;const auto a=localMeleeStats(source,c);
    LocalHumanMeleeSpellRules r;
    r.ranged=d.sourceDamageClass==3;const bool rangedWeapon=r.ranged&&localSpellRangedAttackType(d);
    r.hit=rangedWeapon?localRangedHitChance(source,c):a.hit;
    r.crit=rangedWeapon?localRangedCritChance(source,c):(offHand?a.offHandCrit:a.crit);
    r.expertise=a.expertise;r.targetDodge=a.targetDodge;
    r.weaponSkillBonus=r.ranged?0.f:-localWeaponSkillDeficit(source,offHand);
    r.critFlat=float(localTalentCastModifier(source,c,d,7,false)); // 4.75 SPELLMOD_CRITICAL_CHANCE
    r.critChanceReduction=humanResilienceBonus(target,r.ranged?1:0).value_or(0.f);
    r.alwaysHit=d.sourceAlwaysHit;r.noMiss=d.sourceNoAttackMiss;r.noActiveDefense=d.sourceNoActiveDefense;
    r.fullBlock=localSpellFullyBlockable(d);
    r.noDodge=d.sourceNoAttackDodge;r.noParry=d.sourceNoAttackParry; // SPELL_ATTR7_NO_ATTACK_DODGE / _PARRY
    // SPELL_AURA_IGNORE_COMBAT_RESULT (MELEE_HIT_DODGE) of a learned talent on the spell's family flags (Surprise Attacks).
    if(!r.noDodge&&validLocalTalents(source))for(auto [tid,rank]:source.talents)if(const auto* s=localTalentSpell(c,tid,rank);s&&s->passiveNoDodgeMask!=std::array<uint32_t,3>{}&&
        s->unsupportedReason.empty()&&s->spellFamily==d.spellFamily&&localTalentPrerequisitesReady(source,c,*s)&&((s->passiveNoDodgeMask[0]&d.spellFamilyFlags[0])||
        (s->passiveNoDodgeMask[1]&d.spellFamilyFlags[1])||(s->passiveNoDodgeMask[2]&d.spellFamilyFlags[2]))){r.noDodge=true;break;}
    // SpellInfo::IsCritCapable: a spell without a damaging effect cannot crit.
    r.cantCrit=d.sourceCantCrit||!(d.damage||d.weaponStrike||d.nextSwing||d.meleeSpecialProfile);
    r.victimControlled=(localPlayerControl(target,c)&0xdu)!=0;r.victimCasting=target.castingSpellId!=0;
    r.victimSitting=target.standState==1||target.standState==3||target.standState==4||target.standState==5||target.standState==6;
    return r;
}
LocalMeleeOutcome humanMeleeSpellHitOutcome(const LocalRealmPlayer& source,const LocalRealmPlayer& target,const LocalSpellDefinition& d,bool offHand=false) {
    // WorldObject::SpellHitResult: the immunity first (a MELEE / RANGED spell is never reflected), then MeleeSpellHitResult.
    if(humanSpellImmune(target,d))return LocalMeleeOutcome::Immune;
    const auto rules=humanMeleeRules(source,target,d,offHand);
    const uint32_t hitRoll=meleeRoll(10000),critRoll=meleeRoll();
    return localRollHumanMeleeSpell(source,target,localMeleeStats(target,*content),hitRoll,critRoll,rules);
}
/// Spell::DoAllEffectOnTarget's Player::CastItemCombatSpell at a character victim (spellItemCombatSpells' gates).
void spellItemCombatSpellsAtCharacter(LocalRealmPlayer& p,LocalRealmPlayer& target,const LocalSpellDefinition& d,bool offHand,
                                      const std::vector<LocalRealmPlayer*>& players) {
    if(target.dead||!target.health||p.dead||!spellCastsItemCombatSpells(d))return;
    if(d.sourceDamageClass==3&&localSpellRangedAttackType(d))playerItemChanceOnHitProc(p,target,false,players,true,false);
    else playerMeleeItemCombatSpells(p,target,d.sourceDamageClass==2&&(offHand||d.requiresOffHand),false,players);
}
/// The dealt part: `raw` is the producer's amount with the caster's done bonuses and, for a Critical outcome, the MELEE / RANGED
/// critical already applied (localSpellMeleeCriticalAmount), as for a creature victim. An outcome that nullifies the damage
/// emits its miss / dodge / parry / immune event only.
uint32_t damageHumanMeleeSpell(LocalRealmPlayer& source,LocalRealmPlayer& target,const LocalSpellDefinition& d,uint32_t raw,
                               LocalMeleeOutcome outcome,const std::vector<LocalRealmPlayer*>& players,bool offHand=false,bool itemProcs=true,bool area=false) {
    lastHumanSpellCritical=false;lastHumanSpellBeforeAbsorb=0;
    const bool ranged=d.sourceDamageClass==3;
    const auto resilience=humanResilienceBonus(target,ranged?1:0);
    if(!humanCanAttack(source,target,ranged?1:0)||!resilience)return 0;
    engageHumanCombat(source,target);
    const auto& c=*content;
    const bool landed=!localOutcomeNullifiesDamage(outcome);
    const bool critical=outcome==LocalMeleeOutcome::Critical;
    uint32_t attempted=0,blocked=0,absorbed=0,damage=0,procDamage=0;
    if(landed&&raw) {
        // The caster's side, as damageNpc: the form, the physical talents (already in a weapon strike's and a next swing's
        // amount, MeleeDamageBonusDone) and the MOD_DAMAGE_PERCENT_DONE views.
        uint32_t amount=localFormDamage(source,std::min(raw,1000000u));
        // P4 Spell::DoAllEffectOnLaunchTarget: a MELEE / RANGED class effect of ChainTarget above 1 (Cleave, Heart Strike, Multi-Shot,
        // Swipe, Avenger's Shield, Hammer of the Righteous, Shadow Cleave - not Revenge's or Maul's ChainTarget 0 that a talent or
        // glyph raises) takes the victim's Unit::CalculateAOEDamageReduction at every unit it hits: MOD_AOE_DAMAGE_AVOIDANCE.
        if(d.chainTargets>1)if(const float factor=playerAoeAvoidanceFactor(target);factor!=1.f)amount=uint32_t(std::max(0.f,float(amount)*factor));
        // P4 and an area effect's at each unit it hits (Thunder Clap, Whirlwind, Fan of Knives: humanAreaProfile).
        if(area&&d.chainTargets<=1)if(const float factor=playerAoeAvoidanceFactor(target);factor!=1.f)amount=uint32_t(std::max(0.f,float(amount)*factor));
        if((d.schoolMask&1u)&&!d.weaponStrike&&!d.nextSwing)amount=localPhysicalDamageAfterTalents(source,c,amount);
        if(const auto mods=localPlayerViewModifiers(source,uint8_t(d.schoolMask&127u));mods.damageDonePct)
            amount=uint32_t(std::clamp<int64_t>(int64_t(float(amount)*(1.f+float(std::max(-99,mods.damageDonePct))/100.f)),0,1000000));
        procDamage=amount; // P4 the damage before the victim's side (Blade Flurry's share: humanExtraAttackProc)
        // The victim's MeleeDamageBonusTaken / SpellDamageBonusTaken, then its form.
        amount=localFormDamage(target,humanFromCasterTaken(target,source.guid,d,playerSpellDamageTaken(target,amount,d.schoolMask,&d,false,false)),true); // P4 Noxious Stings
        // Unit::CalculateSpellDamageTaken: CalcArmorReducedDamage for a physical school (IsDamageReducedByArmor).
        if((d.schoolMask&1u)&&!d.directIgnoresArmor) {
            const auto armor=localArmorAfterPenetration(localMeleeArmor(target,c),target.level,float(localFormArmorPenetrationPct(source,c))+localArmorPenetrationRatingPct(source,c)); // 4.211
            amount=localArmorReducedDamage(amount,armor,source.level);
        }
        attempted=amount;
        // isSpellBlocked (a physical MELEE / RANGED spell): "Spell weapon based damage CAN BE crit & blocked at same time" -
        // GetShieldBlockValue off the damage. Deviation: isBlockCritical (MOD_BLOCK_CRIT_CHANCE) is not rolled.
        const auto victimStats=localMeleeStats(target,c);
        if((d.schoolMask&1u)&&localHumanMeleeSpellBlocked(source,target,victimStats,meleeRoll(),humanMeleeRules(source,target,d,offHand)))
            blocked=std::min(amount,victimStats.blockValue);
        // ApplyResilience(CR_CRIT_TAKEN_MELEE / _RANGED): the critical's damage reduction and the flat one.
        const uint32_t before=localHumanResilienceDamage(amount-blocked,*resilience,critical);
        damage=absorbPlayerDamage(target,before,d.schoolMask);absorbed=before-damage;lastHumanSpellBeforeAbsorb=before;
        npcBreakControlsOnDamage(target,&d,damage);stats(target,c,false);
    }
    // Unit::ProcSkillsAndReactives for the victim: a dodged, parried or blocked spell too.
    localPlayerReactiveDefense(target,outcome,blocked>0);
    if(!ranged)humanAttackerReactive(source,target,outcome); // the attacker's side: a warrior's Overpower window
    duelLethal(source.guid,target,damage); // 4.850
    const auto effective=std::min(damage,target.health);
    if(damage&&damage>=target.health) {
        emitCombatEvent(localKillProcEvent(source.guid,target.guid,target.mapId,target.instanceId,true,
                         source.level,target.level>localProcGrayLevel(source.level)),players);
        killPlayerByScript(target,players,source.guid,damage);humanCombatUntil.erase(target.guid);
    } else if(landed) {
        target.health-=damage;humanTakeDirectHit(target,damage,&d,absorbed>0); // 4.1488
        recordPvpDamage(source.guid,target,damage);
        if(damage+absorbed)localRewardRage(target,damage+absorbed,0,false);
    }
    lastHumanSpellCritical=critical&&landed;
    LocalCombatEvent event{0,source.guid,target.guid,d.id,target.mapId,target.instanceId,attempted,effective,absorbed,
                          LocalCombatEventKind::SpellDamage,target.dead,0,outcome,blocked,offHand};
    event.attackType=localProcSpellAttackType(d.sourceDamageClass);event.spellTypeMask=1;event.schoolMask=d.schoolMask;
    emitCombatEvent(event,players);
    if(landed)humanTakenHitProcs(source,target,humanTakenFlagOf(d),d.schoolMask,damage,players); // P4
    // Spell::DoAllEffectOnTarget's Player::CastItemCombatSpell for a MELEE / RANGED class spell at the character: the damage branch
    // and, for a hit that dealt nothing, the no-damage branch ("rogue poisons can proc off cheap shot").
    if(landed&&itemProcs)spellItemCombatSpellsAtCharacter(source,target,d,offHand,players);
    // P4 a MELEE class spell that dealt damage: Blade Flurry / Sweeping Strikes (humanExtraAttackProc).
    if(landed&&damage&&d.sourceDamageClass==2)humanExtraAttackProc(source,target.guid,procDamage,outcome,players);
    return effective;
}
/// P4 spell_hun_chimera_shot::HandleScriptEffect at a character (chimeraShotScript's creature arm): the hunter's first sting on the
/// character (hunter flags[1] 0x80 or flags[0] 0xC000) is refreshed (Aura::RefreshDuration - no tick restart) and answered:
///   - Serpent Sting (flags[0] 0x4000): 53353 cast triggered at the character with 40 % x its total ticks of the tick amount, through
///     the character's SpellDamageBonusTaken (DOT) - 53353 is a RANGED class hit (MeleeSpellHitResult, its critical);
///   - Scorpid Sting (flags[0] 0x8000): 53359 (MOD_DISARM 10 s) unless the hunter's 1 min cooldown on it runs;
///   - Viper Sting (flags[1] 0x80): its POWER_DRAIN is refused at a character, so no character holds one.
/// As at a creature, the tick amount is kept (ChangeAmount(CalculateAmount) is not redone).
void humanChimeraShot(LocalRealmPlayer& p,LocalRealmPlayer& target,const std::vector<LocalRealmPlayer*>& players) {
    const auto& c=*content;
    for(auto& a:npcPeriodic) {
        if(a.caster!=p.guid||a.target!=target.guid||!a.remaining||a.mapId!=target.mapId||a.instanceId!=target.instanceId)continue;
        const auto* sting=c.spell(a.spell);
        if(!sting||sting->spellFamily!=9||!((sting->spellFamilyFlags[1]&0x80u)||(sting->spellFamilyFlags[0]&0xC000u)))continue;
        const uint32_t full=a.durationMs?a.durationMs:sting->durationMs;
        a.remaining=full;
        if(sting->spellFamilyFlags[0]&0x4000u) {
            const uint32_t ticks=a.interval?full/a.interval:0;
            const uint32_t tick=localStackedAuraAmount(a.amount,a.stacks);
            const uint32_t bp=playerSpellDamageTaken(target,uint32_t(std::min<uint64_t>(1000000,uint64_t(tick)*ticks*40/100)),sting->schoolMask,sting,true,false,a.stacks);
            if(const auto* child=c.spell(kLocalChimeraSerpentSpell);child&&child->triggeredOnly&&child->unsupportedReason.empty()&&bp) {
                const auto outcome=humanMeleeSpellHitOutcome(p,target,*child);
                const uint32_t raw=outcome==LocalMeleeOutcome::Critical?localSpellMeleeCriticalAmount(p,c,*child,bp):bp;
                damageHumanMeleeSpell(p,target,*child,raw,outcome,players,false,false);
            }
        } else if(sting->spellFamilyFlags[0]&0x8000u) {
            if(std::any_of(p.cooldowns.begin(),p.cooldowns.end(),[](const LocalCooldown& cd){return cd.spellId==kLocalChimeraScorpidSpell&&cd.remainingMs;}))return;
            if(p.cooldowns.size()<LocalGameplay::MaxCooldowns){LocalCooldown cd;cd.spellId=kLocalChimeraScorpidSpell;cd.remainingMs=kLocalChimeraScorpidCooldownMs;cd.maxDurationMs=cd.remainingMs;p.cooldowns.push_back(cd);}
            if(const auto* child=c.spell(kLocalChimeraScorpidSpell);child&&child->triggeredOnly&&child->unsupportedReason.empty()&&localHasCharacterDebuff(*child)&&
               humanDebuffFields(*child)&&humanControlRoom(p,target,*child))
                applyHumanControl(p,target,*child,child->durationMs,humanMeleeSpellHitOutcome(p,target,*child),players);
        }
        LOG_INFO("[LOCAL_PVP_RANGED] chimera shot player=",p.guid," target=",target.guid," sting=",a.spell);
        return;
    }
}
/// P4 spell_rog_blade_flurry / spell_warr_sweeping_strikes (4.288's playerExtraAttackProc) with characters among the units: CheckProc's
/// SelectNearbyNoTotemTarget - a random attackable unit other than the victim, a creature or a character the caster may attack
/// (IsValidAttackTarget), within NOMINAL_MELEE_RANGE (5 yd and its combat reach) in line of sight - takes the hit's damage before
/// the victim's side as 22482 (the critical result carried over) / 12723 (a charge spent per proc). At a character the child's
/// damage goes through CalculateSpellDamageTaken's MELEE arm (damageHumanMeleeSpell); the child itself procs nothing
/// (humanExtraAttackActive). Deviation, as at a creature: the child's own CalcValue / bonus steps are not rerun.
bool humanExtraAttackActive=false;
void humanExtraAttackProc(LocalRealmPlayer& p,uint64_t victim,uint32_t damage,LocalMeleeOutcome outcome,const std::vector<LocalRealmPlayer*>& players) {
    if(humanExtraAttackActive||p.dead||!p.health||!damage)return;
    for(auto& a:p.statAuras) {
        if(!a.remainingMs||a.mapId!=p.mapId||a.instanceId!=p.instanceId)continue;
        const auto* d=content->spell(a.spellId);
        if(!d||!d->extraAttackSpell||!d->unsupportedReason.empty()||(d->extraAttackCharges&&!a.procCharges))continue;
        std::vector<LocalRealmNpc*> near;std::vector<LocalRealmPlayer*> nearHumans;
        for(auto& m:npcs) {
            if(m.guid==victim||m.dead||!m.health||m.transportEntry||m.mapId!=p.mapId||m.instanceId!=p.instanceId||!npcAttackableBy(p,m))continue;
            const float reach=5.f+localCreatureCombatReach(content->npc(m.entry));
            if(distance2(m.x,m.y,m.z,p.x,p.y,p.z)>reach*reach)continue;
            if(!localLineOfSightReady(&collision,p.mapId,p.x,p.y,p.z,m.x,m.y,m.z,localCreatureCombatReach(content->npc(m.entry))))continue;
            near.push_back(&m);
        }
        const auto* extra=content->spell(d->extraAttackSpell);
        if(extra)for(auto* t:players) {
            if(!t||t==&p||t->guid==victim||t->mapId!=p.mapId||t->instanceId!=p.instanceId||!humanCanAttack(p,*t))continue;
            const float reach=5.f+kLocalDefaultCombatReach;
            if(distance2(t->x,t->y,t->z,p.x,p.y,p.z)>reach*reach)continue;
            if(!localLineOfSightReadyPlayers(&collision,p.mapId,p.x,p.y,p.z,t->x,t->y,t->z))continue;
            nearHumans.push_back(t);
        }
        if(near.empty()&&nearHumans.empty())return;
        const auto pick=size_t(meleeRoll(uint32_t(near.size()+nearHumans.size()-1)));
        if(d->extraAttackCharges&&!--a.procCharges)a.remainingMs=0;
        const bool crit=d->extraAttackSpell==22482u&&outcome==LocalMeleeOutcome::Critical;
        if(pick<near.size())damageNpc(*near[pick],p,damage,players,true,d->extraAttackSpell,false,d->id,nullptr,crit?LocalMeleeOutcome::Critical:LocalMeleeOutcome::Hit,false,0,0,true);
        else {
            humanExtraAttackActive=true;
            damageHumanMeleeSpell(p,*nearHumans[pick-near.size()],*extra,damage,crit?LocalMeleeOutcome::Critical:LocalMeleeOutcome::Hit,players,false,false);
            humanExtraAttackActive=false;
        }
        return;
    }
}
/// P4 Auto Shot 75 at a character: Unit::_UpdateAutoRepeatSpell's repeat once the ranged timer is ready - CheckCast(true) failing
/// (range, facing, line of sight, a stealthed character the hunter cannot detect) only waits (Auto Shot is never interrupted
/// there); a target that died, left or is no longer an enemy, a changed ranged weapon or no usable ammunition ends it, as at a
/// creature. The shot is the TRIGGERED_FULL_MASK spell: its ammunition, MeleeSpellHitResult's RANGED arm (miss, deflect), the
/// separate ranged critical, EffectWeaponDmg's ranged weapon roll (the ranged attack power and the ammunition already in it) with
/// MeleeDamageBonusDone's RANGED_ATTACK_POWER_ATTACKER_BONUS of the victim (Hunter's Mark, humanRangedAttackerAp) over 14 x the
/// unhasted attack time, SpellCriticalDamageBonus, then CalculateSpellDamageTaken's RANGED arm (damageHumanMeleeSpell); the procs it
/// queued are cast as the shot returns (drainHumanTriggered).
/// P4 the attacker's procs of the shot as at a creature: PROC_FLAG_DONE_RANGED_AUTO_ATTACK at the cast phase (Spell::_cast: the hit
/// mask NORMAL; its hit phase is the event's, emitCombatEvent's done side) and Spell::DoAllEffectOnTarget's CastItemCombatSpell
/// (RANGED_ATTACK) of a shot whose damage before the absorbs was above 0 - the worn items' chance-on-hit spells of the ranged slot
/// over GetAttackTime(RANGED_ATTACK), the melee timers already reset at the launch (Unit::_UpdateAutoRepeatSpell).
/// P4 and a wand's Shoot 5019 (rangedAutoProfile 2): _UpdateAutoRepeatSpell interrupts it when the character moves or casts and when
/// CheckCast(true) fails at the ready timer (not Auto Shot's wait); the shot is MAGIC class - MagicSpellHitResult at the character
/// (humanMagicHit: no reflection, Shoot being SPELL_ATTR0_IS_ABILITY), the weapon school's damage with the victim's bonus of
/// MeleeDamageBonusDone, the spell critical (+50 %) less the character's resilience, partial resist and absorbs (damageHumanSpell)
/// and no item combat spells (CastItemCombatSpell needs a MELEE / RANGED class spell).
bool tickHumanAutoShot(LocalRealmPlayer& p,LocalRealmPlayer& target,const LocalSpellDefinition& d,const LocalRangedAmounts& weapon,bool moved,
                       const std::vector<LocalRealmPlayer*>& players,LocalGameplay& gameplay) {
    const auto& c=*content;
    const bool wand=d.rangedAutoProfile==2;
    if(!weapon.active||!humanCanAttack(p,target,wand?2:1)||target.mapId!=p.mapId||target.instanceId!=p.instanceId||
       p.rangedOriginRevision!=p.positionRevision||p.rangedWeapon!=p.equipment[17]||
       std::find(p.knownSpells.begin(),p.knownSpells.end(),p.rangedAutoSpellId)==p.knownSpells.end()||
       (wand&&(moved||p.castingSpellId))){localStopRangedAuto(p);return true;}
    if(p.castingSpellId||moved||p.rangedRemainingMs)return false;
    const auto distance=distance2(p.x,p.y,p.z,target.x,target.y,target.z);
    if(localSpellTargetTooClose(d,float(distance),kLocalDefaultCombatReach)||
       !localWithinCombatRange(float(distance),localSpellMaximumRange(p,c,d),kLocalDefaultCombatReach,kLocalDefaultCombatReach)||
       !localComboFacingReady(p,target,false)||!humanAttackTargetVisible(p,target)||
       !localLineOfSightReadyPlayers(&collision,p.mapId,p.x,p.y,p.z,target.x,target.y,target.z)){if(wand)localStopRangedAuto(p);return wand;}
    if(weapon.ammoId)removeItem(p,weapon.ammoId,1);
    p.rangedRemainingMs=p.rangedPeriodMs=weapon.periodMs;
    LocalCombatEvent cast{0,p.guid,target.guid,d.id,p.mapId,p.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    cast.attackType=LocalCombatAttackType::Ranged;cast.schoolMask=weapon.schoolMask;cast.spellTypeMask=7;
    emitCombatEvent(cast,players);
    playerItemBuffProc(p,0x40u,1,true,d.id,target.guid); // P13 the auto shot's cast phase (Talisman of Ascendance)
    // The weapon amounts carry MeleeDamageBonusDone's physical modifiers already, as a weapon strike's do.
    auto shot=d;shot.schoolMask=weapon.schoolMask;shot.weaponStrike=!wand;
    const auto outcome=wand?humanMagicHit(p,target,shot):humanMeleeSpellHitOutcome(p,target,shot);
    uint32_t amount=0;
    if(!localOutcomeNullifiesDamage(outcome)) {
        const int32_t attackerAp=humanRangedAttackerAp(target);
        const float attackerFlat=attackerAp?float(int32_t(float(attackerAp)/14.f*float(weapon.basePeriodMs)/1000.f)):0.f;
        amount=uint32_t(std::clamp(weapon.low+(weapon.high-weapon.low)*meleeRoll()/9999.f+attackerFlat,0.f,1000000.f));
        if(!wand&&outcome==LocalMeleeOutcome::Critical)amount=localSpellMeleeCriticalAmount(p,c,shot,amount); // 4.477
    }
    if(wand)damageHumanSpell(p,target,shot,amount,outcome,players,d.sourceCantCrit?0.f:std::max(0.f,weapon.crit));
    else {
        damageHumanMeleeSpell(p,target,shot,amount,outcome,players,false,false);
        if(lastHumanSpellBeforeAbsorb&&!target.dead&&target.health)playerItemChanceOnHitProc(p,target,false,players,true,true);
    }
    drainHumanTriggered(p,target,players,gameplay);
    auto finish=cast;finish.target=0;finish.kind=LocalCombatEventKind::SpellFinish;finish.outcome=outcome;
    emitCombatEvent(finish,players);
    p.attackTimer=localMeleeSpeed(p,c);p.offHandTimer=localMeleeSpeed(p,c,true);
    if(!++p.castRevision)++p.castRevision;p.lastCastSpellId=d.id;p.lastCastTarget=target.guid;
    LOG_INFO("[LOCAL_PVP_RANGED] source=",p.guid," target=",target.guid," spell=",d.id," ammo=",weapon.ammoId," period=",weapon.periodMs,
             " outcome=",unsigned(outcome)," amount=",amount);
    return true;
}
/// castScriptMeleeChild at a character: Execute's / Slam's triggered child with its basis points - its own MeleeSpellHitResult,
/// the weapon or school amount, its critical, then the MELEE arm of CalculateSpellDamageTaken.
bool castScriptMeleeChildAtCharacter(LocalRealmPlayer& p,LocalRealmPlayer& target,const LocalSpellDefinition& child,uint32_t value,
                                     const std::vector<LocalRealmPlayer*>& players) {
    if(target.dead)return false;
    auto outcome=humanMeleeSpellHitOutcome(p,target,child);
    if(localOutcomeNullifiesDamage(outcome)){damageHumanMeleeSpell(p,target,child,0,outcome,players);return false;}
    if(outcome==LocalMeleeOutcome::Critical&&child.sourceCantCrit)outcome=LocalMeleeOutcome::Hit;
    uint32_t amount=child.weaponStrike?
        localWeaponStrikeAmount(p,*content,child,0,[&](uint32_t span){return meleeRoll(span);},100.f,&value):
        localSpellAmountWithBonus(p,*content,child,localSpellEffectAmountAfterTalents(p,*content,child,value,false),false,false,0,0);
    amount=localSpellAmountAfterTalents(p,*content,child,amount,false);
    if(outcome==LocalMeleeOutcome::Critical)amount=localSpellMeleeCriticalAmount(p,*content,child,amount); // 4.477
    damageHumanMeleeSpell(p,target,child,amount,outcome,players);
    return true;
}
/// Spell::EffectInterruptCast at a character (Kick, Pummel, Shield Bash): a cast in progress whose PreventionType is SILENCE and
/// whose (channel) InterruptFlags carry the INTERRUPT bit stops, and its school is prohibited for the interrupt's own duration
/// after ModSpellDuration's MECHANIC_DURATION_MOD (Unit::ProhibitSpellSchool) - the lockout a creature's interrupt sets.
bool interruptHumanCast(LocalRealmPlayer& target,const LocalSpellDefinition& d) {
    const auto* casting=target.castingSpellId?content->spell(target.castingSpellId):nullptr;
    if(!casting||!localCastInterruptibleByEffect(casting->preventionType,target.castChanneling,casting->interruptFlags,casting->sourceChannelInterruptFlags))return false;
    burningDetermination(target); // 4.809
    LocalSchoolLockout lock{uint8_t(casting->schoolMask&127u),std::min<uint32_t>(d.durationMs,600000)};
    uint32_t mechanics=d.mechanic&&d.mechanic<32?1u<<d.mechanic:0u;
    for(unsigned k=0;k<3;++k)if(d.sourceEffect[k]==68&&d.effectMechanic[k]&&d.effectMechanic[k]<32)mechanics|=1u<<d.effectMechanic[k];
    if(const int32_t mod=mechanics&&lock.remainingMs?localMechanicDurationMod(target,*content,mechanics):0)
        lock.remainingMs=uint32_t(std::max<int64_t>(0,int64_t(lock.remainingMs)+int64_t(lock.remainingMs)*mod/100));
    if(lock.schoolMask&&lock.remainingMs) {
        auto it=std::find_if(target.schoolLockouts.begin(),target.schoolLockouts.end(),[&](const auto& l){return l.schoolMask==lock.schoolMask;});
        if(it!=target.schoolLockouts.end())it->remainingMs=std::max(it->remainingMs,lock.remainingMs);
        else if(target.schoolLockouts.size()<kLocalMaxSchoolLockouts)target.schoolLockouts.push_back(lock);
    }
    clearCast(target,LocalCastStatus::Interrupted);
    return true;
}
/// Unit::AddComboPoints at a character victim: the rogue's / druid's points move to the character (a creature's combo target is
/// cleared), at most five. The character's points end when it dies or leaves (the tick's localComboTargetValidPlayer sweep).
void addHumanCombo(LocalRealmPlayer& p,const LocalRealmPlayer& target,uint8_t gain,bool keepRetain=false) {
    if(!keepRetain)localRemoveRetainCombo(p);
    const auto previous=localComboTargetValidPlayer(p,&target)?p.comboPoints:0;
    p.comboTarget=target.guid;p.comboTargetEpoch=0;p.comboPositionRevision=p.positionRevision;
    p.comboPoints=uint8_t(std::min(5u,unsigned(previous)+gain));
}
