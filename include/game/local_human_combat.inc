// Inside LocalGameplay::Impl. Authority/session state, never owner-wire data.
std::set<uint64_t> activePvpMatches;
std::unordered_map<uint64_t,uint64_t> humanCombatUntil;
// P4 Unit::ProcDamageAndSpellFor's warrior arm at a character victim: the character that dodged the warrior's melee attack
// (AddComboPoints(victim, 1) + REACTIVE_OVERPOWER for 4 s). Authority-only, neither saved nor sent.
std::unordered_map<uint64_t,uint64_t> humanOverpowerVictims;
bool humanOverpowerReady(const LocalRealmPlayer& p,uint64_t victim) const {
    const auto it=humanOverpowerVictims.find(p.guid);return p.overpowerReactiveMs&&it!=humanOverpowerVictims.end()&&it->second==victim;
}
void humanAttackerReactive(LocalRealmPlayer& attacker,const LocalRealmPlayer& victim,LocalMeleeOutcome outcome) {
    if(attacker.classId!=1||attacker.dead)return;
    if(outcome==LocalMeleeOutcome::Dodge){humanOverpowerVictims[attacker.guid]=victim.guid;attacker.overpowerReactiveMs=4000;}
    else if(outcome==LocalMeleeOutcome::Parry&&localGlyphAuraActive(attacker,*content,58386))attacker.overpowerReadyMs=6000; // Glyph of Overpower
}
std::vector<LocalHumanRatingRatio> humanRatingRatios;
// the host's active duels (Player::duel, DUEL_STATE_IN_PROGRESS) and the defeats they produced:
// Unit::DealDamage leaves the loser at 1 health (DuelComplete(DUEL_WON)) instead of killing.
std::vector<std::pair<uint64_t,uint64_t>> duelPairs;
std::vector<std::pair<uint64_t,uint64_t>> duelLosses; // loser, winner
bool duelPair(uint64_t a,uint64_t b) const {
    return a&&b&&a!=b&&std::any_of(duelPairs.begin(),duelPairs.end(),[&](const auto& d){return (d.first==a&&d.second==b)||(d.first==b&&d.second==a);});
}
bool inDuel(uint64_t guid) const {
    return guid&&std::any_of(duelPairs.begin(),duelPairs.end(),[&](const auto& d){return d.first==guid||d.second==guid;});
}
// the mounted duels among them (DuelInfo::IsMounted: Mounted Duel 62875, spell_gen_tournament_duel) and the
// tournament mount requests the riders' Duel (62863) made this tick: challenger, the challenged character.
std::vector<std::pair<uint64_t,uint64_t>> mountedDuelPairs;
std::vector<std::pair<uint64_t,uint64_t>> mountedDuelRequests;
bool mountedDuelPair(uint64_t a,uint64_t b) const {
    return a&&b&&a!=b&&std::any_of(mountedDuelPairs.begin(),mountedDuelPairs.end(),[&](const auto& d){return (d.first==a&&d.second==b)||(d.first==b&&d.second==a);});
}
/// 4.1669 the rider driving `hull` who fights a mounted duel with `attacker` (Unit::DealDamage's IsVehicle branch: the
/// victim's charmer), or 0.
uint64_t mountedDuelRider(uint64_t attacker,const LocalRealmNpc& hull,const std::vector<LocalRealmPlayer*>& players) const {
    if(!hull.vehicleId||mountedDuelPairs.empty())return 0;
    for(const auto* r:players)if(r&&r->vehicleGuid==hull.guid&&r->vehicleControl&&mountedDuelPair(attacker,r->guid))return r->guid;
    return 0;
}
void duelLethal(uint64_t source,LocalRealmPlayer& target,uint32_t& damage) {
    if(!damage||damage<target.health||!duelPair(source,target.guid))return;
    damage=target.health>1?target.health-1:0;
    if(std::none_of(duelLosses.begin(),duelLosses.end(),[&](const auto& l){return l.first==target.guid;}))duelLosses.push_back({target.guid,source});
}
std::optional<float> humanResilienceBonus(const LocalRealmPlayer& owner,unsigned school) const {
    const auto equipment=localHumanEquipmentResilience(owner,*content);
    if(!equipment||school>=equipment->size())return std::nullopt;
    return localHumanRatingBonus(humanRatingRatios,owner.classId,owner.level,school,(*equipment)[school]);
}
// Unit::processDummyAuras: Cheating Death (icon 2109, misc with the physical bit) adds max(-GetMeleeCritDamageReduction(400), -90)
// pct to every hit taken - four times the resilience's crit damage reduction (2.2 x the rating bonus, capped at 33), so
// without resilience it reduces nothing.
int32_t cheatingDeathTakenPct(const LocalRealmPlayer& p) const {
    if(p.dead||!content)return 0;
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=content->spell(a.spellId);d&&d->buffCheatingDeath&&d->unsupportedReason.empty()) {
            const float bonus=std::clamp(humanResilienceBonus(p,0).value_or(0.f),0.f,100.f);
            const uint32_t reduction=uint32_t(400.f*std::min(bonus*2.2f,33.f)/100.f);
            return std::max(-int32_t(reduction),-90);
        }
    return 0;
}
/// 4.1080 the living creature whose MOD_CHARM holds the character, if any.
const LocalRealmNpc* playerCharmer(const LocalRealmPlayer& p) const {
    for(const auto& a:p.harmfulAuras)if(a.controlKind==6) {
        for(const auto& n:npcs)if(n.guid==a.casterGuid&&!n.dead&&n.health)return &n;
        return nullptr;
    }
    return nullptr;
}
/// 4.1080 SimpleCharmedAI::UpdateAI: a victim the charmer may not attack is dropped for the
/// charmer's nearest target within ATTACK_DISTANCE (5 yd); the character faces its victim.
bool charmedPlayerUpdate(LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    const auto* charmer=playerCharmer(p);
    if(!charmer||p.dead)return false;
    bool changed=false;
    auto* victim=p.attackTarget?player(p.attackTarget,players):nullptr;
    if(!victim||!humanCanAttack(p,*victim)) {
        LocalRealmPlayer* pick=nullptr;float best=0;
        const float reach=localCreatureCombatReach(content->npc(charmer->entry))+kLocalDefaultCombatReach+5.f;
        for(auto* o:players) {
            if(!o||o==&p||!humanCanAttack(p,*o))continue;
            const float d=distance2(charmer->x,charmer->y,charmer->z,o->x,o->y,o->z);
            if(d>reach*reach||(pick&&d>=best))continue;
            pick=o;best=d;
        }
        const uint64_t next=pick?pick->guid:0;
        if(next!=p.attackTarget){p.attackTarget=next;changed=true;}
        victim=pick;
    }
    if(victim) {
        const float facing=std::atan2(victim->y-p.y,victim->x-p.x);
        if(std::isfinite(facing)&&facing!=p.orientation){p.orientation=facing;changed=true;}
    }
    return changed;
}
bool humanCanAttack(const LocalRealmPlayer& source,const LocalRealmPlayer& target,unsigned resilienceSchool=0) const {
    observePvpLifecycle(source);
    if(source.guid==target.guid||source.dead||target.dead||source.ghost||target.ghost||
       !source.health||!target.health||source.vehicleGuid||target.vehicleGuid||
       source.flight.active||target.flight.active||!(source.phaseMask&target.phaseMask)||
       !std::isfinite(source.x)||!std::isfinite(source.y)||!std::isfinite(source.z)||!std::isfinite(source.orientation)||
       !std::isfinite(target.x)||!std::isfinite(target.y)||!std::isfinite(target.z)||!std::isfinite(target.orientation))return false;
    // P4 a character possessed by a character (Mind Control): GetCharmerOrOwnerOrSelf - never its charmer -, then
    // GetAffectingPlayer, the charmer, for the relations (local_character_charm.inc: possessedView).
    if(const auto* e=characterPossessionOf(source.guid))return e->charmer!=target.guid&&humanCanAttack(possessedView(*e,source),target,resilienceSchool);
    if(const auto* e=characterPossessionOf(target.guid))return e->charmer!=source.guid&&humanCanAttack(source,possessedView(*e,target),resilienceSchool);
    // Unit::SetCharmedBy: a character charmed by a creature takes its faction, so it
    // attacks (and is attacked by) whatever the creature may attack (Unit::IsValidAttackTarget).
    if(const auto* charmer=playerCharmer(source))return source.mapId==target.mapId&&source.instanceId==target.instanceId&&canAttackFn&&canAttackFn(target,*charmer);
    if(const auto* charmer=playerCharmer(target))return source.mapId==target.mapId&&source.instanceId==target.instanceId&&canAttackFn&&canAttackFn(source,*charmer);
    if(!duelPair(source.guid,target.guid)&&pvpRelation(source,target)!=LocalPvpRelation::Enemy&&!worldPvpEnemy(source,target))return false;
    if(duelPair(source.guid,target.guid))return true; // 4.850 the duel's own hostility (Unit::IsValidAttackTarget)
    if(worldPvpEnemy(source,target))return humanResilienceBonus(target,resilienceSchool).has_value(); // 4.926 the open world
    const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),
        [&](const auto& row){return row.id==source.instanceId;});
    return world!=pvpInstances.end()&&activePvpMatches.count(world->match)&&humanResilienceBonus(target,resilienceSchool).has_value();
}
/// P4 WorldObject::CanDetect for a character looking at a stealthed character (m_stealth of STEALTH_GENERAL, stealthValue):
/// Player::IsAlwaysDetectableFor first - the seer's group or raid sees it (IsGroupVisibleFor, Visibility.GroupMode 1) unless
/// the two duel; then CanDetectStealthOf: a dead seer never, inside the seer's combat reach always, behind the seer (HasInArc
/// pi) never, else within (30 + 5 x (level - 1) + MOD_STEALTH_DETECT - stealth) x 0.3 yd + the reach, at most
/// MAX_PLAYER_STEALTH_DETECT_RANGE (30 yd). Unit::IsAlwaysDetectableFor's SPELL_AURA_MOD_STALKED of the seer's on the character
/// (Hunter's Mark, humanStalkedBy) comes before all of it.
bool humanStealthDetectedBy(const LocalRealmPlayer& seer,const LocalRealmPlayer& target) const {
    const auto stealth=stealthValue(target);
    if(!stealth||seer.guid==target.guid)return true;
    if(humanStalkedBy(target,seer.guid))return true;
    if(!duelPair(seer.guid,target.guid))if(const auto party=partyOf(seer.guid);party&&partyOf(target.guid)==party)return true;
    if(seer.dead)return false;
    const float dx=target.x-seer.x,dy=target.y-seer.y,dz=target.z-seer.z;const float distance=std::sqrt(dx*dx+dy*dy+dz*dz);
    if(!std::isfinite(distance))return false;
    if(distance<kLocalDefaultCombatReach)return true;
    if(!localHasInArcPi(seer.x,seer.y,seer.orientation,target.x,target.y))return false;
    int64_t detect=0; // m_stealthDetect: a timed MOD_STEALTH_DETECT (Track Hidden), a learned talent's (Heightened Senses)
    for(const auto& a:seer.statAuras)if(a.remainingMs&&a.mapId==seer.mapId&&a.instanceId==seer.instanceId)
        if(const auto* s=content->spell(a.spellId);s&&s->buffStealthDetect&&s->unsupportedReason.empty())detect+=s->buffStealthDetect;
    if(validLocalTalents(seer))for(auto [id,rank]:seer.talents)if(const auto* s=localTalentSpell(*content,id,rank);s&&s->passive&&
        s->unsupportedReason.empty()&&s->passiveStealthDetect&&(s->allowableClasses&(1u<<(seer.classId-1)))&&localTalentPrerequisitesReady(seer,*content,*s))detect+=s->passiveStealthDetect;
    const int64_t detection=30+int64_t(std::max<uint32_t>(seer.level,1)-1)*5+detect-int64_t(stealth);
    return distance<=std::min(float(detection)*0.3f+kLocalDefaultCombatReach,30.f);
}
/// P4 Unit::_IsValidAttackTarget's visibility clause for a character victim: CanSeeOrDetect, stealth ignored for an area spell
/// and for a stealthed character in combat with the attacker (both in PvP combat here).
bool humanAttackTargetVisible(const LocalRealmPlayer& source,const LocalRealmPlayer& target,bool area=false) const {
    if(area||humanStealthDetectedBy(source,target))return true;
    return humanCombatActive(source)&&humanCombatActive(target);
}
bool humanCombatActive(const LocalRealmPlayer& owner) const {
    const auto found=humanCombatUntil.find(owner.guid);
    if(owner.dead||!owner.health||found==humanCombatUntil.end()||found->second<=authorityClockMs)return false;
    if(inDuel(owner.guid))return true; // 4.850
    if(!pvpMap(owner.mapId))return true; // 4.926 the open world's PvP combat (engaged only through humanCanAttack)
    return std::any_of(pvpInstances.begin(),pvpInstances.end(),[&](const auto& world){
        return world.id==owner.instanceId&&world.mapId==owner.mapId&&activePvpMatches.count(world.match)&&
            std::any_of(world.members.begin(),world.members.end(),[&](const auto& member){return member.guid==owner.guid&&!member.departed;});
    });
}
bool combatActive(const LocalRealmPlayer& owner) const {return humanCombatActive(owner)||localCombatActive(owner,npcs);}
#include "game/local_human_spell.inc"
#include "game/local_human_melee_spell.inc"
void engageHumanCombat(LocalRealmPlayer& source,const LocalRealmPlayer& target) {
    worldPvpEngaged(source,target); // 4.926 Unit::Attack's Player::UpdatePvP(true)
    humanCombatUntil[source.guid]=authorityClockMs+5000;
    humanCombatUntil[target.guid]=authorityClockMs+5000;
}
void humanTakeDirectHit(LocalRealmPlayer& target,uint32_t damage,const LocalSpellDefinition* source=nullptr,bool absorbed=true) {
    playerCastTakeDamage(target,damage,source,absorbed); // 4.1488
}
/// P4 Unit::ProcSkillsAndAuras' TAKEN side of a direct hit one character landed on another (`takenFlag`: PROC_FLAG_TAKEN_MELEE_AUTO_ATTACK
/// 0x8, _SPELL_MELEE_DMG_CLASS 0x20, _RANGED_AUTO_ATTACK 0x80, _SPELL_RANGED_DMG_CLASS 0x200, _SPELL_NONE_DMG_CLASS_NEG 0x2000,
/// _SPELL_MAGIC_DMG_CLASS_NEG 0x20000) that landed: Aura::ConsumeProcCharges of the victim's debuffs of that type (Hemorrhage's
/// ten charges, the creature path's playerDebuffChargesSpent - the hit's damage already read the flat bonus).
void humanTakenHitProcs(LocalRealmPlayer& source,LocalRealmPlayer& target,uint32_t takenFlag,uint32_t schoolMask,uint32_t damage,
                        const std::vector<LocalRealmPlayer*>& players) {
    if(target.dead||!target.health)return;
    playerDebuffChargesSpent(target,takenFlag,schoolMask);
    humanMarkOfBloodProc(source,target,players);
    if(damage&&!target.dead)playerSeedDamageTaken(target,damage,players); // P4 the seeds' TAKEN direct hit proc
}
/// P4 spell_dk_mark_of_blood (49005, spell_proc SpellTypeMask DAMAGE, HIT) on the attacking character: its damaging hit at a character
/// (ProcFlags 0x51154 - every DONE melee / ranged / spell / periodic type) spends one of the 20 charges and the marked character casts
/// 61607 at the victim it struck - HEAL_PCT, the mark's 4 % of that victim's maximum health (its healing taken).
void humanMarkOfBloodProc(LocalRealmPlayer& marked,LocalRealmPlayer& victim,const std::vector<LocalRealmPlayer*>& players) {
    if(victim.dead||!victim.health||marked.guid==victim.guid)return;
    for(auto& a:npcPeriodic) {
        if(a.target!=marked.guid||!a.remaining||!a.markOfBloodCharges||a.mapId!=marked.mapId||a.instanceId!=marked.instanceId)continue;
        const auto* heal=content->spell(a.markOfBloodSpell);
        const uint32_t raw=uint32_t(uint64_t(victim.maxHealth)*a.markOfBloodPct/100);
        const uint32_t amount=heal?localPlayerHealingTaken(victim,*content,raw,*heal,false):raw;
        const uint32_t effective=std::min(healAbsorb(victim,amount),victim.maxHealth-victim.health);
        victim.health+=effective;
        LocalCombatEvent event{0,marked.guid,victim.guid,a.markOfBloodSpell,victim.mapId,victim.instanceId,amount,effective,0,LocalCombatEventKind::DirectHeal};
        event.schoolMask=1;event.attackType=LocalCombatAttackType::None;emitCombatEvent(event,players);
        if(!--a.markOfBloodCharges){a.remaining=0;npcAuraRemoved(a);}
        LOG_INFO("[LOCAL_PVP_PROC] mark of blood player=",marked.guid," victim=",victim.guid," heal=",effective);
        break;
    }
}
static uint32_t humanTakenFlagOf(const LocalSpellDefinition& d) {
    return d.rangedAutoProfile?0x80u:d.sourceDamageClass==2?0x20u:d.sourceDamageClass==3?0x200u:d.sourceDamageClass==1?0x20000u:0x2000u;
}
// The producer's raw weapon amount already contains weapon/AP/talent and view
// damage-done modifiers, but not form, armor, critical, block or absorb.
void damageHumanMelee(LocalRealmPlayer& source,LocalRealmPlayer& target,uint32_t raw,
                      LocalMeleeOutcome outcome,bool offHand,const std::vector<LocalRealmPlayer*>& players) {
    const auto resilience=humanResilienceBonus(target,0);
    if(!humanCanAttack(source,target)||!resilience)return;
    engageHumanCombat(source,target);
    const auto& c=*content;
    if(playerImmuneToSchool(target,1))outcome=LocalMeleeOutcome::Immune;
    raw=localFormDamage(source,std::min(raw,1000000u));
    const auto armor=localArmorAfterPenetration(localMeleeArmor(target,c),target.level,float(localFormArmorPenetrationPct(source,c))+localArmorPenetrationRatingPct(source,c)); // 4.211 CR_ARMOR_PENETRATION
    const auto beforeArmor=std::min(1000000u,localFormDamage(target,
        npcDamageTakenByPlayer(target,localIncomingDamageAfterTalents(target,c,raw),1),true));
    const auto victimStats=localMeleeStats(target,c);
    const auto amount=localHumanMeleeAfterArmor(beforeArmor,localArmorReducedDamage(beforeArmor,armor,source.level),
                                               outcome,victimStats.blockValue,*resilience);
    const auto attempted=amount.beforeBlock,blocked=amount.blocked,clean=amount.clean;
    localPlayerReactiveDefense(target,outcome,false);
    humanAttackerReactive(source,target,outcome); // P4
    uint32_t damage=absorbPlayerDamage(target,amount.beforeAbsorb,1);const uint32_t absorbed=amount.beforeAbsorb-damage;
    if(outcome==LocalMeleeOutcome::Parry) {
        const float period=localMeleeSpeed(target,c),minimum=period*.2f;
        if(target.attackTimer>minimum)target.attackTimer=std::max(minimum,target.attackTimer-period*.4f);
    }
    stats(target,c,false);
    const auto effective=std::min(damage,target.health);
    if(!localOutcomeNullifiesDamage(outcome))npcBreakControlsOnDamage(target,nullptr,damage);
    if(source.resourceType==LocalResourceType::Rage) {
        uint32_t factor=uint32_t(localMeleeSpeed(source,c,offHand)*(offHand?1.75f:3.5f));
        if(outcome==LocalMeleeOutcome::Dodge||outcome==LocalMeleeOutcome::Parry||
           (outcome==LocalMeleeOutcome::Block&&blocked&&!damage))localRewardRage(source,clean,factor,true);
        else if(!localOutcomeNullifiesDamage(outcome)&&damage+absorbed) {
            if(outcome==LocalMeleeOutcome::Critical)factor*=2;
            localRewardRage(source,damage+absorbed,factor,true);
            if(!damage&&absorbed)localRewardRage(source,absorbed,0,true);
        }
    }
    duelLethal(source.guid,target,damage); // 4.850
    if(damage&&damage>=target.health) {
        emitCombatEvent(localKillProcEvent(source.guid,target.guid,target.mapId,target.instanceId,true,
                         source.level,target.level>localProcGrayLevel(source.level)),players);
        killPlayerByScript(target,players,source.guid,damage); // Commit counters before lifecycle freeze.
        humanCombatUntil.erase(target.guid);
    } else {
        target.health-=damage;
        recordPvpDamage(source.guid,target,damage);
        if(!localOutcomeNullifiesDamage(outcome))humanTakeDirectHit(target,damage);
        if(damage+absorbed)localRewardRage(target,damage+absorbed,0,false);
    }
    LocalCombatEvent event{0,source.guid,target.guid,0,target.mapId,target.instanceId,attempted,effective,absorbed,
                          LocalCombatEventKind::PlayerMelee,target.dead,0,outcome,blocked,offHand};
    event.schoolMask=1;event.attackType=LocalCombatAttackType::Melee;
    event.weaponPeriodMs=uint32_t(localWeaponAmounts(source,c,offHand).seconds*1000.f);
    emitCombatEvent(event,players);
    if(!localOutcomeNullifiesDamage(outcome))humanTakenHitProcs(source,target,0x8u,1u,damage,players); // P4 TAKEN_MELEE_AUTO_ATTACK
    // P4 Unit::AttackerStateUpdate's Player::CastItemCombatSpell at any Unit victim, a character too: the hand's rune, poison,
    // enchantments and the worn items' chance-on-hit spells on a swing whose damage before the absorbs was above 0
    // (PROC_FLAG_TAKEN_DAMAGE), none at a dead victim (!target->IsAlive()). What they cast at the character lands only where
    // the realm admits that spell's profile at a character (direct, control or periodic magic); the wearer's own auras always.
    if(!localOutcomeNullifiesDamage(outcome)&&amount.beforeAbsorb&&!target.dead&&target.health)
        playerMeleeItemCombatSpells(source,target,offHand,true,players);
    // P4 a white swing that dealt damage: Blade Flurry / Sweeping Strikes (humanExtraAttackProc) with the rolled damage before armor.
    if(!localOutcomeNullifiesDamage(outcome)&&damage)humanExtraAttackProc(source,target.guid,raw,outcome,players);
    // Class retaliations, damage shields and secondary weapon schools must be connected separately and verified.
}
/// The triggered casts an exchange between two characters queued: the attacker's and the defender's own, each cast by its owner.
void drainHumanTriggered(LocalRealmPlayer& source,LocalRealmPlayer& target,const std::vector<LocalRealmPlayer*>& players,LocalGameplay& gameplay) {
    while(!pendingTriggeredCasts.empty()) {
        const auto next=pendingTriggeredCasts.front();pendingTriggeredCasts.erase(pendingTriggeredCasts.begin());
        auto* owner=next.owner==source.guid?&source:next.owner==target.guid?&target:nullptr;
        if(!owner||owner->dead)continue;
        std::string why;++triggeredCastDepth;
        const bool cast=gameplay.executeCastSpell(*owner,{LocalAction::CastSpell,next.target,next.spell},players,why,false);
        --triggeredCastDepth;
        LOG_INFO("[LOCAL_TRIGGERED_CAST] player=",owner->guid," spell=",next.spell," cast=",cast?1:0," result=",why);
    }
}
bool tickHumanMelee(LocalRealmPlayer& source,LocalRealmPlayer& target,const std::vector<LocalRealmPlayer*>& players,LocalGameplay& gameplay) {
    const auto dx=target.x-source.x,dy=target.y-source.y,dz=target.z-source.z;
    const float squared=dx*dx+dy*dy+dz*dz;
    // P4 and a character that stealthed beyond the attacker's detection: Player::UpdateVisibilityOf destroys it at the attacker's
    // client (CanSeeOrDetect fails: SMSG_DESTROY_OBJECT), whose auto attack ends with it (CMSG_ATTACKSTOP, Unit::AttackStop) -
    // the swing in progress stops, in combat or not (visibility has no combat exception).
    if(!humanCanAttack(source,target)||!std::isfinite(squared)||squared>60*60||!humanStealthDetectedBy(source,target)) {
        source.attackTarget=0;source.nextSwingSpellId=0;source.nextSwingTarget=0;return true;
    }
    if(source.castingSpellId||((localPlayerControl(source,*content)&0xdu)&&!(localPlayerControl(source,*content)&32u))|| // 4.1080 a charmed character swings
       localPlayerViewSpellEffects(source,*content).pacify||
       !localWithinMeleeRange(squared,kLocalDefaultCombatReach,kLocalDefaultCombatReach)||
       !localHasInArcPi(source.x,source.y,source.orientation,target.x,target.y))return false;
    const auto attackerStats=localMeleeStats(source,*content);
    bool changed=false;
    for(unsigned hand=0;hand<2&&!target.dead;++hand) {
        auto& timer=hand?source.offHandTimer:source.attackTimer;
        if(timer>0||(hand&&!attackerStats.offHand))continue;
        if(attackerStats.offHand) {
            auto& other=hand?source.attackTimer:source.offHandTimer;other=std::max(.2f,other);
        }
        const bool queued=source.nextSwingSpellId!=0;
        if(!hand&&queued) {
            LocalRealmCommand swing{LocalAction::CastSpell,source.nextSwingTarget,source.nextSwingSpellId};
            source.nextSwingSpellId=0;source.nextSwingTarget=0;std::string why;
            const bool cast=gameplay.executeCastSpell(source,swing,players,why,false,true);
            changed=true;
            if(cast||why!=kLocalNoPowerReason){timer=localMeleeSpeed(source,*content);continue;}
        }
        LocalHumanMeleeModifiers modifiers;modifiers.victimControlled=(localPlayerControl(target,*content)&0xdu)!=0;
        modifiers.critChanceReduction=*humanResilienceBonus(target,0);
        auto outcome=localRollHumanMelee(source,target,attackerStats,localMeleeStats(target,*content),
                                             meleeRoll(),hand!=0,queued,modifiers);
        if((target.standState==1||target.standState==4||target.standState==5||target.standState==6)&&
           outcome!=LocalMeleeOutcome::Miss)outcome=LocalMeleeOutcome::Critical;
        breakStealth(source);
        const auto weapon=localWeaponAmounts(source,*content,hand!=0);
        const auto raw=uint32_t(std::clamp(weapon.low+(weapon.high-weapon.low)*meleeRoll()/9999.f,0.f,1000000.f));
        damageHumanMelee(source,target,raw,outcome,hand!=0,players);
        // P4 what the swing's item combat spells procced, cast triggered as the swing returns (the creature swing's queue); and what
        // the defender's worn items procced on the swing it took (HandleProcTriggerSpellAuraProc: the holder casts).
        drainHumanTriggered(source,target,players,gameplay);
        timer=localMeleeSpeed(source,*content,hand!=0);changed=true;
    }
    return changed;
}
