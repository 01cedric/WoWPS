// creature spell runtime mechanisms (included into LocalGameplay::Impl beside local_npc_smart.inc).
//
// The creature-side ports of spell scripts that need code of their own (tools/local_realm/npc_spell_scripts.py names
// the scripts and the decoder sets the LocalSpellDefinition fields read here):
//   npcAddAuraControl        Unit::AddAura of an entry-area control aura on a creature (Freeze Guards).
//   npcHealTakenEnds         a debuff that its holder's first heal taken removes (the 30023 proc: Rotting Flesh).
//   npcPlayerSelfProcs       a debuff whose holder's melee hits taken make it cast a control spell at itself
//                            (spell_gen_moss_covered_feet).
//   npcRemovalSelfCasts      a debuff whose removal makes its holder cast a spell at itself
//                            (spell_azjol_nerub_web_wrap_aura ...).
//   npcMaxStackCasts         a debuff that, at its StackAmount, is removed and makes its holder cast a spell at itself
//                            (spell_gen_choking_vines, spell_infected_worgen_bite_aura).
//   npcCleave                a creature's buff whose melee hits strike a second enemy beside the victim for the hit's
//                            unmitigated damage (spell_warr_sweeping_strikes, spell_rog_blade_flurry).

/// 4.1435 Unit::AddAura(spell, creature) of a spell whose one aura is a stun or root at the entry-selected creatures
/// (the decoder's npcEntryControl): Aura::BuildEffectMaskForOwner builds the aura on the unit itself whatever the
/// effects' implicit targets - the creature holds the control for the spell's duration (Freeze Guards 71365).
/// P14 or of a spell whose one aura is a stun or root at its unit target (the decoder's npcPlayerControl 1 / 2: Sleep 12098):
/// the same - the creature holds the control for the duration (the generator admits such an AddAura at creature targets).
/// NOT reproduced: the aura's own interrupt flags (a damage-broken sleep holds here for its duration).
bool npcAddAuraControl(LocalRealmNpc& n,LocalRealmNpc& m,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
    (void)players;
    const uint8_t control=(d.npcEntryControlEffect!=255&&d.npcEntryControl)?d.npcEntryControl:
        (!d.npcPositive&&(d.npcPlayerControl==1||d.npcPlayerControl==2))?d.npcPlayerControl:uint8_t(0);
    if(!control||m.dead)return false;
    npcEraseBuffs(m,[&](const auto& b){return b.spellId==d.id;});
    LocalNpcBuff b;b.spellId=d.id;b.remainingMs=d.durationMs;b.durationMs=d.durationMs;b.casterGuid=n.guid;
    b.indefinite=!d.durationMs;b.selfControl=control;
    if(control==1){npcCancelChannelOrCast(m);m.npcNextSwingSpellId=0;}
    if(m.npcBuffs.size()<kLocalMaxNpcBuffs)m.npcBuffs.push_back(b);
    LOG_INFO("[LOCAL_NPC_MECHANISM] add-aura control npc=",m.guid," spell=",d.id," by=",n.guid," control=",unsigned(control));
    return true;
}

/// P14 Spell::EffectDispelMechanic at the caster itself (the decoder's npcSelfDispelMechanicMask): every aura of the creature whose
/// GetAllEffectsMechanicMask meets a mechanic of the spell - the periodic damage on it, its controls, snares and buffs - goes
/// (RemoveAurasWithMechanic; the first alone for a raw BasePoints of 1). A creature's creature_addon mount is no aura: a
/// MECHANIC_MOUNT dispel finds nothing there, as in the reference (29124).
uint32_t npcRemoveMechanics(LocalRealmNpc& n,uint64_t mask,uint32_t exceptSpell,uint32_t limit) {
    const auto meets=[&](uint32_t spellId){const auto* s=spellId?content->spell(spellId):nullptr;return s&&s->id!=exceptSpell&&(localAllEffectsMechanicMask(*s)&mask)!=0;};
    uint32_t removed=0;
    const auto room=[&]{return !limit||removed<limit;};
    for(auto& a:periodicDamage)if(room()&&a.target==n.guid&&a.remaining&&meets(a.spell)){a.remaining=0;++removed;}
    for(auto& c:n.controls)if(room()&&c.remainingMs&&meets(c.spellId)){c.remainingMs=0;++removed;}
    for(auto& s:n.snares)if(room()&&s.remainingMs&&meets(s.spellId)){s.remainingMs=0;++removed;}
    for(auto& b:n.npcBuffs)if(room()&&(b.remainingMs||b.indefinite)&&meets(b.spellId)){b.remainingMs=0;b.indefinite=false;++removed;}
    return removed;
}
void npcSelfDispelMechanics(LocalRealmNpc& n,const LocalSpellDefinition& d) {
    const uint32_t removed=npcRemoveMechanics(n,d.npcSelfDispelMechanicMask,d.id,d.npcDispelMechanicCount);
    LOG_INFO("[LOCAL_NPC_MECHANISM] self dispel mechanic npc=",n.guid," spell=",d.id," mask=",d.npcSelfDispelMechanicMask," removed=",removed);
}

/// P14 F6 spell_black_template_free_friend (instance_black_temple.cpp): the SCRIPT_EFFECT of Free Friend 40081 (the Coilskar General's
/// SmartAI cast at the friendly creature in crowd control) - PreventHitDefaultEffect, and the hit unit's auras of the mechanics of
/// IMMUNE_TO_MOVEMENT_IMPAIRMENT_AND_LOSS_CONTROL_MASK go (Unit::RemoveAurasWithMechanic): charm 1, disoriented 2, fear 5, root 7, sleep 10,
/// snare 11, stun 12, freeze 13, knockout 14, polymorph 17, banish 18, shackle 20, turn 23, horror 24. The spell's own aura stays.
static constexpr uint32_t kLocalFreeFriend=40081;
static constexpr uint64_t kLocalLossOfControlMechanics=(1ull<<1)|(1ull<<2)|(1ull<<5)|(1ull<<7)|(1ull<<10)|(1ull<<11)|(1ull<<12)|(1ull<<13)|(1ull<<14)|
    (1ull<<17)|(1ull<<18)|(1ull<<20)|(1ull<<23)|(1ull<<24);
void npcFreeFriend(uint64_t target,const std::vector<LocalRealmPlayer*>& players) {
    if(auto* m=npc(target);m&&!m->dead) {
        const uint32_t removed=npcRemoveMechanics(*m,kLocalLossOfControlMechanics,kLocalFreeFriend,0);
        LOG_INFO("[LOCAL_NPC_MECHANISM] free friend npc=",m->guid," removed=",removed);
    } else if(auto* p=player(target,players);p&&!p->dead) {
        const uint32_t removed=npcPurgeMechanics(*p,kLocalLossOfControlMechanics,kLocalFreeFriend);
        LOG_INFO("[LOCAL_NPC_MECHANISM] free friend player=",p->guid," removed=",removed);
    }
}

/// P14 F6 spell_alar_ember_blast (boss_alar.cpp): AfterCast of Ember Blast 34133, the Ember of Al'ar's death cast - unless Al'ar (19514) holds
/// Model Visibility (SetModelVisible(false): the port's npcHidden, the "plays dead" phase change) he takes CountPctFromMaxHealth(2) from the
/// caster (Unit::DealDamage: a lethal blow reaches his AI's DamageTaken first, which PortAlar turns into the phase change).
/// GERATEN: DealDamage has no armor or modifier step in AzerothCore; damageNpcByNpc applies the creature's damage taken modifiers (Al'ar
/// has none) - and the dead caster is allowed to strike (npcDeadAttackerHits), the Ember being dead when it casts.
static constexpr uint32_t kLocalAlarEmberBlast=34133,kLocalAlarEntry=19514;
void alarEmberBlast(LocalRealmNpc& ember,const std::vector<LocalRealmPlayer*>& players) {
    for(auto& alar:npcs) {
        if(alar.entry!=kLocalAlarEntry||alar.dead||!alar.health||alar.npcDespawned||alar.npcHidden||alar.mapId!=ember.mapId||alar.instanceId!=ember.instanceId)continue;
        const uint32_t damage=uint32_t(float(alar.maxHealth)*2.f/100.f);
        LOG_INFO("[LOCAL_NPC_MECHANISM] ember blast ember=",ember.guid," alar=",alar.guid," damage=",damage);
        npcDeadAttackerHits=true;
        damageNpcByNpc(alar,ember,damage,LocalMeleeOutcome::Hit,players,0,1,true);
        npcDeadAttackerHits=false;
        return;
    }
}

/// P14 F5 spell_q11010_q11102_q11023_choose_loc (spell_quest.cpp): Choose Loc 40056's DUMMY (the Legion Flak Cannon 23076's own tick under
/// The Aggro Burst 40119) - every character within 65 yd of the caster that flies (Unit::HasFlyAura / HasIncreaseMountedFlightSpeedAura: a
/// flying mount's MOD_INCREASE_MOUNTED_FLIGHT_SPEED or a flight form) gets a bunny 23082 summoned at its spot (SummonCreature, manual despawn;
/// its SmartAI fires the cannon). AzerothCore searches the players with Cell::VisitObjects (no line of sight, any phase).
static constexpr uint32_t kLocalChooseLoc=40056,kLocalChooseLocBunny=23082;
void chooseLocSummon(LocalRealmNpc& caster,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<LocalRealmPlayer*> flyers;
    for(auto* p:players) {
        if(!p||p->dead||p->ghost||p->mapId!=caster.mapId||p->instanceId!=caster.instanceId||distance2(p->x,p->y,p->z,caster.x,caster.y,caster.z)>65.f*65.f)continue;
        const auto* mount=content->spell(p->mountSpellId?p->mountSpellId:p->formSpellId);
        if(mount&&(mount->mountFlightSpeedPercent||(mount->formId&&localFormFlightPercent(mount->formId))))flyers.push_back(p);
    }
    for(auto* p:flyers) {
        const uint64_t by=caster.guid;
        LOG_INFO("[LOCAL_NPC_MECHANISM] choose loc npc=",by," player=",p->guid);
        npcSummonAt(p->mapId,p->instanceId,0,kLocalChooseLocBunny,p->x,p->y,p->z,p->orientation,kLocalSummonManual,0,kLocalChooseLoc,players);
    }
}

/// P14 F6 spell_botanica_shift_form_aura (instance_the_botanica.cpp): Frayer's Shift Form 34201 DoCheckProc (always false, the work is
/// the side effect) on every spell the creature takes (PROC_FLAG_TAKEN_SPELL_NONE / MAGIC_DMG_CLASS, 0xaa800). A spell whose school mask
/// overlaps the last form's school within 6 s does nothing; else the first school in its mask (GetFirstSchoolInMask) picks the form -
/// fire 34203, frost 34202, arcane 34204, shadow 34205 - and with one: the swap time is now + 6 s, the school the spell's, and the creature
/// loses its old form and casts the new one at itself, triggered (AzerothCore defers both 1 ms through m_Events; here at once).
/// GERATEN: only the damaging spells a character's cast deals the creature reach this (the damage path's hit); a debuff without damage
/// does not swap the form.
static constexpr uint32_t kLocalShiftForm=34201;
void npcShiftFormProc(LocalRealmNpc& n,uint32_t schoolMask,const std::vector<LocalRealmPlayer*>& players) {
    if(n.dead||!schoolMask||n.npcBuffs.empty())return;
    uint32_t oldForm=0,form=0;
    const uint32_t nowSec=uint32_t(now);
    for(auto& b:n.npcBuffs) {
        if(b.spellId!=kLocalShiftForm||!(b.remainingMs||b.indefinite))continue;
        if((schoolMask&b.formLastSchool)&&b.formSwapSec>nowSec)return;
        uint32_t first=0;for(;first<7;++first)if(schoolMask&(1u<<first))break;
        form=first==2?34203u:first==4?34202u:first==6?34204u:first==5?34205u:0u;
        if(!form)return;
        b.formSwapSec=nowSec+6;b.formLastSchool=uint8_t(schoolMask&127u);
        oldForm=b.formLast;b.formLast=form;
        break;
    }
    if(!form)return;
    if(oldForm)npcEraseBuffs(n,[&](const LocalNpcBuff& b){return b.spellId==oldForm;});
    const auto* d=content->spell(form);
    if(!d||!npcSpellUsable(d,1))return;
    LOG_INFO("[LOCAL_NPC_MECHANISM] shift form npc=",n.guid," form=",form," old=",oldForm);
    const uint64_t guid=n.guid;
    emitCombatEvent(localNpcSpellPhase(n,*d,LocalCombatEventKind::SpellCast,guid),players);
    npcSpellEffects(n,*d,guid,players,false,false,0,1);
    if(auto* again=npc(guid))emitCombatEvent(localNpcSpellPhase(*again,*d,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
}

/// P14 F6 spell_teron_gorefiend_shadowy_construct (boss_teron_gorefiend.cpp): AfterEffectApply of Shadowy Construct 40326's DUMMY on the
/// creature itself (Load: creatures alone; the Shadowy Construct's SmartAI casts it at itself at AI init) - ApplySpellImmune(IMMUNITY_SCHOOL,
/// SPELL_SCHOOL_MASK_NORMAL) for good (the IMMUNITY_ALLOW_ID of Spirit Lance 40157 / Spirit Chains 40175 / Spirit Volley 40314 lets spells of
/// the frost school through, which physical immunity never meets), SetInCombatWithZone, AddThreat(1000000) on every character it may
/// attack, and Brief Stun 41421 cast at itself, triggered (a stun at TARGET_UNIT_TARGET_ANY: the creature holds it: npcAddAuraControl).
static constexpr uint32_t kLocalShadowyConstruct=40326,kLocalBriefStun=41421;
void shadowyConstructApply(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
    if(n.dead)return;
    npcApplyImmunity(n,2,1,true);
    smartSetInCombatWithZone(n,0.f,players);
    for(auto* p:players)if(p&&!p->dead&&p->health&&p->mapId==n.mapId&&p->instanceId==n.instanceId&&npcCanAttack(*p,n))addThreat(n,p->guid,1000000);
    LOG_INFO("[LOCAL_NPC_MECHANISM] shadowy construct npc=",n.guid);
    if(const auto* stun=content->spell(kLocalBriefStun);stun&&stun->unsupportedReason.empty())npcAddAuraControl(n,n,*stun,players);
}

/// P14 F6 spell_call_of_the_beast (zulaman.cpp): the hit unit (a character) casts Fixate 43360 at itself, triggered. Fixate's one effect is
/// MOD_TAUNT (9 s) at TARGET_UNIT_SRC_AREA_ENTRY, 27 yd, and no spell_implicit_target condition row names it: Spell::SearchAreaTargets with
/// TARGET_CHECK_ENTRY and no condition list (WorldObjectSpellAreaTargetCheck: `if (!_condSrcInfo) return true`) takes every unit in the 2D
/// range - so every living creature within 27 yd of the character is taunted onto it for the aura's duration (applyCharacterTaunt).
/// GERATEN: the character caster's own diminishing returns apply (a taunt aura on a creature).
static constexpr uint32_t kLocalCallOfTheBeast=43359,kLocalFixate=43360;
void callOfTheBeast(LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    const auto* fixate=content->spell(kLocalFixate);
    if(!fixate||p.dead||!p.health)return;
    const uint32_t duration=fixate->durationMs?fixate->durationMs:9000u;
    for(auto& m:npcs) {
        if(m.dead||!m.health||m.npcDespawned||m.npcUnsummoned||m.mapId!=p.mapId||m.instanceId!=p.instanceId)continue;
        const float dx=m.x-p.x,dy=m.y-p.y;
        if(dx*dx+dy*dy>27.f*27.f)continue;
        LOG_INFO("[LOCAL_NPC_MECHANISM] call of the beast player=",p.guid," npc=",m.guid);
        applyCharacterTaunt(p,m,*fixate,false,true,duration,players);
    }
}

/// 4.1435 the heal-taken removal proc (the decoder's npcHealTakenEnds): a character's debuff whose proc on the heals it
/// takes (PROC_FLAG_TAKEN_SPELL_*_POS, TAKEN_PERIODIC with spell_proc SpellTypeMask HEAL) casts 30023, which removes the
/// aura (Rotting Flesh 35321 / 38363 / 39215) - the first heal, direct or periodic, ends it.
void npcHealTakenEnds(LocalRealmPlayer& p) {
    std::erase_if(npcPeriodic,[&](const NpcPeriodic& a){
        if(a.target!=p.guid||!a.remaining)return false;
        const auto* d=content->spell(a.spell);
        if(!d||!d->npcHealTakenEnds)return false;
        npcControlEnded(a,&p);npcAuraRemoved(a);
        LOG_INFO("[LOCAL_NPC_MECHANISM] heal-taken removal player=",p.guid," aura=",a.spell);
        return true;});
}

/// 4.1435 a creature spell cast at a character as the holder's own cast at itself: emitted like the creature's casts.
void npcCastAtHolder(LocalRealmNpc& caster,const LocalSpellDefinition& d,LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    const uint64_t casterGuid=caster.guid;
    emitCombatEvent(localNpcSpellPhase(caster,d,LocalCombatEventKind::SpellCast,p.guid),players);
    npcSpellEffects(caster,d,p.guid,players,false,false,0,1);
    if(auto* again=npc(casterGuid))emitCombatEvent(localNpcSpellPhase(*again,d,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
}

/// 4.1435 a character's debuff whose melee hits taken make the holder cast its trigger at itself
/// (npcPlayerProcSelfCastSpellId; spell_gen_moss_covered_feet: Fall Down 6869). The holder's self-cast is carried as the
/// aura's caster's cast at the holder (the trigger's row aims at the unit target, npc_spell_scripts.py); a gone caster
/// leaves the creature that struck.
void npcPlayerSelfProc(LocalRealmPlayer& p,uint32_t aura,uint32_t trigger,uint64_t casterGuid,LocalRealmNpc* other,const std::vector<LocalRealmPlayer*>& players) {
    const auto* d=content->spell(trigger);
    auto* caster=npc(casterGuid);
    if(!caster||caster->dead||caster->npcDespawned)caster=other;
    if(!caster||!d||!npcSpellUsable(d,1)||p.dead||!p.health)return;
    LOG_INFO("[LOCAL_NPC_MECHANISM] self proc player=",p.guid," aura=",aura," spell=",trigger," caster=",caster->guid);
    npcCastAtHolder(*caster,*d,p,players);
}

/// 4.1435 spell_warr_sweeping_strikes / spell_rog_blade_flurry on a creature (npcCleaveSpellId): a melee hit of the
/// buff's holder - CheckProc's SelectNearbyNoTotemTarget, a random other enemy within melee range of the victim - casts
/// the extra attack at it for the hit's unmitigated damage (CastCustomSpell BP0: GetUnmitigatedDamage), which that
/// target's armor and absorbs then reduce. Sweeping Strikes ends with its five melee charges (npcDoneMeleeProc).
void npcCleaveSwing(LocalRealmNpc& n,LocalRealmPlayer& victim,uint32_t raw,const std::vector<LocalRealmPlayer*>& players) {
    if(!raw||n.npcBuffs.empty())return;
    LocalNpcBuff* holder=nullptr;const LocalSpellDefinition* buff=nullptr;
    for(auto& b:n.npcBuffs)if(b.remainingMs||b.indefinite)if(const auto* d=content->spell(b.spellId);d&&d->npcCleaveSpellId){holder=&b;buff=d;break;}
    if(!holder)return;
    std::vector<LocalRealmPlayer*> near;
    for(auto* p:players)if(p&&p!=&victim&&!p->dead&&!p->ghost&&p->health&&p->mapId==victim.mapId&&p->instanceId==victim.instanceId&&
        localPhaseVisible(p->phaseMask,n.requiredPhaseMask,n.excludedPhaseMask)&&npcCanAttack(*p,n)&&
        distance2(p->x,p->y,p->z,victim.x,victim.y,victim.z)<=5.f*5.f)near.push_back(p);
    if(near.empty())return;
    auto* other=near[near.size()>1?meleeRoll(uint32_t(near.size()-1)):0];
    const auto* extra=content->spell(buff->npcCleaveSpellId);
    if(!extra||!npcSpellUsable(extra,1))return;
    auto copy=*extra;copy.damage=copy.damageMax=std::min(raw,1000000u);
    copy.npcWeaponEffect=false;copy.npcWeaponPercent=0;copy.schoolMask=1;
    (void)holder; // Sweeping Strikes' charges are the buff's melee charges (npcDoneMeleeProc spends them after the swing)
    LOG_INFO("[LOCAL_NPC_MECHANISM] cleave npc=",n.guid," buff=",buff->id," victim=",victim.guid," other=",other->guid," damage=",raw);
    emitCombatEvent(localNpcSpellPhase(n,copy,LocalCombatEventKind::SpellCast,other->guid),players);
    npcSpellEffects(n,copy,other->guid,players,false,false,0,1);
    if(auto* again=npc(n.guid))emitCombatEvent(localNpcSpellPhase(*again,copy,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
}

/// 4.1454 spell_gen_vampiric_touch on a creature (npcDamageHealSpellId): a hit of the buff's DONE proc flags with damage
/// casts the heal at the holder for half of it (CastCustomSpell BP0 = GetDamage() / 2, triggered) - its own HEAL at the
/// caster, through the creature's healing taken.
void npcDamageHealProc(LocalRealmNpc& n,uint32_t procFlag,uint32_t damage,const std::vector<LocalRealmPlayer*>& players) {
    if(damage<2||n.dead||!n.health||n.npcBuffs.empty())return;
    for(const auto& b:n.npcBuffs)if(b.remainingMs||b.indefinite)if(const auto* d=content->spell(b.spellId);d&&d->npcDamageHealSpellId&&(procFlag&d->npcDamageHealProcMask)) {
        const auto* heal=content->spell(d->npcDamageHealSpellId);
        if(!heal||!heal->unsupportedReason.empty())return;
        const uint32_t amount=npcHealingTaken(n,damage/2);const uint32_t effective=std::min(amount,n.maxHealth-n.health);
        n.health+=effective;
        LocalCombatEvent event{0,n.guid,n.guid,heal->id,n.mapId,n.instanceId,amount,effective,0,LocalCombatEventKind::DirectHeal};
        event.attackType=LocalCombatAttackType::Magic;event.positiveSpell=true;
        emitCombatEvent(event,players);
        LOG_INFO("[LOCAL_NPC_MECHANISM] damage heal npc=",n.guid," aura=",d->id," heal=",effective);
        smartFireEvents(n,kLocalSmartEventReceiveHeal,n.guid,players,amount);
        return;
    }
}

/// 4.1435 the queued casts at a debuff's holder: at the aura's removal (npcRemovalSelfCastSpellId -
/// spell_azjol_nerub_web_wrap_aura's Web Wrap 52087 unless the holder has it, spell_black_temple_wyvern_sting_aura's
/// 24336 by the aura's caster, spell_gen_paralytic_poison's Paralysis 35202 at the expiry alone) and at its StackAmount
/// (npcMaxStackSpellId - spell_gen_choking_vines: the vines go, Choking Wound 35247 follows). A holder's own cast is
/// carried as the aura's caster's at the holder (the spells' rows aim at the unit target, npc_spell_scripts.py).
struct NpcMechanismCast { uint64_t caster=0,target=0;uint32_t aura=0;bool expired=false,dispelled=false,charges=false,died=false; }; // 4.1526 dispelled: AURA_REMOVE_BY_ENEMY_SPELL; 4.1588 charges: the last proc charge spent
std::vector<NpcMechanismCast> npcRemovalSelfCasts,npcMaxStackCasts;
/// 4.1470 spell_four_horsemen_mark_aura AfterEffectApply (REAL_OR_REAPPLY): the aura's caster casts Mark of the Horsemen
/// (28836) at the holder with BasePoints 0 by the stack count - 1: none, 2: 500, 3: 1500, 4: 4000, 5: 12500, 6: 20000,
/// then 20000 + 1000 per stack beyond the sixth (CastCustomSpell SPELLVALUE_BASE_POINT0: the cast's own modifiers apply,
/// the creature damage scale does not).
struct NpcStackCast { uint64_t caster=0,target=0;uint32_t aura=0,stacks=0; };
std::vector<NpcStackCast> npcStackCasts;
static uint32_t localHorsemenMarkDamage(uint32_t stacks) {
    switch(stacks){case 0:case 1:return 0;case 2:return 500;case 3:return 1500;case 4:return 4000;case 5:return 12500;case 6:return 20000;
        default:return 20000+1000*(stacks-7);}
}
void npcStackCastsFlush(const std::vector<LocalRealmPlayer*>& players) {
    const auto due=std::move(npcStackCasts);npcStackCasts.clear();
    for(const auto& c:due) {
        auto* p=player(c.target,players);const auto* aura=content->spell(c.aura);
        if(!p||p->dead||!p->health||!aura||!aura->npcStackCastSpellId)continue;
        const uint32_t damage=localHorsemenMarkDamage(c.stacks);
        auto* caster=npc(c.caster);const auto* d=content->spell(aura->npcStackCastSpellId);
        if(!damage||!caster||caster->npcDespawned||!d||!npcSpellUsable(d,1))continue;
        auto custom=*d;custom.damage=custom.damageMax=damage;custom.damagePerLevel=0;custom.npcScales=false;
        LOG_INFO("[LOCAL_NPC_MECHANISM] stack cast player=",p->guid," aura=",c.aura," stacks=",c.stacks," damage=",damage);
        npcCastAtHolder(*caster,custom,*p,players);
    }
}
/// 4.1482 Unit::GetPower(POWER_MANA) of a character: its mana pool (a druid's in a form too), 0 without one.
static uint32_t localPlayerManaPower(const LocalRealmPlayer& p) {
    if(p.resourceType==LocalResourceType::Mana)return p.mana;
    return p.classId==11&&p.druidManaCapacity?p.druidMana:0u;
}
/// 4.1482 spell_mark_of_kazrogal_aura: the holder below the mana threshold casts Mark of Kaz'rogal (31463) at itself,
/// triggered - carried as the aura caster's cast at the holder (the row's area around the holder hits its allies, itself
/// included). A gone caster casts nothing (the creature caster carries the holder's cast).
std::vector<NpcMechanismCast> npcManaBelowCasts;
void npcManaBelowCastsFlush(const std::vector<LocalRealmPlayer*>& players) {
    const auto due=std::move(npcManaBelowCasts);npcManaBelowCasts.clear();
    for(const auto& c:due) {
        auto* p=player(c.target,players);const auto* aura=content->spell(c.aura);
        if(!p||p->dead||!p->health||!aura||!aura->npcManaBelowCastSpellId)continue;
        auto* caster=npc(c.caster);const auto* d=content->spell(aura->npcManaBelowCastSpellId);
        if(!caster||caster->npcDespawned||!d||!npcSpellUsable(d,1))continue;
        LOG_INFO("[LOCAL_NPC_MECHANISM] mana below player=",p->guid," aura=",c.aura," spell=",d->id);
        npcCastAtHolder(*caster,*d,*p,players);
    }
}
/// 4.1583 the tick-cast list scripts (kLocalNpcTickCastLists: spell_item_dementia, spell_shadowfang_keep_forsaken_skills_aura): at
/// each tick of the aura - and at its application for flags 1 - the holder casts one pick of the list at itself, triggered;
/// flags 2 removes the previous pick's aura first (RemoveAurasDueToSpell). The holder's cast is carried as the aura caster's
/// at the holder (the picks' rows aim at the unit target, npc_spell_scripts.py); queued by the aura loop and flushed after it.
std::vector<NpcMechanismCast> npcTickCasts;
void npcTickCastsFlush(const std::vector<LocalRealmPlayer*>& players) {
    const auto due=std::move(npcTickCasts);npcTickCasts.clear();
    for(const auto& c:due) {
        auto* p=player(c.target,players);const auto* aura=content->spell(c.aura);
        if(!p||p->dead||p->ghost||!p->health||!aura||aura->npcListCastMode!=2)continue;
        if(std::none_of(npcPeriodic.begin(),npcPeriodic.end(),[&](const NpcPeriodic& a){return a.target==p->guid&&a.spell==c.aura&&a.caster==c.caster&&a.remaining;}))continue;
        auto* caster=npc(c.caster);
        if(!caster||caster->npcDespawned)continue;
        size_t listed=0;while(listed<aura->npcListCastSpells.size()&&aura->npcListCastSpells[listed])++listed;
        if(!listed)continue;
        const uint32_t id=aura->npcListCastSpells[listed>1?meleeRoll(uint32_t(listed-1)):0];
        if(aura->npcListCastFlags&2u)std::erase_if(npcPeriodic,[&](const NpcPeriodic& a){
            if(a.target!=p->guid||a.caster!=c.caster||a.spell==c.aura||!a.remaining)return false;
            if(std::find(aura->npcListCastSpells.begin(),aura->npcListCastSpells.begin()+long(listed),a.spell)==aura->npcListCastSpells.begin()+long(listed))return false;
            npcControlEnded(a,p);npcAuraRemoved(a);return true;});
        const auto* d=content->spell(id);
        // P14 a summon pick is the holder's own (the character casts it at itself): playerSpellSummon (Haunting Spirits 7057 -> 7067).
        if(d&&d->npcSummonEntry&&npcSpellUsable(d,1)){LOG_INFO("[LOCAL_NPC_MECHANISM] tick list summon player=",p->guid," aura=",c.aura," spell=",id);playerSpellSummon(*p,*d,players);continue;}
        if(!npcSpellUsable(d,1)||d->npcTargetShape==1)continue;
        LOG_INFO("[LOCAL_NPC_MECHANISM] tick list cast player=",p->guid," aura=",c.aura," spell=",id);
        npcCastAtHolder(*caster,*d,*p,players);
    }
}
void npcMechanismCastsFlush(const std::vector<LocalRealmPlayer*>& players) {
    if(!npcStackCasts.empty())npcStackCastsFlush(players); // 4.1470
    for(int round=0;round<2&&(!npcRemovalSelfCasts.empty()||!npcMaxStackCasts.empty());++round) {
        const auto stacked=std::move(npcMaxStackCasts);npcMaxStackCasts.clear();
        for(const auto& c:stacked) {
            auto* p=player(c.target,players);const auto* aura=content->spell(c.aura);
            if(!p||!aura||!aura->npcMaxStackSpellId)continue;
            // Unit::RemoveAurasDueToSpell (spell_infected_worgen_bite_aura: SetDuration(0)) - not a removal cast's trigger.
            if(!aura->npcMaxStackThreshold) // P14 F5r5 kind 21 keeps the aura
            std::erase_if(npcPeriodic,[&](const NpcPeriodic& a){const bool gone=a.target==p->guid&&a.spell==c.aura;if(gone)npcControlEnded(a,p);return gone;});
            auto* caster=npc(c.caster);const auto* d=content->spell(aura->npcMaxStackSpellId);
            if(!caster||caster->npcDespawned||!d||!npcSpellUsable(d,1)||p->dead||!p->health)continue;
            LOG_INFO("[LOCAL_NPC_MECHANISM] full stack player=",p->guid," aura=",c.aura," spell=",d->id);
            npcCastAtHolder(*caster,*d,*p,players);
        }
        const auto removed=std::move(npcRemovalSelfCasts);npcRemovalSelfCasts.clear();
        for(const auto& c:removed) {
            auto* p=player(c.target,players);const auto* aura=content->spell(c.aura);
            // P14 F5r5 kind 22 (spell_consume_aq20): at the holder's death the aura's caster casts its own spell (Consume Leech Heal 25378: HEAL_MAX_HEALTH) at itself.
            if(aura&&aura->npcRemovalCasterDeathOnly) {
                auto* caster=npc(c.caster);
                if(c.died&&caster&&!caster->dead&&!caster->npcDespawned&&aura->npcRemovalCasterSpellId)
                    if(const auto* own=content->spell(aura->npcRemovalCasterSpellId);own&&npcSpellUsable(own,1)) {
                        LOG_INFO("[LOCAL_NPC_MECHANISM] death caster cast npc=",caster->guid," aura=",c.aura," spell=",own->id);
                        emitCombatEvent(localNpcSpellPhase(*caster,*own,LocalCombatEventKind::SpellCast,caster->guid),players);
                        npcSpellEffects(*caster,*own,caster->guid,players,false,false,0,1);
                        if(auto* again=npc(c.caster))emitCombatEvent(localNpcSpellPhase(*again,*own,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                    }
                if(c.died)continue; // the expiry's cast below is for the other removal
            }
            // P14 F6 the death-only removal cast (AURA_REMOVE_BY_DEATH): the dead holder summons at its own spot (playerSpellSummon).
            // P14 F6 and the holder's own summon at any removal (flags 32: Serpentshrine Parasite 39044 -> Summon Serpentshrine Parasite 39045).
            if(p&&aura&&aura->npcRemovalSelfCastSpellId&&((c.died&&aura->npcRemovalSelfCastDeathOnly)||aura->npcRemovalSelfCastHolderSummon)) {
                if(const auto* d=content->spell(aura->npcRemovalSelfCastSpellId);d&&d->npcSummonEntry&&npcSpellUsable(d,1)) {
                    LOG_INFO("[LOCAL_NPC_MECHANISM] death summon player=",p->guid," aura=",c.aura," spell=",d->id);
                    playerSpellSummon(*p,*d,players);
                }
                continue;
            }
            if(!p||p->dead||p->ghost||!p->health||!aura||!aura->npcRemovalSelfCastSpellId||aura->npcRemovalSelfCastDeathOnly||aura->npcRemovalSelfCastHolderSummon)continue;
            if(aura->npcRemovalSelfCastExpireOnly&&!c.expired)continue;
            if(aura->npcRemovalSelfCastDispelOnly&&!c.dispelled)continue; // 4.1526
            if(aura->npcRemovalSelfCastChargesOnly&&!c.charges)continue; // 4.1588
            const uint32_t cast=aura->npcRemovalSelfCastSpellId;
            if(aura->npcRemovalSelfCastUnlessHeld&&std::any_of(npcPeriodic.begin(),npcPeriodic.end(),[&](const NpcPeriodic& a){return a.target==p->guid&&a.spell==cast&&a.remaining;}))continue;
            auto* caster=npc(c.caster);const auto* d=content->spell(cast);
            if(!caster||caster->npcDespawned||!d||!npcSpellUsable(d,1))continue;
            // kind 7 (spell_boss_salramm_steal_flesh_aura): the caster's own cast at itself first, triggered.
            if(aura->npcRemovalCasterSpellId&&!aura->npcRemovalCasterDeathOnly)if(const auto* own=content->spell(aura->npcRemovalCasterSpellId);own&&npcSpellUsable(own,1)) {
                LOG_INFO("[LOCAL_NPC_MECHANISM] removal caster cast npc=",caster->guid," aura=",c.aura," spell=",own->id);
                emitCombatEvent(localNpcSpellPhase(*caster,*own,LocalCombatEventKind::SpellCast,caster->guid),players);
                npcSpellEffects(*caster,*own,caster->guid,players,false,false,0,1);
                if(auto* again=npc(c.caster))emitCombatEvent(localNpcSpellPhase(*again,*own,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                caster=npc(c.caster);if(!caster||caster->npcDespawned||p->dead||!p->health)continue;
            }
            LOG_INFO("[LOCAL_NPC_MECHANISM] removal cast player=",p->guid," aura=",c.aura," spell=",cast);
            npcCastAtHolder(*caster,*d,*p,players);
        }
    }
}
