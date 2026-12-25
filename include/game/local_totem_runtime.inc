// the shaman's totems, inside LocalGameplay::Impl (AzerothCore 4e80596;
// local_totems.hpp for the tables, local_totem_import.hpp for the decoders).
//
// A totem is an owned creature of LocalPetKind::Totem in the pet roster: it is
// replicated like one and drawn like one, and it is neither saved (a
// TempSummon is not) nor steered (it never moves; 4.33 TotemAI only turns an
// active totem to its victim). A passive totem's creature spell 0 is a raid
// area aura whose emitter is the totem itself (the amount fixed once at the
// summon, as AuraEffect::CalculateAmount does on the aura's creation) or a
// pulse carrier; an active totem's is the spell TotemAI casts at a victim.

/// A live totem's raid aura: the aura spell, its amount (CalcValue through the
/// owner's spell modifiers, Unit::GetSpellModOwner) and the totem's slot.
struct TotemAura { uint64_t guid=0; uint32_t spellId=0, amount=0; uint8_t effectMask=0, slot=0; };
std::vector<TotemAura> totemAuras;
const TotemAura* totemAura(uint64_t guid) const {
    for(const auto& t:totemAuras)if(t.guid==guid)return &t;
    return nullptr;
}
/// 3.86 a live pulse totem's carrier aura (AuraEffect::m_periodicTimer): the
/// child it casts, its amplitude and the time left to the next cast.
struct TotemPulse { uint64_t guid=0; uint32_t spellId=0, amplitudeMs=0; int64_t timerMs=0; uint32_t carrierId=0; };
std::vector<TotemPulse> totemPulses;
// the absorb spell_sha_stoneclaw_totem casts on each of the owner's
// totems (55277, SCHOOL_ABSORB of every school): what is left and how long.
struct TotemAbsorb { uint64_t guid=0; uint32_t remaining=0, remainingMs=0; };
std::vector<TotemAbsorb> totemAbsorbs;
// Grounding Totem's SPELL_MAGNET: the aura holds one charge until a
// spell takes it, and the periodic trigger casts the aura afresh.
struct TotemMagnet { uint64_t guid=0; float radius=0; uint32_t refreshMs=0, timerMs=0; bool charged=true; };
std::vector<TotemMagnet> totemMagnets;
void advanceTotemMagnet(uint64_t guid,uint32_t elapsedMs) {
    for(auto& m:totemMagnets)if(m.guid==guid&&m.refreshMs) {
        if(m.timerMs>elapsedMs){m.timerMs-=elapsedMs;continue;}
        m.timerMs=m.refreshMs-std::min(m.refreshMs-1,elapsedMs-m.timerMs);m.charged=true;
    }
}
/// Unit::GetMagicHitRedirectTarget for a creature's hostile magic spell at a
/// character: a charged magnet whose party aura reaches the character (the
/// owner and its party, alive, within the radius of the totem) takes it.
LocalRealmPet* totemMagnetFor(const LocalRealmPlayer& victim,const LocalRealmNpc& caster,const std::vector<LocalRealmPlayer*>& players) {
    for(auto& m:totemMagnets) {
        if(!m.charged)continue;
        auto* totem=pet(m.guid);
        if(!totem||totem->dead||!totem->health||totem->mapId!=victim.mapId||totem->instanceId!=victim.instanceId||totem->mapId!=caster.mapId)continue;
        const auto* owner=localPetOwner(*totem,players);
        if(!owner||owner->dead||(owner->guid!=victim.guid&&(!friendlyPlayer(*owner,victim)||!samePlayerParty(*owner,victim))))continue;
        const float range=m.radius+kLocalDefaultCombatReach;
        const float dist=distance2(totem->x,totem->y,totem->z,victim.x,victim.y,victim.z);
        if(!std::isfinite(dist)||dist>range*range)continue;
        m.charged=false;
        return totem;
    }
    return nullptr;
}
void advanceTotemAbsorb(uint64_t guid,uint32_t elapsedMs) {
    for(auto& a:totemAbsorbs)if(a.guid==guid)a.remainingMs-=std::min(a.remainingMs,elapsedMs);
    std::erase_if(totemAbsorbs,[](const TotemAbsorb& a){return !a.remainingMs||!a.remaining;});
}
/// Unit::CalcAbsorbResist on a totem holding the absorb: what it takes.
uint32_t totemAbsorbDamage(uint64_t guid,uint32_t damage) {
    for(auto& a:totemAbsorbs)if(a.guid==guid&&a.remainingMs) {
        const uint32_t taken=std::min(a.remaining,damage);a.remaining-=taken;
        std::erase_if(totemAbsorbs,[](const TotemAbsorb& x){return !x.remaining;});
        return taken;
    }
    return 0;
}
TotemPulse* totemPulseState(uint64_t guid) {
    for(auto& t:totemPulses)if(t.guid==guid)return &t;
    return nullptr;
}
/// Unit::m_SummonSlot[slot] for slots 1-4 (SUMMON_SLOT_TOTEM_FIRE..AIR).
LocalRealmPet* totemInSlot(uint64_t ownerGuid,uint8_t slot) {
    for(auto& v:pets)if(v.ownerGuid==ownerGuid&&v.kind==LocalPetKind::Totem)
        if(const auto* summon=content->spell(v.summonSpellId);summon&&summon->totemSlot==slot)return &v;
    return nullptr;
}
/// Unit::UnsummonAllTotems (Unit.cpp:8361-8381): owner death, logout, a
/// map change, the dual-specialization switch. The derived applications go on
/// the next reconciliation, which the caller runs.
bool unsummonTotems(uint64_t ownerGuid,const char* reason,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<uint64_t> gone;
    for(const auto& v:pets)if(v.ownerGuid==ownerGuid&&v.kind==LocalPetKind::Totem)gone.push_back(v.guid);
    for(const auto guid:gone)retirePet(guid,reason,players);
    return !gone.empty();
}
/// Spell::EffectSummonType's SUMMON_TYPE_TOTEM arm (SpellEffects.cpp:2425-2443)
/// with Map::SummonCreature, Totem::InitStats and Totem::InitSummon
/// (Totem.cpp:55-128):
///   - the place: the caster-relative totem target (41-44) at
///     max(3.0 yd, the caster's combat reach) along the caster's facing
///     (Spell::SelectImplicitCasterDestTargets, Spell.cpp:1689-1728), at the
///     caster's height;
///   - the duration: SpellDuration.dbc through the owner's SPELLMOD_DURATION;
///   - the display: player_totem_model by slot and owner race, 0 without a row;
///   - the level: the owner's; the health: the summon effect's value through
///     the owner's ALL_EFFECTS / EFFECTn modifiers (CalculateSpellDamage);
///   - the slot's previous totem is unsummoned (TempSummon::InitStats);
///   - the passive totem casts creature spell 0 on itself: its raid aura, whose
///     amount the owner's modifiers set once (SpellEffectInfo::CalcValue ->
///     Unit::ApplyEffectModifiers through GetSpellModOwner); 3.86 or the
///     periodic trigger aura of a pulse totem, whose timer starts at the
///     amplitude - at 100 ms with SPELL_ATTR5_EXTRA_INITIAL_PERIOD, "for
///     totems only" (AuraEffect::CalculatePeriodic, SpellAuraEffects.cpp:
///     669-685).
bool summonTotem(LocalRealmPlayer& owner,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
    const auto& c=*content;
    const auto* aura=d.totemAuraSpell?c.spell(d.totemAuraSpell):nullptr;
    const auto* pulse=d.totemPulseSpell?c.spell(d.totemPulseSpell):nullptr;
    const auto* active=d.totemActiveSpell?c.spell(d.totemActiveSpell):nullptr;
    const auto* creature=localTotemCreature(d.totemEntry);
    const bool auraReady=aura&&aura->areaAuraProfile==kLocalAreaAuraProfileTotem&&aura->unsupportedReason.empty();
    const bool pulseReady=pulse&&pulse->triggeredOnly&&pulse->unsupportedReason.empty()&&d.totemPulseMs;
    const bool activeReady=active&&active->triggeredOnly&&active->unsupportedReason.empty()&&active->damage&&active->castTimeMs; // 4.33
    const bool magnetReady=d.totemMagnetRadius>0&&d.totemMagnetRefreshMs; // 4.110
    const bool guardianReady=d.totemGuardianEntry&&d.totemGuardianDurationMs&&(localPetTemplate(d.totemGuardianEntry)||c.npc(d.totemGuardianEntry)); // 4.112
    if(!d.totemSlot||d.totemSlot>kLocalTotemSlots||!localTotemTarget(d.totemTarget)||!creature||
       (!d.totemHealthPctOwner&&d.totemHealthMax<d.totemHealth)||
       int(auraReady)+int(pulseReady)+int(activeReady)+int(magnetReady)+int(guardianReady)+int(d.totemInert)!=1)return false;
    const auto duration=localSpellDuration(owner,c,d);
    if(!duration||duration>3600000)return false;
    const auto slot=uint8_t(d.effectMask&1u?0:d.effectMask&2u?1:2);
    uint32_t health=0;
    if(d.totemHealthPctOwner) {
        // Spell::EffectSummonType's explicit Mana Tide Totem exception.
        health=std::max<uint32_t>(1,owner.maxHealth/10);
    } else {
        const auto range=localTotemHealthRangeAtLevel(owner.level,d.baseLevel,d.spellLevel,d.maxLevel,
                                                       d.totemHealth,d.totemHealthMax,d.totemHealthPerLevel);
        const uint32_t span=uint32_t(int64_t(range.second)-range.first);
        const int32_t rolled=localTotemHealthAtRoll(range,span?meleeRoll(span):0);
        health=uint32_t(std::clamp(localSpellEffectModifiers(owner,c,d,float(rolled),slot),1.f,1000000.f));
    }
    const auto amount=auraReady?uint32_t(std::clamp(localSpellEffectModifiers(owner,c,*aura,float(aura->areaAuraAmounts[0]),0),0.f,100000.f)):0u;
    // Totem::InitStats sends SMSG_TOTEM_CREATED first; Minion::InitStats then
    // unsummons the slot's previous totem.
    if(auto* previous=totemInSlot(owner.guid,d.totemSlot))retirePet(previous->guid,"replaced",players);
    if(localTotemCount(pets)>=kLocalMaxTotems)return false;
    LocalRealmPet totem;
    totem.guid=allocatePetGuid(owner.instanceId);
    totem.ownerGuid=owner.guid;totem.summonEpoch=allocateSummonEpoch();
    totem.entry=d.totemEntry;totem.displayId=localTotemModel(d.totemSlot,owner.race);
    totem.mapId=owner.mapId;totem.instanceId=owner.instanceId;
    totem.summonSpellId=d.id;totem.kind=LocalPetKind::Totem;
    totem.level=std::clamp<uint8_t>(owner.level,1,80);
    totem.maxHealth=totem.health=health;
    totem.remainingMs=duration;
    totem.react=LocalPetReact::Passive;
    totem.name=creature->name;
    const float distance=d.totemPlaceDistance>0?std::max(d.totemPlaceDistance,kLocalDefaultCombatReach):std::max(kLocalTotemDistance,kLocalDefaultCombatReach); // 4.112 the radius
    const float angle=owner.orientation+localTotemTargetAngle(d.totemTarget);
    totem.x=owner.x+distance*std::cos(angle);totem.y=owner.y+distance*std::sin(angle);totem.z=owner.z;
    totem.orientation=owner.orientation;
    if(!validLocalPet(totem))return false;
    pets.push_back(std::move(totem));
    if(auraReady)totemAuras.push_back({pets.back().guid,aura->id,amount,aura->areaAuraEffectMask,d.totemSlot});
    else if(activeReady)totemAttacks.push_back({pets.back().guid,0,0,0,active->id,0,false}); // 4.33 TotemAI, no victim yet
    else if(magnetReady)totemMagnets.push_back({pets.back().guid,d.totemMagnetRadius,d.totemMagnetRefreshMs,d.totemMagnetRefreshMs,true}); // 4.110
    else if(guardianReady) {
        // Totem::InitSummon's creature spell: Spell::SummonGuardian at
        // TARGET_DEST_CASTER_SUMMON (PET_FOLLOW_DIST before the totem), the
        // owner's level, its duration; npc_pet_shaman_earth_elemental then
        // starts on the owner's selected unit (here the owner's attack target).
        const auto t=pets.back();
        summonTotemGuardian(owner,d,t.x+std::cos(t.orientation),t.y+std::sin(t.orientation),t.z,t.orientation);
    }
    else if(pulseReady) {
        // SPELLMOD_ACTIVATION_TIME of the owner on the carrier
        // (AuraEffect::CalculatePeriodic: Player::ApplySpellMod - the
        // percentage on the amplitude, the flat amount beside it).
        int64_t amplitude=d.totemPulseMs;
        if(const auto* carrier=c.spell(d.totemPulseAura))
            amplitude+=int64_t(float(amplitude)*float(localTalentCastModifier(owner,c,*carrier,19,true))/100.f)+localTalentCastModifier(owner,c,*carrier,19,false);
        amplitude=std::clamp<int64_t>(amplitude,1,600000);
        totemPulses.push_back({pets.back().guid,pulse->id,uint32_t(amplitude),d.totemPulseAtApply?kLocalTotemInitialPulseMs:amplitude,d.totemPulseAura});
    }
    LOG_INFO("[LOCAL_TOTEM] owner=",owner.guid," totem=",pets.back().guid," entry=",pets.back().entry,
        " action=summon spell=",d.id," slot=",unsigned(d.totemSlot)," aura=",auraReady?aura->id:d.totemPulseAura," amount=",amount,
        " pulse=",pulseReady?pulse->id:0u," active=",activeReady?active->id:0u," health=",health," durationMs=",duration," display=",pets.back().displayId);
    // Totem::InitSummon casts creature spell 1 too: Stoneclaw Totem's
    // script (spell_sha_stoneclaw_totem) - 55277 with the effect's value on
    // every totem in the owner's totem slots, this one included, and with
    // value x Glyph of Stoneclaw Totem's amount on the owner.
    if(d.stoneclawAbsorb)
        if(const auto* absorb=c.spell(d.stoneclawAbsorbSpell);absorb&&absorb->unsupportedReason.empty()&&absorb->triggeredOnly) {
            const uint32_t lasting=std::clamp<uint32_t>(localSpellDuration(owner,c,*absorb),1,600000);
            for(const auto& other:pets) {
                if(other.kind!=LocalPetKind::Totem||other.ownerGuid!=owner.guid||other.dead||!other.health)continue;
                std::erase_if(totemAbsorbs,[&](const TotemAbsorb& a){return a.guid==other.guid;});
                totemAbsorbs.push_back({other.guid,d.stoneclawAbsorb,lasting});
            }
            int32_t glyph=0;
            forEachLocalGlyphPassive(owner,c,[&](const LocalSpellDefinition& g){if(g.id==kLocalStoneclawGlyphSpell)glyph=g.glyphDummyAmount;});
            if(glyph>0) {
                const uint32_t amount=uint32_t(std::min<uint64_t>(uint64_t(d.stoneclawAbsorb)*uint32_t(glyph),1000000));
                if(localApplyItemTriggeredAura(owner,c,*absorb,owner.guid))
                    for(auto& b:owner.statAuras)if(b.spellId==absorb->id&&b.casterGuid==owner.guid)b.absorbRemaining=amount;
            }
            LOG_INFO("[LOCAL_TOTEM] owner=",owner.guid," action=stoneclaw-absorb amount=",d.stoneclawAbsorb," glyph=",glyph," durationMs=",lasting);
        }
    // Spell::DoSpellHitOnUnit -> EffectApplyAreaAura: everyone in range at once.
    reconcileAreaAuras(players);
    return true;
}
/// 4.112 npc_pet_shaman_earth_elemental's EventMap: Angered Earth when it
/// engages (JustEngagedWith, 0 ms), then every 5 to 20 s while it has a victim.
// or a periodic aura's taunt every `intervalMs`, engaged or not (the Army
// of the Dead Ghoul's 43264 -> 43263).
struct GuardianTaunt { uint64_t guid=0; float radius=0; uint32_t threat=0; uint32_t timerMs=0; bool engaged=false; uint32_t intervalMs=0, spellId=kLocalAngeredEarthSpell; };
std::vector<GuardianTaunt> guardianTaunts;
bool guardianTaunted(uint64_t guid)const{return std::any_of(guardianTaunts.begin(),guardianTaunts.end(),[&](const GuardianTaunt& t){return t.guid==guid;});}
bool guardianFiring(uint64_t guid)const{return std::any_of(guardianFires.begin(),guardianFires.end(),[&](const auto& f){return f.guid==guid;});}
/// 4.112 the totem's guardian (Spell::SummonGuardian of its creature spell).
bool summonTotemGuardian(LocalRealmPlayer& owner,const LocalSpellDefinition& d,float x,float y,float z,float o) {
    const auto* tmpl=localPetTemplate(d.totemGuardianEntry);
    const auto* def=content->npc(d.totemGuardianEntry);
    if((!tmpl&&!def)||pets.size()-localTotemCount(pets)>=kLocalMaxPets)return false;
    if(size_t(std::count_if(pets.begin(),pets.end(),[&](const LocalRealmPet& v){return v.ownerGuid==owner.guid&&v.kind==LocalPetKind::Guardian;}))>=kLocalMaxGuardiansPerOwner)return false;
    LocalRealmPet summon;
    summon.guid=allocatePetGuid(owner.instanceId);
    summon.ownerGuid=owner.guid;summon.summonEpoch=allocateSummonEpoch();
    summon.entry=d.totemGuardianEntry;summon.displayId=tmpl?tmpl->displayId:def->displayId;
    summon.mapId=owner.mapId;summon.instanceId=owner.instanceId;
    summon.summonSpellId=d.id;summon.kind=LocalPetKind::Guardian;summon.resourceType=0;
    applyPetLevelStats(summon,owner.level);
    summon.remainingMs=d.totemGuardianDurationMs;
    summon.name=tmpl&&tmpl->name?tmpl->name:def?def->name:"";
    summon.x=x;summon.y=y;summon.z=z;summon.orientation=o;
    if(auto* chosen=npc(owner.attackTarget);chosen&&!chosen->dead&&chosen->health&&chosen->mapId==owner.mapId&&chosen->instanceId==owner.instanceId)
        summon.targetGuid=chosen->guid;
    if(!validLocalPet(summon))return false;
    pets.push_back(std::move(summon));
    if(d.guardianTauntRadius>0)guardianTaunts.push_back({pets.back().guid,d.guardianTauntRadius,d.guardianTauntThreat,0,false});
    if(d.guardianNovaMax)guardianFires.push_back({pets.back().guid}); // 4.113
    LOG_INFO("[LOCAL_TOTEM] owner=",owner.guid," guardian=",pets.back().guid," entry=",pets.back().entry," durationMs=",d.totemGuardianDurationMs);
    return true;
}
/// Spell::EffectTaunt (ATTACK_ME: MatchUnitThreatToHighestThreat unless the
/// caster already is the victim) and Spell::EffectThreat at every enemy of
/// TARGET_UNIT_SRC_AREA_ENEMY around the guardian: a NONE-class spell, no
/// hit roll; the target's reach within the radius, in sight.
void guardianTauntTick(LocalRealmPet& summon,const LocalRealmPlayer& owner,bool hasVictim,uint32_t elapsedMs,
                       const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay) {
    auto it=std::find_if(guardianTaunts.begin(),guardianTaunts.end(),[&](const GuardianTaunt& t){return t.guid==summon.guid;});
    if(it==guardianTaunts.end())return;
    if(it->intervalMs) {
        if(it->timerMs>elapsedMs){it->timerMs-=elapsedMs;return;}
        it->timerMs=it->intervalMs;
    } else {
    if(!hasVictim){it->engaged=false;return;}
    if(!it->engaged){it->engaged=true;it->timerMs=0;}
    if(it->timerMs>elapsedMs){it->timerMs-=elapsedMs;return;}
    it->timerMs=5000+meleeRoll(15000);
    }
    const auto& c=*content;
    for(auto& n:npcs) {
        if(n.dead||!n.health||n.mapId!=summon.mapId||n.instanceId!=summon.instanceId||!gameplay.canAttack(owner,n)||npcTrigger(n))continue;
        const auto* definition=c.npc(n.entry);
        if(definition&&definition->immuneAoE)continue;
        const float reach=localCreatureCombatReach(definition);
        const float range=it->radius+reach;
        const float dist=distance2(summon.x,summon.y,summon.z,n.x,n.y,n.z);
        if(!std::isfinite(dist)||dist>range*range)continue;
        if(!localLineOfSightReady(&collision,summon.mapId,summon.x,summon.y,summon.z,n.x,n.y,n.z,reach))continue;
        if(n.targetGuid!=summon.guid&&std::any_of(n.threat.begin(),n.threat.end(),[](const auto& e){return e.guid!=0;})) {
            uint64_t highest=0;for(const auto& e:n.threat)if(e.guid)highest=std::max(highest,e.amount);
            reduceThreat(n,summon.guid,0);
            for(auto& e:n.threat)if(e.guid==summon.guid){e.amount=std::max(e.amount,highest);break;}
        }
        addThreat(n,summon.guid,uint64_t(it->threat)*1000);
        selectThreatTarget(n,players);
    }
    LocalCombatEvent cast{0,summon.guid,0,it->spellId,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    cast.attackType=LocalCombatAttackType::None;cast.spellTypeMask=7;emitCombatEvent(cast,players);
}
/// 4.113 npc_pet_shaman_fire_elemental's EventMap and its Fire Shield: on
/// engaging, Fire Nova and Fire Blast are due in 5 to 20 s and Fire Shield is
/// cast afresh (its pulse 3 s later); Fire Nova (a cast time, no swing
/// meanwhile) then every 8 to 15 s, Fire Blast every 4 to 8 s. The shield
/// stays after combat (no duration).
struct GuardianFire { uint64_t guid=0; uint32_t novaMs=0, blastMs=0, shieldMs=0, castMs=0; bool engaged=false, shield=false; };
std::vector<GuardianFire> guardianFires;
bool guardianCasting(uint64_t guid) const {
    return std::any_of(guardianFires.begin(),guardianFires.end(),[&](const GuardianFire& f){return f.guid==guid&&f.castMs;});
}
/// One of the guardian's damaging spells landing on a creature, as
/// petSpellImpact lands the Imp's: Unit::MagicSpellHitResult for the
/// creature caster (the owner's spell hit inherited, 11 per level against a
/// creature), its 5 % critical, the partial resistance, then the damage.
/// SpellDamageBonusDone takes spell_sha_fire_elemental_scaling's
/// MOD_DAMAGE_DONE: 100 % of the owner's fire spell power, at the spell's
/// spell_bonus_data coefficient.
uint32_t guardianSpellDamage(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmNpc& target,uint32_t spellId,uint32_t schoolMask,
                         uint32_t base,float coefficient,bool area,const std::vector<LocalRealmPlayer*>& players) {
    const auto* definition=content->npc(target.entry);if(!definition||target.dead)return 0;
    LocalSpellDefinition spell;spell.id=spellId;spell.schoolMask=schoolMask;spell.sourceDamageClass=1;spell.areaKind=area?1:0;
    auto outcome=LocalMeleeOutcome::Hit;
    if(localNpcImmuneToSpell(*definition,target,spell,false))outcome=LocalMeleeOutcome::Immune;
    else {
        const int difference=int(target.level)-int(summon.level);
        const int hit=(difference<3?96-difference:94-(difference-2)*11)+int(localSpellHitRatingPercent(owner,*content));
        if(meleeRoll()+1<uint32_t(10000-std::clamp(hit*100,100,10000)))outcome=LocalMeleeOutcome::Miss;
    }
    const int32_t power=std::max<int32_t>(0,localPlayerSpellPower(owner,*content,false,4u));
    uint32_t damage=localOutcomeNullifiesDamage(outcome)?0:uint32_t(std::clamp(double(base)+double(power)*coefficient,0.0,1000000.0));
    if(damage&&meleeRoll()<500){outcome=LocalMeleeOutcome::Critical;damage=localMagicCriticalAmount(damage);}
    uint32_t resisted=0;
    if(damage&&localPartialResistApplies(schoolMask,true,false,false)) {
        resisted=localResistedAmount(damage,localPartialResistBucket(localAverageResist(
            localResistanceForMask(definition->resistances,schoolMask),summon.level,target.level),float(meleeRoll())/10000.f));
        damage-=resisted;if(resisted&&!damage)outcome=LocalMeleeOutcome::Resist;
    }
    if(!localOutcomeNullifiesDamage(outcome))breakNpcControlsOnDamage(target,spellId,&spell,true,damage);
    npcTakenHitProc(target,npcTakenHitFlag(&spell,false,false),outcome,false);
    if(damage&&!target.lootOwner)target.lootOwner=owner.guid;
    npcLowerPlayerDamageReq(target,damage,false);
    if(!localOutcomeNullifiesDamage(outcome))addThreat(target,summon.guid,std::max<uint64_t>(1,uint64_t(damage)*1000));
    selectThreatTarget(target,players);
    const uint32_t effective=std::min(damage,target.health);
    if(damage>=target.health&&damage)kill(target,owner,players,summon.guid,summon.level);else target.health-=damage;
    LocalCombatEvent event{0,summon.guid,target.guid,spellId,target.mapId,target.instanceId,damage+resisted,effective,0,LocalCombatEventKind::SpellDamage,target.dead};
    event.outcome=outcome;event.resisted=resisted;event.attackType=LocalCombatAttackType::Magic;event.schoolMask=schoolMask;
    event.spellTypeMask=localOutcomeNullifiesDamage(outcome)?4:1;emitCombatEvent(event,players);
    return damage;
}
/// 4.1902 npc_pet_gen_valkyr_guardian::UpdateAI: with no victim it takes its owner's (InitializeAI / OwnerAttacked /
/// the 1 s targetCheck, here the summon's acquisition above); ScriptedAI::AttackStart chases to melee; on each ready
/// attack timer DoSpellAttackIfReady casts creature_template_spell 0 (Smite, instant) at the victim inside the spell's
/// range (IsWithinCombatRange) and resets the timer (BaseAttackTime 2000); spell_pet_gen_valkyr_guardian_smite heals
/// the Val'kyr for the share of the damage dealt. It never swings.
void valkyrGuardianTick(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmNpc* victim,const LocalSpellDefinition& d,float dt,
                        const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay) {
    summon.attackTimer=std::max(0.f,summon.attackTimer-dt);
    if(!victim||victim->dead||!victim->health||!gameplay.canAttack(owner,*victim)) {
        const float dx=owner.x-summon.x,dy=owner.y-summon.y,dz=owner.z-summon.z,length=std::sqrt(dx*dx+dy*dy+dz*dz);
        const float step=std::min(dt*7.0f,std::max(0.f,length-kLocalPetFollowDistance));
        if(length>0.001f&&step>0.f){summon.x+=dx/length*step;summon.y+=dy/length*step;summon.z+=dz/length*step;summon.orientation=std::atan2(dy,dx);}
        return;
    }
    const auto* definition=content->npc(victim->entry);
    const float reach=localCreatureCombatReach(definition);
    const float squared=distance2(summon.x,summon.y,summon.z,victim->x,victim->y,victim->z);
    summon.orientation=std::atan2(victim->y-summon.y,victim->x-summon.x);
    if(!localWithinMeleeRange(squared,kLocalWorldObjectSize,reach)) { // MoveChase
        const float dist=std::sqrt(std::max(0.f,squared));
        const float step=std::min(dt*7.0f,std::max(0.f,dist-reach));
        if(dist>0.f&&step>0.f){summon.x+=(victim->x-summon.x)/dist*step;summon.y+=(victim->y-summon.y)/dist*step;summon.z+=(victim->z-summon.z)/dist*step;}
    }
    if(summon.attackTimer>0.f)return;
    const float now=distance2(summon.x,summon.y,summon.z,victim->x,victim->y,victim->z);
    if(!localWithinCombatRange(now,d.guardianBlastRange,kLocalWorldObjectSize,reach)||
       !localLineOfSightReady(&collision,summon.mapId,summon.x,summon.y,summon.z,victim->x,victim->y,victim->z,reach))return;
    LocalCombatEvent cast{0,summon.guid,victim->guid,d.guardianSmiteSpell,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    cast.attackType=LocalCombatAttackType::Magic;cast.spellTypeMask=1;cast.schoolMask=d.guardianSmiteSchool;emitCombatEvent(cast,players);
    summon.attackTimer=2.0f; // resetAttackTimer: the creature's BaseAttackTime
    const uint32_t dealt=guardianSpellDamage(summon,owner,*victim,d.guardianSmiteSpell,d.guardianSmiteSchool,
        d.guardianBlastMin+meleeRoll(d.guardianBlastMax-d.guardianBlastMin),0.f,false,players);
    if(dealt&&!summon.dead&&summon.health)
        summon.health=uint32_t(std::min<uint64_t>(summon.maxHealth,uint64_t(summon.health)+uint64_t(dealt)*d.guardianSmiteHealPct/100u));
}
/// TARGET_UNIT_SRC_AREA_ENEMY around the guardian: the radius plus the
/// target's reach, in sight, attackable by its owner; in guid order.
std::vector<LocalRealmNpc*> guardianAreaEnemies(const LocalRealmPet& summon,const LocalRealmPlayer& owner,float radius,const LocalGameplay& gameplay) {
    std::vector<LocalRealmNpc*> targets;
    for(auto& n:npcs) {
        if(n.dead||!n.health||n.mapId!=summon.mapId||n.instanceId!=summon.instanceId||!gameplay.canAttack(owner,n))continue;
        const auto* definition=content->npc(n.entry);
        if(definition&&definition->immuneAoE)continue;
        const float reach=localCreatureCombatReach(definition);
        const float range=radius+reach;
        const float dist=distance2(summon.x,summon.y,summon.z,n.x,n.y,n.z);
        if(!std::isfinite(dist)||dist>range*range)continue;
        if(!localLineOfSightReady(&collision,summon.mapId,summon.x,summon.y,summon.z,n.x,n.y,n.z,reach))continue;
        targets.push_back(&n);
    }
    std::sort(targets.begin(),targets.end(),[](const auto* a,const auto* b){return a->guid<b->guid;});
    return targets;
}
// P4 pet PvP `human`: a character for the victim (Fire Blast at it); Fire Shield's and Fire Nova's TARGET_UNIT_SRC_AREA_ENEMY
// take the characters its owner may attack as well (guardianAreaHumans, guardianSpellDamageHuman).
void guardianFireTick(LocalRealmPet& summon,LocalRealmPlayer& owner,LocalRealmNpc* victim,uint32_t elapsedMs,
                      const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay,LocalRealmPlayer* human=nullptr) {
    auto it=std::find_if(guardianFires.begin(),guardianFires.end(),[&](const GuardianFire& f){return f.guid==summon.guid;});
    if(it==guardianFires.end())return;
    const auto* d=content->spell(summon.summonSpellId);
    if(!d||!d->guardianNovaMax)return;
    const auto emitCast=[&](uint32_t spellId,uint64_t target) {
        LocalCombatEvent cast{0,summon.guid,target,spellId,summon.mapId,summon.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        cast.attackType=LocalCombatAttackType::Magic;cast.spellTypeMask=7;cast.schoolMask=4;emitCombatEvent(cast,players);
    };
    // Fire Shield: AuraEffect::PeriodicTick of the trigger, every 3 s; 13376's
    // CalcValue grows by RealPointsPerLevel from its base level.
    if(it->shield) {
        if(it->shieldMs>elapsedMs)it->shieldMs-=elapsedMs;
        else {
            it->shieldMs=kLocalFireElementalShieldIntervalMs;
            const float levels=float(summon.level>d->guardianShieldBaseLevel?summon.level-d->guardianShieldBaseLevel:0);
            const uint32_t base=d->guardianShieldBase+uint32_t(levels*d->guardianShieldPerLevel);
            const auto targets=guardianAreaEnemies(summon,owner,d->guardianShieldRadius,gameplay);
            const auto humans=guardianAreaHumans(summon,owner,d->guardianShieldRadius,players); // P4 pet PvP
            if(!targets.empty()||!humans.empty())emitCast(kLocalFireElementalShieldSpell,0);
            for(auto* n:targets)guardianSpellDamage(summon,owner,*n,kLocalFireElementalShieldSpell,4u,base,kLocalFireElementalShieldCoefficient,true,players);
            for(auto* h:humans)guardianSpellDamageHuman(summon,owner,*h,kLocalFireElementalShieldSpell,4u,base,kLocalFireElementalShieldCoefficient,true,players);
        }
    }
    if(it->castMs) {
        if(it->castMs>elapsedMs){it->castMs-=elapsedMs;return;}
        it->castMs=0;
        for(auto* n:guardianAreaEnemies(summon,owner,d->guardianNovaRadius,gameplay))
            guardianSpellDamage(summon,owner,*n,kLocalFireElementalNovaSpell,4u,
                d->guardianNovaMin+meleeRoll(d->guardianNovaMax-d->guardianNovaMin),kLocalFireElementalNovaCoefficient,true,players);
        for(auto* h:guardianAreaHumans(summon,owner,d->guardianNovaRadius,players)) // P4 pet PvP
            guardianSpellDamageHuman(summon,owner,*h,kLocalFireElementalNovaSpell,4u,
                d->guardianNovaMin+meleeRoll(d->guardianNovaMax-d->guardianNovaMin),kLocalFireElementalNovaCoefficient,true,players);
    }
    if(!victim&&!human){it->engaged=false;return;}
    if(!it->engaged) {
        it->engaged=true;it->novaMs=5000+meleeRoll(15000);it->blastMs=5000+meleeRoll(15000);
        it->shield=true;it->shieldMs=kLocalFireElementalShieldIntervalMs;
    }
    it->novaMs-=std::min(it->novaMs,elapsedMs);it->blastMs-=std::min(it->blastMs,elapsedMs);
    if(!it->novaMs) {
        it->novaMs=8000+meleeRoll(7000);
        emitCast(kLocalFireElementalNovaSpell,0);
        it->castMs=std::max<uint32_t>(1,d->guardianNovaCastMs);
        return;
    }
    if(!it->blastMs) {
        it->blastMs=4000+meleeRoll(4000);
        if(human) { // P4 pet PvP Fire Blast at the character: its range plus both reaches, in sight
            const auto* petTemplate=localPetTemplate(summon.entry);
            if(localWithinCombatRange(distance2(summon.x,summon.y,summon.z,human->x,human->y,human->z),d->guardianBlastRange,
                   petTemplate?petTemplate->combatReach:kLocalWorldObjectSize,kLocalDefaultCombatReach)&&
               localLineOfSightReadyPlayers(&collision,summon.mapId,summon.x,summon.y,summon.z,human->x,human->y,human->z)) {
                emitCast(kLocalFireElementalBlastSpell,human->guid);
                guardianSpellDamageHuman(summon,owner,*human,kLocalFireElementalBlastSpell,4u,
                    d->guardianBlastMin+meleeRoll(d->guardianBlastMax-d->guardianBlastMin),kLocalFireElementalBlastCoefficient,false,players);
            }
            return;
        }
        const auto* definition=content->npc(victim->entry);
        const auto* petTemplate=localPetTemplate(summon.entry);
        const float squared=distance2(summon.x,summon.y,summon.z,victim->x,victim->y,victim->z);
        if(localWithinCombatRange(squared,d->guardianBlastRange,petTemplate?petTemplate->combatReach:kLocalWorldObjectSize,localCreatureCombatReach(definition))&&
           localLineOfSightReady(&collision,summon.mapId,summon.x,summon.y,summon.z,victim->x,victim->y,victim->z,localCreatureCombatReach(definition))) {
            emitCast(kLocalFireElementalBlastSpell,victim->guid);
            guardianSpellDamage(summon,owner,*victim,kLocalFireElementalBlastSpell,4u,
                d->guardianBlastMin+meleeRoll(d->guardianBlastMax-d->guardianBlastMin),kLocalFireElementalBlastCoefficient,false,players);
        }
    }
}
/// UnitAura::FillTargetMap for a totem's APPLY_AREA_AURA_RAID (SpellAuras.cpp:
/// 2814-2881): the totem is the aura's owner and caster, so its owner is a
/// recipient whatever the grouping (IsInRaidWith compares the owner with
/// itself) and the owner's party otherwise; the distance is 3D from the totem,
/// under the radius plus both combat reaches (IsWithinDistInMap, Object.cpp:
/// 1256-1287); there is no line-of-sight test. A dead recipient takes none.
void addTotemApplications(const LocalRealmPlayer& recipient,LocalAreaAuraApplication* next,size_t& count,
                          const std::vector<LocalRealmPlayer*>& players) {
    if(recipient.dead||!recipient.health)return;
    for(const auto& totem:pets) {
        if(totem.kind!=LocalPetKind::Totem||totem.dead||totem.mapId!=recipient.mapId||totem.instanceId!=recipient.instanceId)continue;
        const auto* owner=localPetOwner(totem,players);
        if(!owner||!friendlyPlayer(*owner,recipient))continue;
        const auto* state=totemAura(totem.guid);
        const auto* d=state?content->spell(state->spellId):nullptr;
        if(!d||d->areaAuraProfile!=kLocalAreaAuraProfileTotem||!state->effectMask)continue;
        // P13 APPLY_AREA_AURA_PARTY: IsInPartyWith (the owner's subgroup) instead of IsInRaidWith.
        if(!(d->areaAuraParty?samePlayerParty(*owner,recipient):samePlayerRaid(*owner,recipient)))continue;
        const float reach=d->areaAuraRadius+localTotemCombatReach(totem.displayId)+kLocalDefaultCombatReach;
        if(!(distance2(totem.x,totem.y,totem.z,recipient.x,recipient.y,recipient.z)<reach*reach))continue;
        if(count>=kLocalMaxAreaAuraApplications)continue;
        next[count++]={state->spellId,recipient.mapId,recipient.instanceId,totem.guid,totem.summonEpoch,state->amount,state->effectMask,true};
    }
}
/// Aura::UpdateTargetMap's new-target checks (SpellAuras.cpp:608-640) of a
/// totem's application against the recipient's own auras, in the reference's
/// order: Unit::IsHighestExclusiveAura(aura, true) - an EXCLUSIVE_HIGHEST
/// group-mate the application outweighs is removed as it is met, a stronger
/// one refuses it (Unit.cpp:4311-4348) - then Aura::CanStackWith against what
/// is left. Returns whether the application stays; `removed` reports a
/// removed stat aura.
bool totemApplicationFits(LocalRealmPlayer& recipient,const LocalAreaAuraApplication& application,bool& removed) {
    const auto& c=*content;
    const auto* fresh=c.spell(application.spellId);
    if(!fresh)return false;
    unsigned effects=0;for(unsigned k=0;k<3;++k)effects+=(application.effectMask>>k)&1u;
    const auto first=[](const LocalSpellDefinition& s){return s.firstRankSpell?s.firstRankSpell:s.id;};
    for(size_t i=0;i<recipient.statAuras.size();) {
        const auto& a=recipient.statAuras[i];
        const auto* old=a.remainingMs?c.spell(a.spellId):nullptr;
        if(!old||localSpellGroupStackRule(first(*fresh),first(*old))!=LocalSpellGroupStackRule::ExclusiveHighest){++i;continue;}
        const int64_t mine=application.amount,theirs=localStatAuraExclusiveAmount(recipient,c,*old,&a);
        int64_t diff=mine-theirs;
        if(!diff)diff=int64_t(effects)-int64_t(localAuraEffectCount(*old));
        if(diff<0)return false;
        if(diff>0) {
            LOG_INFO("[LOCAL_TOTEM] recipient=",recipient.guid," totem=",application.emitterGuid," action=outweigh aura=",a.spellId,
                " amount=",theirs," by=",application.spellId," amount=",mine);
            recipient.statAuras.erase(recipient.statAuras.begin()+std::ptrdiff_t(i));removed=true;continue;
        }
        ++i;
    }
    for(const auto& a:recipient.statAuras) {
        const auto* old=a.remainingMs?c.spell(a.spellId):nullptr;
        if(old&&!localAuraCanStackWith(c,*fresh,application.emitterGuid,*old,a.casterGuid?a.casterGuid:recipient.guid))return false;
    }
    return true;
}

/// 3.83 Spell::EffectDestroyAllTotems (SpellEffects.cpp:5269-5296), Totemic
/// Recall: for every totem slot of the caster, fire through air, the totem's
/// summon spell adds its ManaCost and CalculatePct(GetCreateMana(),
/// ManaCostPercentage) - the base cost, before any modifier - and the totem is
/// unsummoned; ApplyPct(mana, the effect's value) and, if anything is left,
/// the caster casts 39104 on itself with that amount: Spell::EffectEnergize
/// gives it whole to a living caster whose mana is its power
/// (Unit::EnergizeBySpell: ModifyPower, half of it forwarded as threat).
void recallTotems(LocalRealmPlayer& owner,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
    const auto& c=*content;
    int32_t mana=0;
    bool recalled=false;
    for(uint8_t slot=1;slot<=kLocalTotemSlots;++slot) {
        auto* totem=totemInSlot(owner.guid,slot);
        if(!totem)continue;
        if(const auto* summon=c.spell(totem->summonSpellId)) {
            mana+=int32_t(std::min<uint32_t>(summon->mana,1000000));
            mana+=int32_t(float(localBaseMana(owner))*float(std::min<uint32_t>(summon->manaPercent,100))/100.0f);
        }
        retirePet(totem->guid,"recalled",players);recalled=true;
    }
    if(recalled)reconcileAreaAuras(players);
    const auto pct=int32_t(localSpellEffectModifiers(owner,c,d,float(d.totemRecallPct),d.totemRecallSlot));
    mana=int32_t(float(mana)*float(pct)/100.0f);
    LOG_INFO("[LOCAL_TOTEM] owner=",owner.guid," action=recall spell=",d.id," pct=",pct," mana=",mana);
    if(mana<=0||owner.dead||!owner.health||owner.resourceType!=LocalResourceType::Mana||!owner.maxMana)return;
    const auto before=owner.mana;
    owner.mana=uint32_t(std::min<uint64_t>(owner.maxMana,uint64_t(owner.mana)+uint64_t(mana)));
    energizeLog(owner.guid,owner,kLocalTotemicRecallEnergizeSpell,uint32_t(mana),owner.mana-before,true,players); // P20 LAN272 SMSG_SPELLENERGIZELOG
    forwardThreatForAssisting(owner.guid,owner.guid,uint64_t(mana)*1000/2,owner.mapId,owner.instanceId,players);
    LOG_INFO("[LOCAL_ENERGIZE] player=",owner.guid," spell=",kLocalTotemicRecallEnergizeSpell," gain=",mana);
}
/// 3.83 the totems' SPELL_AURA_MOD_POWER_REGEN on POWER_MANA (Mana Spring):
/// Player::UpdateManaRegen puts it in the flat regeneration of both casting
/// states, so it runs like a stat aura's mana per five - for a living
/// character whose mana it is (a druid's hidden pool in form) - with its
/// sub-5000 remainder kept per recipient while any counts.
struct TotemManaRegen { uint64_t guid=0; uint32_t remainder=0; };
std::vector<TotemManaRegen> totemManaRegen;
void creditTotemManaRegen(const std::vector<LocalRealmPlayer*>& players,uint32_t elapsedMs) {
    std::erase_if(totemManaRegen,[&](const TotemManaRegen& s) {
        return std::none_of(players.begin(),players.end(),[&](const LocalRealmPlayer* p){return p&&p->guid==s.guid;});
    });
    if(!elapsedMs)return;
    for(auto* p:players) {
        if(!p)continue;
        const auto found=std::find_if(totemManaRegen.begin(),totemManaRegen.end(),[&](const TotemManaRegen& s){return s.guid==p->guid;});
        const bool hiddenMana=p->classId==11&&p->formSpellId&&p->resourceType!=LocalResourceType::Mana;
        const uint32_t amount=p->dead||!p->health||(p->resourceType!=LocalResourceType::Mana&&!hiddenMana)?0u:localAreaManaPer5(*p,*content);
        if(!amount){if(found!=totemManaRegen.end())totemManaRegen.erase(found);continue;}
        auto& state=found!=totemManaRegen.end()?*found:totemManaRegen.emplace_back(TotemManaRegen{p->guid,0});
        auto& mana=hiddenMana?p->druidMana:p->mana;
        const auto capacity=localManaCapacity(*p);
        const uint64_t credit=uint64_t(amount)*elapsedMs+state.remainder;
        mana=uint32_t(std::min(uint64_t(capacity),uint64_t(mana)+credit/5000));
        state.remainder=mana==capacity?0:uint32_t(credit%5000);
    }
}

/// P13 a totem application's SPELL_AURA_PERIODIC_ENERGIZE (Enamored Water Spirit's Mana Spring 24853): each
/// recipient's aura has its own AuraEffect::m_periodicTimer from its application (Aura::UpdateTargetMap adds a fresh
/// aura when the recipient comes back in range), one tick per amplitude. HandlePeriodicEnergizeAuraTick: nothing for a
/// character without mana as its active power (no SPELL_ATTR7_ONLY_IN_SPELLBOOK_UNTIL_LEARNED), a dead one, or - the
/// aura IsPermanent - one at full mana; ModifyPower's gain, half of it forwarded for assisting the totem (the caster).
struct TotemPeriodicTick { uint64_t recipient=0,totem=0,generation=0; uint32_t spellId=0; int64_t timerMs=0; };
std::vector<TotemPeriodicTick> totemPeriodicTicks;
void creditTotemPeriodicEnergize(const std::vector<LocalRealmPlayer*>& players,uint32_t elapsedMs) {
    const auto periodic=[&](const LocalAreaAuraApplication& a)->const LocalSpellDefinition*{
        const auto* d=localPetGuid(a.emitterGuid)?content->spell(a.spellId):nullptr;
        return d&&d->areaAuraProfile==kLocalAreaAuraProfileTotem&&d->areaAuraPeriodicMs&&(a.effectMask&1u)&&d->areaAuraTypes[0]==24/* SPELL_AURA_PERIODIC_ENERGIZE */?d:nullptr;};
    std::erase_if(totemPeriodicTicks,[&](const TotemPeriodicTick& t){
        const auto* p=player(t.recipient,players);
        return !p||std::none_of(p->areaAuras.begin(),p->areaAuras.end(),[&](const LocalAreaAuraApplication& a){
            return a.emitterGuid==t.totem&&a.emitterGeneration==t.generation&&a.spellId==t.spellId&&periodic(a);});});
    for(auto* p:players) {
        if(!p)continue;
        for(const auto& a:p->areaAuras) {
            const auto* d=periodic(a);
            if(!d||a.mapId!=p->mapId||a.instanceId!=p->instanceId)continue;
            auto it=std::find_if(totemPeriodicTicks.begin(),totemPeriodicTicks.end(),[&](const TotemPeriodicTick& t){
                return t.recipient==p->guid&&t.totem==a.emitterGuid&&t.generation==a.emitterGeneration&&t.spellId==a.spellId;});
            if(it==totemPeriodicTicks.end()){totemPeriodicTicks.push_back({p->guid,a.emitterGuid,a.emitterGeneration,a.spellId,int64_t(d->areaAuraPeriodicMs)});continue;}
            it->timerMs-=int64_t(elapsedMs);
            unsigned ticks=0;
            while(it->timerMs<=0&&ticks<kLocalMaxTotemPulsesPerUpdate){it->timerMs+=d->areaAuraPeriodicMs;++ticks;}
            if(it->timerMs<=0)it->timerMs=d->areaAuraPeriodicMs;
            for(unsigned k=0;k<ticks;++k) {
                if(p->dead||!p->health||p->resourceType!=LocalResourceType::Mana||!p->maxMana||p->mana>=p->maxMana)break;
                const auto before=p->mana;
                p->mana=uint32_t(std::min<uint64_t>(p->maxMana,uint64_t(p->mana)+a.amount));
                forwardThreatForAssisting(p->guid,a.emitterGuid,uint64_t(p->mana-before)*1000/2,p->mapId,p->instanceId,players);
                LOG_INFO("[LOCAL_TOTEM] recipient=",p->guid," totem=",a.emitterGuid," action=periodic-energize spell=",a.spellId," gain=",p->mana-before);
            }
        }
    }
}

/// 3.86 the carrier aura's AuraEffect::Update (SpellAuraEffects.cpp:926-956)
/// on a pulse totem that Totem::Update kept (Totem.cpp:34-53 unsummons an
/// expired totem before its auras update, so it never pulses at its last
/// moment): every amplitude that elapsed is one tick - several in one long
/// update. Returns the number of casts now due.
unsigned advanceTotemPulse(uint64_t guid,uint32_t elapsedMs) {
    auto* pulse=totemPulseState(guid);
    if(!pulse||!pulse->amplitudeMs)return 0;
    pulse->timerMs-=int64_t(elapsedMs);
    unsigned due=0;
    while(pulse->timerMs<=0&&due<kLocalMaxTotemPulsesPerUpdate){pulse->timerMs+=pulse->amplitudeMs;++due;}
    if(pulse->timerMs<=0)pulse->timerMs=pulse->amplitudeMs;
    return due;
}
/// 3.86 Unit::MagicSpellHitResult with a totem as the caster (Unit.cpp:
/// 3489-3575): the level difference between the creature (its
/// getLevelForTarget, a world boss three above) and the totem, 11 per level
/// against a creature; SPELLMOD_RESIST_MISS_CHANCE through the totem's spell
/// mod owner; then "Totems should inherit casters ratings": the owner's
/// m_modSpellHitChance - its spell hit rating and SPELL_AURA_MOD_SPELL_HIT_CHANCE
/// - in hundredths; one draw 1..10000; a binary spell's resistance at the
/// totem's level.
LocalMeleeOutcome totemSpellHitOutcome(const LocalRealmPet& totem,const LocalRealmPlayer& owner,const LocalRealmNpc& target,const LocalSpellDefinition& d) {
    if(d.sourceAlwaysHit)return LocalMeleeOutcome::Hit;
    const int32_t difference=int32_t(localNpcLevelForTarget(target,totem.level))-int32_t(totem.level);
    int32_t hitPercent=difference<3?96-difference:94-(difference-2)*11;
    hitPercent+=localTalentCastModifier(owner,*content,d,16,false);
    const int32_t rating=int32_t(localSpellHitRatingPercent(owner,*content)*100.f)+npcViewSpellHitPercent(owner)*100;
    const uint32_t miss=uint32_t(10000-std::clamp(hitPercent*100+rating,100,10000));
    float binaryAverage=0.f;
    if(localBinaryResistApplies(d.schoolMask,true,d.sourceNoCastLog,d.sourceBinary))
        if(const auto* definition=content->npc(target.entry))
            binaryAverage=localAverageResist(uint32_t(std::max<int64_t>(0,int64_t(localResistanceForMask(definition->resistances,d.schoolMask))+npcBuffResistance(target,d.schoolMask))),
                                             totem.level,target.level,true);
    return localMagicHitOutcome(miss,binaryAverage,meleeRoll()+1);
}
/// 3.86 Unit::SpellDoneCritChance of a totem: a creature with a spell mod
/// owner, so m_baseSpellCritChance (5) and no player field; then
/// Player::ApplySpellMod(SPELLMOD_CRITICAL_CHANCE) of the owner - the
/// percentage on the base, the flat amount beside it. A totem carries no
/// critical aura and no creature's taken term is admitted.
bool totemSpellCritical(const LocalRealmPlayer& owner,const LocalSpellDefinition& d) {
    if(!localDirectMagicCritEligible(d))return false;
    const float chance=5.f+5.f*float(localTalentCastModifier(owner,*content,d,7,true))/100.f+float(localTalentCastModifier(owner,*content,d,7,false));
    return std::isfinite(chance)&&chance>0&&meleeRoll()<std::clamp(chance,0.f,100.f)*100;
}
/// 3.86 Unit::DealDamage of a totem's spell at a creature: the owner's
/// creature views' MOD_DAMAGE_PERCENT_DONE (its SpellPctDamageModsDone), the
/// partial resistance at the totem's level, the creature's taken modifiers
/// and absorbs; the loot tag and the damage requirement (a creature a player
/// controls lowers it, but damagedByPlayer stays false: Unit.cpp:1201-1219),
/// the DAMAGED rows and DamageTaken with the totem as the attacker; the
/// threat on the totem (ThreatManager::CalculateModifiedThreat: spell_threat's
/// pctMod and SPELLMOD_THREAT through the owner, no aura on the totem); the
/// kill credited to the owner (Unit::Kill: GetCharmerOrOwnerPlayer).
void damageNpcByTotem(LocalRealmNpc& n,LocalRealmPet& totem,LocalRealmPlayer& owner,const LocalSpellDefinition& d,uint32_t damage,
                      LocalMeleeOutcome outcome,const std::vector<LocalRealmPlayer*>& players) {
    lastHitDamage=0;
    if(n.dead)return;
    const auto* def=content->npc(n.entry);if(!def)return;
    const uint8_t school=uint8_t(d.schoolMask?d.schoolMask&127u:1u);
    if(const auto mods=localPlayerViewModifiers(owner,school);mods.damageDonePct)
        damage=uint32_t(std::clamp<int64_t>(int64_t(float(damage)*(1.f+float(std::max(-99,mods.damageDonePct))/100.f)),0,1000000));
    if(localOutcomeNullifiesDamage(outcome))damage=0;
    uint32_t resisted=0;
    if(damage&&localPartialResistApplies(d.schoolMask,true,d.sourceNoCastLog,d.sourceBinary)) {
        const auto average=localAverageResist(uint32_t(std::max<int64_t>(0,int64_t(localResistanceForMask(def->resistances,d.schoolMask))+npcBuffResistance(n,d.schoolMask))),
                                              totem.level,n.level,false);
        resisted=localResistedAmount(damage,localPartialResistBucket(average,float(meleeRoll())/10000.f));
        damage-=resisted;
        if(resisted&&!damage)outcome=LocalMeleeOutcome::Resist;
    }
    const bool reached=!localOutcomeNullifiesDamage(outcome)||(outcome==LocalMeleeOutcome::Resist&&resisted);
    if(reached)breakNpcControlsOnDamage(n,d.id,&d,true,damage);
    damage=npcDamageTaken(n,damage,school,false,localSpellMechanicMask(d));
    uint32_t absorbed=0;
    if(!localOutcomeNullifiesDamage(outcome))damage=npcAbsorbDamage(n,damage,school,absorbed,0,owner.guid,d.id); // P14 the share's attacker: the owner (Unit::Kill's GetCharmerOrOwnerPlayer)
    npcAbsorbSpentCastsFlush(players); // 4.1461 AfterEffectAbsorb's cast (mechanism kind 4)
    npcSplitDamageFlush(players); // P14 SPLIT_DAMAGE_PCT's share at the aura's caster
    lastHitDamage=damage;
    npcTakenHitProc(n,npcTakenHitFlag(&d,false,false),outcome,false);
    if(reached) {
        if(damage&&!n.lootOwner)n.lootOwner=owner.guid;
        npcLowerPlayerDamageReq(n,damage,false);
        smartFireEvents(n,kLocalSmartEventDamaged,totem.guid,players,damage);
        npcProcBuffs(n,0x20000u|(damage?0x100000u:0u),nullptr,players);
        if(n.dead)return;
        creatureAIDamageTaken(n,totem.guid,damage,players);
        if(n.dead)return;
        if(n.npcInvincibleHp&&n.health>n.npcInvincibleHp&&damage>=n.health-n.npcInvincibleHp)damage=n.health-n.npcInvincibleHp;
    }
    if(!d.sourceNoThreat) {
        const uint64_t threat=localSpellThreatPct(&d,uint64_t(damage)*1000)*uint64_t(std::max(0,100+localTalentCastModifier(owner,*content,d,2,true)))/100;
        addThreat(n,totem.guid,std::max<uint64_t>(1,threat));
    }
    selectThreatTarget(n,players);
    auto effective=std::min(damage,n.health);
    if(damage>=n.health){if(!kill(n,owner,players,totem.guid,totem.level,damage))effective=0;}
    else {n.health-=damage;recordPvpUnitDamage(owner,totem.guid,n.guid,n.mapId,n.instanceId,damage);}
    LocalCombatEvent event{0,totem.guid,n.guid,d.id,n.mapId,n.instanceId,damage+resisted+absorbed,effective,absorbed,LocalCombatEventKind::SpellDamage,n.dead};
    event.outcome=outcome;event.resisted=resisted;event.attackType=LocalCombatAttackType::Magic;
    event.schoolMask=d.schoolMask;event.spellFamily=d.spellFamily;event.spellFamilyFlags=d.spellFamilyFlags;
    event.spellTypeMask=localOutcomeNullifiesDamage(outcome)?4:1;
    emitCombatEvent(event,players);
    // CreatureAI::SpellHit with the totem as the caster (Spell::DoAllEffectOnTarget).
    if(reached&&!n.dead)smartFireEvents(n,kLocalSmartEventSpellHit,totem.guid,players,d.id,d.schoolMask);
}
/// 3.86 one tick of a pulse totem: HandlePeriodicTriggerSpellAuraTick casts
/// the child from the totem, triggered, the totem its original caster.
///   - the targets (Spell::SelectImplicitAreaTargets around the totem): the
///     creatures its owner may attack (the totem wears the owner's faction),
///     not immune to area effects, of the spell's creature types, within the
///     radius plus the creature's combat reach by the exact 3D distance from
///     the totem (WorldObjectSpellAreaTargetCheck: a caster a player
///     controls), in the totem's line of sight (Spell::CheckEffectTarget);
///   - each target's own hit result (Spell::AddUnitTarget: the template
///     immunity, then totemSpellHitOutcome);
///   - the initial threat (Spell::HandleThreatSpells): SpellLevel, or the
///     spell_threat row, divided among the targets, nothing for a missed one,
///     on the totem without modifiers;
///   - Spell::EffectSchoolDMG: CalcValue and the effect modifiers of the owner
///     (the totem's level equals it), SpellDamageBonusDone forwarded to the
///     owner (Unit.cpp:8775-8781) with SPELLMOD_DAMAGE, the totem's critical,
///     and no ten-target division (Spell.cpp:8440-8447 reserves it to a
///     player caster);
///   - or the snare: the aura on every target it hit, its duration through the
///     owner's SPELLMOD_DURATION, stacking by the same rules as the owner's
///     own snares. The application names the owner, whose presence the
///     creature's snare list checks (the reference's aura outlives its
///     totem, not its owner's departure - a documented simplification).
/// 4.812 a shaman talent's chance (Storm, Earth and Fire's EFFECT1, Earthen Power's DUMMY base amount).
uint8_t earthbindTalentChance(const LocalRealmPlayer& owner,bool earthen) const {
    if(owner.classId!=7||!validLocalTalents(owner))return 0;
    for(auto [tid,rank]:owner.talents)if(const auto* s=localTalentSpell(*content,tid,rank);s&&s->passive&&s->unsupportedReason.empty()&&
        (earthen?s->passiveEarthenPowerChance:s->passiveEarthgrabChance)&&localTalentPrerequisitesReady(owner,*content,*s))
        return earthen?s->passiveEarthenPowerChance:s->passiveEarthgrabChance;
    return 0;
}
/// 4.812 spell_sha_earthbind_totem's Apply: with Storm, Earth and Fire the new Earthbind Totem (its carrier 6474) casts
/// Earthgrab (64695) at EFFECT1's chance - MOD_ROOT for 5 s on the enemies within 10 yards of it (TARGET_SRC_CASTER /
/// TARGET_UNIT_SRC_AREA_ENEMY, their reach and its line of sight), each with the totem's magic hit roll; a creature
/// immune to MECHANIC_ROOT keeps moving.
void earthgrab(const LocalRealmPlayer& owner,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay) {
    if(d.totemPulseAura!=6474||pets.empty())return;
    const auto& totem=pets.back();
    const auto* pulse=d.totemPulseSpell?content->spell(d.totemPulseSpell):nullptr;
    if(totem.kind!=LocalPetKind::Totem||totem.ownerGuid!=owner.guid||totem.dead||!pulse)return;
    const uint8_t chance=earthbindTalentChance(owner,false);
    if(!chance||meleeRoll(99)>=chance)return;
    (void)players;
    for(auto& n:npcs) {
        if(n.dead||!n.health||n.transportEntry||n.mapId!=totem.mapId||n.instanceId!=totem.instanceId||!gameplay.canAttack(owner,n))continue;
        const auto* definition=content->npc(n.entry);
        if(definition&&definition->immuneAoE)continue;
        const float reach=localCreatureCombatReach(definition);
        const float range=10.f+reach;
        const float dist=distance2(totem.x,totem.y,totem.z,n.x,n.y,n.z);
        if(!std::isfinite(dist)||dist>range*range)continue;
        if(!localLineOfSightReady(&collision,totem.mapId,totem.x,totem.y,totem.z,n.x,n.y,n.z,reach))continue;
        if(definition&&((definition->immuneMechanicsMask>>7)&1u))continue;
        if(localOutcomeNullifiesDamage(totemSpellHitOutcome(totem,owner,n,*pulse)))continue;
        std::erase_if(n.controls,[](const LocalNpcControl& a){return a.spellId==64695;});
        if(n.controls.size()<kLocalMaxNpcControls)n.controls.push_back({64695,5000,owner.guid,owner.positionRevision,uint8_t(LocalNpcControlKind::Root)});
    }
}
/// 4.812 spell_sha_earthbind_totem's HandleEffectPeriodic: with Earthen Power every pulse of the carrier rolls the talent's
/// chance to cast 59566 - DISPEL_MECHANIC of MECHANIC_SNARE on the friendly characters within 10 yards of the totem
/// (TARGET_UNIT_SRC_AREA_ALLY, EarthenPowerTargetSelector: those with a snare).
void earthenPower(const LocalRealmPet& totem,const LocalRealmPlayer& owner,const std::vector<LocalRealmPlayer*>& players) {
    const uint8_t chance=earthbindTalentChance(owner,true);
    if(!chance||meleeRoll(99)>=chance)return;
    for(auto* p:players) {
        if(!p||p->dead||!p->health||p->mapId!=totem.mapId||p->instanceId!=totem.instanceId||!friendlyPlayer(owner,*p))continue;
        const float range=10.f+kLocalDefaultCombatReach;
        const auto dist=distance2(totem.x,totem.y,totem.z,p->x,p->y,p->z);
        if(!std::isfinite(dist)||dist>range*range)continue;
        if(!localLineOfSightReadyPlayers(collision.inert()?nullptr:&collision,totem.mapId,totem.x,totem.y,totem.z,p->x,p->y,p->z))continue;
        if(const auto removed=npcPurgeMechanics(*p,1u<<11,0))
            LOG_INFO("[LOCAL_TOTEM] totem=",totem.guid," action=earthen-power player=",p->guid," removed=",removed);
    }
}
void totemPulse(uint64_t guid,const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay) {
    auto* totem=pet(guid);
    const auto* state=totemPulseState(guid);
    if(!totem||!state||totem->dead||!totem->health||totem->kind!=LocalPetKind::Totem)return;
    auto* owner=localPetOwner(*totem,players);
    const auto& c=*content;
    const auto* d=c.spell(state->spellId);
    if(!owner||owner->dead||!d||!d->unsupportedReason.empty())return;
    if(d->totemHealSpell){totemHealPulse(*totem,*owner,*d,state->carrierId,players);return;} // 3.87
    if(d->totemDispelMechanicMask||d->totemDispelSpell){totemDispelPulse(*totem,*owner,*d,players);return;} // 3.89
    if(d->totemManaTidePct){totemManaTidePulse(*totem,*owner,*d,players);return;} // 4.337
    if(state->carrierId==6474)earthenPower(*totem,*owner,players); // 4.812
    if(d->areaKind!=1||!(d->damage||d->snarePercent||d->totemThreat))return;
    std::vector<LocalRealmNpc*> targets;
    for(auto& candidate:npcs) {
        if(candidate.dead||!candidate.health||candidate.mapId!=totem->mapId||candidate.instanceId!=totem->instanceId||!gameplay.canAttack(*owner,candidate))continue;
        const auto* definition=c.npc(candidate.entry);
        if(definition&&definition->immuneAoE)continue;
        if(!localSpellCreatureTypeAllowed(*d,localNpcCreatureType(candidate.entry)))continue;
        const float reach=localCreatureCombatReach(definition);
        const float range=d->areaRadius+reach;
        const float dist=distance2(totem->x,totem->y,totem->z,candidate.x,candidate.y,candidate.z);
        if(!std::isfinite(dist)||dist>range*range)continue;
        if(!localLineOfSightReady(&collision,totem->mapId,totem->x,totem->y,totem->z,candidate.x,candidate.y,candidate.z,reach))continue;
        targets.push_back(&candidate);
    }
    std::sort(targets.begin(),targets.end(),[](const auto* a,const auto* b){return a->guid<b->guid;});
    LocalCombatEvent cast{0,totem->guid,0,d->id,totem->mapId,totem->instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    cast.attackType=LocalCombatAttackType::Magic;cast.spellTypeMask=7;emitCombatEvent(cast,players);
    std::vector<LocalMeleeOutcome> outcomes(targets.size(),LocalMeleeOutcome::Hit);
    for(size_t i=0;i<targets.size();++i) {
        const auto* definition=c.npc(targets[i]->entry);
        outcomes[i]=definition&&localNpcImmuneToSpell(*definition,*targets[i],*d,false)?LocalMeleeOutcome::Immune:
            totemSpellHitOutcome(*totem,*owner,*targets[i],*d);
    }
    if(const float initial=localSpellInitialThreat(*d,0.f);initial>0.f&&std::isfinite(initial)&&!targets.empty()) {
        const uint64_t share=uint64_t(std::min(1.0e9,double(initial)*1000.0))/targets.size();
        for(size_t i=0;i<targets.size();++i)if(!targets[i]->dead&&!localOutcomeNullifiesDamage(outcomes[i]))
            {addThreat(*targets[i],totem->guid,share);selectThreatTarget(*targets[i],players);}
    }
    const uint32_t snareMs=d->snarePercent?localSpellDuration(*owner,c,*d):0;
    for(size_t i=0;i<targets.size();++i) {
        auto& target=*targets[i];
        if(target.dead)continue;
        if(localOutcomeNullifiesDamage(outcomes[i])){damageNpcByTotem(target,*totem,*owner,*d,0,outcomes[i],players);continue;}
        // Spell::DoSpellHitOnUnit: the hit removes the creature's HITBYSPELL auras.
        npcInterruptBuffs(target,kLocalAuraInterruptHitBySpell);
        // Spell::EffectThreat: ThreatManager::AddThreat of the totem.
        if(d->totemThreat){addThreat(target,totem->guid,uint64_t(d->totemThreat)*1000);selectThreatTarget(target,players);continue;}
        if(d->damage) {
            const uint32_t base=localSpellEffectAmountAfterTalents(*owner,c,*d,spellAmount(*owner,*d,false),false);
            const uint32_t amount=localSpellAmountAfterTalents(*owner,c,*d,localSpellAmountWithBonus(*owner,c,*d,base,false,false,0,localSpellDamageVersus(*owner,c,*d,target.entry)),false);
            const bool critical=totemSpellCritical(*owner,*d);
            damageNpcByTotem(target,*totem,*owner,*d,critical?localMagicCriticalAmount(amount):amount,
                             critical?LocalMeleeOutcome::Critical:outcomes[i],players);
            continue;
        }
        const auto* definition=c.npc(target.entry);
        const uint8_t stripped=definition?localNpcStrippedEffects(localNpcImmunitySet(*definition,target),*d):0;
        if(target.transportEntry||!snareMs||(stripped&(1u<<d->areaSnareSlot)))continue;
        // Aura::CanStackWith against the creature's snares: the owner's own
        // application of the spell is refreshed, the first it cannot stack
        // with is replaced, and every other it cannot stack with goes
        // (Unit::_RemoveNoStackAurasDueToAura).
        size_t slot=target.snares.size();
        for(size_t k=0;k<target.snares.size();++k) {
            if(target.snares[k].spellId==d->id&&target.snares[k].casterGuid==owner->guid){slot=k;break;}
            const auto* old=c.spell(target.snares[k].spellId);
            if(slot==target.snares.size()&&old&&!localAuraCanStackWith(c,*d,owner->guid,*old,target.snares[k].casterGuid))slot=k;
        }
        if(slot==target.snares.size()&&target.snares.size()>=kLocalMaxNpcSnares){LOG_WARNING("[LOCAL_TOTEM] snares full npc=",target.guid," spell=",d->id);continue;}
        const LocalNpcSnare applied{d->id,snareMs,owner->guid,d->snarePercent,owner->positionRevision};
        if(slot<target.snares.size())target.snares[slot]=applied;else{slot=target.snares.size();target.snares.push_back(applied);}
        for(size_t k=target.snares.size();k-- >0;) {
            if(k==slot)continue;
            const auto* old=c.spell(target.snares[k].spellId);
            if(!old||localAuraCanStackWith(c,*d,owner->guid,*old,target.snares[k].casterGuid))continue;
            target.snares.erase(target.snares.begin()+std::ptrdiff_t(k));
            if(k<slot)--slot;
        }
        sweepCharacterAuras(*owner,target,*d,false,true,true);
        LOG_INFO("[LOCAL_TOTEM] totem=",totem->guid," action=snare spell=",d->id," npc=",target.guid," pct=",unsigned(d->snarePercent)," durationMs=",snareMs);
    }
    LocalCombatEvent finish{0,totem->guid,0,d->id,totem->mapId,totem->instanceId,0,0,0,LocalCombatEventKind::SpellFinish};
    finish.attackType=LocalCombatAttackType::Magic;finish.spellTypeMask=7;emitCombatEvent(finish,players);
}

/// 3.87 TARGET_UNIT_CASTER_AREA_PARTY / 3.89 TARGET_UNIT_SRC_AREA_PARTY of a
/// totem's pulse `d` (the source is the totem): the owner and its party,
/// alive, within the radius plus their combat reach by the exact 3D distance
/// from the totem, in its line of sight unless the pulse carries
/// SPELL_ATTR2_IGNORE_LINE_OF_SIGHT (Spell::CheckEffectTarget); in guid order.
std::vector<LocalRealmPlayer*> totemPartyTargets(const LocalRealmPet& totem,const LocalRealmPlayer& owner,const LocalSpellDefinition& d,
                                                 const std::vector<LocalRealmPlayer*>& players) {
    const float radius=d.areaRadius;
    std::vector<LocalRealmPlayer*> targets;
    for(auto* p:players) {
        if(!p||p->dead||!p->health||p->mapId!=totem.mapId||p->instanceId!=totem.instanceId)continue;
        if(!friendlyPlayer(owner,*p)||!samePlayerParty(owner,*p))continue;
        const float range=radius+kLocalDefaultCombatReach;
        const auto dist=distance2(totem.x,totem.y,totem.z,p->x,p->y,p->z);
        if(!std::isfinite(dist)||dist>range*range)continue;
        if(!d.sourceIgnoreLineOfSight&&
           !localLineOfSightReadyPlayers(collision.inert()?nullptr:&collision,totem.mapId,totem.x,totem.y,totem.z,p->x,p->y,p->z))continue;
        targets.push_back(p);
    }
    std::sort(targets.begin(),targets.end(),[](const auto* a,const auto* b){return a->guid<b->guid;});
    return targets;
}
/// Spell::HandleThreatSpells of a positive cast from the totem: its initial
/// threat split over its targets and forwarded for the totem to the
/// creatures fighting each (ThreatManager::ForwardThreatForAssistingMe).
void totemForwardInitialThreat(const LocalRealmPet& totem,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& targets,
                               const std::vector<LocalRealmPlayer*>& players) {
    const float initial=localSpellInitialThreat(d,0.f);
    if(!(initial>0.f)||!std::isfinite(initial)||targets.empty())return;
    const uint64_t share=localSpellThreatPct(&d,uint64_t(std::min(1.0e9,double(initial)*1000.0)))/targets.size();
    for(auto* p:targets)forwardThreatForAssisting(p->guid,totem.guid,share,totem.mapId,totem.instanceId,players);
}

/// 3.89 one tick of Tremor or Cleansing Totem: the pulse from the totem at
/// the owner's party around it (totemPartyTargets), its own initial threat
/// (SpellLevel 18 / 38 over its targets) forwarded for the totem, then per
/// target
///   - Tremor Totem Effect: Spell::EffectDispelMechanic for charm, fear and
///     sleep - every aura of the character whose GetAllEffectsMechanicMask
///     meets one goes (npcPurgeMechanics: a control's diminishing window
///     starts, the removal links follow);
///   - Cleansing Totem Pulse: spell_sha_cleansing_totem_pulse's triggered
///     52025 from the totem at the target - Spell::EffectDispel's draws, one
///     poison and one disease (dispelPlayerAuras), whatever the target holds
///     (a triggered cast skips SPELL_FAILED_NOTHING_TO_DISPEL) - and that
///     cast's own initial threat (SpellLevel 38 at its one target).
/// The dispels' "put in combat" forwards 0 threat, which adds nothing here.
void totemDispelPulse(LocalRealmPet& totem,LocalRealmPlayer& owner,const LocalSpellDefinition& d,
                      const std::vector<LocalRealmPlayer*>& players) {
    const auto& c=*content;
    const auto* effect=d.totemDispelSpell?c.spell(d.totemDispelSpell):nullptr;
    if(d.areaKind!=2||!(d.areaRadius>0)||(d.totemDispelSpell&&!effect))return;
    const auto targets=totemPartyTargets(totem,owner,d,players);
    LocalCombatEvent cast{0,totem.guid,0,d.id,totem.mapId,totem.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    cast.positiveSpell=true;cast.attackType=LocalCombatAttackType::Magic;cast.spellTypeMask=7;emitCombatEvent(cast,players);
    totemForwardInitialThreat(totem,d,targets,players);
    for(auto* p:targets) {
        if(d.totemDispelMechanicMask) {
            if(const auto removed=npcPurgeMechanics(*p,d.totemDispelMechanicMask,0))
                LOG_INFO("[LOCAL_TOTEM] totem=",totem.guid," action=dispel-mechanic spell=",d.id," player=",p->guid," removed=",removed);
            continue;
        }
        LocalCombatEvent hit{0,totem.guid,p->guid,effect->id,totem.mapId,totem.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
        hit.positiveSpell=true;hit.attackType=LocalCombatAttackType::Magic;hit.spellTypeMask=7;emitCombatEvent(hit,players);
        totemForwardInitialThreat(totem,*effect,{p},players);
        dispelPlayerAuras(owner,*p,*effect);
    }
    LocalCombatEvent finish{0,totem.guid,0,d.id,totem.mapId,totem.instanceId,0,0,0,LocalCombatEventKind::SpellFinish};
    finish.positiveSpell=true;finish.attackType=LocalCombatAttackType::Magic;finish.spellTypeMask=7;emitCombatEvent(finish,players);
}

/// 3.87 one tick of Healing Stream Totem: the carrier casts the dummy from the
/// totem (TARGET_UNIT_CASTER_AREA_PARTY: the owner and its party, alive, the
/// radius plus their combat reach by the exact 3D distance from the totem -
/// 3.89: regardless of line of sight, the corrected SPELL_ATTR2_IGNORE_LINE_-
/// OF_SIGHT), and spell_sha_healing_stream_totem's
/// OnEffectHitTarget heals each (spell_shaman.cpp:849-873):
///   - the dummy's value, CalcValue through the owner's effect modifiers;
///   - owner->SpellHealingBonusDone(target, the carrier) - the carrier is a
///     MAGIC spell without a spell_bonus_data row and a bonus multiplier of 0,
///     so its DoneTotal is nothing, its SPELLMOD_DAMAGE still counts;
///   - Restorative Totems (4.617) and Glyph of Healing Stream Totem
///     (+20 %, AddPct);
///   - target->SpellHealingBonusTaken;
///   - CastCustomSpell(52042) with that value, the totem the original caster:
///     Spell::EffectHeal's SpellHealingBonusDone forwarded to the owner
///     (Unit.cpp:9502-9505; the 0.0827 spell_bonus_data row, SpellLevel 1 at
///     MaxLevel 0 without a level penalty), no critical (DmgClass NONE), the
///     taken modifiers again, and no threat forwarded - 52042 carries
///     SPELL_ATTR1_NO_THREAT (ThreatManager::ForwardThreatForAssistingMe).
/// The dummy's own initial threat - SpellLevel 1 over the targets - is
/// forwarded for the totem to the creatures fighting each target.
void totemHealPulse(LocalRealmPet& totem,LocalRealmPlayer& owner,const LocalSpellDefinition& d,uint32_t carrierId,
                    const std::vector<LocalRealmPlayer*>& players) {
    const auto& c=*content;
    const auto* heal=c.spell(d.totemHealSpell);
    const auto* carrier=carrierId?c.spell(carrierId):nullptr;
    if(!heal||d.areaKind!=2||!(d.areaRadius>0))return;
    const auto targets=totemPartyTargets(totem,owner,d,players);
    LocalCombatEvent cast{0,totem.guid,0,d.id,totem.mapId,totem.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    cast.positiveSpell=true;cast.attackType=LocalCombatAttackType::Magic;cast.spellTypeMask=7;emitCombatEvent(cast,players);
    totemForwardInitialThreat(totem,d,targets,players);
    for(auto* p:targets) {
        int64_t value=localSpellEffectAmountAfterTalents(owner,c,d,spellAmount(owner,d,true),false);
        if(carrier)value=localSpellAmountAfterTalents(owner,c,*carrier,localSpellAmountWithBonus(owner,c,*carrier,uint32_t(std::max<int64_t>(0,value)),false,true),false);
        // Restorative Totems: the owner's DUMMY (icon 338, EFFECT1) AddPct before the glyph's.
        if(validLocalTalents(owner))
            for(auto [tid,rank]:owner.talents)if(const auto* s=localTalentSpell(c,tid,rank);s&&s->passive&&s->unsupportedReason.empty()&&
                s->passiveRestorativeTotemsPct&&localTalentPrerequisitesReady(owner,c,*s)){value+=int64_t(float(value)*float(s->passiveRestorativeTotemsPct)/100.f);break;}
        if(localGlyphAuraActive(owner,c,kLocalGlyphOfHealingStreamTotem))value+=int64_t(float(value)*20.f/100.f);
        // the script's taken with the carrier, Spell::EffectHeal's with 52042.
        value=carrier?localPlayerHealingTaken(*p,c,uint32_t(std::clamp<int64_t>(value,0,1000000)),*carrier,false):
                      localPlayerHealingTaken(*p,c,uint32_t(std::clamp<int64_t>(value,0,1000000)));
        uint32_t amount=localSpellAmountAfterTalents(owner,c,*heal,localSpellAmountWithBonus(owner,c,*heal,uint32_t(value),false,true),false);
        amount=localPlayerHealingTaken(*p,c,amount,*heal,false);
        const auto before=p->health;
        p->health=uint32_t(std::min(uint64_t(p->maxHealth),uint64_t(p->health)+healAbsorb(*p,amount)));
        LocalCombatEvent event{0,totem.guid,p->guid,heal->id,totem.mapId,totem.instanceId,amount,p->health-before,0,
            LocalCombatEventKind::DirectHeal,false,0,LocalMeleeOutcome::Hit};
        event.positiveSpell=true;emitCombatEvent(event,players);
        playerAuraMeleeProcs(*p,0x8800u,nullptr,players); // PROC_FLAG_TAKEN_SPELL_*_POS: a heal taken
    }
    LocalCombatEvent finish{0,totem.guid,0,d.id,totem.mapId,totem.instanceId,0,0,0,LocalCombatEventKind::SpellFinish};
    finish.positiveSpell=true;finish.attackType=LocalCombatAttackType::Magic;finish.spellTypeMask=7;emitCombatEvent(finish,players);
}

/// 4.337 one tick of Mana Tide Totem: the dummy from the totem at the owner's
/// party around it (totemPartyTargets), its initial threat forwarded for the
/// totem, and spell_sha_mana_tide_totem's OnEffectHitTarget for each whose
/// active power is mana (spell_shaman.cpp:1122-1139): the carrier's amount,
/// plus Glyph of Mana Tide's on the owner, percent of the target's maximum
/// mana, cast as 39609 (SPELL_EFFECT_ENERGIZE, SPELL_ATTR1_NO_THREAT: nothing
/// forwarded for the gain).
void totemManaTidePulse(LocalRealmPet& totem,LocalRealmPlayer& owner,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
    const auto& c=*content;
    if(d.areaKind!=2||!(d.areaRadius>0))return;
    const auto targets=totemPartyTargets(totem,owner,d,players);
    LocalCombatEvent cast{0,totem.guid,0,d.id,totem.mapId,totem.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    cast.positiveSpell=true;cast.attackType=LocalCombatAttackType::Magic;cast.spellTypeMask=7;emitCombatEvent(cast,players);
    totemForwardInitialThreat(totem,d,targets,players);
    uint32_t pct=d.totemManaTidePct;
    if(localGlyphAuraActive(owner,c,kLocalGlyphOfManaTide))pct+=kLocalGlyphOfManaTideAmount;
    for(auto* p:targets) {
        if(p->resourceType!=LocalResourceType::Mana||!p->maxMana)continue;
        const uint32_t gain=uint32_t(uint64_t(p->maxMana)*pct/100);
        if(!gain)continue;
        const auto before=p->mana;
        p->mana=uint32_t(std::min<uint64_t>(p->maxMana,uint64_t(p->mana)+gain));
        LocalCombatEvent event{0,totem.guid,p->guid,kLocalManaTideEnergizeSpell,totem.mapId,totem.instanceId,gain,p->mana-before,0,
            LocalCombatEventKind::ProcMana,false,0,LocalMeleeOutcome::Hit};
        event.positiveSpell=true;emitCombatEvent(event,players);
        LOG_INFO("[LOCAL_ENERGIZE] player=",p->guid," spell=",kLocalManaTideEnergizeSpell," gain=",gain);
    }
    LocalCombatEvent finish{0,totem.guid,0,d.id,totem.mapId,totem.instanceId,0,0,0,LocalCombatEventKind::SpellFinish};
    finish.positiveSpell=true;finish.attackType=LocalCombatAttackType::Magic;finish.spellTypeMask=7;emitCombatEvent(finish,players);
}

/// 4.33 TotemAI's state for an active totem (TotemAI.cpp:61-122): the victim
/// it remembers (i_victimGuid) and the cast in progress - its target, that
/// target's combat epoch and the time left.
struct TotemAttack { uint64_t guid=0,victim=0,castTarget=0,castTargetEpoch=0; uint32_t spellId=0,castRemainingMs=0; bool casting=false; };
std::vector<TotemAttack> totemAttacks;
TotemAttack* totemAttackState(uint64_t guid) {
    for(auto& t:totemAttacks)if(t.guid==guid)return &t;
    return nullptr;
}
/// 4.33 a launched Attack in flight (Spell::AddUnitTarget's timeDelay): the
/// hit result and the damage are the launch's, the impact deals them. The
/// spell is the totem's (its SpellEvent dies with the caster), so a missile
/// whose totem is gone never lands.
struct TotemMissile { uint64_t source=0,epoch=0,target=0,targetEpoch=0; uint32_t spellId=0,remainingMs=0,damage=0,map=0,instance=0;
                      LocalMeleeOutcome outcome=LocalMeleeOutcome::Hit; };
std::vector<TotemMissile> totemMissiles;
/// A creature the totem is in combat with: one that fights it or holds threat on it.
static bool totemEngaged(const LocalRealmNpc& n,uint64_t totemGuid) {
    return n.targetGuid==totemGuid||std::any_of(n.threat.begin(),n.threat.end(),[&](const auto& e){return e.guid==totemGuid&&e.amount;});
}
/// TotemAI's victim test (TotemAI.cpp:92-97): Unit::isTargetableForAttack,
/// IsWithinDistInMap(range) - the 3D distance under the range plus both
/// combat reaches -, !IsFriendlyTo and CanSeeOrDetect, read through the
/// owner's disposition towards the creature (the totem wears its owner's
/// faction; what the owner sees stands for what the totem sees).
bool totemVictimFits(const LocalRealmPet& totem,const LocalRealmPlayer& owner,const LocalRealmNpc& n,float range,const LocalGameplay& gameplay) const {
    if(n.dead||!n.health||n.transportEntry||n.mapId!=totem.mapId||n.instanceId!=totem.instanceId||!gameplay.canAttack(owner,n))return false;
    return localWithinCombatRange(distance2(totem.x,totem.y,totem.z,n.x,n.y,n.z),range,localTotemCombatReach(totem.displayId),
                                  localCreatureCombatReach(content->npc(n.entry)));
}
/// Spell::CheckCast of the totem's spell at its unit target: alive, an enemy,
/// within Spell::CheckRange (the maximum through the owner's SPELLMOD_RANGE
/// plus both combat reaches, min(3, 10 %) more at the completion) and in the
/// totem's line of sight.
bool totemAttackTargetReady(const LocalRealmPet& totem,const LocalRealmPlayer& owner,const LocalRealmNpc& n,const LocalSpellDefinition& d,
                            bool strict,const LocalGameplay& gameplay) const {
    if(n.dead||!n.health||n.transportEntry||n.mapId!=totem.mapId||n.instanceId!=totem.instanceId||!gameplay.canAttack(owner,n))return false;
    float range=localSpellMaximumRange(owner,*content,d);
    if(!strict)range+=std::min(3.f,range*.1f);
    const float reach=localCreatureCombatReach(content->npc(n.entry));
    return localWithinCombatRange(distance2(totem.x,totem.y,totem.z,n.x,n.y,n.z),range,localTotemCombatReach(totem.displayId),reach)&&
        localLineOfSightReady(&collision,totem.mapId,totem.x,totem.y,totem.z,n.x,n.y,n.z,reach);
}
/// 4.33 Spell::cast of the totem's Attack once its cast time ran out (its
/// CheckCast(false): totemAttackTargetReady with the completion tolerance; a
/// failed check casts nothing), then the launch:
///   - Spell::AddUnitTarget: the hit result (the template immunity first,
///     then totemSpellHitOutcome) and the incoming time - the 3D distance less
///     the totem's object size, at least 5 yards, over the spell's speed;
///   - Spell::HandleThreatSpells: the initial threat (SpellLevel, or the
///     spell_threat row) on the totem unless the target was missed;
///   - Spell::EffectSchoolDMG at the launch target: CalcValue through the
///     owner's effect modifiers, SpellDamageBonusDone forwarded to the owner
///     (Unit.cpp:8775-8781: its spell power by the spell_bonus_data row,
///     SPELLMOD_DAMAGE), and the critical (DoAllEffectOnLaunchTarget:
///     totemSpellCritical); the creature's taken modifiers, resistance and
///     absorbs apply at the impact (damageNpcByTotem).
void launchTotemAttack(LocalRealmPet& totem,LocalRealmPlayer& owner,LocalRealmNpc& target,const LocalSpellDefinition& d,
                       const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay) {
    const auto& c=*content;
    if(!totemAttackTargetReady(totem,owner,target,d,false,gameplay)) {
        LOG_INFO("[LOCAL_TOTEM] totem=",totem.guid," action=attack-failed spell=",d.id," npc=",target.guid);
        return;
    }
    totem.orientation=std::atan2(target.y-totem.y,target.x-totem.x);
    const auto* definition=c.npc(target.entry);
    const auto outcome=definition&&localNpcImmuneToSpell(*definition,target,d,false)?LocalMeleeOutcome::Immune:totemSpellHitOutcome(totem,owner,target,d);
    LocalCombatEvent cast{0,totem.guid,target.guid,d.id,totem.mapId,totem.instanceId,0,0,0,LocalCombatEventKind::SpellCast};
    cast.attackType=LocalCombatAttackType::Magic;cast.spellTypeMask=7;emitCombatEvent(cast,players);
    if(const float initial=localSpellInitialThreat(d,0.f);initial>0.f&&std::isfinite(initial)&&!localOutcomeNullifiesDamage(outcome)) {
        addThreat(target,totem.guid,uint64_t(std::min(1.0e9,double(initial)*1000.0)));
        selectThreatTarget(target,players);
    }
    uint32_t damage=0;
    LocalMeleeOutcome result=outcome;
    if(!localOutcomeNullifiesDamage(outcome)) {
        const uint32_t base=localSpellEffectAmountAfterTalents(owner,c,d,spellAmount(owner,d,false),false);
        damage=localSpellAmountAfterTalents(owner,c,d,localSpellAmountWithBonus(owner,c,d,base,false,false,0,localSpellDamageVersus(owner,c,d,target.entry)),false);
        if(totemSpellCritical(owner,d)){damage=localMagicCriticalAmount(damage);result=LocalMeleeOutcome::Critical;}
    }
    const float reach=localTotemCombatReach(totem.displayId);
    const float dist=std::max(5.f,std::sqrt(distance2(totem.x,totem.y,totem.z,target.x,target.y,target.z))-reach);
    const uint32_t delay=d.sourceProjectileSpeed>0?uint32_t(std::floor(dist/d.sourceProjectileSpeed*1000.f)):0u;
    LOG_INFO("[LOCAL_TOTEM] totem=",totem.guid," action=attack spell=",d.id," npc=",target.guid," damage=",damage," delayMs=",delay);
    const TotemMissile missile{totem.guid,totem.summonEpoch,target.guid,target.combatEpoch,d.id,delay,damage,totem.mapId,totem.instanceId,result};
    if(!delay){totemMissileImpact(missile,players);return;}
    if(totemMissiles.size()<256)totemMissiles.push_back(missile);
}
/// 4.33 the impact (Spell::handle_delayed -> DoAllEffectOnTarget): the totem
/// and the creature as they were launched at, the creature still alive; the
/// hit removes its HITBYSPELL auras and damageNpcByTotem deals the damage.
void totemMissileImpact(const TotemMissile& m,const std::vector<LocalRealmPlayer*>& players) {
    auto* totem=pet(m.source);auto* target=npc(m.target);
    const auto* d=content->spell(m.spellId);
    if(!totem||totem->summonEpoch!=m.epoch||totem->dead||!target||target->dead||target->combatEpoch!=m.targetEpoch||
       target->mapId!=m.map||target->instanceId!=m.instance||totem->mapId!=m.map||totem->instanceId!=m.instance||!d)return;
    auto* owner=localPetOwner(*totem,players);
    if(!owner)return;
    if(!localOutcomeNullifiesDamage(m.outcome))npcInterruptBuffs(*target,kLocalAuraInterruptHitBySpell);
    damageNpcByTotem(*target,*totem,*owner,*d,m.damage,m.outcome,players);
    LocalCombatEvent finish{0,totem->guid,0,d->id,totem->mapId,totem->instanceId,0,0,0,LocalCombatEventKind::SpellFinish};
    finish.attackType=LocalCombatAttackType::Magic;finish.spellTypeMask=7;emitCombatEvent(finish,players);
}
/// 4.33 the totems' Attacks in flight advance; the ones due land in launch order.
void tickTotemMissiles(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(auto& m:totemMissiles)m.remainingMs-=std::min(m.remainingMs,elapsedMs);
    std::vector<TotemMissile> landed;
    std::erase_if(totemMissiles,[&](const auto& m){if(m.remainingMs)return false;landed.push_back(m);return true;});
    for(const auto& m:landed)totemMissileImpact(m,players);
}
/// 4.33 one update of an active totem: its cast in progress first (Unit::Update
/// runs the totem's spell before Creature::Update calls the AI), then
/// TotemAI::UpdateAI:
///   - while it casts, a victim that died interrupts the cast; a target that
///     is gone cancels it (Spell::update loses its unit target);
///   - the remembered victim stays while totemVictimFits within the spell's
///     maximum range (GetMaxRange(false): no SPELLMOD_RANGE); otherwise the
///     nearest creature by GetDistance (the gap between the combat reaches)
///     that fits and is in combat with the totem or hostile to it
///     (NearestAttackableUnitInObjectRangeCheck) - equal gaps in guid order,
///     where the reference keeps its grid's last;
///   - none, and the owner in combat: its victim, else the first creature
///     fighting it (Unit::getAttackerForHelper);
///   - the totem faces the victim and casts the spell, not triggered: a cast
///     that fails Spell::CheckCast (totemAttackTargetReady, strict) casts
///     nothing and the victim stays; its cast time is the spell's through the
///     owner's SPELLMOD_CASTING_TIME (Unit::ModSpellCastTime: the totem's
///     UNIT_MOD_CAST_SPEED is 1 - no aura on the totem is carried).
void totemAttackUpdate(uint64_t guid,uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay) {
    auto* state=totemAttackState(guid);auto* totem=pet(guid);
    if(!state||!totem||totem->dead||!totem->health||totem->kind!=LocalPetKind::Totem)return;
    auto* owner=localPetOwner(*totem,players);
    const auto& c=*content;
    const auto* d=c.spell(state->spellId);
    if(!owner||owner->dead||!d||!d->unsupportedReason.empty())return;
    if(state->casting) {
        auto* target=npc(state->castTarget);
        if(!target||target->combatEpoch!=state->castTargetEpoch)state->casting=false;
        else if(state->castRemainingMs-=std::min(state->castRemainingMs,elapsedMs);!state->castRemainingMs) {
            state->casting=false;
            launchTotemAttack(*totem,*owner,*target,*d,players,gameplay);
        }
    }
    if(state->casting) {
        if(const auto* victim=npc(state->victim);victim&&victim->dead) {
            state->casting=false;
            LOG_INFO("[LOCAL_TOTEM] totem=",totem->guid," action=attack-interrupted spell=",d->id," npc=",victim->guid);
        }
        return;
    }
    LocalRealmNpc* victim=state->victim?npc(state->victim):nullptr;
    if(victim&&!totemVictimFits(*totem,*owner,*victim,d->range,gameplay))victim=nullptr;
    if(!victim) {
        const float reach=localTotemCombatReach(totem->displayId);
        float best=0;
        for(auto& n:npcs) {
            if(!totemVictimFits(*totem,*owner,n,d->range,gameplay))continue;
            if(!totemEngaged(n,totem->guid)&&!gameplay.npcFactionHostile(*owner,n))continue;
            const float gap=std::max(0.f,std::sqrt(distance2(totem->x,totem->y,totem->z,n.x,n.y,n.z))-reach-localCreatureCombatReach(c.npc(n.entry)));
            if(!victim||gap<best||(gap==best&&n.guid<victim->guid)){victim=&n;best=gap;}
        }
    }
    if(!victim&&localCombatActive(*owner,npcs)) {
        if(owner->attackTarget)victim=npc(owner->attackTarget);
        else for(auto& n:npcs)
            if(!n.dead&&n.targetGuid==owner->guid&&n.mapId==owner->mapId&&n.instanceId==owner->instanceId&&(!victim||n.guid<victim->guid))victim=&n;
    }
    if(!victim){state->victim=0;return;}
    state->victim=victim->guid;
    totem->orientation=std::atan2(victim->y-totem->y,victim->x-totem->x);
    if(!totemAttackTargetReady(*totem,*owner,*victim,*d,true,gameplay))return;
    state->casting=true;state->castTarget=victim->guid;state->castTargetEpoch=victim->combatEpoch;
    state->castRemainingMs=std::max<uint32_t>(1,localSpellCastTime(*owner,c,*d));
}

/// 4.341 an Anti-Magic Zone: where it stands, whose it is, how long it lasts
/// and the amount each application absorbs (spell_dk_anti_magic_zone's
/// CalculateAmount at the cast).
struct AntiMagicZone { uint64_t owner=0; uint32_t mapId=0,instanceId=0,remainingMs=0,amount=0,aura=0; float x=0,y=0,z=0,radius=0; };
std::vector<AntiMagicZone> antiMagicZones;
void placeAntiMagicZone(LocalRealmPlayer& owner,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
    const auto duration=localSpellDuration(owner,*content,d);
    if(!duration||!d.antiMagicZoneAura||!content->spell(d.antiMagicZoneAura))return;
    const float ap=std::max(0.f,localMeleeStats(owner,*content).attackPower);
    AntiMagicZone z;z.owner=owner.guid;z.mapId=owner.mapId;z.instanceId=owner.instanceId;z.remainingMs=duration;z.aura=d.antiMagicZoneAura;
    z.amount=uint32_t(std::min<uint64_t>(10000000,uint64_t(d.antiMagicZoneBase)+uint64_t(2.f*ap)));
    z.x=owner.x;z.y=owner.y;z.z=owner.z;z.radius=d.antiMagicZoneRadius;
    antiMagicZones.push_back(z);
    LOG_INFO("[LOCAL_AMZ] owner=",owner.guid," amount=",z.amount," ms=",duration);
    tickAntiMagicZones(0,players);
}
/// UnitAura::FillTargetMap of the zone's APPLY_AREA_AURA_PARTY: the owner and
/// its party, alive, within the radius by the 3D distance; an application
/// keeps its own absorb pool and goes with the zone or when its holder leaves.
void tickAntiMagicZones(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    for(auto& z:antiMagicZones)z.remainingMs-=std::min(z.remainingMs,elapsedMs);
    for(auto* p:players) {
        if(!p)continue;
        for(auto& a:p->statAuras) {
            if(!a.remainingMs||a.spellId!=kLocalAntiMagicZoneAuraSpell)continue;
            const auto zone=std::find_if(antiMagicZones.begin(),antiMagicZones.end(),[&](const AntiMagicZone& z){return z.owner==a.casterGuid&&z.remainingMs;});
            const bool inside=zone!=antiMagicZones.end()&&!p->dead&&p->mapId==zone->mapId&&p->instanceId==zone->instanceId&&
                distance2(zone->x,zone->y,zone->z,p->x,p->y,p->z)<=zone->radius*zone->radius;
            if(!inside)a.remainingMs=0;
        }
    }
    for(const auto& z:antiMagicZones) {
        if(!z.remainingMs)continue;
        const auto* owner=player(z.owner,players);
        if(!owner)continue;
        for(auto* p:players) {
            if(!p||p->dead||!p->health||p->mapId!=z.mapId||p->instanceId!=z.instanceId)continue;
            if(p!=owner&&(!friendlyPlayer(*owner,*p)||!samePlayerParty(*owner,*p)))continue;
            if(distance2(z.x,z.y,z.z,p->x,p->y,p->z)>z.radius*z.radius)continue;
            if(std::any_of(p->statAuras.begin(),p->statAuras.end(),[&](const LocalStatAura& a){return a.remainingMs&&a.spellId==z.aura;}))continue;
            if(p->statAuras.size()>=kLocalMaxStatAuras)continue;
            LocalStatAura fresh{z.aura,z.remainingMs,p->mapId,p->instanceId,z.owner};fresh.absorbRemaining=z.amount;
            p->statAuras.push_back(fresh);
        }
    }
    std::erase_if(antiMagicZones,[](const AntiMagicZone& z){return !z.remainingMs;});
}

/// 4.344 spell_hun_chimera_shot::HandleScriptEffect: the caster's first sting at
/// the target (Serpent: hunter flags[0] 0x4000; Scorpid: flags[0] 0x8000;
/// Viper: flags[1] 0x80) is refreshed (RefreshDuration) and answered:
///   - Serpent Sting: 53353 with 40 % x its total ticks of the tick amount;
///   - Viper Sting: 60 % x its total ticks of one tick's drain (the pct of the
///     target's maximum mana, at most twice the caster's), as mana (53358);
///   - Scorpid Sting: 53359 (the disarm) unless the caster's 1 min cooldown runs.
/// The tick amount is kept (a deviation: ChangeAmount(CalculateAmount) is not
/// redone).
void chimeraShotScript(LocalRealmPlayer& p,LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
    const auto& c=*content;
    for(auto& a:periodicDamage) {
        if(a.owner!=p.guid||a.target!=n.guid||!a.remaining||a.targetEpoch!=n.combatEpoch)continue;
        const auto* sting=c.spell(a.spell);
        if(!sting||sting->spellFamily!=9)continue;
        const bool serpent=(sting->spellFamilyFlags[0]&0x4000u)!=0,viper=(sting->spellFamilyFlags[1]&0x80u)!=0;
        if(!serpent&&!viper)continue;
        const uint32_t full=a.maxDuration?a.maxDuration:sting->durationMs;
        const uint32_t ticks=a.interval?full/a.interval:0;
        a.remaining=full;a.ticks=0;a.next=a.interval;
        if(serpent) {
            if(const auto* child=c.spell(kLocalChimeraSerpentSpell);child&&child->triggeredOnly&&child->unsupportedReason.empty()) {
                const uint32_t bp=uint32_t(std::min<uint64_t>(1000000,uint64_t(a.damage)*ticks*40/100));
                castChannelChild(p,n,*child,bp,true,players);
            }
        } else if(sting->manaLeechPct&&npcEnsureMana(n)&&p.resourceType==LocalResourceType::Mana&&p.maxMana) {
            uint32_t tick=uint32_t(uint64_t(n.npcMaxMana)*sting->manaLeechPct/100);
            tick=std::min(tick,uint32_t(uint64_t(p.maxMana)*sting->manaLeechPct*2/100));
            const uint32_t gain=uint32_t(std::min<uint64_t>(1000000,uint64_t(tick)*ticks*60/100));
            const auto before=p.mana;p.mana=uint32_t(std::min<uint64_t>(p.maxMana,uint64_t(p.mana)+gain));
            energizeLog(p.guid,p,kLocalChimeraViperSpell,gain,p.mana-before,true,players); // P20 LAN272 SMSG_SPELLENERGIZELOG
            LOG_INFO("[LOCAL_ENERGIZE] player=",p.guid," spell=",kLocalChimeraViperSpell," gain=",p.mana-before);
        }
        return;
    }
    for(auto& b:n.npcBuffs) {
        if(b.casterGuid!=p.guid||!b.remainingMs)continue;
        const auto* sting=c.spell(b.spellId);
        if(!sting||sting->spellFamily!=9||!(sting->spellFamilyFlags[0]&0x8000u))continue;
        b.remainingMs=b.durationMs?b.durationMs:sting->durationMs;
        if(std::any_of(p.cooldowns.begin(),p.cooldowns.end(),[](const LocalCooldown& cd){return cd.spellId==kLocalChimeraScorpidSpell&&cd.remainingMs;}))return;
        if(p.cooldowns.size()<LocalGameplay::MaxCooldowns){LocalCooldown cd;cd.spellId=kLocalChimeraScorpidSpell;cd.remainingMs=kLocalChimeraScorpidCooldownMs;cd.maxDurationMs=cd.remainingMs;p.cooldowns.push_back(cd);}
        if(const auto* child=c.spell(kLocalChimeraScorpidSpell);child&&child->triggeredOnly&&child->unsupportedReason.empty())
            if(const auto* def=c.npc(n.entry))applyCharacterDebuff(p,n,*child,localNpcStrippedEffects(localNpcImmunitySet(*def,n),*child),child->durationMs);
        return;
    }
}
// spell_pal_divine_sacrifice::Load: CountPctFromMaxHealth(EFFECT_2) times
// the group's member count (1 without a group).
uint32_t divineSacrificeBudget(const LocalRealmPlayer& p,const LocalSpellDefinition& d) const {
    uint32_t members=1;
    if(const auto party=partyOf(p.guid))
        members=std::max<uint32_t>(1,uint32_t(std::count_if(partyMembership.begin(),partyMembership.end(),[&](const auto& m){return m.second==party;})));
    return uint32_t(std::min<uint64_t>(1000000000ull,uint64_t(p.maxHealth)*d.divineSacrificeBudgetPct/100*members));
}
// Unit::CalcAbsorbResist: the party member's SPLIT_DAMAGE_PCT of Divine
// Sacrifice (APPLY_AREA_AURA_PARTY within its radius, the paladin herself never
// splits to herself); the aura script's Split spends the budget first and
// removes the aura once it is spent or the paladin is under the health floor,
// then the paladin takes the share through DealDamage (no absorb, no resist).
uint32_t splitDivineSacrifice(LocalRealmPlayer& p,uint32_t damage,uint32_t school) {
    if(!tickPlayers||!(school&127u))return damage;
    for(auto* caster:*tickPlayers) {
        if(!damage)break;
        if(!caster||caster->guid==p.guid||caster->dead||!caster->health||caster->mapId!=p.mapId||caster->instanceId!=p.instanceId)continue;
        for(auto& a:caster->statAuras) {
            if(!a.remainingMs||(a.casterGuid&&a.casterGuid!=caster->guid))continue;
            const auto* d=content->spell(a.spellId);
            if(!d||!d->divineSacrificePct||!d->unsupportedReason.empty())continue;
            if(!samePlayerParty(*caster,p)||!friendlyPlayer(*caster,p)||p.flight.active||caster->flight.active)break;
            const auto distance=playerDistance2(*caster,p);
            if(!std::isfinite(distance)||distance>d->divineSacrificeRadius*d->divineSacrificeRadius)break;
            const uint32_t split=std::min(damage,uint32_t(uint64_t(damage)*d->divineSacrificePct/100));
            if(!split)break;
            damage-=split;
            a.absorbRemaining=split>=a.absorbRemaining?0:a.absorbRemaining-split;
            if(!a.absorbRemaining||uint64_t(caster->health)*100<uint64_t(caster->maxHealth)*d->divineSacrificeMinHpPct)a.remainingMs=0;
            const uint32_t effective=std::min(split,caster->health);
            emitCombatEvent({0,p.guid,caster->guid,d->id,caster->mapId,caster->instanceId,split,effective,0,LocalCombatEventKind::SpellDamage,false,0,
                             LocalMeleeOutcome::Hit},*tickPlayers);
            LOG_INFO("[LOCAL_SPLIT] divine sacrifice victim=",p.guid," paladin=",caster->guid," split=",split);
            if(split>=caster->health) {
                emitCombatEvent(localDeathProcEvent(caster->guid,caster->mapId,caster->instanceId,true,caster->level),*tickPlayers);
                if(!spiritOfRedemption(*caster,*tickPlayers)) { // 4.833
                caster->health=0;localStopRangedAuto(*caster);leaveLocalForm(*caster);clearLocalCombo(*caster);
                caster->dead=true;recordPvpDeath(*caster);caster->mountSpellId=0;caster->deadTimer=0;caster->attackTarget=0;clearCast(*caster,LocalCastStatus::Interrupted);
                observePvpLifecycle(*caster);
                }
            } else caster->health-=split;
            break;
        }
    }
    return damage;
}
// spell_pal_light_s_beacon::HandleProc: a heal of the paladin's Holy Light,
// Flash of Light or Holy Shock / Lay on Hands family (spell_proc 53651: paladin
// flags[0] 0xC0008000, flags[1] 0x10000) at a holder of Light's Beacon - a raid
// member within the radius of the unit holding this paladin's Beacon of Light,
// the beacon's holder itself excepted (CheckProc) - casts the copy (53652 Holy
// Light, 53653 Flash of Light, else 53654) at the beacon's holder for the % of
// the heal before the target's taken modifiers (no done bonus, no critical:
// SPELL_ATTR3_NO_DONE_BONUS); the beacon's own taken modifiers apply.
void beaconOfLightHeal(LocalRealmPlayer& p,const LocalRealmPlayer& healed,const LocalSpellDefinition& heal,uint32_t beforeTaken,const std::vector<LocalRealmPlayer*>& players) {
    if(!beforeTaken||heal.spellFamily!=10)return;
    uint32_t copy=0;
    if(heal.spellFamilyFlags[0]&0x80000000u)copy=kLocalBeaconHolyLightSpell;
    else if(heal.spellFamilyFlags[0]&0x40000000u)copy=kLocalBeaconFlashSpell;
    else if((heal.spellFamilyFlags[0]&0x8000u)||(heal.spellFamilyFlags[1]&0x10000u))copy=kLocalBeaconHolyShockSpell;
    if(!copy)return;
    for(auto* beacon:players) {
        if(!beacon||beacon->dead||!beacon->health||beacon->guid==healed.guid||beacon->mapId!=healed.mapId||beacon->instanceId!=healed.instanceId)continue;
        const LocalSpellDefinition* d=nullptr;
        for(const auto& a:beacon->statAuras)if(a.remainingMs&&a.casterGuid==p.guid&&a.mapId==beacon->mapId&&a.instanceId==beacon->instanceId)
            if(const auto* s=content->spell(a.spellId);s&&s->beaconOfLightPct&&s->unsupportedReason.empty()){d=s;break;}
        if(!d)continue;
        if(!samePlayerRaid(*beacon,healed)||!friendlyPlayer(*beacon,healed)||healed.dead)continue;
        const auto distance=playerDistance2(*beacon,healed);
        if(!std::isfinite(distance)||distance>d->beaconOfLightRadius*d->beaconOfLightRadius)continue;
        const uint32_t amount=localPlayerHealingTaken(*beacon,*content,uint32_t(uint64_t(beforeTaken)*d->beaconOfLightPct/100));
        const auto before=beacon->health;
        beacon->health=uint32_t(std::min(uint64_t(beacon->maxHealth),uint64_t(beacon->health)+healAbsorb(*beacon,amount)));
        emitCombatEvent({0,p.guid,beacon->guid,copy,beacon->mapId,beacon->instanceId,amount,beacon->health-before,0,
            LocalCombatEventKind::DirectHeal,false,0,LocalMeleeOutcome::Hit},players);
        if(beacon->health>before)forwardThreatForAssisting(beacon->guid,p.guid,uint64_t(beacon->health-before)*1000/2,beacon->mapId,beacon->instanceId,players);
        LOG_INFO("[LOCAL_BEACON] paladin=",p.guid," healed=",healed.guid," beacon=",beacon->guid," amount=",amount);
    }
}
// Aura::UpdateTargetMap of a timed APPLY_AREA_AURA_RAID held in the stat
// container (Path of Frost): each pass, every raid member of the holder within
// the radius (alive, same map, friendly) holds the aura with the holder as its
// caster and the holder's time left; an application whose holder no longer
// holds it, or out of range, goes.
void reconcileRaidStatAuras(const std::vector<LocalRealmPlayer*>& players) {
    for(auto* p:players) {
        if(!p)continue;
        for(auto& a:p->statAuras) {
            if(!a.remainingMs||!a.casterGuid||a.casterGuid==p->guid)continue;
            const auto* d=content->spell(a.spellId);
            if(!d||!(d->raidStatAuraRadius>0.f))continue;
            const auto* holder=player(a.casterGuid,players);
            const LocalStatAura* own=nullptr;
            if(holder)for(const auto& b:holder->statAuras)if(b.spellId==a.spellId&&b.remainingMs&&(!b.casterGuid||b.casterGuid==holder->guid)){own=&b;break;}
            const auto distance=holder?playerDistance2(*holder,*p):std::numeric_limits<float>::infinity();
            if(!own||p->dead||holder->dead||holder->mapId!=p->mapId||holder->instanceId!=p->instanceId||!std::isfinite(distance)||
               distance>d->raidStatAuraRadius*d->raidStatAuraRadius)a.remainingMs=0;
            else a.remainingMs=own->remainingMs;
        }
    }
    for(auto* holder:players) {
        if(!holder||holder->dead)continue;
        for(const auto& own:holder->statAuras) {
            if(!own.remainingMs||(own.casterGuid&&own.casterGuid!=holder->guid)||own.mapId!=holder->mapId||own.instanceId!=holder->instanceId)continue;
            const auto* d=content->spell(own.spellId);
            if(!d||!(d->raidStatAuraRadius>0.f)||!d->unsupportedReason.empty())continue;
            for(auto* p:players) {
                if(!p||p==holder||p->dead||!p->health||p->mapId!=holder->mapId||p->instanceId!=holder->instanceId)continue;
                if(!samePlayerRaid(*holder,*p)||!friendlyPlayer(*holder,*p))continue;
                const auto distance=playerDistance2(*holder,*p);
                if(!std::isfinite(distance)||distance>d->raidStatAuraRadius*d->raidStatAuraRadius)continue;
                if(std::any_of(p->statAuras.begin(),p->statAuras.end(),[&](const LocalStatAura& b){return b.spellId==own.spellId&&b.remainingMs&&b.casterGuid==holder->guid;}))continue;
                if(p->statAuras.size()>=kLocalMaxStatAuras)continue;
                LocalStatAura copy{own.spellId,own.remainingMs,p->mapId,p->instanceId,holder->guid};
                p->statAuras.push_back(copy);
            }
        }
    }
}
// Soul Link: Player::AddPetAura (not saved - the session's), the demon's
// 25228 at its owner while both live, on one map, within the radius:
// Unit::CalcAbsorbResist's SPLIT_DAMAGE_PCT (its caster another unit, alive) -
// the % of what is left after the owner's absorbs goes to the demon through
// DealDamage (no armor, no absorb).
struct SoulLinkState { uint64_t owner=0,pet=0; uint32_t spell=0; };
std::vector<SoulLinkState> soulLinks;
uint32_t splitSoulLink(LocalRealmPlayer& p,uint32_t damage,uint32_t school) {
    if(!(school&127u))return damage;
    for(auto& s:soulLinks) {
        if(s.owner!=p.guid)continue;
        auto* demon=pet(s.pet);
        const auto* d=content->spell(s.spell);
        if(!demon||demon->dead||!demon->health||demon->ownerGuid!=p.guid||!d||!d->soulLinkPct){s.owner=0;continue;}
        if(demon->mapId!=p.mapId||demon->instanceId!=p.instanceId||distance2(demon->x,demon->y,demon->z,p.x,p.y,p.z)>d->soulLinkRadius*d->soulLinkRadius)continue;
        // Glyph of Soul Link (63312): ALL_EFFECTS +5 (bp 4, die 1) on 25228's split.
        const uint32_t pct=d->soulLinkPct+(localGlyphAuraActive(p,*content,63312)?5u:0u);
        const uint32_t split=std::min(damage,uint32_t(uint64_t(damage)*std::min(pct,100u)/100));
        if(!split)break;
        damage-=split;
        const bool lethal=split>=demon->health;
        const uint32_t effective=std::min(split,demon->health);
        demon->health=lethal?0:demon->health-split;
        if(tickPlayers)emitCombatEvent({0,p.guid,demon->guid,kLocalSoulLinkPetAura,demon->mapId,demon->instanceId,split,effective,0,LocalCombatEventKind::SpellDamage,lethal,0,
                         LocalMeleeOutcome::Hit},*tickPlayers);
        if(lethal) {
            demon->dead=true;demon->targetGuid=0;demon->attackTimer=0;demon->commandAttack=false;s.owner=0;
            if(tickPlayers)emitCombatEvent(localDeathProcEvent(demon->guid,demon->mapId,demon->instanceId,false,demon->level),*tickPlayers);
        }
        LOG_INFO("[LOCAL_SPLIT] soul link owner=",p.guid," demon=",demon->guid," split=",split);
        break;
    }
    std::erase_if(soulLinks,[](const SoulLinkState& s){return !s.owner;});
    return damage;
}
/// 4.360 a worn enchantment's equip spell of PROC_TRIGGER_SPELL on a taken melee
/// hit (Minor / Lesser Absorption, the armor kits' Absorption): its ProcChance casts
/// the child at the wearer, one SCHOOL_ABSORB of its amount and school mask that
/// lasts until spent; a new proc refreshes it to the full amount.
struct EnchantAbsorbState { uint64_t player=0; uint32_t spell=0,remaining=0,schoolMask=0; };
std::vector<EnchantAbsorbState> enchantAbsorbs;
void playerEnchantAbsorbProc(LocalRealmPlayer& p) {
    if(p.dead||!p.health)return;
    for(size_t slot=0;slot<p.equipment.size();++slot) {
        const auto* stack=p.equipment[slot]?localWornStack(p,slot):nullptr;
        if(!stack)continue;
        for(const auto enchantId:{stack->instance.permanentEnchantId,stack->instance.temporaryEnchantId}) {
            const auto* e=enchantId?localItemEnchantment(enchantId):nullptr;
            if(!e||!localItemEnchantActive(p,*e))continue;
            for(size_t k=0;k<3;++k) {
                if(e->type[k]!=42||e->amount[k]<=0||meleeRoll(99)>=uint32_t(e->amount[k]))continue;
                for(size_t m=0;m<3;++m)if(e->type[m]==69&&e->amount[m]>0) {
                    std::erase_if(enchantAbsorbs,[&](const EnchantAbsorbState& s){return s.player==p.guid&&s.spell==e->arg[k];});
                    enchantAbsorbs.push_back({p.guid,e->arg[k],uint32_t(e->amount[m]),e->arg[m]});
                    LOG_INFO("[LOCAL_ABSORB] enchant proc player=",p.guid," spell=",e->arg[k]," amount=",e->amount[m]);
                }
            }
        }
    }
}
uint32_t absorbEnchantShields(const LocalRealmPlayer& p,uint32_t damage,uint32_t school) {
    for(auto& s:enchantAbsorbs) {
        if(!damage)break;
        if(s.player!=p.guid||!s.remaining||!(s.schoolMask&school))continue;
        const auto absorbed=std::min(damage,s.remaining);
        damage-=absorbed;s.remaining-=absorbed;
    }
    std::erase_if(enchantAbsorbs,[](const EnchantAbsorbState& s){return !s.remaining;});
    return damage;
}
/// 4.361 the worn item's enchantment use spell (local_item_enchant.hpp).
uint32_t wornEnchantUseSpell(const LocalRealmPlayer& p,uint32_t itemId) const { return localWornEnchantUseSpell(p,itemId); }
