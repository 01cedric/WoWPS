    // Included inside Impl. Hostile spell outcomes are snapshotted at launch;
    // a ward applied after launch does not retroactively reflect a missile.
    bool npcSpellReflects(const LocalRealmNpc& n,LocalRealmPlayer& target,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
        return spellReflectsFrom(n.guid,target,d,players);
    }
    // P4 pet PvP the same roll for an owned creature's spell (its guid the source).
    bool spellReflectsFrom(uint64_t source,LocalRealmPlayer& target,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
        const auto chance=localWardIncomingReflectChanceBasisPoints(target,*content,d,source);
        if(!chance||meleeRoll()>=chance)return false;
        // Spell Reflection's charge goes with the reflected spell (Aura::DropCharge).
        for(auto& aura:target.statAuras)if(aura.remainingMs&&aura.procCharges)
            if(const auto* s=content->spell(aura.spellId);s&&s->buffReflectChancePct&&s->reflectCharges) {
                if(!--aura.procCharges) {
                    aura.remainingMs=0;
                    // spell_warr_improved_spell_reflection_trigger_aura: 59725 gone before its time takes the same
                    // warrior's 59725 off the holder's party members.
                    if(aura.spellId==59725)for(auto* other:players)if(other&&other!=&target&&samePlayerParty(target,*other))
                        for(auto& a:other->statAuras)if(a.spellId==59725&&a.casterGuid==aura.casterGuid)a.remainingMs=0;
                }
                break;
            }
        // P13 a charged item reflection (the Sheen of Zanza's 30003) spends its charge with the reflected spell too.
        for(auto& aura:target.statAuras)if(aura.remainingMs&&aura.procCharges)
            if(const auto* s=content->spell(aura.spellId);s&&s->buffReflectSchoolMask&&s->reflectCharges&&!--aura.procCharges)aura.remainingMs=0;
        return true;
    }
    /// 3.51 the hostile magic roll's result for the paths that only ask
    /// whether it missed: SPELL_MISS_MISS or SPELL_MISS_RESIST, reported so.
    LocalMeleeOutcome npcMissOutcome=LocalMeleeOutcome::Miss;
    bool npcSpellMisses(const LocalRealmNpc& n,const LocalRealmPlayer& target,const LocalSpellDefinition& d) {
        const auto outcome=npcSpellMissOutcome(n,target,d);
        npcMissOutcome=outcome==LocalMeleeOutcome::Resist||outcome==LocalMeleeOutcome::Deflect?outcome:LocalMeleeOutcome::Miss; // 4.54 Deflect
        return outcome!=LocalMeleeOutcome::Hit;
    }
    /// WorldObject::MagicSpellHitResult of a creature's spell at a character:
    /// one draw 1..10000 below the miss chance misses; 3.51 below the miss
    /// chance plus GetEffectiveResistChance x 10000 a harmful binary spell of
    /// a magic school other than holy is resisted (the character's
    /// resistances; no level term for a binary spell).
    LocalMeleeOutcome npcSpellMissOutcome(const LocalRealmNpc& n,const LocalRealmPlayer& target,const LocalSpellDefinition& d) {
        if(d.sourceAlwaysHit)return LocalMeleeOutcome::Hit;
        // WorldObject::MagicSpellHitResult, reference default player-target
        // multiplier 7. These whole-entry profiles have no hit/avoidance auras.
        // Unit::MagicSpellHitResult: a trigger casts at max(level, SpellLevel).
        // 3.13: getLevelForTarget(victim) - a world boss casts as the target's level plus three.
        const int32_t forTarget=int32_t(localNpcLevelForTarget(n,target.level));
        const int32_t casterLevel=npcTrigger(n)?std::max<int32_t>(forTarget,d.spellLevel):forTarget;
        const int32_t difference=int32_t(target.level)-casterLevel;
        // the victim's SPELL_AURA_MOD_ATTACKER_SPELL_HIT_CHANCE of the spell's
        // schools (Cloak of Shadows), GetTotalAuraModifierByMiscMask.
        int32_t hitPercent=(difference<3?96-difference:94-(difference-2)*7)+localPlayerAttackerSpellHit(target,*content,d.schoolMask);
        // a learned talent's MOD_ATTACKER_SPELL_HIT_CHANCE of the spell's schools (Divine Purpose).
        if(target.classId>=1&&target.classId<=11&&validLocalTalents(target))
            for(auto [tid,rank]:target.talents)if(const auto* s=localTalentSpell(*content,tid,rank);s&&s->passive&&s->unsupportedReason.empty()&&
                s->passiveAttackerSpellHitPct&&(s->passiveAttackerSpellHitMask&d.schoolMask)&&localTalentPrerequisitesReady(target,*content,*s))
                hitPercent-=s->passiveAttackerSpellHitPct;
        const uint32_t miss=uint32_t(10000-std::clamp(hitPercent*100,100,10000));
        float binaryAverage=0.f;
        if(localBinaryResistApplies(d.schoolMask,!d.npcPositive,d.sourceNoCastLog,d.sourceBinary))
            binaryAverage=localAverageResist(localResistanceForMask(localPlayerResistances(target,*content),d.schoolMask),
                                             uint8_t(std::clamp(casterLevel,0,255)),target.level,true);
        // a negative aura: the victim's largest MOD_DEBUFF_RESISTANCE of the spell's dispel type joins the resist
        // threshold past the miss (an aura with a duration or a periodic/control effect stands in for bNegativeAura).
        uint32_t debuffResist=0;
        if(!d.npcPositive&&d.dispelType&&d.dispelType<16&&(d.durationMs||d.periodicDamage||d.controlProfile))
            for(const auto& a:target.statAuras)if(a.remainingMs&&a.mapId==target.mapId&&a.instanceId==target.instanceId)
                if(const auto* b=content->spell(a.spellId);b&&b->buffDebuffResistPct&&b->unsupportedReason.empty()&&(b->buffDebuffResistDispelMask&(1u<<d.dispelType)))
                    debuffResist=std::max<uint32_t>(debuffResist,uint32_t(b->buffDebuffResistPct)*100u);
        // The pinned source draws 1..10000 and uses a strict less-than test.
        const uint32_t roll=meleeRoll()+1;
        auto outcome=localMagicHitOutcome(miss,binaryAverage,roll);
        if(outcome==LocalMeleeOutcome::Hit&&debuffResist&&roll<miss+debuffResist+uint32_t(std::clamp(binaryAverage,0.f,0.75f)*10000.f))outcome=LocalMeleeOutcome::Resist;
        // SPELL_MISS_DEFLECT (Deterrence): the same draw past the miss and
        // resist chances, a caster in front of a victim that is not stunned.
        if(outcome==LocalMeleeOutcome::Hit)
            if(const float deflect=localMeleeStats(target,*content).deflect;deflect>0&&!(localPlayerControl(target,*content)&1u)&&
               localHasInArcPi(target.x,target.y,target.orientation,n.x,n.y)) {
                const uint32_t resist=uint32_t(std::clamp(binaryAverage,0.f,0.75f)*10000.f);
                if(roll<miss+resist+debuffResist+uint32_t(deflect*100.f))outcome=LocalMeleeOutcome::Deflect;
            }
        return outcome;
    }
    /// WorldObject::MagicSpellHitResult in the player-to-creature direction
    /// (Object.cpp:3574-3628). The reference's per-level multiplier is 11 against
    /// a creature victim, not the 7 used against a player.
    ///
    /// P05-4 (the implementation): the caster's spell hit rating is now applied, as
    /// `HitChance = modHitChance * 100 + int32(m_modSpellHitChance * 100)`
    /// clamped to 1..100 % (:3605-3621). The rating is the same item column and
    /// class/level ratio the wand shot has read since the implementation
    /// (localSpellHitRatingPercent); before the implementation the header here said this
    /// ruleset had no spell-hit stat, which was stale from the moment the wand
    /// landed (audit D11, correction 2 of section 7). SPELLMOD_RESIST_MISS_CHANCE
    /// (op 16, :3585-3586) is applied to the percentage before the scale, as the
    /// reference does; it has 0 accepted producers. The victim-side terms -
    /// aura 186, aura 160 and CR_HIT_TAKEN_SPELL - and the caster's aura 199
    /// have no producer on either side (audit section 2.5). 2.90: aura 55 on the
    /// character from creature spells (npcViewSpellHitPercent).
    /// 2.91 SCHOOL_IMMUNITY from a creature view on the character.
    bool playerImmuneToSchool(const LocalRealmPlayer& p,uint32_t schoolMask) const {
        return schoolMask&&(localPlayerViewSpellEffects(p,*content).schoolImmunity&schoolMask)!=0;
    }
    /// 2.91 MOD_PACIFY (1) / MOD_PACIFY_SILENCE (2) buffs on the creature itself.
    uint8_t npcBuffPacify(const LocalRealmNpc& n) const {
        uint8_t pacify=0;
        for(const auto& b:n.npcBuffs)if(b.remainingMs||b.indefinite)if(const auto* s=content->spell(b.spellId))pacify=std::max(pacify,s->npcSelfPacify);
        return pacify;
    }
    /// 2.90 SPELL_AURA_MOD_SPELL_HIT_CHANCE on a character: the creature
    /// views whose spell carries it beside its MOD_HIT_CHANCE amount (the view
    /// keeps that one amount for both).
    int32_t npcViewSpellHitPercent(const LocalRealmPlayer& p) const {
        int32_t total=0;
        for(const auto& a:p.harmfulAuras)if(a.hitChancePct)if(const auto* s=content->spell(a.spellId);s&&s->npcSpellHitChance)total+=a.hitChancePct;
        return std::clamp(total,-100,100);
    }
    LocalMeleeOutcome playerSpellHitOutcome(const LocalRealmPlayer& caster,const LocalRealmNpc& target,const LocalSpellDefinition& d) {
        if(d.sourceAlwaysHit)return LocalMeleeOutcome::Hit;
        const int32_t difference=int32_t(localNpcLevelForTarget(target,caster.level))-int32_t(caster.level); // 3.13: victim->getLevelForTarget(this) - the raid boss's three levels
        int32_t hitPercent=difference<3?96-difference:94-(difference-2)*11;
        hitPercent+=localTalentCastModifier(caster,*content,d,16,false);
        // a talent's MOD_SPELL_HIT_CHANCE (m_modSpellHitChance, every school).
        if(caster.classId>=1&&caster.classId<=11&&validLocalTalents(caster))
            for(auto [tid,rank]:caster.talents)if(const auto* s=localTalentSpell(*content,tid,rank);s&&s->passive&&s->unsupportedReason.empty()&&s->passiveSpellHitPct&&
                (s->allowableClasses&(1u<<(caster.classId-1)))&&localTalentPrerequisitesReady(caster,*content,*s)&&localSpellEquipmentReady(caster,*content,*s))hitPercent+=s->passiveSpellHitPct; // 4.511 Player::ApplyItemDependentAuras: Precision with a fitting weapon
        // and a talent's MOD_INCREASES_SPELL_PCT_TO_HIT on the spell's school mask.
        if(caster.classId>=1&&caster.classId<=11&&validLocalTalents(caster))
            for(auto [tid,rank]:caster.talents)if(const auto* s=localTalentSpell(*content,tid,rank);s&&s->passive&&s->unsupportedReason.empty()&&s->passiveSchoolHitPct&&
                (s->passiveSchoolHitMask&d.schoolMask)&&(s->allowableClasses&(1u<<(caster.classId-1)))&&localTalentPrerequisitesReady(caster,*content,*s))hitPercent+=s->passiveSchoolHitPct;
        // the victim's MOD_ATTACKER_SPELL_HIT_CHANCE total by the spell's school (Misery).
        for(const auto& b:target.npcBuffs)if(b.remainingMs&&b.spellHitTakenPct>0&&(b.spellHitTakenSchool&d.schoolMask))hitPercent+=b.spellHitTakenPct;
        // and the creature's own MOD_ATTACKER_SPELL_HIT_CHANCE by its school mask (GetTotalAuraModifierByMiscMask).
        for(const auto& b:target.npcBuffs)if((b.remainingMs||b.indefinite)&&b.attackerSpellHitPct&&(b.attackerSpellHitMask&d.schoolMask))hitPercent+=b.attackerSpellHitPct;
        const int32_t rating=int32_t(localSpellHitRatingPercent(caster,*content)*100.f)+npcViewSpellHitPercent(caster)*100;
        const uint32_t miss=uint32_t(10000-std::clamp(hitPercent*100+rating,100,10000));
        float binaryAverage=0.f;
        // This entry point is called only for a legal hostile player cast.
        if(localBinaryResistApplies(d.schoolMask,true,d.sourceNoCastLog,d.sourceBinary))
            if(const auto* definition=content->npc(target.entry))
                binaryAverage=localAverageResist(localResistanceAfterPenetration(caster,uint32_t(std::max<int64_t>(0,int64_t(localResistanceForMask(definition->resistances,d.schoolMask))+npcBuffResistance(target,d.schoolMask))),d.schoolMask,content.get()), // 4.159
                                                 caster.level,target.level,true);
        return localMagicHitOutcome(miss,binaryAverage,meleeRoll()+1);
    }
    void npcSpellReflectEvent(const LocalRealmNpc& n,const LocalRealmPlayer& target,const LocalSpellDefinition& d,
                             const std::vector<LocalRealmPlayer*>& players) {
        // ReflectEvent supplies only TAKEN_MAGIC_NEG, REFLECT and amount 1;
        // no DamageInfo exists, hence OTHER rather than DAMAGE spell type.
        LocalCombatEvent event{0,n.guid,target.guid,d.id,n.mapId,n.instanceId,1,0,0,LocalCombatEventKind::SpellHit};
        event.outcome=LocalMeleeOutcome::Reflect;event.attackType=LocalCombatAttackType::Magic;
        event.spellTypeMask=4;event.reflectionOnly=true;event.reflectionSource=target.guid;
        emitCombatEvent(event,players);
    }
    /// SpellEffectInfo::CalcValue for one damage effect of a creature spell:
    /// the die roll, the level term (caster level clamped to [BaseLevel,
    /// MaxLevel] minus max(BaseLevel, SpellLevel), truncated), then creature
    /// scaling only for an effect without RealPointsPerLevel.
    uint32_t npcEffectValue(const LocalRealmNpc& n,const LocalSpellDefinition& d,uint32_t low,uint32_t high,float perLevel,bool scalable=true) {
        const uint32_t rolled=low+(high>low?meleeRoll(high-low):0);
        int32_t level=int32_t(n.level);
        if(d.maxLevel&&level>int32_t(d.maxLevel))level=int32_t(d.maxLevel);
        else if(level<int32_t(d.baseLevel))level=int32_t(d.baseLevel);
        level-=int32_t(std::max<uint32_t>(d.baseLevel,d.spellLevel));
        const int64_t base=int64_t(rolled)+(perLevel!=0?int64_t(int32_t(float(level)*perLevel)):0);
        float value=float(base);
        if(perLevel==0&&scalable)value*=npcDamageScale(n,d.npcScales,d.spellLevel);
        return uint32_t(std::clamp(value,0.f,1000000.f));
    }
    uint32_t npcSpellRawDamage(const LocalRealmNpc& n,const LocalSpellDefinition& d) {
        return soloDamage(n,npcEffectValue(n,d,d.damage,std::max(d.damage,d.damageMax),d.damagePerLevel)); // Solo-Balance x1.5 (own value)
    }
    LocalMeleeOutcome npcSpellReflectedHit(LocalRealmNpc& n,const LocalSpellDefinition& d,
                                         const std::vector<LocalRealmPlayer*>& players,uint64_t reflectorGuid) {
        if(n.dead||!n.health||!d.npcOnly||!d.clientSpell||!d.unsupportedReason.empty()||d.sourceDamageClass!=1||!d.damage)
            return LocalMeleeOutcome::Miss;
        const uint32_t raw=npcSpellRawDamage(n,d),effective=std::min(raw,n.health);
        // Unit::SpellDoneCritChance returns -100 for an unowned creature. The
        // reflector's intellect, spellpower and talents never supply a crit.
        if(raw&&!n.lootOwner)n.lootOwner=reflectorGuid;
        npcLowerPlayerDamageReq(n,raw,true); // the reflector is the attacker
        if(raw>=n.health) {
            auto* credit=player(reflectorGuid,players);
            if(!credit)credit=player(n.lootOwner,players);
            if(credit)kill(n,*credit,players);
            else if(const auto* def=content->npc(n.entry)) {
                // The returning missile survives a departed reflector. No
                // unavailable player is recreated merely to award rewards.
                n.health=0;n.dead=true;n.combatEpoch=allocateNpcEpoch();n.targetGuid=0;n.threat={};
                n.snares.clear();n.damageAuras.clear();n.stormstrikeAuras.clear();localResetNpcSpellState(n);
                n.lootMoney=localRollCreatureGold(n.entry,def->money,objectRandom);n.lootable=(def->lootTable.empty()&&!def->loot.empty())||n.lootMoney;n.rolledLoot.clear();n.respawnTimer=npcDeathRespawn(n,def);creatureAIDied(n,0,players);bossEvent(n,kLocalBossFlagDeath,players);
                respawnAt[n.guid]=now+n.respawnTimer;
                for(auto* p:players)if(p) {
                    if(p->attackTarget==n.guid)p->attackTarget=0;
                    if(p->rangedTarget==n.guid)localStopRangedAuto(*p);
                    if(p->comboTarget==n.guid)clearLocalCombo(*p);
                }
                emitCombatEvent(localKillProcEvent(n.guid,n.guid,n.mapId,n.instanceId,false,n.level,false),players);
                emitCombatEvent(localDeathProcEvent(n.guid,n.mapId,n.instanceId,false,n.level),players);
            }
        } else n.health-=raw;
        // Spell.cpp retains the NPC as damage/proc caster; reflectionSource is
        // explanatory attribution only and never enters the caster-owner pair.
        LocalCombatEvent event{0,n.guid,n.guid,d.id,n.mapId,n.instanceId,raw,effective,0,LocalCombatEventKind::SpellDamage,n.dead};
        event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=1;event.reflectionSource=reflectorGuid;
        emitCombatEvent(event,players);return LocalMeleeOutcome::Reflect;
    }
    /// Unit::MeleeDamageBonusTaken / SpellDamageBonusTaken on a player from the
    /// creature views it carries: flat MOD_DAMAGE_TAKEN, then MOD_DAMAGE_PERCENT_TAKEN.
    /// 4.24 MeleeDamageBonusTaken's TakenFlatBenefit also sums the character's
    /// timed buffs on the school (Dampen / Amplify Magic, no physical bit).
    /// P13 `melee`: an attack other than RANGED_ATTACK adds MOD_MELEE_DAMAGE_TAKEN (localPlayerMeleeTakenFlat).
    uint32_t npcDamageTakenByPlayer(const LocalRealmPlayer& p,uint32_t damage,uint32_t schoolMask,bool melee=false) const {
        auto m=localPlayerViewModifiers(p,uint8_t(schoolMask&127u));
        m.damageTakenPct+=wsgDamageTakenPct(p,schoolMask);
        if(content)m.damageTakenPct+=localPlayerSchoolTakenPct(p,*content,schoolMask)+localTalentSchoolTakenPct(p,*content,schoolMask); // 4.378, 4.471
        m.damageTakenPct+=cheatingDeathTakenPct(p); // 4.736
        // the holder's own aura whose zero MOD_DAMAGE_PERCENT_TAKEN its glyph fills (Cloak of Shadows, Divine Plea).
        if(content&&!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId&&(!a.casterGuid||a.casterGuid==p.guid))
            if(const auto* g=content->spell(a.spellId);g&&g->unsupportedReason.empty()&&g->glyphTakenSlot<3&&(g->glyphTakenMask&schoolMask))
                m.damageTakenPct+=std::clamp(localTalentCastModifier(p,*content,*g,g->glyphTakenSlot==0?3:g->glyphTakenSlot==1?12:23,false),-100,0);
        // a worn rune's MOD_DAMAGE_PERCENT_TAKEN of the magic schools.
        if(content&&(schoolMask&126u))if(const float rune=localRuneEquipTotals(p,*content).magicTakenMultiplier;rune!=1.f)
            damage=uint32_t(std::clamp(float(damage)*rune,0.f,1000000.f));
        const int64_t buffFlat=content?localPlayerTakenFlat(p,*content,schoolMask,false)+(melee?localPlayerMeleeTakenFlat(p,*content):0):0;
        if(!m.damageTakenFlat&&!m.damageTakenPct&&!buffFlat)return damage;
        const int64_t flat=std::max<int64_t>(0,int64_t(damage)+m.damageTakenFlat+buffFlat);
        return uint32_t(std::clamp<int64_t>(int64_t(float(flat)*(1.f+float(std::max(-99,m.damageTakenPct))/100.f)),0,1000000));
    }
    /// 4.24 Unit::SpellDamageBonusTaken on a player (Unit.cpp:8941-9036) once a
    /// MOD_DAMAGE_TAKEN meets the spell's school - the creature views' and the
    /// character's timed buffs' (Dampen / Amplify Magic): their sum x the
    /// coefficient (the spell_bonus_data row's direct / dot one; for 0 or less
    /// the caster's CalculateDefaultCoefficient x stack - a creature's or a
    /// character's) x the victim's CalculateLevelPenalty x stack, added to the
    /// damage before every percentage (the talents' and timed buffs'
    /// MOD_DAMAGE_PERCENT_TAKEN, then the views'). Without such a modifier, or
    /// without the spell, the older path runs unchanged.
    uint32_t playerSpellDamageTaken(const LocalRealmPlayer& p,uint32_t raw,uint32_t schoolMask,const LocalSpellDefinition* d,
                                    bool periodic,bool creatureCaster,uint8_t stacks=1) const {
        // spell_dk_spell_deflection: a direct magic hit loses absorbPct at the parry chance - none while
        // casting (IsNonMeleeSpellCast) or controlled (UNIT_STATE_CONTROLLED: stunned, fleeing, confused).
        const auto deflected=[&](uint32_t damage){
            if(periodic||!d||!content||!(schoolMask&126u)||!damage||p.dead||p.castingSpellId||(localPlayerControl(p)&13u))return damage;
            for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(*content,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&
                s->passiveSpellDeflectAbsorbPct&&(s->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,*content,*s)) {
                const float parry=localMeleeStats(p,*content).parry;
                if(parry>0&&float(std::uniform_int_distribution<uint32_t>(0,9999)(meleeRandom))<parry*100.f)
                    damage-=uint32_t(uint64_t(damage)*s->passiveSpellDeflectAbsorbPct/100u);
                break;
            }
            return damage;
        };
        auto m=localPlayerViewModifiers(p,uint8_t(schoolMask&127u));
        m.damageTakenPct+=wsgDamageTakenPct(p,schoolMask);
        if(content)m.damageTakenPct+=localPlayerSchoolTakenPct(p,*content,schoolMask)+localTalentSchoolTakenPct(p,*content,schoolMask); // 4.378, 4.471
        m.damageTakenPct+=cheatingDeathTakenPct(p); // 4.736
        const int64_t flat=content?int64_t(m.damageTakenFlat)+localPlayerTakenFlat(p,*content,schoolMask,false):0;
        if(!d||!flat||!content)return deflected(npcDamageTakenByPlayer(p,localIncomingDamageAfterTalents(p,*content,raw),schoolMask));
        const float stack=float(std::max<uint8_t>(stacks,1));
        float coeff=0.f;
        if(const auto* row=localSpellBonusRow(d->id))coeff=periodic?row->dot:row->direct;
        if(coeff<=0.f)coeff=(creatureCaster?d->takenCoefficientCreature:d->takenCoefficient)[periodic?1:0]*stack;
        const int64_t total=int32_t(float(flat)*coeff*localSpellLevelPenalty(p,*d)*stack);
        const float mod=localTimedDamageMultiplier(p,*content,true)*(1.f+float(std::max(-99,m.damageTakenPct))/100.f)*
            ((schoolMask&126u)?localRuneEquipTotals(p,*content).magicTakenMultiplier:1.f); // 4.114
        if(!std::isfinite(mod)||mod<=0.f)return 0;
        return deflected(uint32_t(std::clamp(float(int64_t(raw)+total)*mod,0.f,1000000.f)));
    }
    /// Unit::DealDamage: any damage (an absorbed hit included) removes the
    /// controls carrying AURA_INTERRUPT_FLAG_TAKE_DAMAGE unless the damaging
    /// spell has SPELL_ATTR4_DAMAGE_DOESNT_BREAK_AURAS.
    // Frost Armor / Ice Armor: the creature's melee hit that landed procs
    // the armor's PROC_TRIGGER_SPELL at it (HandleProcTriggerSpellAuraProc) - the
    // Chilled child cast triggered: its template immunity and magic hit roll,
    // then its snare and its melee slow.
    void playerArmorChill(const LocalRealmPlayer& p,LocalRealmNpc& n) {
        if(n.dead||!n.health||p.dead)return;
        for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
            if(const auto* d=content->spell(a.spellId);d&&d->attackerChillSpell&&d->unsupportedReason.empty()) {
                const auto* child=content->spell(d->attackerChillSpell);
                const auto* def=content->npc(n.entry);
                if(!child||!child->unsupportedReason.empty()||!def)return;
                if(localNpcImmuneToSpell(*def,n,*child,false))return;
                if(localOutcomeNullifiesDamage(playerSpellHitOutcome(p,n,*child)))return;
                applyCharacterSnare(p,n,*child,child->durationMs);
                applyCharacterDebuff(p,n,*child,0,child->durationMs);
                LOG_INFO("[LOCAL_PROC] chill player=",p.guid," spell=",child->id," npc=",n.guid);
                return;
            }
    }
    // Barkskin's EFFECT2 PROC_TRIGGER_SPELL (Dazed, 50411) at a creature whose melee hit
    // landed: ProcChance 0 plus Brambles' SPELLMOD_CHANCE_OF_SUCCESS (Aura::CalcProcChance), cast
    // triggered - its template immunity and magic hit roll, then its snare.
    void playerBarkskinDaze(const LocalRealmPlayer& p,LocalRealmNpc& n) {
        if(n.dead||!n.health||p.dead||!validLocalTalents(p))return;
        if(std::none_of(p.statAuras.begin(),p.statAuras.end(),[&](const auto& a){return a.spellId==22812&&a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId;}))return;
        uint32_t chance=0;
        for(auto [tid,rank]:p.talents)if(const auto* s=localTalentSpell(*content,tid,rank);s&&s->passive&&s->unsupportedReason.empty()&&
            s->passiveBarkskinDazeChance&&localTalentPrerequisitesReady(p,*content,*s)){chance=s->passiveBarkskinDazeChance;break;}
        if(!chance||meleeRoll(99)>=chance)return;
        const auto* child=content->spell(50411);
        const auto* def=content->npc(n.entry);
        if(!child||!child->unsupportedReason.empty()||!def||!child->snarePercent)return;
        if(localNpcImmuneToSpell(*def,n,*child,false))return;
        if(localOutcomeNullifiesDamage(playerSpellHitOutcome(p,n,*child)))return;
        applyCharacterSnare(p,n,*child,child->durationMs);
        LOG_INFO("[LOCAL_PROC] barkskin daze player=",p.guid," npc=",n.guid);
    }
    void npcBreakControlsOnDamage(LocalRealmPlayer& p,const LocalSpellDefinition* damaging,uint32_t damage,bool periodic=false) { // 4.1769 periodic: a DOT tick
        // a self buff's damage-taken charges (Inner Fire, ProcFlags 0x2A8): a
        // melee or ranged auto attack, or a melee or ranged class spell, spends
        // one; the last removes the aura (Aura::ConsumeProcCharges).
        breakStealth(p); // 4.02 Stealth / Prowl's one damage-taken charge
        // and Bone Shield's: a magic class spell too (ProcFlags 0x2A2A8), one
        // charge every 2000 ms at most (spell_proc Cooldown).
        const bool physicalHit=!damaging||damaging->sourceDamageClass==2||damaging->sourceDamageClass==3;
        const bool magicHit=damaging&&damaging->sourceDamageClass==1;
        if(physicalHit||magicHit)
            for(auto& a:p.statAuras)if(a.remainingMs&&a.procCharges&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
                if(const auto* d=content->spell(a.spellId);d&&d->buffTakenCharges&&(physicalHit||d->buffTakenChargesMagic)) {
                    if(d->buffTakenChargeCooldownMs) {
                        auto& ready=takenChargeReadyMs[{p.guid,a.spellId}];
                        if(authorityClockMs<ready)continue;
                        ready=authorityClockMs+d->buffTakenChargeCooldownMs;
                    }
                    if(!--a.procCharges){a.remainingMs=0;LOG_INFO("[LOCAL_AURA] charges spent player=",p.guid," spell=",a.spellId);}
                }
        if(damaging&&damaging->sourceDamageDoesNotBreakAuras)return;
        // Unit::DealDamage's RemoveAurasWithInterruptFlags(TAKE_DAMAGE) on the
        // character's own timed auras (Levitate, Water Walking).
        for(auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
            if(const auto* d=content->spell(a.spellId);d&&!d->passive&&(d->auraInterruptFlags&kLocalAuraInterruptTakeDamage)&&d->unsupportedReason.empty()) {
                a.remainingMs=0;LOG_INFO("[LOCAL_AURA] damage ends player=",p.guid," spell=",a.spellId);
            }
        if(!lightwellGuards.empty())lightwellRenewDamaged(p,damage); // 4.169
        // and a bandage's PERIODIC_HEAL on the character (its channel then
        // has nothing left to hold).
        for(auto& a:periodicHeals)if(a.target==p.guid&&a.remaining)
            if(const auto* d=content->spell(a.spell);d&&d->bandage&&(d->auraInterruptFlags&kLocalAuraInterruptTakeDamage)) {
                a.remaining=0;LOG_INFO("[LOCAL_AURA] damage ends player=",p.guid," spell=",a.spell);
            }
        // Entries end in place (remaining 0) and are erased by tickNpcPeriodic,
        // which may be iterating them right now. A control carrying Spell.dbc
        // proc charges instead spends one per damaging hit at its proc chance
        // (AuraEffect::CheckEffectProc / Aura::ConsumeProcCharges) and ends
        // with the last one.
        for(auto& a:npcPeriodic)if(a.target==p.guid&&a.control&&a.remaining) {
            if(!damage||(damaging&&damaging->id==a.spell&&a.remaining==a.durationMs))continue;
            bool broken=a.breakOnDamage;
            // Aura::TriggerProcOnEvent on a damage-taken proc (one chance
            // roll): AuraEffect::HandleBreakableCCAuraProc takes the damage off
            // the control's amount and removes it at zero, then a charge goes.
            // a direct-only proc mask (PROC_TAKEN_DIRECT) is never procced by a periodic tick.
            if(!broken&&a.procBreaks&&!(periodic&&a.procBreakDirect)&&(a.breakChance>=100||meleeRoll(99)<a.breakChance)) {
                const int64_t left=int64_t(a.breakAmount)-int64_t(damage);
                if(left<=0)broken=true;else a.breakAmount=int32_t(left);
                if(!broken&&a.breakCharges&&!--a.breakCharges)broken=true;
            }
            if(!broken)continue;
            npcControlEnded(a,&p);npcAuraRemoved(a);a.remaining=0;a.control=0;
            LOG_INFO("[LOCAL_NPC_AURA] broken npc=",a.caster," spell=",a.spell," target=",p.guid);
        }
    }
    /// 2.80 Aura::TriggerProcOnEvent on the cursed player's own melee hit
    /// (procFlag: PROC_FLAG_DONE_MELEE_AUTO_ATTACK 0x4 or
    /// DONE_SPELL_MELEE_DMG_CLASS 0x10): at the aura's chance the player casts
    /// the trigger on itself (HandleProcTriggerSpellAuraProc,
    /// TARGET_UNIT_CASTER) - school damage by SpellEffectInfo::CalcValue with
    /// the player's level, then Unit::DealDamage from the player to itself.
    void npcPlayerMeleeProcs(LocalRealmPlayer& p,uint32_t procFlag,const std::vector<LocalRealmPlayer*>& players,uint64_t victimGuid=0) {
        for(size_t i=0;i<npcPeriodic.size();++i) {
            const auto a=npcPeriodic[i];
            if(a.target!=p.guid||!a.remaining||!a.procSpell||p.dead||!p.health)continue;
            if(!(a.procFlags&procFlag)&&!(procFlag==0x4u&&(a.procFlags&0x10u)&&content->spell(a.spell)&&content->spell(a.spell)->npcPlayerProcAtVictim))continue; // P14 round 6 F1b a victim proc takes the DONE_SPELL_MELEE bit at the auto attack too
            const auto* aura=content->spell(a.spell);if(!aura||aura->npcPlayerProcSpellId!=a.procSpell)continue;
            if(aura->npcPlayerProcSchoolMask)continue; // P14 a school-filtered curse procs from npcPlayerSchoolProcs alone
            if(a.procChance<100&&meleeRoll(99)>=a.procChance)continue;
            // P14 round 6 F1b HandleProcTriggerDamageAuraProc: the damage goes to the proc target, the unit the character hit.
            // GERATEN: dealt as the character's own typed spell damage (damageNpc), no hit roll, crit or damage-done modifiers.
            if(aura->npcPlayerProcAtVictim) {
                auto* victim=victimGuid?npc(victimGuid):nullptr;if(!victim||victim->dead)continue;
                int64_t level=p.level;
                if(aura->npcPlayerProcMaxLevel&&level>aura->npcPlayerProcMaxLevel)level=aura->npcPlayerProcMaxLevel;
                else if(level<aura->npcPlayerProcBaseLevel)level=aura->npcPlayerProcBaseLevel;
                level-=aura->npcPlayerProcSpellLevel;
                const int32_t span=aura->npcPlayerProcHigh-aura->npcPlayerProcLow;
                const int64_t raw=int64_t(aura->npcPlayerProcLow)+(span>0?int64_t(meleeRoll(uint32_t(span))):0)+int64_t(float(level)*aura->npcPlayerProcPerLevel);
                damageNpc(*victim,p,uint32_t(std::clamp<int64_t>(raw,0,1000000)),players,false,a.procSpell);
                continue;
            }
            npcPlayerProcSelfDamage(p,*aura,a.procSpell,players);
        }
    }
    /// P14 the generator's player_school_damage_proc: Aura::TriggerProcOnEvent for every typed damage the character takes
    /// (procFlag: TAKEN_MELEE_AUTO_ATTACK 0x8, TAKEN_SPELL_MELEE / RANGED / NONE / MAGIC_DMG_CLASS 0x20 / 0x200 / 0x2000 / 0x20000,
    /// TAKEN_PERIODIC 0x80000) whose school the spell_proc row names (SpellMgr::CanSpellTriggerProcOnEvent, SpellMgr.cpp:900; its
    /// SpellTypeMask DAMAGE on the spell events, SpellMgr.cpp:908). A hit of the aura's own trigger never procs it
    /// (Aura::GetProcEffectMask, SpellAuras.cpp:2146). The trigger as npcPlayerMeleeProcs casts it (Curse of Burning Shadows 36541).
    /// A hostile spell hit without damage (damage false: PROC_SPELL_TYPE_NO_DMG_HEAL) procs only the default rows' auras (mask bit 0x80,
    /// SpellTypeMask PROC_SPELL_TYPE_MASK_ALL; Judgement of Darkness 34112 - its own landing too, the aura being applied in
    /// Spell::DoSpellHitOnUnit before Spell::DoAllEffectOnTarget's ProcSkillsAndAuras).
    void npcPlayerSchoolProcs(LocalRealmPlayer& p,uint32_t procFlag,uint32_t schoolMask,uint32_t spell,const std::vector<LocalRealmPlayer*>& players,bool damage=true,uint64_t source=0) {
        for(size_t i=0;i<npcPeriodic.size();++i) {
            const auto a=npcPeriodic[i];
            if(a.target!=p.guid||!a.remaining||!a.procSpell||p.dead||!p.health||(spell&&spell==a.procSpell))continue;
            const auto* aura=content->spell(a.spell);
            if(!aura||aura->npcPlayerProcSpellId!=a.procSpell||!(aura->npcPlayerProcSchoolMask&schoolMask&0x7fu)||!(aura->npcProcFlags&procFlag)||
               (!damage&&!(aura->npcPlayerProcSchoolMask&0x80u)))continue;
            // P14 F6 spell_utgarde_pinnacle_beast_mark's CheckProc: the damage's attacker is a beast creature (CREATURE_TYPE_BEAST 1), damage above 0.
            if(aura->npcPlayerProcBeastOnly) {
                const auto* attacker=source?npc(source):nullptr;
                if(!damage||!attacker||localNpcCreatureType(attacker->entry)!=1u)continue;
            }
            if(a.procChance<100&&meleeRoll(99)>=a.procChance)continue;
            npcPlayerProcSelfDamage(p,*aura,a.procSpell,players);
        }
    }
    /// 2.80 the cursed character's trigger at itself: SpellEffectInfo::CalcValue with its level, then Unit::DealDamage to itself.
    void npcPlayerProcSelfDamage(LocalRealmPlayer& p,const LocalSpellDefinition& d,uint32_t procSpell,const std::vector<LocalRealmPlayer*>& players) {
        {
            const auto* aura=&d;
            int64_t level=p.level;
            if(aura->npcPlayerProcMaxLevel&&level>aura->npcPlayerProcMaxLevel)level=aura->npcPlayerProcMaxLevel;
            else if(level<aura->npcPlayerProcBaseLevel)level=aura->npcPlayerProcBaseLevel;
            level-=aura->npcPlayerProcSpellLevel;
            const int32_t span=aura->npcPlayerProcHigh-aura->npcPlayerProcLow;
            const int64_t raw=int64_t(aura->npcPlayerProcLow)+(span>0?int64_t(meleeRoll(uint32_t(span))):0)+int64_t(float(level)*aura->npcPlayerProcPerLevel);
            playerSelfSpellDamage(p,procSpell,aura->npcPlayerProcSchool,uint32_t(std::clamp<int64_t>(raw,0,1000000)),players);
        }
    }
    /// 3.49 Unit::CalcAbsorbResist with a character as the victim: the gate
    /// (no NORMAL school, no HOLY against a player, not binary or NO_CAST_LOG),
    /// GetEffectiveResistChance of the character's resistance for the mask and
    /// the attacker's level, one rand_norm(), `damage * bucket / 10` resisted -
    /// before the absorbs.
    uint32_t playerPartialResist(const LocalRealmPlayer& victim,uint8_t attackerLevel,uint32_t damage,uint32_t schoolMask,const LocalSpellDefinition* d) {
        if(!damage||!localPartialResistApplies(schoolMask,false,d&&d->sourceNoCastLog,d&&d->sourceBinary))return 0;
        const auto average=localAverageResist(localResistanceForMask(localPlayerResistances(victim,*content),schoolMask),attackerLevel,victim.level,false);
        return localResistedAmount(damage,localPartialResistBucket(average,float(meleeRoll())/10000.f));
    }
    /// 4.872 Player::DurabilityPointsLoss: the item's durability less the points, at least 0; at 0 it is broken and its
    /// mods come off (the stats recompute). Player::DurabilityLoss: max x percent, at least 1 point.
    bool durabilityPointsLoss(LocalItemStack& s,uint32_t points) {
        auto& i=s.instance;if(!i.maxDurability||!points||!i.curDurability)return false;
        i.curDurability-=std::min(i.curDurability,points);return true;
    }
    /// Player::DurabilityLossAll: every worn item (and with `inventory` every item carried in the backpack and bags).
    void durabilityLossAll(LocalRealmPlayer& p,uint32_t percent,bool inventory) {
        normalizeLocalInventory(p);
        std::vector<const LocalItemStack*> worn;
        for(size_t slot=0;slot<p.equipment.size();++slot)if(const auto* s=localWornStack(p,slot))worn.push_back(s);
        bool changed=false;
        for(auto& s:p.inventory) {
            if(!s.itemId||!s.instance.maxDurability)continue;
            if(!inventory&&std::find(worn.begin(),worn.end(),&s)==worn.end())continue;
            changed=durabilityPointsLoss(s,std::max<uint32_t>(1,uint32_t(double(s.instance.maxDurability)*double(percent)/100.0)))||changed;
        }
        if(changed){stats(p,*content,false);LOG_INFO("[LOCAL_DURABILITY] loss player=",p.guid," pct=",percent,inventory?" (inventory)":"");}
    }
    /// Unit::Kill of a character by a creature outside a battleground: DurabilityLossAll(DurabilityLoss.OnDeath / 100).
    void durabilityDeathLoss(LocalRealmPlayer& p) {
        if(!p.dead||scoreWorld(p))return;
        durabilityLossAll(p,kLocalDurabilityLossOnDeathPct,false);
    }
    /// Unit::DealDamage's random wear (DurabilityLossChance.Damage 0.5 %): one point off the item in a random equipment slot.
    void durabilityWearRoll(LocalRealmPlayer& p) {
        if(p.dead||meleeRoll(9999)>=kLocalDurabilityLossDamageChanceBp)return; // meleeRoll is inclusive
        const size_t slot=meleeRoll(18); // urand(0, EQUIPMENT_SLOT_END - 1)
        if(auto* s=localWornStack(p,slot);s&&durabilityPointsLoss(*s,1)&&!s->instance.curDurability)stats(p,*content,false);
    }
    /// 4.876 AchievementMgr::UpdateAchievementCriteria at the character's map, area and team (unix seconds).
    LocalAchievementContext achievementContext(const LocalRealmPlayer& p) const {
        LocalAchievementContext ctx;ctx.mapId=p.mapId;ctx.now=uint32_t(std::time(nullptr));
        // P15 the running holidays (IsHolidayActive) for the HOLIDAY data rows.
        if(content)for(const auto& e:content->worldEvents)if(e.holidayId&&holidayActive(e.holidayId)&&
            std::find(ctx.activeHolidays.begin(),ctx.activeHolidays.end(),e.holidayId)==ctx.activeHolidays.end())ctx.activeHolidays.push_back(e.holidayId);
        if(const auto at=playerAreas.find(p.guid);at!=playerAreas.end())ctx.areaId=at->second.second;
        ctx.horde=p.race==2||p.race==5||p.race==6||p.race==8||p.race==10;
        ctx.sourceHasAura=[this,pp=&p](uint32_t spell){return playerHasAura(*pp,spell);}; // 4.1899 S_AURA
        if(p.vehicleGuid)for(const auto& n:npcs)if(n.guid==p.vehicleGuid){ctx.vehicleEntry=n.entry;break;} // 4.1899 GetVehicleBase
        // AchievementCriteriaData::Meets' MAP_DIFFICULTY (the instance save's difficulty) and MAP_PLAYER_COUNT
        // (Map::GetPlayersCountExceptGMs of the character's map instance).
        if(p.instanceId) {
            for(const auto& s:instances)if(s.id==p.instanceId){ctx.difficulty=s.difficulty;break;}
            if(auraOwnerProvider)for(const auto* other:auraOwnerProvider())
                if(other&&other->mapId==p.mapId&&other->instanceId==p.instanceId)++ctx.players;
            if(!ctx.players)ctx.players=1;
            if(const auto met=instanceCriteriaMet.find(p.instanceId);met!=instanceCriteriaMet.end())ctx.metCriteria=met->second; // 4.1871
            // the death-failed flags and the DONE bosses (InstanceScript::GetBossState) of the character's instance.
            if(const auto bad=instanceCriteriaFailed.find(p.instanceId);bad!=instanceCriteriaFailed.end())ctx.failedCriteria=bad->second;
            if(const auto mk=instanceCharacterMarks.find(p.instanceId);mk!=instanceCharacterMarks.end()) // 4.1899 this character's marks
                for(const auto& [c,guid]:mk->second)if(guid==p.guid)ctx.characterMarks.push_back(c);
            for(uint32_t boss=0;boss<64;++boss)if(bossState(p.instanceId,boss)==kLocalBossDone)ctx.bossDoneMask|=uint64_t(1)<<boss;
        }
        return ctx;
    }
    float achievementSyncSeconds=0,exploreSeconds=0,achievementTimerSeconds=0;
    /// 4.1895 InstanceScript::DoStartTimedAchievement: StartTimedAchievement for every character in the instance.
    void startTimedAchievement(uint32_t instanceId,uint32_t mapId,uint32_t type,uint32_t entry) {
        if(!instanceId||!auraOwnerProvider)return;
        for(auto* p:auraOwnerProvider())
            if(p&&p->gameplayInitialized&&p->mapId==mapId&&p->instanceId==instanceId)localAchievementStartTimed(*p,type,entry);
    }
    /// 4.1895 InstanceScript::DoUpdateAchievementCriteria for every character in the instance.
    void instanceAchievementUpdate(uint32_t instanceId,uint32_t mapId,uint32_t type,uint32_t misc1,uint64_t misc2=0) {
        if(!instanceId||!auraOwnerProvider)return;
        for(auto* p:auraOwnerProvider())
            if(p&&p->gameplayInitialized&&p->mapId==mapId&&p->instanceId==instanceId)achievementEvent(*p,type,misc1,misc2); // no target unit (nullptr)
    }
    /// 4.1895 InstanceScript::DoStopTimedAchievement: RemoveTimedAchievement for every character in the instance.
    void stopTimedAchievement(uint32_t instanceId,uint32_t mapId,uint32_t type,uint32_t entry) {
        if(!instanceId||!auraOwnerProvider)return;
        for(auto* p:auraOwnerProvider())
            if(p&&p->gameplayInitialized&&p->mapId==mapId&&p->instanceId==instanceId)localAchievementStopTimed(*p,type,entry);
    }
    /// 4.877 Player::CheckAreaExploreAndOutdoor at each zone update (a second): a living character not in flight sets
    /// its area's PLAYER_EXPLORED_ZONES bit the first time, gains the area's exploration experience and updates
    /// EXPLORE_AREA.
    bool exploreTick(float seconds,const std::vector<LocalRealmPlayer*>& players) {
        exploreSeconds+=seconds;
        if(exploreSeconds<1.f)return false;
        exploreSeconds=0;
        bool changed=false;
        for(auto* p:players) {
            if(!p||!p->gameplayInitialized||p->dead||p->ghost||!p->health||p->flight.active)continue;
            const auto at=playerAreas.find(p->guid);
            if(at==playerAreas.end())continue;
            const uint32_t areaId=at->second.second?at->second.second:at->second.first;
            const auto* area=areaId?localExploreArea(areaId):nullptr;
            if(!area)continue;
            auto& word=p->exploredZones[area->exploreFlag/32];
            const uint32_t bit=1u<<(area->exploreFlag%32);
            if(word&bit)continue;
            word|=bit;
            const uint32_t xp=localExplorationXp(p->level,area->areaLevel,soloXpRate()); // Rate.XP.Explore
            if(xp)experience(*p,*content,xp);
            p->lastExploredArea=areaId;p->lastExploredXp=xp;++p->exploredRevision;changed=true;
            achievementEvent(*p,LocalAchievementType::ExploreArea,areaId);
            LOG_INFO("[LOCAL_EXPLORE] player=",p->guid," area=",areaId," xp=",xp);
        }
        return changed;
    }
    /// 4.876 CheckAllAchievementCriteria's state types, every two seconds for each initialized character.
    bool achievementsTick(float seconds,const std::vector<LocalRealmPlayer*>& players) {
        exploreTick(seconds,players); // 4.877
        // AchievementMgr::UpdateTimedAchievements(diff) for the characters with a running timer.
        bool timersExpired=false;
        achievementTimerSeconds+=std::max(0.f,seconds);
        if(const auto ms=uint32_t(achievementTimerSeconds*1000.f)) {
            achievementTimerSeconds-=float(ms)/1000.f;
            for(auto* p:players)if(p&&!p->achievementTimers.empty()&&localAchievementTimersTick(*p,ms))timersExpired=true;
        }
        achievementSyncSeconds+=seconds;
        if(achievementSyncSeconds<2.f)return timersExpired;
        achievementSyncSeconds=0;
        bool changed=timersExpired;
        for(auto* p:players)if(p&&p->gameplayInitialized) {
            const auto before=p->achievementProgress.size()+p->achievementsEarned.size()*65536u;
            std::vector<uint32_t> earned;
            localAchievementSync(*p,achievementContext(*p),earned);
            achievementRewards(*p,earned);
            changed=changed||!earned.empty()||before!=p->achievementProgress.size()+p->achievementsEarned.size()*65536u;
        }
        return changed;
    }
    /// 4.878 AchievementMgr::CompletedAchievement's reward: the title of the character's team (SetTitle) and the item
    /// the sender creature mails (MailDraft with the reward's subject and text).
    void achievementRewards(LocalRealmPlayer& p,const std::vector<uint32_t>& earned) {
        const bool horde=p.race==2||p.race==5||p.race==6||p.race==8||p.race==10;
        for(const auto id:earned) {
            LOG_INFO("[LOCAL_ACHIEVEMENT] player=",p.guid," earned=",id);
            const auto* reward=localAchievementReward(id);
            if(!reward)continue;
            if(const uint32_t bit=horde?reward->titleHorde:reward->titleAlliance;bit&&bit<kLocalMaxTitleIndex)p.knownTitles[bit/32]|=1u<<(bit%32);
            if(reward->item&&pendingQuestMails.size()<256) {
                LocalPendingQuestMail mail;mail.recipient=p.guid;
                if(const auto* npc=reward->sender&&content?content->npc(reward->sender):nullptr)mail.sender=npc->name;
                mail.subject=reward->subject;mail.body=reward->body;mail.items.push_back(LocalItemStack{reward->item,1});
                pendingQuestMails.push_back(std::move(mail));
            }
        }
    }
    void achievementEvent(LocalRealmPlayer& p,uint32_t type,uint32_t misc1,uint64_t misc2=0,std::function<bool(uint32_t)> targetHasAura={}) {
        std::vector<uint32_t> earned;
        auto ctx=achievementContext(p);ctx.targetHasAura=std::move(targetHasAura); // 4.1898 T_AURA's target unit
        localAchievementUpdate(p,type,misc1,misc2,ctx,earned);
        achievementRewards(p,earned);
    }
    /// 4.887 a character's team: its battleground team, else its race's (Player::GetTeamId).
    uint8_t pvpTeamOf(const LocalRealmPlayer& p) {
        if(const auto* world=scoreWorld(p))for(const auto& m:world->members)if(m.guid==p.guid&&!m.departed)return m.team;
        return p.race&&p.race<=32&&((1u<<(p.race-1))&kLocalRaceMaskAlliance)?0:1;
    }
    /// P15 Player::KilledPlayerCredit (KillRewarder::_RewardPlayer, outside a battleground, for each rewarded group member whatever the
    /// honour): the first INCOMPLETE quest of the log with a RequiredPlayerKills objective whose zone (QuestSortID: Icecrown for No
    /// Mercy! 13233 / Make Them Pay! 13234) is the killer's own gets one more kill (KilledPlayerCreditForQuest: up to the required
    /// count, then CanCompleteQuest) - "there is only one quest per zone". NOT kept: the raid-group gate (a raid group only for a
    /// quest IsAllowedInRaid) - see the report.
    void pvpKillQuestCredit(LocalRealmPlayer& p) {
        if(!content||scoreWorld(p))return;
        const auto at=playerAreas.find(p.guid);if(at==playerAreas.end()||!at->second.first)return;
        for(auto& q:p.quests) {
            if(q.status!=LocalQuestStatus::Active)continue;
            const auto* def=content->quest(q.id);if(!def)continue;
            q.progress.resize(def->objectives.size(),0);
            for(size_t i=0;i<def->objectives.size();++i) {
                const auto& o=def->objectives[i];
                if(o.type!=LocalQuestObjective::Type::Pvp||o.entry!=at->second.first)continue;
                if(q.progress[i]<o.count)++q.progress[i];
                questStatus(p,*content);
                LOG_INFO("[LOCAL_QUEST] pvp kill credit player=",p.guid," quest=",q.id," ",q.progress[i],"/",o.count);
                return;
            }
        }
    }
    /// 4.887 KillRewarder at a character's death by another character: the killer's party members alive on the map
    /// within 74 yards share it, each Player::RewardHonor(victim, groupsize) - none in an arena, none of the victim's
    /// team, none at a victim of the member's grey level; ceil(hk_honor_at_level_f(level) x (victim - grey) /
    /// (level - grey)) / groupsize honour, the kill counters (today, lifetime) and the honourable-kill criteria.
    void honorableKill(uint64_t killerGuid,LocalRealmPlayer& victim,const std::vector<LocalRealmPlayer*>& players) {
        LocalRealmPlayer* killer=nullptr;
        killerGuid=charmRewardGuid(killerGuid); // P4 Unit::Kill's GetCharmerOrOwnerPlayerOrPlayerItself: the charmer's honour
        for(auto* p:players)if(p&&p->guid==killerGuid)killer=p;
        if(!killer||killer==&victim)return;
        if(const auto* world=scoreWorld(*killer);world&&world->arena)return;
        // Player::RewardHonor: a victim under SPELL_AURA_NO_PVP_CREDIT (Resurrection Sickness 15007, Honorless
        // Target 2479, the inactive 43681) yields no honour and no kill.
        if(std::any_of(victim.statAuras.begin(),victim.statAuras.end(),[](const LocalStatAura& a){
               return a.remainingMs&&(a.spellId==15007||a.spellId==2479||a.spellId==43681);}))return;
        const auto party=partyOf(killer->guid);
        std::vector<LocalRealmPlayer*> group;
        for(auto* p:players) {
            if(!p||(p!=killer&&(!party||partyOf(p->guid)!=party)))continue;
            if(p!=killer&&(p->dead||!p->health||p->mapId!=victim.mapId||p->instanceId!=victim.instanceId))continue;
            const float dx=p->x-victim.x,dy=p->y-victim.y,dz=p->z-victim.z;
            if(p!=killer&&dx*dx+dy*dy+dz*dz>74.f*74.f)continue;
            group.push_back(p);
        }
        const uint32_t day=uint32_t(std::time(nullptr)/86400);
        for(auto* p:group) {
            if(pvpTeamOf(*p)==pvpTeamOf(victim))continue;
            pvpKillQuestCredit(*p); // P15 _RewardPlayer: KilledPlayerCredit beside the honour (a grey victim still counts)
            const uint8_t grey=localProcGrayLevel(p->level);
            if(victim.level<=grey||p->level<=grey)continue;
            float honor=std::ceil(float(p->level)*1.55f*float(victim.level-grey)/float(p->level-grey));
            if(group.size()>1)honor/=float(group.size());
            if(p->honorKillDay!=day){p->honorKillDay=day;p->todayHonorableKills=0;} // Player::UpdateHonorFields
            if(p->todayHonorableKills<0xFFFF)++p->todayHonorableKills;
            if(p->lifetimeHonorableKills<0xFFFFFFFFu)++p->lifetimeHonorableKills;
            const auto ctx=achievementContext(*p);
            achievementEvent(*p,LocalAchievementType::EarnHonorableKill,0);
            achievementEvent(*p,LocalAchievementType::HkClass,victim.classId);
            achievementEvent(*p,LocalAchievementType::HkRace,victim.race);
            if(ctx.areaId)achievementEvent(*p,LocalAchievementType::HonorableKillAtArea,ctx.areaId);
            achievementEvent(*p,LocalAchievementType::HonorableKill,1);
            const auto awarded=uint32_t(std::max(0.f,honor));
            p->honorPoints=p->afkInactiveMs?p->honorPoints:localAddHonorPoints(p->honorPoints,awarded);
            // P20 LAN268 RewardHonor's SMSG_PVP_CREDIT: the honour, the victim, its LIFETIME_MAX_PVP_RANK (0: AzerothCore
            // 4e80596 never sets that byte); none while SPELL_AURA_PLAYER_INACTIVE holds the character.
            if(!p->afkInactiveMs)localPushKillRecord(*p,{0,awarded,0,kLocalKillPvpCredit,0,victim.guid});
            if(auto* world=scoreWorld(*p))if(auto* row=scoreRow(*world,p->guid))localPvpScoreAdd(row->bonusHonor,awarded);
            LOG_INFO("[LOCAL_HONOR] kill player=",p->guid," victim=",victim.guid," honor=",awarded," lifetime=",p->lifetimeHonorableKills);
        }
    }
    /// P20 LAN268 Unit::Kill's SMSG_PARTYKILLLOG (killer, victim) when a character lands the killing blow on a rewarded
    /// victim: Group::BroadcastPacket to every member of the killer's group wherever it is, else to the killer alone.
    void partyKillLog(uint64_t killerGuid,uint64_t victimGuid,const std::vector<LocalRealmPlayer*>& players) {
        LocalRealmPlayer* killer=nullptr;
        for(auto* p:players)if(p&&p->guid==killerGuid)killer=p;
        if(!killer||killerGuid==victimGuid)return;
        const auto party=partyOf(killerGuid);
        for(auto* p:players)if(p&&(p==killer||(party&&partyOf(p->guid)==party)))
            localPushKillRecord(*p,{0,0,0,kLocalKillPartyKill,killerGuid,victimGuid});
    }
    /// 4.890 Battleground::HandleKillPlayer: SCORE_HONORABLE_KILLS for the killer and every member of its team alive
    /// within the group reward distance (74 yards) of the victim - in a battleground, not an arena.
    void battlegroundKillScore(uint64_t killerGuid,const LocalRealmPlayer& victim,const std::vector<LocalRealmPlayer*>& players) {
        if(!killerGuid||killerGuid==victim.guid)return;
        LocalRealmPlayer* killer=nullptr;for(auto* p:players)if(p&&p->guid==killerGuid)killer=p;
        if(!killer)return;
        auto* world=scoreWorld(*killer);if(!world||world->arena||world!=scoreWorld(victim))return;
        alteracValleyPlayerKilled(*world,victim); // 4.909
        const uint8_t team=pvpTeamOf(*killer);
        for(auto* p:players) {
            if(!p||scoreWorld(*p)!=world||pvpTeamOf(*p)!=team)continue;
            if(p!=killer) {
                if(p->dead||!p->health||p->mapId!=victim.mapId||p->instanceId!=victim.instanceId)continue;
                const float dx=p->x-victim.x,dy=p->y-victim.y,dz=p->z-victim.z;
                if(dx*dx+dy*dy+dz*dz>74.f*74.f)continue;
            }
            if(auto* row=scoreRow(*world,p->guid))localPvpScoreAdd(row->honorableKills,uint32_t(1));
        }
    }
    /// 4.879 Battleground::EndBattleground: UpdateAchievementCriteria(WIN_BG, mapId) for each member of the winning team.
    void battlegroundWinAchievements(uint64_t match,uint8_t team,const std::vector<LocalRealmPlayer*>& supplied) {
        auto owners=supplied;
        if(auraOwnerProvider)for(auto* owner:auraOwnerProvider())owners.push_back(owner);
        std::set<uint64_t> visited;
        for(auto* owner:owners) {
            if(!owner||!visited.insert(owner->guid).second)continue;
            auto* world=scoreWorld(*owner);if(!world||world->match!=match||world->arena)continue;
            const bool member=std::any_of(world->members.begin(),world->members.end(),[&](const auto& m){
                return m.guid==owner->guid&&!m.departed&&m.team==team;});
            if(member)achievementEvent(*owner,LocalAchievementType::WinBg,world->mapId);
        }
        battlegroundWeekendRewards(match,team,supplied);
    }
    /// 4.967 Battleground::EndBattleground on a Call to Arms weekend (BattlegroundMgr::IsBGWeekend of the map's
    /// holiday, its game_event here): the winners UpdatePlayerScore(SCORE_BONUS_HONOR, GetBonusHonorFromKill(30, or 15
    /// after the day's first such win)), 25 arena points at level 71 or above on the first win, SetRandomWinner and the
    /// "Call to Arms!" quest criteria; the losers GetBonusHonorFromKill(5). 4.968 the same for a Random Battleground (IsRandom).
    void battlegroundWeekendRewards(uint64_t match,uint8_t team,const std::vector<LocalRealmPlayer*>& supplied) {
        const auto level=bgEndRewardLevel.find(match);
        if(level==bgEndRewardLevel.end()||!level->second)return;
        auto owners=supplied;
        if(auraOwnerProvider)for(auto* owner:auraOwnerProvider())owners.push_back(owner);
        const uint32_t day=uint32_t((std::time(nullptr)-6*3600)/86400)+1;
        std::set<uint64_t> visited;
        for(auto* owner:owners) {
            if(!owner||!visited.insert(owner->guid).second)continue;
            auto* world=scoreWorld(*owner);if(!world||world->match!=match||world->arena)continue;
            const auto weekend=localBattlegroundWeekendEvent(world->mapId);
            // IsRandom() || BattlegroundMgr::IsBGWeekend(GetBgTypeID(true))
            if(!bgRandomMatches.count(match)&&(!weekend.event||!std::binary_search(activeWorldEvents.begin(),activeWorldEvents.end(),weekend.event)))continue;
            const auto member=std::find_if(world->members.begin(),world->members.end(),[&](const auto& m){return m.guid==owner->guid&&!m.departed;});
            if(member==world->members.end())continue;
            auto* row=scoreRow(*world,owner->guid);if(!row)continue;
            const bool firstWin=owner->randomBgWinDay!=day;
            const bool winner=member->team==team;
            const uint32_t kills=winner?(firstWin?30u:15u):5u;
            const uint32_t honor=localBgBonusHonorFromKill(level->second,kills);
            owner->honorPoints=owner->afkInactiveMs?owner->honorPoints:localAddHonorPoints(owner->honorPoints,honor);
            if(!owner->afkInactiveMs)localPushKillRecord(*owner,{0,honor,0,kLocalKillPvpCredit,0,0}); // P20 LAN268 RewardHonor(nullptr, 1, honor)
            localPvpScoreAdd(row->bonusHonor,honor);
            // Player::RewardHonor's battleground experience of a victimless award: honor * (3 + level * 0.30).
            if(owner->level<80&&honor)experience(*owner,*content,uint32_t(float(honor)*(3.0f+float(owner->level)*0.30f)));
            if(!winner)continue;
            if(firstWin&&owner->level>=71)owner->arenaPoints=std::min<uint32_t>(10000,owner->arenaPoints+25u);
            owner->randomBgWinDay=day;
            for(const auto quest:weekend.quests)if(quest)achievementEvent(*owner,LocalAchievementType::CompleteQuest,quest);
            LOG_INFO("[LOCAL_BG_WEEKEND] player=",owner->guid," match=",match," honor=",honor," first=",firstWin?1:0);
        }
    }
    /// 4.871 Player::EnvironmentalDamage: DAMAGE_LAVA through Unit::CalcAbsorbResist (fire), the rest as it comes;
    /// Unit::DealDamage as SELF_DAMAGE - a lethal amount kills with no killer, the fall's death path.
    /// 4.1546 Player::EnvironmentalDamage's IsImmuneToEnvironmentalDamage (local_environment_rules.hpp): every type but
    /// DAMAGE_FALL_TO_VOID is refused under any SCHOOL_IMMUNITY (isTotalImmune). A death by DAMAGE_FALL costs
    /// durability, the others none (DealDamage's SELF_DAMAGE passes durabilityLoss false).
    uint32_t environmentalDamage(LocalRealmPlayer& p,uint32_t damage,uint32_t schoolMask,const std::vector<LocalRealmPlayer*>& players,uint8_t environment=0xff) {
        if(p.dead||!p.health||!damage)return 0;
        if(localEnvironmentImmune(environment,p.dead,localPlayerViewSpellEffects(p,*content).schoolImmunity))return 0;
        uint32_t resisted=0,absorbed=0;
        if(schoolMask) {
            resisted=playerPartialResist(p,p.level,damage,schoolMask,nullptr);
            const uint32_t left=damage-resisted;
            damage=localAbsorbDamage(p,*content,left,uint8_t(schoolMask),localFrostWardingChance(p,*content)?meleeRoll(99):100u,npcHealThrough());
            absorbed=left-std::min(left,damage);
        }
        // P20 LAN272 the EnvironmentalDamageLog to the set, the victim too (SendMessageToSet(true)) - before DealDamage, a fully
        // absorbed hit included; DAMAGE_FALL_TO_VOID is sent as DAMAGE_FALL. 0xff: a liquid spell's damage, not this packet.
        if(environment<=kLocalEnvironmentFallToVoid) {
            LocalUnitNotice n;n.kind=kLocalNoticeEnvironmentalDamage;n.subject=p.guid;n.item=damage;
            n.enchant=environment==kLocalEnvironmentFallToVoid?kLocalEnvironmentFall:environment;n.caster=uint64_t(absorbed)<<32|resisted;
            n.mapId=p.mapId;n.instanceId=p.instanceId;n.x=p.x;n.y=p.y;n.z=p.z;unitNoticeHistory.record(n);
        }
        if(!damage)return 0;
        if(damage>=p.health) {
            emitCombatEvent(localDeathProcEvent(p.guid,p.mapId,p.instanceId,true,p.level),players);
            if(!spiritOfRedemption(p,players)) {
                p.health=0;localStopRangedAuto(p);leaveLocalForm(p);clearLocalCombo(p);p.dead=true;recordPvpDeath(p,0,0,environment);p.mountSpellId=0;p.deadTimer=0;p.attackTarget=0;
                // the fall's DurabilityLossAll comes before the corpse, as Unit::Kill's does; unlike Unit::Kill it
                // has no battleground exception (4.872 used durabilityDeathLoss, which skips a score world).
                if(localEnvironmentDeathCostsDurability(environment))durabilityLossAll(p,kLocalDurabilityLossOnDeathPct,false);
                clearCast(p,LocalCastStatus::Interrupted);clearLocalTravelMotion(p);localCaptureCorpse(p);observePvpLifecycle(p);
            }
        } else p.health-=damage;
        return damage;
    }
    /// 4.1546 Unit::HasAura for Player::HandleFall's two named auras: the character's own timed buffs (Divine
    /// Protection) and the creature-cast views (Gust of Wind).
    bool playerHasAura(const LocalRealmPlayer& p,uint32_t spellId) const {
        for(const auto& a:p.statAuras)if(a.spellId==spellId&&a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)return true;
        for(const auto& a:p.harmfulAuras)if(a.spellId==spellId&&a.remainingMs)return true;
        return false;
    }
    /// Unit::DealDamage of a spell the player cast on itself: the creature
    /// views' damage-taken modifiers, form and talent reductions and absorbs
    /// as for any spell hit; a lethal amount kills the player with no killer.
    void playerSelfSpellDamage(LocalRealmPlayer& p,uint32_t spellId,uint8_t schoolMask,uint32_t raw,const std::vector<LocalRealmPlayer*>& players) {
        if(p.dead||!p.health)return;
        const uint32_t attempted=localFormDamage(p,playerSpellDamageTaken(p,raw,schoolMask,content->spell(spellId),false,false),true); // 4.24 its own caster
        const uint32_t resisted=playerPartialResist(p,p.level,attempted,schoolMask,content->spell(spellId)); // 3.49
        const uint32_t damage=localAbsorbDamage(p,*content,attempted-resisted,schoolMask,localFrostWardingChance(p,*content)?meleeRoll(99):100u,npcHealThrough()); // 4.775
        stats(p,*content,false);
        const uint32_t effective=std::min(damage,p.health);
        LocalCombatEvent event{0,p.guid,p.guid,spellId,p.mapId,p.instanceId,damage,effective,0,LocalCombatEventKind::SpellDamage};
        event.outcome=resisted&&!damage&&attempted?LocalMeleeOutcome::Resist:LocalMeleeOutcome::Hit;event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=1;event.schoolMask=schoolMask;
        event.resisted=resisted;
        emitCombatEvent(event,players);
        npcBreakControlsOnDamage(p,content->spell(spellId),damage);
        LOG_INFO("[LOCAL_NPC_AURA] self-proc player=",p.guid," spell=",spellId," damage=",damage);
        if(damage>=p.health) {
            emitCombatEvent(localDeathProcEvent(p.guid,p.mapId,p.instanceId,true,p.level),players);
            if(!spiritOfRedemption(p,players)) { // 4.833
            p.health=0;localStopRangedAuto(p);leaveLocalForm(p);clearLocalCombo(p);
            p.dead=true;recordPvpDeath(p);p.mountSpellId=0;p.deadTimer=0;p.attackTarget=0;clearCast(p,LocalCastStatus::Interrupted);
            observePvpLifecycle(p);
            }
        } else p.health-=damage;
    }
    /// Spell::EffectHealthLeech / HandlePeriodicHealthLeechAuraTick: the
    /// caster heals by the damage dealt times the multiplier.
    void npcLeechHeal(LocalRealmNpc& n,uint32_t spellId,uint32_t dealt,float multiplier,const std::vector<LocalRealmPlayer*>& players,bool periodic) {
        if(n.dead||!n.health||!dealt||!(multiplier>0))return;
        const uint32_t amount=npcHealingTaken(n,uint32_t(std::min<float>(1000000.f,float(dealt)*multiplier)));
        const uint32_t effective=std::min(amount,n.maxHealth-n.health);
        n.health+=effective;
        LocalCombatEvent event{0,n.guid,n.guid,spellId,n.mapId,n.instanceId,amount,effective,0,periodic?LocalCombatEventKind::PeriodicHeal:LocalCombatEventKind::DirectHeal};
        event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=2;event.positiveSpell=true;
        emitCombatEvent(event,players);
    }
    // Spell::DoAllEffectOnTarget: a hostile spell that starts combat
    // (SpellInfo::HasInitialAggro: no SPELL_ATTR1_NO_THREAT, no
    // SPELL_ATTR3_SUPPRESS_TARGET_PROCS) stands its seated target up - hit or
    // missed - which removes the auras that need it seated.
    void npcHostileSpellStand(LocalRealmPlayer& target,const LocalSpellDefinition& d) {
        if(d.npcPositive||d.sourceNoThreat||d.sourceSuppressTargetProcs||localStandingState(target.standState))return;
        if(localSetStandState(target,kLocalStandStateStand,*content))stats(target,*content,false);
    }
    /// 4.97 Unit::CalculateAOEDamageReduction: an area creature spell (the enemies
    /// around the caster, around the target, a cone, around the destination; a
    /// ground effect) loses the target's MOD_AOE_DAMAGE_AVOIDANCE, each aura a factor.
    uint32_t playerAoeDamageReduction(const LocalRealmPlayer& target,const LocalSpellDefinition& d,uint32_t damage) const {
        const auto shape=d.npcTargetShape;
        if(!damage||!(shape==2||shape==3||shape==4||shape==6||(d.npcGroundAura&&shape!=0)))return damage; // P14 a ground spell's hit on its explicit target alone is no area hit
        const float factor=playerAoeAvoidanceFactor(target);
        return factor==1.f?damage:uint32_t(std::max(0.f,float(damage)*factor));
    }
    /// The character's MOD_AOE_DAMAGE_AVOIDANCE multiplier (GetTotalAuraMultiplierByMiscMask): its buffs' and talents' factors.
    float playerAoeAvoidanceFactor(const LocalRealmPlayer& target) const {
        float factor=1.f;
        for(const auto& a:target.statAuras)if(a.remainingMs&&a.mapId==target.mapId&&a.instanceId==target.instanceId)
            if(const auto* s=content->spell(a.spellId);s&&s->buffAoeAvoidancePct&&s->unsupportedReason.empty())factor*=1.f+float(s->buffAoeAvoidancePct)/100.f;
        // a talent's MOD_AOE_DAMAGE_AVOIDANCE (Enveloping Shadows) is one more factor.
        for(auto [tid,rank]:target.talents)if(const auto* s=localTalentSpell(*content,tid,rank);s&&s->passive&&s->unsupportedReason.empty()&&s->passiveAoeAvoidancePct&&
            (s->allowableClasses&(1u<<(target.classId-1)))&&localTalentPrerequisitesReady(target,*content,*s)) {
            // Predatory Instincts holds only in Cat Form (its Stances).
            if(s->passiveRequiredForms){const auto* f=localActiveForm(target);if(!f||f->form<1||f->form>32||!(s->passiveRequiredForms&(1u<<(f->form-1))))continue;}
            factor*=1.f+float(s->passiveAoeAvoidancePct)/100.f;
        }
        return factor;
    }
    LocalMeleeOutcome npcSpellHit(LocalRealmNpc& n,LocalRealmPlayer& target,const LocalSpellDefinition& d,
                                 const std::vector<LocalRealmPlayer*>& players,bool reflected=false,bool missed=false,float damageMultiplier=1.f,
                                 int64_t rawOverride=-1) {
        if(reflected)return npcSpellReflectedHit(n,d,players,target.guid);
        // 2.37: a NONE class spell deals school damage as a MAGIC one does
        // (Unit::SpellHitResult never misses it); a power burn or a proc
        // damage aura hands its own amount in.
        if(((n.dead||!n.health)&&!npcDeadCasterCast)||target.dead||!target.health||n.mapId!=target.mapId||n.instanceId!=target.instanceId||
           !d.npcOnly||!d.clientSpell||!d.unsupportedReason.empty()||d.sourceDamageClass>1||(!d.damage&&rawOverride<0))
            return LocalMeleeOutcome::Miss;
        npcHostileSpellStand(target,d);
        const auto outcome=missed?npcMissOutcome:LocalMeleeOutcome::Hit;
        if(missed) {
            LocalCombatEvent event{0,n.guid,target.guid,d.id,n.mapId,n.instanceId,0,0,0,LocalCombatEventKind::SpellDamage};
            event.outcome=outcome;event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=4;
            emitCombatEvent(event,players);return outcome;
        }
        // Spell::DoAllEffectOnTarget: a character the spell hits updates BE_SPELL_TARGET / BE_SPELL_TARGET2.
        localAchievementStartTimed(target,6,d.id); // 4.1895 StartTimedAchievement(ACHIEVEMENT_TIMED_TYPE_SPELL_TARGET) first
        {   // 4.1898 UpdateAchievementCriteria(BE_SPELL_TARGET, spell, 0, m_caster): T_AURA reads the casting creature's auras.
            const uint64_t casterGuid=n.guid;
            const auto casterAura=[this,casterGuid](uint32_t s){const auto* c=npc(casterGuid);return c&&npcBuffPresent(*c,s);};
            achievementEvent(target,LocalAchievementType::BeSpellTarget,d.id,0,casterAura);
            achievementEvent(target,LocalAchievementType::BeSpellTarget2,d.id,0,casterAura);
        }
        uint32_t raw=rawOverride>=0?uint32_t(std::min<int64_t>(1000000,rawOverride)):uint32_t(std::min<float>(1000000.f,float(npcSpellRawDamage(n,d))*std::max(0.f,damageMultiplier)));
        if(d.npcPctMaxHealthDamage)raw=uint32_t(std::min<uint64_t>(1000000u,uint64_t(target.maxHealth)*d.npcPctMaxHealthDamage/100u)); // 4.1374 SetHitDamage
        // spell_gluth_decimate_damage: what leaves the target at the percentage of its maximum health, at least 0.
        if(d.npcLeaveHealthPct){const uint64_t keep=uint64_t(target.maxHealth)*d.npcLeaveHealthPct/100u;raw=target.health>keep?uint32_t(std::min<uint64_t>(1000000u,target.health-keep)):0u;}
        creatureAISpellHitDamage(n,target.guid,d.id,raw,players);raw=std::min<uint32_t>(1000000u,raw); // 3.16 a port's SpellScript SetHitDamage
        // Unit::IsImmunedToDamage (SPELL_AURA_DAMAGE_IMMUNITY of the school): the damage is zero, the spell's other effects land.
        const bool damageImmune=(localPlayerViewSpellEffects(target,*content).damageImmunity&d.schoolMask)!=0;
        if(damageImmune)raw=0;
        const uint32_t attempted=playerAoeDamageReduction(target,d,localFormDamage(target,playerSpellDamageTaken(target,raw,d.schoolMask,&d,false,true),true)); // 4.24, 4.97
        const uint32_t resisted=playerPartialResist(target,n.level,attempted,d.schoolMask,&d); // 3.49
        const uint32_t damage=absorbPlayerDamage(target,attempted-resisted,d.schoolMask);
        stats(target,*content,false);
        const uint32_t effective=std::min(damage,target.health);
        npcBreakControlsOnDamage(target,&d,damage);
        if(d.npcLeech)npcLeechHeal(n,d.id,effective,d.npcLeechMultiplier,players,false);
        npcDealtDamage(n,target,damage,d.sourceDamageClass==1?0x10000u:0x1000u,d.schoolMask,players);
        if(damage>=target.health) {
            emitCombatEvent(localKillProcEvent(n.guid,target.guid,target.mapId,target.instanceId,false,n.level,false),players);
            emitCombatEvent(localDeathProcEvent(target.guid,target.mapId,target.instanceId,true,target.level),players);
            npcKilledPlayer(n,target,players);
            if(!spiritOfRedemption(target,players)) { // 4.833
            target.health=0;localStopRangedAuto(target);leaveLocalForm(target);clearLocalCombo(target);
            target.dead=true;recordPvpDeath(target);durabilityDeathLoss(target); /* 4.872 */target.mountSpellId=0;target.deadTimer=0;target.attackTarget=0;
            clearCast(target,LocalCastStatus::Interrupted);
            observePvpLifecycle(target);
            }
            selectThreatTarget(n,players);
            if(!n.targetGuid) {
                n.threat={};n.combatEpoch=allocateNpcEpoch();n.lootOwner=0;n.health=n.maxHealth;
                n.x=n.homeX;n.y=n.homeY;n.z=n.homeZ;n.snares.clear();n.damageAuras.clear();n.stormstrikeAuras.clear();
                localResetNpcSpellState(n);
            }
        } else {
            target.health-=damage;
            playerCastTakeDamage(target,damage,&d,attempted-resisted>damage); // 4.1488 Unit::DealDamage's cast reaction (abort, pushback, channel delay)
            if(damage)localRewardRage(target,damage,0,false); // 4.54 Unit::DealDamage's rage from damage received
        }
        LocalCombatEvent event{0,n.guid,target.guid,d.id,target.mapId,target.instanceId,attempted,effective,attempted-resisted-damage,
            LocalCombatEventKind::SpellDamage,target.dead};
        event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=1;event.resisted=resisted;
        if(resisted&&!damage)event.outcome=LocalMeleeOutcome::Resist; // HITINFO_FULL_RESIST
        if(damageImmune)event.outcome=LocalMeleeOutcome::Immune; // 4.1902 SPELL_MISS_IMMUNE of the damage alone
        emitCombatEvent(event,players);return outcome; // a full resist still lands the spell's other effects
    }
    /// A creature melee or ranged special against a player
    /// (Spell::DoAllEffectOnTarget for DmgClass MELEE/RANGED).
    /// Unit::MeleeSpellHitResult decides the whole spell;
    /// Spell::EffectWeaponDmg is the creature's weapon damage (the local
    /// creature swing value) with its fixed bonus and percentage in effect
    /// order, school damage is CalcValue. Then MeleeDamageBonusTaken, armor for
    /// physical damage, Unit::isSpellBlocked's separate partial block and
    /// absorption; creatures never crit with spells. The aura part lands on a
    /// survivor. Parry haste belongs to white swings only.
    LocalMeleeOutcome npcRollMeleeSpell(const LocalRealmNpc& n,const LocalRealmPlayer& target,const LocalSpellDefinition& d) {
        return localRollNpcMeleeSpell(n,target,localMeleeStats(target,*content),d,meleeRoll(10000));
    }
    LocalMeleeOutcome npcMeleeSpellImpact(LocalRealmNpc& n,LocalRealmPlayer& target,const LocalSpellDefinition& d,
                                          const std::vector<LocalRealmPlayer*>& players,uint8_t launchOutcome=0,float damageMultiplier=1.f) {
        const auto* def=content->npc(n.entry);
        const bool weapon=d.npcWeaponEffect||d.npcWeaponPercent;
        // 2.37: a weapon-damage effect on a NONE / MAGIC class spell reaches
        // this path too, its hit result handed in from the magic roll.
        const bool meleeClass=d.sourceDamageClass==2||d.sourceDamageClass==3;
        if(!def||n.dead||!n.health||target.dead||!target.health||n.mapId!=target.mapId||n.instanceId!=target.instanceId||
           !d.npcOnly||!d.clientSpell||!d.unsupportedReason.empty()||(!meleeClass&&!(weapon&&launchOutcome)))return LocalMeleeOutcome::Miss;
        const auto meleeStats=localMeleeStats(target,*content);
        const auto attackType=d.sourceDamageClass==3?LocalCombatAttackType::Ranged:meleeClass?LocalCombatAttackType::Melee:LocalCombatAttackType::Magic;
        auto outcome=launchOutcome?LocalMeleeOutcome(launchOutcome-1):localRollNpcMeleeSpell(n,target,meleeStats,d,meleeRoll(10000));
        // Unit::GetUnitCriticalChance: a melee-class spell that hits a
        // sitting or sleeping character is a critical (100 %), read before the
        // hit stands it up; SpellCriticalDamageBonus doubles a melee one.
        const bool seatedCritical=d.sourceDamageClass==2&&!d.sourceCantCrit&&outcome==LocalMeleeOutcome::Hit&&
            (localSitState(target.standState)||target.standState==kLocalStandStateSleep);
        npcHostileSpellStand(target,d);
        // DONE_SPELL_MELEE_DMG_CLASS: a melee-class spell's hit spends the
        // creature's charge-only aura charges (a ranged one does not).
        if(d.sourceDamageClass==2)npcDoneMeleeProc(n,true,outcome);
        if(meleeClass)npcAttackerDodged(n,target.guid,outcome); // 3.21 Overpower's combo point
        const bool damaging=weapon||d.damage;
        localPlayerReactiveDefense(target,outcome,false); // 3.43 AURA_STATE_DEFENSE
        if(outcome==LocalMeleeOutcome::Block)playerBlockProc(target,n,players); // 4.36 Holy Shield
        if(outcome!=LocalMeleeOutcome::Hit) {
            LocalCombatEvent event{0,n.guid,target.guid,d.id,n.mapId,n.instanceId,0,0,0,
                damaging?LocalCombatEventKind::SpellDamage:LocalCombatEventKind::SpellHit};
            event.outcome=outcome;event.attackType=attackType;event.spellTypeMask=damaging?1:4;
            emitCombatEvent(event,players);
            LOG_INFO("[LOCAL_NPC_MELEE_SPELL] npc=",n.guid," spell=",d.id," target=",target.guid," outcome=",int(outcome));
            return outcome;
        }
        if(!damaging) return npcAuraApply(n,target,d,players,false,true);
        uint32_t raw=0;
        if(weapon) {
            int64_t w=int64_t(npcMeleeDamage(n,def->damage));
            int64_t bonus=d.npcWeaponEffect?int64_t(soloInstanceDamage(n,npcEffectValue(n,d,d.npcWeaponBonus,std::max(d.npcWeaponBonus,d.npcWeaponBonusMax),
                                                               d.npcWeaponBonusPerLevel,d.npcWeaponScales))):0; // Solo-Balance instance factor (own value)
            if(d.npcWeaponBonusNegative)bonus=-bonus; // 4.1506
            const float percent=d.npcWeaponPercent?float(d.npcWeaponPercent)/100.f:1.f;
            if(d.npcWeaponPercentFirst){w=int64_t(int32_t(float(w)*percent));w+=bonus;}
            else {w+=bonus;w=int64_t(int32_t(float(w)*percent));}
            // school damage beside the weapon roll: EffectSchoolDMG adds to the same m_damage (Charged Smash 61380).
            if(d.damage)w+=int64_t(npcSpellRawDamage(n,d));
            raw=uint32_t(std::clamp<int64_t>(w,0,1000000));
        } else raw=npcSpellRawDamage(n,d);
        raw=uint32_t(std::min<float>(1000000.f,float(raw)*std::max(0.f,damageMultiplier)));
        if(seatedCritical){raw=std::min(1000000u,raw*2);outcome=LocalMeleeOutcome::Critical;}
        const bool physical=(d.schoolMask&1u)!=0;
        // Unit::IsImmunedToDamage: a weapon or school strike of an immune school deals nothing, its other effects stay.
        if(localPlayerViewSpellEffects(target,*content).damageImmunity&(d.schoolMask?d.schoolMask:1u)){raw=0;outcome=LocalMeleeOutcome::Immune;}
        // a weapon strike takes MeleeDamageBonusTaken, a school spell SpellDamageBonusTaken.
        uint32_t reduced=weapon?npcDamageTakenByPlayer(target,localIncomingDamageAfterTalents(target,*content,raw),d.schoolMask?d.schoolMask:1u,d.sourceDamageClass!=3):
                                playerSpellDamageTaken(target,raw,d.schoolMask?d.schoolMask:1u,&d,false,true);
        if(physical&&!d.directIgnoresArmor)reduced=localArmorReducedDamage(reduced,npcVictimArmor(n,localMeleeArmor(target,*content)),n.level); // P14 npcVictimArmor
        const uint32_t attempted=playerAoeDamageReduction(target,d,localFormDamage(target,reduced,true)); // 4.97
        const uint32_t blocked=physical&&meleeClass&&localNpcMeleeSpellBlocked(n,target,meleeStats,d,meleeRoll())?
            std::min(attempted,[&]{const uint32_t crit=uint32_t(localTalentBlockCritPct(target,*content));return crit&&meleeRoll()<crit*100u?meleeStats.blockValue*2u:meleeStats.blockValue;}()):0u; // 4.518 isBlockCritical
        if(blocked){localPlayerReactiveDefense(target,outcome,true);playerBlockProc(target,n,players);} // 3.43, 4.36 Holy Shield
        const uint32_t resisted=playerPartialResist(target,n.level,attempted-blocked,d.schoolMask,&d); // 3.49 a magic-school special
        const uint32_t damage=absorbPlayerDamage(target,attempted-blocked-resisted,d.schoolMask);
        stats(target,*content,false);
        const uint32_t effective=std::min(damage,target.health);
        npcBreakControlsOnDamage(target,&d,damage);
        if(d.npcLeech)npcLeechHeal(n,d.id,effective,d.npcLeechMultiplier,players,false);
        npcDealtDamage(n,target,damage,d.sourceDamageClass==3?0x100u:meleeClass?0x10u:d.sourceDamageClass==1?0x10000u:0x1000u,d.schoolMask?d.schoolMask:1u,players);
        if(damage>=target.health) {
            emitCombatEvent(localKillProcEvent(n.guid,target.guid,target.mapId,target.instanceId,false,n.level,false),players);
            emitCombatEvent(localDeathProcEvent(target.guid,target.mapId,target.instanceId,true,target.level),players);
            npcKilledPlayer(n,target,players);
            if(!spiritOfRedemption(target,players)) { // 4.833
            target.health=0;localStopRangedAuto(target);leaveLocalForm(target);clearLocalCombo(target);
            target.dead=true;recordPvpDeath(target);durabilityDeathLoss(target); /* 4.872 */target.mountSpellId=0;target.deadTimer=0;target.attackTarget=0;
            clearCast(target,LocalCastStatus::Interrupted);clearLocalTravelMotion(target);localCaptureCorpse(target);
            observePvpLifecycle(target);
            }
            selectThreatTarget(n,players);
            if(!n.targetGuid) {
                n.threat={};n.combatEpoch=allocateNpcEpoch();n.lootOwner=0;n.health=n.maxHealth;
                n.x=n.homeX;n.y=n.homeY;n.z=n.homeZ;n.snares.clear();n.damageAuras.clear();n.stormstrikeAuras.clear();
                localResetNpcSpellState(n);
            }
        } else {
            target.health-=damage;
            playerCastTakeDamage(target,damage,&d,attempted-blocked-resisted>damage); // 4.1488 Unit::DealDamage's cast reaction (abort, pushback, channel delay)
            if(damage)localRewardRage(target,damage,0,false); // 4.54 Unit::DealDamage's rage from damage received
        }
        LocalCombatEvent event{0,n.guid,target.guid,d.id,target.mapId,target.instanceId,attempted,effective,attempted-blocked-resisted-damage,
            LocalCombatEventKind::SpellDamage,target.dead,0,outcome,blocked};
        event.attackType=attackType;event.spellTypeMask=1;event.schoolMask=d.schoolMask;event.resisted=resisted;
        emitCombatEvent(event,players);
        LOG_INFO("[LOCAL_NPC_MELEE_SPELL] npc=",n.guid," spell=",d.id," target=",target.guid," raw=",raw," damage=",damage," blocked=",blocked);
        if(!target.dead&&npcSpellUnitAura(d))npcAuraApply(n,target,d,players,false,false);
        // Retaliation: PROC_FLAG_TAKEN_SPELL_MELEE_DMG_CLASS of a hit that dealt damage.
        if(!target.dead&&damage&&d.sourceDamageClass==2)playerRetaliation(target,n,players);
        return outcome;
    }
    /// Unit::AttackerStateUpdate: a queued CURRENT_MELEE_SPELL is cast instead
    /// of the main-hand white swing. Spell::cast checks and takes the mana
    /// then; without it (SPELL_FAILED_NO_POWER) the special is dropped and the
    /// swing is a regular melee attack (3.41; Unit.cpp:2785-2789 - it was
    /// spent before). A special queued at another target is dropped and the
    /// swing is white.
    bool npcNextSwingSpecial(LocalRealmNpc& n,LocalRealmPlayer& target,const std::vector<LocalRealmPlayer*>& players) {
        if(!n.npcNextSwingSpellId)return false;
        const auto spellId=n.npcNextSwingSpellId;const auto queued=n.npcNextSwingTargetGuid;
        n.npcNextSwingSpellId=0;n.npcNextSwingTargetGuid=0;
        const auto* special=content->spell(spellId);
        if(!special||!special->npcNextSwing)return false;
        // 2.37: a self-shaped special (a next-swing buff) fires on whatever the
        // swing hits; a hostile one only at the target it was queued for.
        const bool selfShape=special->npcPositive;
        if(!selfShape&&queued!=target.guid)return false;
        const uint32_t cost=npcSpellCost(n,*special);
        if(!npcCanPay(n,*special,cost)){LOG_INFO("[LOCAL_NPC_SPELL] cancel npc=",n.guid," spell=",spellId," reason=no-power");return false;}
        npcPay(n,*special,cost);
        const uint64_t at=selfShape?n.guid:target.guid;
        emitCombatEvent(localNpcSpellPhase(n,*special,LocalCombatEventKind::SpellCast,at),players);
        // Spell::AddUnitTarget rolls the hit result at cast (the melee roll of
        // a MELEE / RANGED class, the magic roll of a MAGIC class, none for a
        // NONE class); a cleave's chain targets and cones select their recipients then.
        uint8_t launched=0;bool missed=false;
        if(!selfShape) {
            if(special->sourceDamageClass>=2)launched=uint8_t(uint8_t(npcRollMeleeSpell(n,target,*special))+1);
            else if(special->sourceDamageClass==1)missed=npcSpellMisses(n,target,*special);
        }
        const auto outcome=npcSpellEffects(n,*special,at,players,false,missed,launched,0);
        emitCombatEvent(localNpcSpellPhase(n,*special,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
        LOG_INFO("[LOCAL_NPC_SPELL] next-swing npc=",n.guid," spell=",spellId," target=",target.guid," outcome=",int(outcome));
        return true;
    }
    void orphanIgniteHit(LocalRealmNpc& n,uint32_t damage,uint64_t originalCasterGuid,
                         const std::vector<LocalRealmPlayer*>& players) {
        const auto* def=content->npc(n.entry);
        if(n.dead||!n.health||!def)return;
        damage=std::min(damage,1000000u);
        const auto effective=std::min(damage,n.health);
        // The installed periodic effect already owns its damage snapshot.
        // Aura::GetCaster may be null; never recreate a player or apply their
        // current form, armor handling, Stormstrike marks, or outgoing talents.
        npcLowerPlayerDamageReq(n,damage,false); // no attacker: counted, not a player's strike
        if(damage>=n.health) {
            auto* credit=player(n.lootOwner,players);
            if(credit&&(credit->mapId!=n.mapId||credit->instanceId!=n.instanceId))credit=nullptr;
            if(credit)kill(n,*credit,players);
            else {
                n.health=0;n.dead=true;n.combatEpoch=allocateNpcEpoch();n.targetGuid=0;n.threat={};
                n.snares.clear();n.damageAuras.clear();n.stormstrikeAuras.clear();localResetNpcSpellState(n);
                n.lootMoney=localRollCreatureGold(n.entry,def->money,objectRandom);n.lootable=(def->lootTable.empty()&&!def->loot.empty())||n.lootMoney;n.rolledLoot.clear();n.respawnTimer=npcDeathRespawn(n,def);creatureAIDied(n,0,players);bossEvent(n,kLocalBossFlagDeath,players);
                respawnAt[n.guid]=now+n.respawnTimer;
                for(auto* p:players)if(p) {
                    if(p->attackTarget==n.guid)p->attackTarget=0;
                    if(p->rangedTarget==n.guid)localStopRangedAuto(*p);
                    if(p->comboTarget==n.guid)clearLocalCombo(*p);
                }
                emitCombatEvent(localDeathProcEvent(n.guid,n.mapId,n.instanceId,false,n.level),players);
            }
        } else n.health-=damage;
        LocalCombatEvent event{0,0,n.guid,12654,n.mapId,n.instanceId,damage,effective,0,
            LocalCombatEventKind::PeriodicDamage,n.dead};
        event.schoolMask=4;event.spellFamily=3;event.attackType=LocalCombatAttackType::Magic;
        event.spellTypeMask=1;event.auraCasterGuid=originalCasterGuid;
        emitCombatEvent(event,players);
    }

    // Creature auras on players from a reviewed SmartAI cast: PERIODIC_DAMAGE,
    // MOD_DECREASE_SPEED and MOD_RESISTANCE (armor), one aura per spell and
    // caster holding every effect of the spell. AuraEffect::CalculateAmount
    // resolves the amounts once at application; periodic damage ticks at the
    // aura amplitude. The aura outlives its caster's death or evade and ends
    // with the target's death, map change or expiry. Authority-only;
    // presented as harmfulAuras (with the resolved slow and armor amounts).
    struct NpcPeriodic { uint64_t caster=0,target=0;uint32_t spell=0,remaining=0,next=0,interval=0,amount=0,mapId=0,instanceId=0,casterEntry=0;uint8_t casterLevel=1;
        uint8_t slowPercent=0;int32_t armor=0;uint8_t stacks=1;int8_t armorPercent=0;
        uint8_t control=0,drGroup=0;uint32_t durationMs=0;
        // 2.36: the remaining resolved amounts, the school they scope to, the
        // break-on-damage flag and a periodic trigger's spell.
        int32_t attackPower=0,damageDoneFlat=0,damageTakenFlat=0;int32_t damageDoneFlat2=0;uint8_t damageDoneSchool2=0;std::array<int8_t,5> baseStatLevel{};int16_t damageDonePct=0,damageTakenPct=0,healingPct=0,hastePct=0;
        uint8_t schoolMask=0;bool breakOnDamage=false,leech=false;float leechMultiplier=0,manaLeechMultiplier=0;uint32_t triggerSpell=0;
        int32_t triggerValue=-1; // P14F2 a WITH_VALUE trigger aura's amount rolled at the application (-1: the spell's fixed one)
        bool hasteRanged=false; // 4.1362
        // 2.37: cast speed, hit chance, dodge/parry/block, a magic resistance
        // with its school, disarm, and the proc charges a control spends on
        // damage taken (AuraEffect::CheckEffectProc) with their chance.
        int16_t castSpeedPct=0;int8_t hitChancePct=0,dodgePct=0,parryPct=0,blockPct=0;int32_t resistance=0;uint8_t resistanceSchool=0;
        std::array<int8_t,5> statPct{}; // 2.54
        bool manaLeech=false;          // 2.54
        bool healPlayer=false;         // P14 F5r5 PERIODIC_HEAL of the ground aura's enemy fill: the amount is the heal each tick (npcPeriodicHealPlayer)
        bool energize=false;           // F4 round 4 PERIODIC_ENERGIZE of mana: the amount is the mana each tick gives the character
        uint8_t manaLeechPower=0;      // P14 the leeched power: 0 mana, 1 rage, 3 energy (npcManaLeechPower)
        uint32_t manaAmount=0;         // 2.91: a mana leech beside the periodic damage
        bool disarmed=false;uint8_t breakChance=0,breakCharges=0;
        uint8_t markOfBloodCharges=0,markOfBloodPct=0;uint32_t markOfBloodSpell=0; // P4 spell_dk_mark_of_blood on a character
        int16_t fromCasterPct=0; // P4 MOD_DAMAGE_FROM_CASTER of a character's aura on a character (Haunt: humanFromCasterTaken)
        uint32_t removalHeal=0; // P4 spell_warl_haunt_aura: EFFECT_1's amount the holder heals the caster with at the removal (48210)
        uint8_t decayPct=0;uint32_t decayIntervalMs=0,decayElapsedMs=0; // P4 spell_dk_chains_of_ice_aura on a character's snare
        uint8_t disarmMask=0; // P4 a character's MOD_DISARM (1), MOD_DISARM_OFFHAND (2), MOD_DISARM_RANGED (4) on a character
        bool procBreaks=false;int32_t breakAmount=0; // 2.57
        bool procBreakDirect=false; // 4.1769 the break procs on direct damage alone (npcProcBreakDirect)
        // 2.48: SPELL_AURA_MECHANIC_IMMUNITY on the player, bit per mechanic
        // (Unit::m_spellImmune[IMMUNITY_MECHANIC] for the aura's lifetime).
        uint32_t mechanicImmunity=0;
        // 2.80: a curse's proc trigger that hurts the cursed player itself.
        uint32_t procSpell=0;uint8_t procFlags=0,procChance=0;
        // 3.18: the debuff's charges, spent by the typed direct damage taken (school 0: any).
        uint32_t takenChargeFlags=0;uint8_t takenCharges=0,takenChargeSchool=0;
        // the generic Seed of Corruption's buffer left (the damage its holder may still take).
        uint32_t seedRemaining=0,seedDetonation=0;
        // Typed human-origin lease. Zero preserves every existing NPC aura;
        // nonzero binds this committed control to its actual PvP match.
        uint64_t humanMatch=0,humanReflector=0;
        // Human DoTs own immutable application values and a callback-safe identity.
        // Runtime only: never serialized into saves, owner input or public icons.
        uint64_t humanPeriodicGeneration=0;uint16_t humanPeriodicCritBasisPoints=0;
        uint32_t humanTicks=0; // P4 AuraEffect::m_tickNumber of a character's DoT (spell_warl_curse_of_agony's ramp)
        // SPELL_AURA_SCHOOL_HEAL_ABSORB (301): the heal the aura may still absorb and its MiscValue school mask.
        uint32_t healAbsorb=0;uint8_t healAbsorbSchool=0;
        // P4 a character's Hunter's Mark on a character: RANGED_ATTACK_POWER_ATTACKER_BONUS (humanRangedAttackerAp).
        int32_t rangedAttackerAp=0;
        // P14 R5 F1 the second PERIODIC_TRIGGER_SPELL effect of a hostile pair (Incubation 36622: 36634 every 10 s, 36633 every 11 s): its own timer.
        uint32_t triggerSpell2=0,interval2=0,next2=0;
        uint32_t extraAmount[2]={0,0}; // P14 R5 F1 the further drains' amounts of a multi-power leech (the powers: the spell's npcLeechExtraPower)
        };
    /// Unit::ApplyDiminishingToDuration's removal side: the control's group
    /// stack drops so the 15 s window can start (Unit::ApplyDiminishingAura).
    void npcControlEnded(const NpcPeriodic& a,LocalRealmPlayer* target) {
        if(a.control&&a.drGroup&&target)localDiminishingApply(*target,LocalDiminishingGroup(a.drGroup),false,authorityClockMs);
    }
    std::vector<NpcPeriodic> npcPeriodic;
    /// P14F2 Unit::GetUnitCriticalChance's victim term: the summed MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE (npcPlayerAttackerCritPct x stacks) of the
    /// creature auras held on the character.
    float npcAuraAttackerCrit(const LocalRealmPlayer& p) const {
        int32_t total=0;
        for(const auto& a:npcPeriodic)if(a.target==p.guid&&a.remaining)if(const auto* d=content->spell(a.spell);d&&d->npcPlayerAttackerCritPct)total+=int32_t(d->npcPlayerAttackerCritPct)*int32_t(std::max<uint8_t>(1,a.stacks));
        return float(total);
    }
    /// 3.20 Aura::HandleAuraSpecificMods at an aura's removal (onReapply false,
    /// any mode but AURA_REMOVE_BY_DEATH): GetSpellLinked(-id) makes the holder
    /// CastSpell(itself, link, triggered). A removal site queues the aura here
    /// (never at a refresh, a death or a departure from the map) and
    /// tickNpcPeriodic casts the queue once the aura vector is settled.
    struct NpcRemovalCast{uint64_t target=0;uint32_t aura=0;};
    std::vector<NpcRemovalCast> npcRemovalCasts;
    /// 4.1305 spell_warl_unstable_affliction's AfterDispel: the dispelled aura's caster casts 31117 at the dispeller
    /// with nine times the aura's amount (backfire damage and silence).
    struct NpcDispelBackfire { uint64_t caster=0,dispeller=0;uint32_t amount=0; };
    std::vector<NpcDispelBackfire> npcDispelBackfires;
    /// 4.1320 Call of the Falcon's threat while its aura lasts.
    struct FalconCall { uint64_t player=0;uint32_t remainingMs=0;std::vector<uint64_t> falcons; };
    std::vector<FalconCall> falconCalls;
    static constexpr uint32_t kLocalCallOfTheFalcon=34852,kLocalBloodfalcon=18155,kLocalAnimalBlood=46221;
    void tickFalconCalls(uint32_t elapsedMs) {
        for(auto& c:falconCalls) {
            if(c.remainingMs>elapsedMs){c.remainingMs-=elapsedMs;continue;}
            c.remainingMs=0;
            for(const auto guid:c.falcons)if(auto* m=npc(guid))for(auto& e:m->threat)if(e.guid==c.player)e.amount=e.amount>10000000?e.amount-10000000:0;
        }
        std::erase_if(falconCalls,[](const auto& c){return !c.remainingMs;});
    }
    static constexpr uint32_t kLocalNpcUnstableAffliction=34439,kLocalUnstableAfflictionDispel=31117,kLocalNpcCurseOfAgony=980,kLocalNpcCurseOfPain=38048,
        kLocalNpcBrutallusBurn=46394, // 4.1529 spell_gen_burn_brutallus
        kLocalNpcCurseOfVitality=41351, // 4.1578 spell_black_temple_curse_of_vitality_aura
        kLocalNpcOpticLink=54396,kLocalOpticLinkBase=499; // P14 F6 spell_optic_link_aura (Moragg's Optic Link: EFFECT_0 BasePoints 499)
    /// 3.27 spell_warl_seed_of_corruption_generic's HandleProc on the
    /// character's seeds: a damaging proc it takes (a direct hit or a periodic
    /// tick, after the absorbs) comes off each seed's buffer; the seed it uses up
    /// is removed and its caster casts the detonation (32865) at the character,
    /// triggered by the aura - a caster gone or dead casts nothing
    /// (SPELL_FAILED_CASTER_DEAD for an aura-triggered cast).
    void playerSeedDamageTaken(LocalRealmPlayer& p,uint32_t damage,const std::vector<LocalRealmPlayer*>& players) {
        if(!damage||p.dead||!p.health)return;
        struct Detonation { uint64_t caster;uint32_t spell; };
        std::vector<Detonation> fired;
        for(auto& a:npcPeriodic) {
            if(a.target!=p.guid||!a.remaining||!a.seedRemaining)continue;
            // P4 a character's Seed of Corruption (spell_warl_seed_of_corruption_dummy::HandleProc): the buffer left, unless the hit
            // takes the holder below 1 % health (HealthBelowPctDamaged(1, damage)).
            const auto* own=content->spell(a.spell);const bool warlock=own&&own->seedBuffer&&a.humanPeriodicGeneration;
            if(damage<a.seedRemaining){a.seedRemaining-=damage;if(!warlock||int64_t(p.health)-int64_t(damage)>=int64_t(float(p.maxHealth)/100.f))continue;}
            a.seedRemaining=0;a.remaining=0;npcAuraRemoved(a);
            fired.push_back({a.caster,a.seedDetonation});
            LOG_INFO("[LOCAL_NPC_AURA] seed detonates npc=",a.caster," spell=",a.spell," target=",p.guid);
        }
        for(const auto& f:fired) {
            // P4 Detonate: the warlock casts the rank's 27285 at the holder, triggered - its area at the holder's place.
            if(const auto* warlock=player(f.caster,players)) {
                if(!warlock->dead&&pendingSeedDetonations.size()<MaxNpcs*4)pendingSeedDetonations.push_back({warlock->guid,f.spell,p.mapId,p.instanceId,p.x,p.y,p.z});
                continue;
            }
            auto* caster=npc(f.caster);const auto* d=content->spell(f.spell);
            if(!caster||caster->dead||!npcSpellUsable(d,1)||p.dead||!p.health)continue;
            emitCombatEvent(localNpcSpellPhase(*caster,*d,LocalCombatEventKind::SpellCast,p.guid),players);
            npcSpellEffects(*caster,*d,p.guid,players,false,false,0,1);
            emitCombatEvent(localNpcSpellPhase(*caster,*d,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
        }
    }
    /// 4.1501 Unit::CalcHealAbsorb (Unit::HealBySpell, before DealHeal): the holder's SCHOOL_HEAL_ABSORB auras whose
    /// MiscValue meets the heal's school mask take what they can of the heal, in order, each down by what it took; an
    /// aura brought to 0 goes (Aura::Remove(AURA_REMOVE_BY_ENEMY_SPELL)). Returns the heal left. Every SCHOOL_HEAL_ABSORB
    /// aura of the DBC (Incinerate Flesh 66236/66237/67049-67051, Necrotic Strike 70659/71951/72490-72492) carries the
    /// MiscValue 127, so the heal sites pass no school (127) without changing the result.
    /// 4.1509 healAbsorb as a callable for the free helpers (localAbsorbDamage's Guardian Spirit heal).
    std::function<uint32_t(LocalRealmPlayer&,uint64_t)> npcHealThrough(){return [this](LocalRealmPlayer& q,uint64_t h){return healAbsorb(q,h);};}
    uint32_t healAbsorb(LocalRealmPlayer& p,uint64_t heal,uint32_t schoolMask=127) {
        const uint32_t healing=uint32_t(std::min<uint64_t>(heal,0xffffffffu));
        if(!healing||p.dead)return healing;
        // the consumption is localConsumeHealAbsorb (local_combat_rules.hpp); the emptied auras go afterwards.
        uint32_t absorbed=0;
        std::vector<LocalHealAbsorbSlot> slots;std::vector<size_t> owners;
        for(size_t i=0;i<npcPeriodic.size();++i){auto& a=npcPeriodic[i];
            if(a.target!=p.guid||!a.remaining||!a.healAbsorb||!(a.healAbsorbSchool&schoolMask)||a.mapId!=p.mapId||a.instanceId!=p.instanceId)continue;
            slots.push_back({&a.healAbsorb,a.healAbsorbSchool});owners.push_back(i);}
        if(slots.empty())return healing;
        localConsumeHealAbsorb(slots.data(),slots.size(),healing,schoolMask,&absorbed);
        for(const size_t i:owners){auto& a=npcPeriodic[i];if(!a.healAbsorb&&a.remaining){npcControlEnded(a,&p);a.remaining=0;npcAuraRemoved(a);a.control=0;}}
        // the absorbed part rides the next heal event at this unit (SMSG_SPELLHEALLOG's absorb field; emitCombatEvent).
        if(absorbed){if(healAbsorbPendingTarget!=p.guid){healAbsorbPendingTarget=p.guid;healAbsorbPending=0;}healAbsorbPending+=absorbed;}
        return healing-absorbed;
    }
    uint64_t healAbsorbPendingTarget=0;uint32_t healAbsorbPending=0;
    bool npcAuraRemovalByDispel=false; // 4.1526 set around the removals Spell::EffectDispel / EffectDispelMechanic make (AURA_REMOVE_BY_ENEMY_SPELL)
    bool npcAuraRemovalByCharges=false; // 4.1588 set around the removal Aura::ConsumeProcCharges makes (the last charge spent)
    void npcAuraRemoved(const NpcPeriodic& a) {
        if(a.removalHeal)queueRemovalHeal(a.caster,a.removalHeal); // P4 spell_warl_haunt_aura HandleRemove: the holder's 48210 at the caster
        if(a.spell==kLocalHarpoonersMarkSpell)for(auto& m:npcs)if(m.entry==kLocalDragonTurtleEntry)reduceThreat(m,a.target,10000000); // P14 F5 HandleEffectRemove: AddThreat(owner, -10000000)
        if(!a.humanMatch)if(const auto* d=content->spell(a.spell);d&&(d->npcRemovalSpellId||d->npcRemovalPhaseSpellId))npcRemovalCasts.push_back({a.target,a.spell}); // P15 the phase link too
        if(const auto* d=content->spell(a.spell);d&&d->npcRemovalSelfCastSpellId)npcRemovalSelfCasts.push_back({a.caster,a.target,a.spell,a.remaining==0,npcAuraRemovalByDispel,npcAuraRemovalByCharges}); // 4.1435, 4.1526, 4.1588
    }
    /// The queued links: school damage the character deals itself
    /// (SpellEffectInfo::CalcValue with its own level, then playerSelfSpellDamage).
    /// A link's own damage may end further auras; their links follow in the
    /// next round, bounded.
    void npcRemovalCastsFlush(const std::vector<LocalRealmPlayer*>& players) {
        npcMechanismCastsFlush(players); // 4.1435 the removal and full-stack casts at the holder
        if(!npcDispelBackfires.empty()) {
            const auto pending=std::move(npcDispelBackfires);npcDispelBackfires.clear();
            for(const auto& b:pending) {
                auto* caster=npc(b.caster);auto* p=player(b.dispeller,players);const auto* d=content->spell(kLocalUnstableAfflictionDispel);
                if(!caster||caster->npcDespawned||caster->npcUnsummoned||!p||p->dead||!p->health||!npcSpellUsable(d,1))continue;
                auto copy=*d;copy.damage=copy.damageMax=uint32_t(std::min<uint64_t>(uint64_t(b.amount)*9,1000000));
                LOG_INFO("[LOCAL_DISPEL] unstable affliction backfire npc=",caster->guid," player=",p->guid," damage=",copy.damage);
                npcSpellEffects(*caster,copy,p->guid,players,false,false,0,1);
            }
        }
        for(int round=0;round<4&&!npcRemovalCasts.empty();++round) {
            const auto pending=std::move(npcRemovalCasts);npcRemovalCasts.clear();
            for(const auto& c:pending) {
                auto* p=player(c.target,players);const auto* d=content->spell(c.aura);
                if(!p||p->dead||p->ghost||!p->health||!d)continue;
                if(d->npcRemovalPhaseSpellId) { // P15 the holder's phase aura (applyPlayerPhaseAura: local_phasing_extras.inc)
                    if(const auto* phase=content->spell(d->npcRemovalPhaseSpellId)) {
                        LOG_INFO("[LOCAL_NPC_AURA] removal-phase player=",p->guid," aura=",c.aura," spell=",phase->id);
                        applyPlayerPhaseAura(*p,*phase,p->guid,"removal-link");
                        // P14 F5 r6 GERATEN: Void Shift 54343's PERIODIC_DAMAGE (300 shadow a second, its duration) beside the phase: the holder's own
                        // periodic entry, the generic tick dealing it (the caster is not tracked through the removal link, so none credited).
                        if(phase->periodicDamage&&phase->periodicIntervalMs&&phase->durationMs&&p->health) {
                            std::erase_if(npcPeriodic,[&](const auto& e){return e.target==p->guid&&e.spell==phase->id;});
                            NpcPeriodic tick{};tick.target=p->guid;tick.spell=phase->id;tick.remaining=phase->durationMs;tick.durationMs=phase->durationMs;
                            tick.next=tick.interval=phase->periodicIntervalMs;tick.amount=phase->periodicDamage;tick.mapId=p->mapId;tick.instanceId=p->instanceId;
                            tick.casterLevel=uint8_t(std::min<uint32_t>(p->level,255));tick.schoolMask=uint8_t(phase->schoolMask);
                            npcPeriodic.push_back(tick);
                        }
                    }
                    continue;
                }
                if(!d->npcRemovalSpellId)continue;
                int64_t level=p->level;
                if(d->npcRemovalMaxLevel&&level>d->npcRemovalMaxLevel)level=d->npcRemovalMaxLevel;
                else if(level<d->npcRemovalBaseLevel)level=d->npcRemovalBaseLevel;
                level-=d->npcRemovalSpellLevel;
                const int32_t span=d->npcRemovalHigh-d->npcRemovalLow;
                const int64_t raw=int64_t(d->npcRemovalLow)+(span>0?int64_t(meleeRoll(uint32_t(span))):0)+int64_t(float(level)*d->npcRemovalPerLevel);
                LOG_INFO("[LOCAL_NPC_AURA] removal-cast player=",p->guid," aura=",c.aura," spell=",d->npcRemovalSpellId);
                playerSelfSpellDamage(*p,d->npcRemovalSpellId,d->npcRemovalSchool,uint32_t(std::clamp<int64_t>(raw,0,1000000)),players);
            }
        }
        npcRemovalCasts.clear();
    }
    static constexpr size_t MaxNpcPeriodicPerTarget=8;
    bool npcDebuffPresent(uint64_t target,uint32_t spellId) const {
        return std::any_of(npcPeriodic.begin(),npcPeriodic.end(),[&](const auto& a){return a.target==target&&a.spell==spellId&&a.remaining;});
    }
    /// 2.48: the mechanics a creature's SPELL_AURA_MECHANIC_IMMUNITY still
    /// holds the character immune to - the IMMUNITY_MECHANIC entries
    /// Unit::ApplySpellImmune added, alive while their aura lives.
    uint32_t npcPlayerMechanicImmunity(uint64_t target) const {
        uint32_t mask=0;
        for(const auto& a:npcPeriodic)if(a.target==target&&a.remaining)mask|=a.mechanicImmunity;
        return mask;
    }
    /// 4.809 spell_mage_burning_determination: a taken spell carrying MECHANIC_INTERRUPT or MECHANIC_SILENCE that lands
    /// rolls the talent's chance for 54748 (MECHANIC_IMMUNITY silence and interrupt, 20 s, one charge); one the immunity
    /// meets spends that charge (the PROC_HIT_IMMUNE arm below).
    void burningDetermination(LocalRealmPlayer& p) {
        if(p.classId!=8||p.dead||!validLocalTalents(p))return;
        for(const auto& a:p.statAuras)if(a.spellId==54748&&a.remainingMs)return;
        for(auto [tid,rank]:p.talents)if(const auto* s=localTalentSpell(*content,tid,rank);s&&s->passive&&s->unsupportedReason.empty()&&
            s->passiveBurningDeterminationChance&&localTalentPrerequisitesReady(p,*content,*s)) {
            if(meleeRoll(99)<s->passiveBurningDeterminationChance)
                if(const auto* buff=content->spell(54748);buff&&buff->unsupportedReason.empty()&&localApplyItemTriggeredAura(p,*content,*buff,p.guid))
                    for(auto& a:p.statAuras)if(a.spellId==54748)a.procCharges=1;
            return;
        }
    }
    /// 4.47 every MECHANIC_IMMUNITY the character holds: the creature views'
    /// and its timed auras' (Hand of Freedom, Icebound Fortitude, Weakened Soul).
    uint32_t playerMechanicImmunity(const LocalRealmPlayer& p) const {
        uint32_t mask=npcPlayerMechanicImmunity(p.guid)|wsgMechanicImmunity(p);
        for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
            if(const auto* s=content->spell(a.spellId);s&&s->unsupportedReason.empty())mask|=s->buffMechanicImmunityMask;
        // Aura Mastery's 64364 at a Concentration Aura holder.
        for(const auto& a:p.areaAuras)if(localAreaAuraApplies(p,a))
            if(const auto* s=content->spell(a.spellId);s&&s->auraMasteryPct)mask|=s->auraMasteryImmuneMask;
        return mask;
    }
    /// 2.48: take off the character's auras whose GetAllEffectsMechanicMask
    /// meets `mask` - the mount, the creature auras, the timed recipient auras;
    /// the nine modelled forms carry no mechanic in Spell.dbc, so the form is
    /// not walked. `limit` 0 removes every one, else at most that many; the
    /// aura of spell `except` stays. Two callers:
    ///  - SpellInfo::ApplyAllSpellImmunitiesTo (SpellInfo.cpp:2529-2537 at the
    ///    pin) for SPELL_ATTR1_IMMUNITY_PURGES_EFFECT: Unit::RemoveAurasWithMechanic
    ///    (mask, AURA_REMOVE_BY_DEFAULT, the immunity's own id) - Dismounting Blast;
    ///  - Spell::EffectDispelMechanic (SpellEffects.cpp:5174-5215): every
    ///    matching aura, the first alone at a raw BasePoints of 1. Its per-aura
    ///    CalcDispelChance roll is 100 here: no SPELLMOD_RESIST_DISPEL_CHANCE or
    ///    SPELL_AURA_MOD_DISPEL_RESIST producer exists for a character.
    uint32_t npcPurgeMechanics(LocalRealmPlayer& target,uint64_t mask,uint32_t except,uint32_t limit=0) {
        const auto meets=[&](uint32_t spellId){
            if(!spellId||spellId==except)return false;
            const auto* s=content->spell(spellId);return s&&(localAllEffectsMechanicMask(*s)&mask)!=0;
        };
        uint32_t removed=0;
        const auto room=[&]{return !limit||removed<limit;};
        if(room()&&target.mountSpellId&&meets(target.mountSpellId)) {
            LOG_INFO("[LOCAL_NPC_AURA] mechanic-dismount spell=",except," target=",target.guid," mount=",target.mountSpellId);
            target.mountSpellId=0;++removed;
        }
        for(auto& a:npcPeriodic)if(room()&&a.target==target.guid&&a.remaining&&meets(a.spell)){npcControlEnded(a,&target);npcAuraRemovalByDispel=true;npcAuraRemoved(a);npcAuraRemovalByDispel=false;a.remaining=0;a.control=0;++removed;} // 4.1526 EffectDispelMechanic: AURA_REMOVE_BY_ENEMY_SPELL
        for(auto& a:target.statAuras)if(room()&&a.remainingMs&&meets(a.spellId)){a.remainingMs=0;++removed;}
        return removed;
    }
    /// 2.38: the aura part lands on the units a cast reaches unless it belongs
    /// to a persistent area aura (then the ground effect applies it).
    static bool npcSpellUnitAura(const LocalSpellDefinition& d) { return npcSpellHasAura(d)&&!d.npcGroundAura; }
    static bool npcSpellHasAura(const LocalSpellDefinition& d) {
        return (d.periodicDamage&&d.periodicIntervalMs&&d.durationMs)||d.npcSlowPercent||d.npcArmorAmount||d.npcArmorAmountMax||d.npcArmorPerLevel!=0||d.npcArmorPercent||d.npcArmorPercentWide||d.npcPlayerControl||d.npcVictimControl||
            d.npcDamageTakenFlat.set||d.npcDamageTakenPct.set||d.npcHealingPct.set||d.npcHaste.set||d.npcDamagePct.set||d.npcDamageFlat.set||
            d.npcAttackPower.set||d.npcCastSpeed.set||d.npcHitChance.set||d.npcDisarm||d.npcDodge.set||d.npcParry.set||d.npcBlock.set||d.npcResistance.set||
            (d.npcPeriodicTriggerSpellId&&d.npcPeriodicTriggerIntervalMs)||(d.npcCosmetic&&d.durationMs&&!d.npcPositive&&d.npcTargetShape!=1)||
            d.npcPlayerMechanicImmunity||std::any_of(d.npcPlayerStatPct.begin(),d.npcPlayerStatPct.end(),[](int8_t v){return v!=0;})||
            // auras read through the view's spell
            d.npcPlayerSpeedPct||d.npcPlayerSchoolImmunity||std::any_of(d.npcPlayerBaseStatPct.begin(),d.npcPlayerBaseStatPct.end(),[](int8_t v){return v!=0;})||
            d.npcPlayerPacify||d.npcPlayerCritPct||d.npcPlayerSpellCritPct||d.npcForcedReactionCount||
            d.npcPlayerProcSpellId||
            d.npcPlayerDamageMirrorSpellId|| // 4.1717 Soul Deflection
            d.npcStalked||d.npcDetaunt||d.npcFeatherFall|| // P14 the caster-bound marks the runtime reads (npcStalks, npcDetaunted)
            d.npcPlayerProcTriggerSpellId|| // 3.15: the character's melee proc casting an entry heal (Shadow of Ebonroc)
            d.npcPlayerProcSelfCastSpellId|| // 4.1435 the holder's melee hits taken casting a control at itself
            d.npcPlayerProcVictimHealSpellId|| // P14 the character's DONE procs healing the unit it hits (Curse of Mending 7098, 39647)
            d.npcPlayerMaxHealth||d.npcPlayerMaxHealthPct||d.npcPlayerSchoolCostPct||d.npcPlayerSpellHastePct|| // 4.1454
            d.npcPlayerHealAbsorb|| // 4.1501
            d.npcPlayerHealingTakenFlat; // 4.1505
    }
    /// SpellEffectInfo::CalcValue for the armor effect: the die, then the
    /// caster level clamped to [BaseLevel, MaxLevel] minus max(BaseLevel,
    /// SpellLevel) times RealPointsPerLevel; no creature scaling. 2.37: any
    /// sign (a bonus on the creature itself, a reduction on players).
    int32_t npcArmorAmount(const LocalSpellDefinition& d,uint32_t casterLevel) {
        if(!d.npcArmorAmount&&!d.npcArmorAmountMax&&d.npcArmorPerLevel==0)return 0;
        int32_t level=int32_t(casterLevel);
        if(d.maxLevel&&level>int32_t(d.maxLevel))level=int32_t(d.maxLevel);
        else if(level<int32_t(d.baseLevel))level=int32_t(d.baseLevel);
        level-=int32_t(std::max<uint32_t>(d.baseLevel,d.spellLevel));
        const int32_t high=std::max(d.npcArmorAmount,d.npcArmorAmountMax);
        const int64_t rolled=int64_t(d.npcArmorAmount)+(high>d.npcArmorAmount?int64_t(meleeRoll(uint32_t(high-d.npcArmorAmount))):0);
        const int64_t base=rolled+int64_t(int32_t(float(level)*d.npcArmorPerLevel));
        return int32_t(std::clamp<int64_t>(base,-100000,100000));
    }
    /// Installs the aura part of a creature spell that has hit (the direct
    /// part, if any, has already been dealt). A pure aura spell reports its own
    /// SpellHit/miss event; a direct spell's hit was reported with its damage.
    uint64_t npcAuraVictimGuid=0; // 4.1094 the explicit target of the creature spell being resolved
    // P14 set while an instant spell a dead creature cast lands (a death cast: Spell::CheckCast lets a triggered or
    // SPELL_ATTR0_ALLOW_CAST_WHILE_DEAD cast through, Spell.cpp:5665): its hits and auras land though the caster is dead.
    bool npcDeadCasterCast=false;
    LocalMeleeOutcome npcAuraApply(LocalRealmNpc& n,LocalRealmPlayer& target,const LocalSpellDefinition& d,
                                   const std::vector<LocalRealmPlayer*>& players,bool missed,bool reportHit=true) {
        if(n.mapId!=target.mapId||n.instanceId!=target.instanceId||
           !d.npcOnly||!d.clientSpell||!d.unsupportedReason.empty()||!npcSpellHasAura(d)||(!d.durationMs&&!d.npcEndlessCharacterAura))
            return LocalMeleeOutcome::Miss; // 4.1847 an endless character aura (4.1845) has no duration and lands all the same
        LocalCombatEvent hit{0,n.guid,target.guid,d.id,n.mapId,n.instanceId,0,0,0,LocalCombatEventKind::SpellHit};
        hit.attackType=LocalCombatAttackType::Magic;hit.spellTypeMask=4;
        if(!d.npcGroundAlly&&!d.npcPeriodicHealPlayer)npcHostileSpellStand(target,d); // P14 F5r5 a heal starts no fight either // F6r4 the friendly fill's aura starts no fight
        if(missed){if(reportHit){hit.outcome=npcMissOutcome;emitCombatEvent(hit,players);}return npcMissOutcome;}
        // the explicit target's own control beside the area's (Intimidating Roar 16508: root and fear).
        const uint8_t playerControl=d.npcVictimControl&&target.guid==npcAuraVictimGuid?d.npcVictimControl:d.npcPlayerControl;
        // A lethal direct part leaves nothing to attach the aura to.
        if(target.dead||!target.health||((n.dead||!n.health)&&!npcDeadCasterCast))return LocalMeleeOutcome::Hit;
        if(localAntiMagicAuraImmunity(target,*content,d)) {
            if(reportHit){hit.outcome=LocalMeleeOutcome::Immune;emitCombatEvent(hit,players);}
            return LocalMeleeOutcome::Immune;
        }
        // Unit::IsImmunedToSpell: SPELL_AURA_DISPEL_IMMUNITY of the spell's DispelType (60803).
        if(d.dispelType&&d.dispelType<32) {
            bool immune=false;
            for(const auto& a:target.statAuras)if(a.remainingMs&&a.mapId==target.mapId&&a.instanceId==target.instanceId)
                if(const auto* s=content->spell(a.spellId);s&&s->unsupportedReason.empty()&&((s->buffDispelImmuneMask>>d.dispelType)&1u))immune=true;
            if(immune){if(reportHit){hit.outcome=LocalMeleeOutcome::Immune;emitCombatEvent(hit,players);}return LocalMeleeOutcome::Immune;}
        }
        // Unit::IsImmunedToSpell / IsImmunedToSpellEffect against the
        // character's MECHANIC_IMMUNITY: the spell's own mechanic, or every
        // mechanic its effects carry (no aura part lands).
        if(const uint32_t immune=playerMechanicImmunity(target)) {
            bool all=d.mechanic&&d.mechanic<32&&((immune>>d.mechanic)&1u);
            if(!all){bool any=false,each=true;for(const auto m:d.effectMechanic)if(m){any=true;if(m>=32||!((immune>>m)&1u))each=false;}all=any&&each;}
            if(all) {
                if(reportHit){hit.outcome=LocalMeleeOutcome::Immune;emitCombatEvent(hit,players);}
                LOG_INFO("[LOCAL_NPC_AURA] mechanic-immune npc=",n.guid," spell=",d.id," target=",target.guid);
                // Fear Ward: PROC_HIT_IMMUNE on a taken magic / none-class
                // negative spell spends the immunity aura's charge (the last
                // removes it, Aura::ConsumeProcCharges).
                if(d.sourceDamageClass<=1)
                    for(auto& a:target.statAuras)if(a.remainingMs&&a.procCharges&&a.mapId==target.mapId&&a.instanceId==target.instanceId)
                        if(const auto* s=content->spell(a.spellId);s&&s->immunityCharges&&s->unsupportedReason.empty()) {
                            if(!--a.procCharges)a.remainingMs=0;
                            LOG_INFO("[LOCAL_PROC] fear-ward target=",target.guid," spell=",d.id," charges=",unsigned(a.procCharges));
                        }
                return LocalMeleeOutcome::Immune;
            }
        }
        const bool periodic=(d.periodicDamage&&d.periodicIntervalMs)||(d.npcPeriodicTriggerSpellId&&d.npcPeriodicTriggerIntervalMs);
        // a tick list's drawn amplitude (kLocalNpcTickTimings: spell_allergies' urand(10 s, 60 s)) - CalcPeriodic at each
        // application builds the effect's periodic timer anew.
        const uint32_t interval=d.npcTickMaxMs?d.npcTickMinMs+(d.npcTickMaxMs>d.npcTickMinMs?meleeRoll(d.npcTickMaxMs-d.npcTickMinMs+1):0u):
                                d.periodicDamage?d.periodicIntervalMs:d.npcPeriodicTriggerIntervalMs;
        // Spell.cpp's cast-site diminishing: the level is read for this hit,
        // then raised (DRTYPE_ALL, or DRTYPE_PLAYER on a player - always here),
        // and the aura's duration shrinks to 100/50/25 %; at the immune rung
        // the aura does not land (SPELL_MISS_IMMUNE).
        uint32_t duration=d.durationMs;
        if(!duration&&d.npcEndlessCharacterAura)duration=kLocalNpcEndlessAuraMs; // 4.1845 held until removed
        // Unit::CalcSpellDuration: a finishing move's aura stretches from the
        // base toward the maximum duration by the caster's combo points / 5.
        if(d.npcNeedsComboPoints&&d.npcDurationMaxMs>duration&&n.npcComboPoints)
            duration+=uint32_t(uint64_t(d.npcDurationMaxMs-duration)*std::min<uint8_t>(n.npcComboPoints,5)/5);
        // Unit::CalcSpellDuration: MECHANIC_DURATION_MOD_NOT_STACK of a
        // worn rune for the spell's silence / disarm mechanic, the strongest.
        if(const auto mechanics=localAllEffectsMechanicMask(d);mechanics&((1ull<<9)|(1ull<<3))) {
            const auto runes=localRuneEquipTotals(target,*content);
            int32_t mod=std::min((mechanics&(1ull<<9))?runes.silencePct:0,(mechanics&(1ull<<3))?runes.disarmPct:0);
            // and a worn enchantment's (the weapon chains' disarm), the strongest of all.
            forEachLocalItemEnchantAmount(target,234,uint32_t(mechanics&((1ull<<9)|(1ull<<3))),[&](int32_t amount){mod=std::min(mod,amount);});
            if(mod)duration=uint32_t(std::max<int64_t>(0,int64_t(duration)+int64_t(duration)*std::max(-100,mod)/100));
        }
        // Unit::ModSpellDuration: MOD_AURA_DURATION_BY_DISPEL of the target's
        // auras for the spell's dispel type (Mage Armor: magic -50 %), AddPct.
        if(d.dispelType) {
            int32_t mod=0;
            for(const auto& a:target.statAuras)if(a.remainingMs&&a.mapId==target.mapId&&a.instanceId==target.instanceId)
                if(const auto* s=content->spell(a.spellId);s&&s->buffDispelDurationPct&&s->buffDispelDurationType==d.dispelType)mod+=s->buffDispelDurationPct;
            // the strongest talent MOD_AURA_DURATION_BY_DISPEL_NOT_STACK (Pure of Heart); the
            // stronger of the two kinds counts.
            int32_t notStack=0;
            if(target.classId>=1&&target.classId<=11&&validLocalTalents(target))
                for(auto [tid,rank]:target.talents)if(const auto* s=localTalentSpell(*content,tid,rank);s&&s->passive&&s->unsupportedReason.empty()&&
                    (s->allowableClasses&(1u<<(target.classId-1)))&&localTalentPrerequisitesReady(target,*content,*s))
                    for(const auto& [type,pct]:s->passiveDispelDuration)if(type&&type==d.dispelType)notStack=std::min<int32_t>(notStack,pct);
            if(mod>notStack)mod=notStack;
            if(mod)duration=uint32_t(std::max<int64_t>(0,int64_t(duration)+int64_t(duration)*std::max(-100,mod)/100));
        }
        // Unit::ModSpellDuration: the target's MECHANIC_DURATION_MOD for the
        // spell's mechanics (the lowest of them) on a harmful aura - a known passive's
        // (On a Pale Horse: stun and fear).
        if(const auto mechanics=localSpellMechanicMask(d);mechanics&&duration) {
            // and a talent rank's (Toughness: snares); 4.579 summed per mechanic, timed auras too.
            const int32_t mod=localMechanicDurationMod(target,*content,mechanics);
            if(mod)duration=uint32_t(std::max<int64_t>(0,int64_t(duration)+int64_t(duration)*std::max(-100,mod)/100));
        }
        auto drGroup=LocalDiminishingGroup::None;
        if(playerControl) {
            drGroup=localDiminishingGroupForSpell(d,false);
            if(drGroup!=LocalDiminishingGroup::None) {
                const auto level=localDiminishingRead(target,drGroup,authorityClockMs);
                if(localDiminishingGroupType(drGroup)!=LocalDiminishingType::None)localDiminishingIncrement(target,drGroup,authorityClockMs);
                duration=uint32_t(float(duration)*localDiminishingMultiplier(drGroup,level,true,false));
                if(!duration) {
                    if(reportHit){hit.outcome=LocalMeleeOutcome::Immune;emitCombatEvent(hit,players);}
                    LOG_INFO("[LOCAL_NPC_AURA] immune npc=",n.guid," spell=",d.id," target=",target.guid," group=",int(drGroup));
                    return LocalMeleeOutcome::Immune;
                }
            }
        }
        // Aura::CanStackWith: the same spell from another caster stacks only
        // when the spell carries a periodic effect; otherwise it replaces.
        // SPELL_ATTR0_CU_SINGLE_AURA_STACK: Unit::_TryStackingOrRefreshingExistingAura
        // looks the aura up without a caster, so another creature's cast stacks
        // or refreshes the one aura (which keeps its first caster).
        if(!periodic&&!d.npcSingleAuraStack)std::erase_if(npcPeriodic,[&](const auto& a){
            const bool gone=a.target==target.guid&&a.spell==d.id&&a.caster!=n.guid;
            if(gone){npcControlEnded(a,&target);npcAuraRemoved(a);}
            return gone;});
        auto existing=std::find_if(npcPeriodic.begin(),npcPeriodic.end(),[&](const auto& a){return (d.npcSingleAuraStack||a.caster==n.guid)&&a.target==target.guid&&a.spell==d.id;});
        const bool created=existing==npcPeriodic.end();
        const uint8_t prevStacks=created?uint8_t(0):existing->stacks; // P14 F5r5
        if(created) {
            if(std::count_if(npcPeriodic.begin(),npcPeriodic.end(),[&](const auto& a){return a.target==target.guid;})>=long(MaxNpcPeriodicPerTarget))
                return LocalMeleeOutcome::Miss;
            npcPeriodic.push_back({});existing=npcPeriodic.end()-1;
        }
        // Unit::_TryStackingOrRefreshingExistingAura -> Aura::ModStackAmount(1):
        // one more stack up to StackAmount (a refresh without one), the full
        // duration again, and every amount recalculated as CalcValue x stacks
        // (AuraEffect::CalculateAmount). AuraEffect::CalculatePeriodic keeps a
        // running PERIODIC_DAMAGE tick timer on reapplication.
        // a stack decay script's ModStackAmount(stacks) at the first application (kLocalNpcStackDecays: Fungal Decay's five).
        const uint8_t stacks=created?uint8_t(std::min<uint32_t>(1u+d.npcStackDecayStacks,std::max<uint32_t>(1,d.maxAuraStacks))):
                                     uint8_t(std::min<uint32_t>(uint32_t(existing->stacks)+1,std::max<uint32_t>(1,d.maxAuraStacks)));
        // AuraEffect::CalculatePeriodic: a reapplication keeps the running timer only for PERIODIC_DAMAGE /
        // PERIODIC_DAMAGE_PERCENT (resetPeriodicTimer = create || another aura type); a reset timer runs one amplitude,
        // or none with SPELL_ATTR5_EXTRA_INITIAL_PERIOD (m_periodicTimer 0: the first tick at the next update).
        const bool timerKept=!created&&existing->next&&!d.npcTickMaxMs&&((d.periodicDamage&&!d.npcPeriodicLeech&&!d.npcLeech)||d.npcPeriodicPct);
        const uint32_t next=periodic?(timerKept?existing->next:d.sourceExtraInitialPeriod?0u:interval):0;
        uint32_t amount=0;
        // F4 round 4 a periodic energize's mana is the effect's own value (no creature damage scale, no solo-instance factor).
        if((d.npcPeriodicEnergize||d.npcPeriodicHealPlayer)&&d.periodicDamage&&d.periodicIntervalMs)
            amount=uint32_t(std::min<uint64_t>(1000000,uint64_t(npcEffectValue(n,d,d.periodicDamage,std::max(d.periodicDamage,d.periodicDamageMax),0.f,false))*stacks));
        else
        if(d.periodicDamage&&d.periodicIntervalMs)amount=uint32_t(std::min<uint64_t>(1000000,uint64_t(soloInstanceDamage(n,npcEffectValue(n,d,d.periodicDamage,std::max(d.periodicDamage,d.periodicDamageMax),d.periodicDamagePerLevel)))*stacks)); // Solo-Balance instance factor (own value)
        // PERIODIC_DAMAGE_PERCENT: the amount is the percentage itself (no
        // creature scaling: SpellInfo's lists do not name aura 89), x stacks.
        if(d.npcPeriodicPct&&d.periodicIntervalMs)amount=std::min<uint32_t>(100u*stacks,d.periodicDamage*stacks);
        // 2.91: the mana a leech beside the periodic damage takes at each tick.
        const uint32_t manaAmount=d.npcManaLeechWithDamage?uint32_t(std::min<uint64_t>(1000000,uint64_t(npcEffectValue(n,d,d.npcManaLeechLow,std::max(d.npcManaLeechLow,d.npcManaLeechHigh),d.npcManaLeechPerLevel))*stacks)):0u;
        // CalcValue's level term applies to every aura amount; creature
        // scaling to none of these (SpellInfo.cpp:461-515 lists neither).
        const auto levelTerm=[&](float perLevel){return npcEffectAmount(n,d,{0,0,perLevel,false,true});};
        const uint8_t slow=uint8_t(std::clamp<int32_t>((int32_t(d.npcSlowPercent)-levelTerm(d.npcSlowPerLevel))*stacks,d.npcSlowPercent?1:0,99));
        const int32_t armor=int32_t(std::max<int64_t>(-100000,int64_t(npcArmorAmount(d,n.level))*stacks));
        const int8_t armorPercent=int8_t(std::clamp<int32_t>((int32_t(d.npcArmorPercent)+levelTerm(d.npcArmorPercentPerLevel))*stacks,-99,d.npcArmorPercent?-1:0));
        if(!created)npcControlEnded(*existing,&target);
        *existing={n.guid,target.guid,d.id,duration,next,periodic?interval:0,amount,
                   target.mapId,target.instanceId,n.entry,n.level,slow,armor,stacks,armorPercent,
                   playerControl,uint8_t(drGroup),duration};
        // the full stack's cast at the holder (npcMaxStackSpellId: spell_gen_choking_vines).
        // P14 F5r5 kind 21 (spell_gen_turkey_marker): the cast when the stacks first reach the threshold (the script latches at 40 after the cast; here the
        // stack count crossing it), the aura staying. GERATEN: a marker whose stacks fell below the threshold and rise again casts again (AC keeps its latch ~25 s).
        if(d.npcMaxStackSpellId&&d.npcMaxStackThreshold&&stacks>=d.npcMaxStackThreshold&&(created||prevStacks<d.npcMaxStackThreshold))npcMaxStackCasts.push_back({n.guid,target.guid,d.id});
        else if(d.npcMaxStackSpellId&&!d.npcMaxStackThreshold&&d.maxAuraStacks>1&&stacks>=d.maxAuraStacks)npcMaxStackCasts.push_back({n.guid,target.guid,d.id});
        // each application's cast at the holder by the stack count (npcStackCastSpellId: spell_four_horsemen_mark_aura).
        if(d.npcStackCastSpellId)npcStackCasts.push_back({n.guid,target.guid,d.id,stacks});
        // a tick-cast list's pick at the application too (flags 1: spell_shadowfang_keep_forsaken_skills_aura's OnEffectApply).
        // flags 4: at every application, a refresh included (Focused Bursts' EFFECT_1 TRIGGER_SPELL at each hit).
        if((created||(d.npcListCastFlags&4u))&&d.npcListCastMode==2&&(d.npcListCastFlags&1u)&&npcTickCasts.size()<64)npcTickCasts.push_back({n.guid,target.guid,d.id});
        const auto scaled=[&](const LocalSpellDefinition::NpcAmount& a){return a.set?int32_t(std::clamp<int64_t>(int64_t(npcEffectAmount(n,d,a))*stacks,-100000,100000)):0;};
        existing->attackPower=scaled(d.npcAttackPower);existing->damageDoneFlat=scaled(d.npcDamageFlat);existing->damageTakenFlat=scaled(d.npcDamageTakenFlat);
        for(size_t stat=0;stat<5;++stat)existing->baseStatLevel[stat]=d.npcPlayerBaseStatPctPerLevel[stat]!=0.f?int8_t(std::clamp<int32_t>(levelTerm(d.npcPlayerBaseStatPctPerLevel[stat]),-100,100)):int8_t(0); // P14 round 6 F1b CalcValue's level term of the creature caster
        existing->damageDoneFlat2=scaled(d.npcDamageFlat2);existing->damageDoneSchool2=d.npcDamageFlat2.set?d.npcDamageFlatSchool2:uint8_t(0); // P14 round 6 F1b
        existing->damageDonePct=int16_t(std::clamp(scaled(d.npcDamagePct),-99,1000));existing->damageTakenPct=int16_t(std::clamp(scaled(d.npcDamageTakenPct),-99,1000));
        existing->healingPct=int16_t(std::clamp(scaled(d.npcHealingPct),-100,0));
        // SCHOOL_HEAL_ABSORB: AuraEffect::CalculateAmount's amount at each application (the refresh starts it over).
        existing->healAbsorb=d.npcPlayerHealAbsorb;existing->healAbsorbSchool=d.npcPlayerHealAbsorbSchool;existing->hastePct=int16_t(std::clamp(scaled(d.npcHaste),-1000,1000));existing->hasteRanged=d.npcHasteRanged;
        existing->castSpeedPct=int16_t(std::clamp(scaled(d.npcCastSpeed),d.npcHaste.set?-1000:-99,1000)); /* P14 a MELEE_SLOW's cast time: (100 + |amount|) % at any magnitude */existing->hitChancePct=int8_t(std::clamp(scaled(d.npcHitChance),-100,100));
        existing->dodgePct=int8_t(std::clamp(scaled(d.npcDodge),-100,100));existing->parryPct=int8_t(std::clamp(scaled(d.npcParry),-100,100));
        existing->blockPct=int8_t(std::clamp(scaled(d.npcBlock),-100,100));existing->resistance=scaled(d.npcResistance);existing->resistanceSchool=d.npcResistanceSchool;
        existing->manaLeech=d.npcPeriodicManaLeech;existing->manaAmount=manaAmount;existing->manaLeechPower=d.npcManaLeechPower;
        // P14 R5 F1 each further drain of a multi-power leech: its own value, as the first one's amount is rolled (no die: the fixed amount).
        for(unsigned q=0;q<2&&q<d.npcLeechExtraCount;++q)
            existing->extraAmount[q]=uint32_t(std::min<uint64_t>(1000000,uint64_t(soloInstanceDamage(n,npcEffectValue(n,d,d.npcLeechExtraAmount[q],d.npcLeechExtraAmount[q],0.f)))*stacks));
        existing->energize=d.npcPeriodicEnergize; // F4 round 4
        existing->healPlayer=d.npcPeriodicHealPlayer; // P14 F5r5
        // CalcValue's level term on the multiplier (the caster's level over the spell's).
        const int32_t statLevelTerm=d.npcPlayerStatPctPerLevel!=0.f?levelTerm(d.npcPlayerStatPctPerLevel):0;
        for(size_t stat=0;stat<5;++stat)existing->statPct[stat]=int8_t(std::clamp<int32_t>(d.npcPlayerStatPct[stat]?(int32_t(d.npcPlayerStatPct[stat])+statLevelTerm)*stacks:0,-100,100));
        existing->disarmed=d.npcDisarm;existing->breakChance=d.npcProcBreakChance;existing->breakCharges=d.npcProcBreakCharges;
        existing->procBreaks=d.npcProcBreaks&&d.npcProcBreakChance;existing->breakAmount=d.npcProcBreakAmount;existing->procBreakDirect=d.npcProcBreakDirect; /* 4.1769 */
        existing->schoolMask=d.npcDamageTakenSchool?d.npcDamageTakenSchool:d.npcDamagePctSchool?d.npcDamagePctSchool:d.npcDamageFlatSchool;
        existing->breakOnDamage=playerControl&&d.npcBreakOnDamage;existing->leech=d.npcPeriodicLeech;existing->leechMultiplier=d.npcLeechMultiplier;
        existing->manaLeechMultiplier=d.npcManaLeechWithDamage?d.npcManaLeechMultiplier:d.npcLeechMultiplier; // 4.1148
        existing->triggerSpell=d.npcPeriodicTriggerSpellId;
        // P14 R5 F1 AuraEffect::CalculatePeriodic of the second effect: its own amplitude, a new timer at each application.
        existing->triggerSpell2=d.npcPeriodicTriggerIntervalMs2?d.npcPeriodicTriggerSpellId2:0u;existing->interval2=d.npcPeriodicTriggerIntervalMs2;existing->next2=d.npcPeriodicTriggerIntervalMs2;
        // P14F2 AuraEffect::CalculateAmount of a trigger-with-value aura: base + the die, rolled at each application (and kept for its ticks).
        existing->triggerValue=d.npcPeriodicTriggerHasValue&&d.npcPeriodicTriggerValueHigh>d.npcPeriodicTriggerValue?d.npcPeriodicTriggerValue+int32_t(meleeRoll(uint32_t(d.npcPeriodicTriggerValueHigh-d.npcPeriodicTriggerValue))):-1;
        // spell_warr_second_wind: a stun or root another unit lands on the warrior casts 29841 / 29842 at her.
        if((localControlKindMask(playerControl)&3)&&target.classId==1&&!target.dead&&validLocalTalents(target)&&pendingTriggeredCasts.size()<64)
            for(auto [tid,rank]:target.talents)if(const auto* s=localTalentSpell(*content,tid,rank);s&&s->passive&&s->unsupportedReason.empty()&&
                s->passiveSecondWindSpell&&localTalentPrerequisitesReady(target,*content,*s)) {
                if(const auto* heal=content->spell(s->passiveSecondWindSpell);heal&&heal->unsupportedReason.empty())
                    pendingTriggeredCasts.push_back({target.guid,target.guid,heal->id});
                break;
            }
        existing->procSpell=d.npcPlayerProcSpellId;existing->procFlags=uint8_t(d.npcProcFlags&0xffu);existing->procChance=uint8_t(std::min<uint32_t>(d.npcProcChance,100));
        existing->takenChargeFlags=d.npcPlayerTakenChargeFlags;existing->takenCharges=d.npcPlayerTakenCharges;existing->takenChargeSchool=d.npcPlayerTakenChargeSchool; // 3.18
        // AuraEffect::CalculateAmount at every application: the seed's buffer anew.
        existing->seedRemaining=d.npcSeedAmount;existing->seedDetonation=d.npcSeedDetonationSpellId;
        // 2.48: the immunity rides the aura; a purging one takes off what it covers.
        existing->mechanicImmunity=d.npcPlayerMechanicImmunity;
        if(d.npcPlayerMechanicImmunity&&d.npcImmunityPurges)npcPurgeMechanics(target,d.npcPlayerMechanicImmunity,d.id);
        if(playerControl) {
            if(drGroup!=LocalDiminishingGroup::None)localDiminishingApply(target,drGroup,true,authorityClockMs);
            // Unit::SetStunned / SetFeared / SetConfused: CastStop interrupts
            // every non-melee spell, Auto Shot included. A root only holds the
            // character in place; a silence stops a silence-prevented cast
            // (HandleAuraModSilence).
            if(localControlKindMask(playerControl)&(1|4|8)){clearCast(target,LocalCastStatus::Interrupted);localStopRangedAuto(target);}
            if((localControlKindMask(playerControl)&16)&&target.castingSpellId)if(const auto* casting=content->spell(target.castingSpellId);casting&&casting->preventionType==kLocalPreventionSilence)clearCast(target,LocalCastStatus::Interrupted);
            if(localControlKindMask(playerControl)&16)burningDetermination(target); // 4.809
            // Unit::SetCharmedBy: CastStop and AttackStop, a mount dismissed (RemoveAurasByType MOUNTED),
            // the shapeshift removed (RemoveAurasByType MOD_SHAPESHIFT) for a creature charmer.
            if(playerControl==6) {
                clearCast(target,LocalCastStatus::Interrupted);localStopRangedAuto(target);target.attackTarget=0;
                target.mountSpellId=0;leaveLocalForm(target);
            }
        }
        if(reportHit){hit.outcome=LocalMeleeOutcome::Hit;emitCombatEvent(hit,players);}
        // P14 F5 spell_black_template_harpooners_mark_aura (Harpooner's Mark 40084): HandleEffectApply of EFFECT_1 - every Dragon Turtle (22885) within 80 yd of the
        // holder gets 10000000 threat on it and AttackStart(holder). GERATEN: the removal takes the threat from every turtle of the map (AzerothCore keeps the guids it
        // reached at the application) - an entry of a turtle the mark never reached only drops to zero.
        if(d.id==kLocalHarpoonersMarkSpell)for(auto& m:npcs)if(m.entry==kLocalDragonTurtleEntry&&!m.dead&&m.health&&!m.npcDespawned&&m.mapId==target.mapId&&m.instanceId==target.instanceId&&
            distance2(m.x,m.y,m.z,target.x,target.y,target.z)<=80.f*80.f){addThreat(m,target.guid,10000000);m.targetGuid=target.guid;}
        // The authority reads the player's modifiers from the views, so they
        // are rebuilt at once: a swing later in this very tick already sees
        // the new amounts (Unit::ApplyModifier is immediate in the source).
        refreshHealingViews(players);
        LOG_INFO("[LOCAL_NPC_AURA] apply npc=",n.guid," spell=",d.id," target=",target.guid," periodic=",amount,
                 " slow=",unsigned(existing->slowPercent)," armor=",existing->armor," armorPct=",int(existing->armorPercent)," control=",unsigned(existing->control)," stacks=",unsigned(stacks)," durationMs=",duration);
        return LocalMeleeOutcome::Hit;
    }
    LocalMeleeOutcome npcPeriodicApply(LocalRealmNpc& n,LocalRealmPlayer& target,const LocalSpellDefinition& d,
                                       const std::vector<LocalRealmPlayer*>& players,bool missed) {
        return npcAuraApply(n,target,d,players,missed,true);
    }
    /// One periodic tick against a player: shapeshift/talent/absorb as the
    /// direct creature spell, then death through the ordinary player path.
    bool npcPeriodicTick(const NpcPeriodic& a,LocalRealmPlayer& target,const std::vector<LocalRealmPlayer*>& players) {
        const auto* d=content->spell(a.spell);if(!d)return false;
        // a tick-cast list's aura (kLocalNpcTickCastLists): the script's PreventDefaultAction - the tick casts the
        // list's pick at the holder instead of the carried trigger, after the aura loop (npcTickCastsFlush).
        // a timed list's chance (kLocalNpcTickTimings: spell_karazhan_brittle_bones_aura's roll_chance_i(35)).
        if(d->npcListCastMode==2){if(npcTickCasts.size()<64&&(d->npcTickChance>=100||meleeRoll(100)<d->npcTickChance))npcTickCasts.push_back({a.caster,a.target,a.spell});if(!(d->npcListCastFlags&8u))return true;} // P14 F5 flag 8: the aura's own tick runs as well (spell_eredar_twins_handle_dark_touched_periodic)
        if(a.triggerSpell) {
            const auto* triggered=content->spell(a.triggerSpell);
            // 2.77: a triggered spell that needs no caster target is cast by
            // the aura's target itself (HandlePeriodicTriggerSpellAuraTick's
            // triggerCaster): its kill credit on the caster goes to the player.
            if(triggered&&triggered->npcSelfKillCredit&&triggered->npcPositive&&triggered->npcTargetShape==1) {
                if(target.dead||!target.health)return false;
                npcKillCredit(target,triggered->npcSelfKillCredit);
                if(triggered->npcAreaKillCredit)npcAreaKillCreditAt(target.x,target.y,target.z,target.mapId,target.instanceId,*triggered,players);
                return true;
            }
            // HandlePeriodicTriggerSpellAuraTick with the aura's target as
            // triggerCaster: the character casts the harm-on-allies spell at the
            // characters around itself, itself included (its party or raid for
            // TARGET_UNIT_SRC_AREA_PARTY / CASTER_AREA_RAID); each hit is the
            // character's own magic hit roll against the ally (MagicSpellHitResult
            // between their levels); the damage is the aura's caster's.
            // the same tick with TARGET_UNIT_CHANNEL_TARGET: the character
            // casts the spell at itself - the channel target the aura carries
            // (SetObjectTargetChannel), when the aura came from a channel; a self
            // cast never misses (Unit::SpellHitResult). The damage is the aura's
            // caster's, as below. Electrified Net 35107's ticks (35108).
            // TARGET_UNIT_CASTER of a triggered spell that names no explicit unit: the character casts it at itself
            // without a channel (the self-harm shape, 9) - Spore Explosion, Death Blast.
            // P14 R5 F1 a summon at the triggered spell's own caster: the aura's target is the triggerCaster (HandlePeriodicTriggerSpellAuraTick), so the
            // character summons at its own spot (playerSpellSummon) - the generator's holder_summon (Incubation 36622 -> Summon Protean Spawn 36633).
            if(triggered&&triggered->npcSummonEntry&&triggered->npcTargetShape==1) {
                if(target.dead||!target.health||!npcSpellUsable(triggered,1))return false;
                playerSpellSummon(target,*triggered,players);
                return true;
            }
            if(triggered&&(triggered->npcTargetShape==8||triggered->npcTargetShape==9)) {
                auto* caster=npc(a.caster);
                if(!caster||caster->dead||target.dead||!target.health||(triggered->npcTargetShape==8&&!d->npcChannel)||!npcSpellUsable(triggered,1))return false;
                emitCombatEvent(localNpcSpellPhase(*caster,*triggered,LocalCombatEventKind::SpellCast,target.guid),players);
                npcSpellEffectsOn(*caster,*triggered,target,players,false,false,0,1.f);
                emitCombatEvent(localNpcSpellPhase(*caster,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                return true;
            }
            // P14 round 6 F1b hostile_holder_area: the creature casts the triggered area around the holder (GERATEN: AC centres it on the
            // aura's caster-less SRC_AREA_ENEMY of each holder, whose enemies are the characters around it).
            if(triggered&&d->npcPeriodicHolderArea&&triggered->npcTargetShape==2) {
                auto* caster=npc(a.caster);
                if(!caster||caster->dead||target.dead||!target.health||!npcSpellUsable(triggered,1))return false;
                const float radius=triggered->npcAreaRadius+kLocalDefaultCombatReach;
                for(auto* victim:players) {
                    if(!victim||victim->dead||!victim->health||victim->mapId!=target.mapId||victim->instanceId!=target.instanceId||victim->flight.active)continue;
                    if(distance2(victim->x,victim->y,victim->z,target.x,target.y,target.z)>radius*radius)continue;
                    emitCombatEvent(localNpcSpellPhase(*caster,*triggered,LocalCombatEventKind::SpellCast,victim->guid),players);
                    npcSpellEffectsOn(*caster,*triggered,*victim,players,false,false,0,1.f);
                    emitCombatEvent(localNpcSpellPhase(*caster,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                    if(caster->dead)break;
                }
                if(!a.amount)return true;
            } else
            if(triggered&&triggered->npcTargetShape==7) {
                auto* caster=npc(a.caster);
                if(!caster||caster->dead||target.dead||!target.health||!npcSpellUsable(triggered,1))return false;
                const float radius=triggered->npcAreaRadius+kLocalDefaultCombatReach;
                const uint32_t party=triggered->npcAllyParty?partyOf(target.guid):0;
                for(auto* ally:players) {
                    if(!ally||ally->dead||!ally->health||ally->mapId!=target.mapId||ally->instanceId!=target.instanceId||ally->flight.active)continue;
                    if(distance2(ally->x,ally->y,ally->z,target.x,target.y,target.z)>radius*radius)continue;
                    if(triggered->npcAllyParty&&ally!=&target&&(!party||partyOf(ally->guid)!=party))continue;
                    emitCombatEvent(localNpcSpellPhase(*caster,*triggered,LocalCombatEventKind::SpellCast,ally->guid),players);
                    const int32_t difference=int32_t(ally->level)-int32_t(target.level);
                    const int32_t hitPercent=difference<3?96-difference:94-(difference-2)*7;
                    const bool missed=triggered->sourceDamageClass==1&&!triggered->sourceAlwaysHit&&meleeRoll()+1<uint32_t(10000-std::clamp(hitPercent*100,100,10000));
                    // P14 a trigger-with-value aura's amount as the cast's damage (CastCustomSpell BasePoints0), doubled per tick number for
                    // kLocalNpcTickValueDoubles (spell_karazhan_overload_aura: amount x 2^GetTickNumber, the first tick 2^1).
                    if(d->npcPeriodicTriggerHasValue) {
                        int32_t value=a.triggerValue>=0?a.triggerValue:d->npcPeriodicTriggerValue; // P14F2 the aura's rolled amount
                        if(d->npcTickValueDoubles&&a.interval) {
                            const uint32_t tick=(std::max(a.durationMs,a.remaining)-a.remaining)/a.interval;
                            value=int32_t(std::min<int64_t>(1000000,int64_t(std::max(0,value))<<std::min<uint32_t>(tick,20)));
                        }
                        if(const auto custom=npcTriggerWithValue(d,*triggered,value)) {
                            npcSpellEffectsOn(*caster,*custom,*ally,players,false,missed,0,1.f);
                            emitCombatEvent(localNpcSpellPhase(*caster,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                            if(caster->dead)break;
                            continue;
                        }
                    }
                    if(triggered->npcHolderWeaponStrike) {
                        // P14 Spell::EffectWeaponDmg with the character as the caster: Unit::CalculateDamage(BASE_ATTACK, false, true) - its
                        // main hand's UNIT_FIELD_MINDAMAGE..MAXDAMAGE (urand over the truncated bounds) - plus the bonus, scaled by the
                        // main hand's TOTAL_PCT (localWeaponStrikeAmount's physical fixed bonus). Carried as fixed physical damage of the
                        // aura's caster (the Sweeping Strikes precedent): MeleeDamageBonusTaken, armor and absorbs follow at the ally.
                        // NOT kept: the character's own melee hit table, critical and damage-done modifiers against the ally - every
                        // strike lands as a hit; the armor reduction reads the creature's level.
                        const auto w=localWeaponAmounts(target,*content,false,false,true);
                        float low=std::clamp(w.primaryLow,0.f,1000000.f),high=std::clamp(w.primaryHigh,0.f,1000000.f);
                        if(low>high)std::swap(low,high);
                        const uint32_t lowBound=uint32_t(low),highBound=uint32_t(high);
                        const uint32_t bonus=triggered->npcWeaponBonus+(triggered->npcWeaponBonusMax>triggered->npcWeaponBonus?meleeRoll(triggered->npcWeaponBonusMax-triggered->npcWeaponBonus):0);
                        int64_t raw=int64_t(lowBound)+int64_t(highBound>lowBound?meleeRoll(highBound-lowBound):0);
                        const int64_t fixed=int64_t(int32_t(float(bonus)*w.totalPct));
                        raw=triggered->npcWeaponBonusNegative?raw-fixed:raw+fixed;
                        auto strike=*triggered;strike.npcWeaponEffect=false;strike.npcWeaponPercent=0;strike.schoolMask=1;strike.npcScales=false;
                        strike.damage=strike.damageMax=uint32_t(std::clamp<int64_t>(raw,0,1000000));strike.damagePerLevel=0;
                        npcDoneSideSuppressed=true; // the character struck, not the creature: no creature DONE procs or rows
                        npcSpellEffectsOn(*caster,strike,*ally,players,false,false,uint8_t(uint8_t(LocalMeleeOutcome::Hit)+1),1.f);
                        npcDoneSideSuppressed=false;
                    } else
                    npcSpellEffectsOn(*caster,*triggered,*ally,players,false,missed,0,1.f);
                    emitCombatEvent(localNpcSpellPhase(*caster,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
                    if(caster->dead)break;
                }
                // P14 a PERIODIC_DAMAGE beside the trigger on one aura (spell_ulduar_energy_sap_aura's tick cast, written as EFFECT_1):
                // the damage tick follows the holder's cast.
                if(!a.amount)return true;
            } else {
            // HandlePeriodicTriggerSpellAuraTick: the creature casts the
            // triggered spell at the aura's target.
            auto* caster=npc(a.caster);
            if(!caster||caster->dead||!npcSpellUsable(triggered,1))return false;
            emitCombatEvent(localNpcSpellPhase(*caster,*triggered,LocalCombatEventKind::SpellCast,target.guid),players);
            bool tMissed=false;uint8_t tMelee=0;
            if(triggered->npcTargetShape==0&&!triggered->npcPositive) {
                tMissed=triggered->sourceDamageClass==1&&npcSpellMisses(*caster,target,*triggered);
                tMelee=triggered->sourceDamageClass>=2?uint8_t(uint8_t(npcRollMeleeSpell(*caster,target,*triggered))+1):0;
            }
            const auto custom=npcTriggerWithValue(d,*triggered,a.triggerValue); // 2.77; P14F2 the amount rolled at the application
            npcSpellEffects(*caster,custom?*custom:*triggered,target.guid,players,false,tMissed,tMelee,1);
            emitCombatEvent(localNpcSpellPhase(*caster,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
            return true;
            }
        }
        if(!a.amount)return false;
        // P14 F5r5 AuraEffect::HandlePeriodicHealAurasTick on a character (Quenching Mist 53350): the amount through the healing-taken mods, capped at the
        // missing health (the heal log carries the full amount), and spell_q12730_quenching_mist's OnEffectPeriodic: Flickering Flames 53504 off the holder -
        // at every tick, the heal or not. NOT kept: the caster's healing-done bonuses (a creature's) and the periodic log's crit roll.
        if(a.healPlayer) {
            if(target.dead||!target.health)return false;
            for(auto& q:npcPeriodic)if(q.target==target.guid&&q.spell==kLocalQuenchingFlamesSpell)q.remaining=0; // ended by tickNpcPeriodic's own pass (the list is being walked: no erase here)
            if(target.health>=target.maxHealth)return false;
            const uint32_t amount=localPlayerHealingTaken(target,*content,a.amount);
            const auto before=target.health;
            target.health=uint32_t(std::min<uint64_t>(target.maxHealth,uint64_t(target.health)+healAbsorb(target,amount)));
            if(auto* caster=npc(a.caster)){
                LocalCombatEvent heal{0,caster->guid,target.guid,a.spell,target.mapId,target.instanceId,amount,target.health-before,0,LocalCombatEventKind::PeriodicHeal};
                heal.attackType=LocalCombatAttackType::Magic;heal.spellTypeMask=2;heal.positiveSpell=true;emitCombatEvent(heal,players);
            }
            return target.health!=before;
        }
        // 2.91: a character immune to the aura's school ignores the tick
        // (SendTickImmune), the damage and the mana leech alike.
        if(playerImmuneToSchool(target,d->schoolMask))return false;
        // F4 round 4 AuraEffect::HandlePeriodicEnergizeAuraTick of mana (SpellAuraEffects.cpp:6814-6846): a living character with mana as its
        // active power (HasActivePowerType) and a mana pool gains the amount, capped at its maximum (Unit::ModifyPower); the caster is not read.
        // NOT kept: the periodic log line and the threat forward to the caster.
        if(a.energize) {
            if(target.dead||!target.health||target.resourceType!=LocalResourceType::Mana||!target.maxMana)return false;
            const uint32_t before=target.mana;target.mana=std::min(target.maxMana,target.mana+a.amount);
            LOG_INFO("[LOCAL_NPC_AURA] energize npc=",a.caster," spell=",a.spell," target=",target.guid," gained=",target.mana-before);
            return target.mana!=before;
        }
        // AuraEffect::HandlePeriodicManaLeechAuraTick: nothing without a
        // mana pool (GetMaxPower); the drained mana, times the multiplier,
        // energizes the caster.
        const auto leechMana=[&](uint32_t amount,int powerOverride=-1)->uint32_t{
            const uint8_t leechPower=powerOverride<0?a.manaLeechPower:uint8_t(powerOverride); // P14 R5 F1 a further drain names its own power
            // P14 HandlePeriodicManaLeechAuraTick of POWER_RAGE / POWER_ENERGY: nothing unless that is the target's active power
            // (HasActivePowerType); ModifyPower takes rage in tenths (the character's whole points here: a tenth of the amount,
            // rounded up as the power burn's), energy in points. The caster's gain is not kept - a creature holds neither.
            if(leechPower) {
                const bool rage=leechPower==1;
                if(target.resourceType!=(rage?LocalResourceType::Rage:LocalResourceType::Energy))return 0;
                const uint32_t drained=std::min(target.mana,rage?(amount+9u)/10u:amount);target.mana-=drained;
                LOG_INFO("[LOCAL_NPC_AURA] power-leech npc=",a.caster," spell=",a.spell," target=",target.guid," power=",int(leechPower)," drained=",drained);
                return drained;
            }
            uint32_t* pool=target.resourceType==LocalResourceType::Mana?&target.mana:
                           (target.classId==11&&target.druidManaCapacity?&target.druidMana:nullptr);
            if(!pool)return 0;
            const uint32_t drained=std::min(*pool,amount);*pool-=drained;
            if(auto* caster=npc(a.caster);caster&&!caster->dead&&caster->npcManaReady&&caster->npcMaxMana)
                caster->npcMana=std::min(caster->npcMaxMana,caster->npcMana+uint32_t(std::min<float>(1000000.f,float(drained)*std::max(0.f,a.manaLeechMultiplier))));
            LOG_INFO("[LOCAL_NPC_AURA] mana-leech npc=",a.caster," spell=",a.spell," target=",target.guid," drained=",drained);
            return drained;
        };
        if(a.manaLeech&&!d->npcPeriodicPowerBurn) {
            bool drained=leechMana(a.amount)!=0;
            // P14 R5 F1 the further drains of leech_trio, each of its own power (HandlePeriodicManaLeechAuraTick per effect).
            for(unsigned q=0;q<2&&q<d->npcLeechExtraCount;++q)drained=(leechMana(a.extraAmount[q],d->npcLeechExtraPower[q])!=0)||drained;
            return drained;
        }
        // HandlePeriodicDamageAurasTick: SpellDamageBonusTaken, then armor for a
        // physical tick unless it bleeds (Unit::IsDamageReducedByArmor).
        // PERIODIC_DAMAGE_PERCENT: ceil(amount % of the maximum health),
        // without the taken bonuses and without armor.
        uint32_t attempted=0;
        if(a.manaLeech) {
            // HandlePeriodicPowerBurnAuraTick: nothing unless the character's power is mana;
            // the burned mana times the multiplier is the damage (CalculateSpellDamageTaken).
            if(target.resourceType!=LocalResourceType::Mana)return false;
            const uint32_t burned=std::min(target.mana,a.amount);target.mana-=burned;
            attempted=uint32_t(std::min<float>(1000000.f,float(burned)*std::max(0.f,a.leechMultiplier)));
        }
        else if(d->npcPeriodicPct)attempted=uint32_t(std::min<double>(1000000.0,std::ceil(double(target.maxHealth)*double(a.amount)/100.0)));
        else {
            uint32_t reduced=playerSpellDamageTaken(target,a.amount,d->schoolMask,d,true,true,a.stacks); // 4.24 DOT with the stack
            // P14 Unit::CalcArmorReducedDamage(caster, ...) (SpellAuraEffects.cpp:6353): the aura caster's SPELL_AURA_MOD_TARGET_RESISTANCE of
            // the physical school added to the character's armor, floored at 0 (npcVictimArmor) - as its melee and direct physical hits.
            if((d->schoolMask&1u)&&!d->periodicIgnoresArmor) {
                const uint32_t armor=localMeleeArmor(target,*content);const auto* caster=npc(a.caster);
                reduced=localArmorReducedDamage(reduced,caster?npcVictimArmor(*caster,armor):armor,a.casterLevel);
            }
            attempted=localFormDamage(target,reduced,true);
        }
        attempted=playerAoeDamageReduction(target,*d,attempted); // 4.97 an area aura's tick
        // each tick's partial resist (SpellAuraEffects.cpp: CalcAbsorbResist per tick).
        const uint32_t resisted=playerPartialResist(target,a.casterLevel,attempted,d->schoolMask,d);
        const uint32_t damage=absorbPlayerDamage(target,attempted-resisted,d->schoolMask);
        stats(target,*content,false);
        const uint32_t effective=std::min(damage,target.health);
        npcBreakControlsOnDamage(target,d,damage,true); // 4.1769 a periodic tick
        if(a.leech)if(auto* caster=npc(a.caster))npcLeechHeal(*caster,a.spell,effective,a.leechMultiplier,players,true);
        if(auto* caster=npc(a.caster);caster&&!caster->dead)npcDealtDamage(*caster,target,damage,0x40000u,d->schoolMask,players);
        if(damage>=target.health) {
            emitCombatEvent(localKillProcEvent(a.caster,target.guid,target.mapId,target.instanceId,false,a.casterLevel,false),players);
            emitCombatEvent(localDeathProcEvent(target.guid,target.mapId,target.instanceId,true,target.level),players);
            const bool spirit=spiritOfRedemption(target,players); // 4.833
            if(!spirit) {
            target.health=0;localStopRangedAuto(target);leaveLocalForm(target);clearLocalCombo(target);
            target.dead=true;recordPvpDeath(target);durabilityDeathLoss(target); /* 4.872 */target.mountSpellId=0;target.deadTimer=0;target.attackTarget=0;
            clearCast(target,LocalCastStatus::Interrupted);clearLocalTravelMotion(target);localCaptureCorpse(target);
            }
            if(auto* caster=npc(a.caster);caster&&!caster->dead)npcKilledPlayer(*caster,target,players);
            if(!spirit)observePvpLifecycle(target);
        } else {
            target.health-=damage;
            if(damage)localRewardRage(target,damage,0,false); // 4.54 Unit::DealDamage's rage from damage received
        }
        LocalCombatEvent event{0,a.caster,target.guid,a.spell,target.mapId,target.instanceId,attempted,effective,attempted-resisted-damage,
            LocalCombatEventKind::PeriodicDamage,target.dead};
        event.resisted=resisted;
        event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=1;
        emitCombatEvent(event,players);
        // 2.91: the mana leech effect of the same amplitude, after the damage.
        if(a.manaAmount&&!target.dead)leechMana(a.manaAmount);
        if(!target.dead)playerAuraMeleeProcs(target,0x80000u,npc(a.caster),players); // 3.17 PROC_FLAG_TAKEN_PERIODIC
        if(!target.dead)playerSeedDamageTaken(target,damage,players); // 3.27 the seeds' TAKEN_PERIODIC proc
        return true;
    }
    /// 4.1588 Aura::ModStackAmount(-1) of a stack decay script: every stacked amount (CalcValue x stacks, set at the application)
    /// scales to one stack fewer - exact for the amounts that are a per-stack value times the stacks.
    void npcStackDecayStep(NpcPeriodic& a) {
        const int32_t from=a.stacks,to=from-1;
        if(from<=1)return;
        const auto scale=[&](auto& v){v=static_cast<std::remove_reference_t<decltype(v)>>(int64_t(v)*to/from);};
        scale(a.amount);scale(a.slowPercent);scale(a.armor);scale(a.armorPercent);scale(a.manaAmount);
        scale(a.attackPower);scale(a.damageDoneFlat);scale(a.damageDoneFlat2);scale(a.damageTakenFlat);scale(a.damageDonePct);scale(a.damageTakenPct);
        scale(a.healingPct);scale(a.hastePct);scale(a.castSpeedPct);scale(a.hitChancePct);scale(a.dodgePct);scale(a.parryPct);
        scale(a.blockPct);scale(a.resistance);for(auto& v:a.statPct)scale(v);
        a.stacks=uint8_t(to);
    }
    /// 4.1847 spell_scourge_disguise_instability (zone_zuldrak.cpp) of Scourge Disguise Instability 51971 on a character:
    /// SetDuration(urand(3 min, 5 min)); at its removal a character still wearing Scourge Disguise 51966 / 52192 casts Scourge
    /// Disguise Expiring 52010 (10 s), whose fade removes both disguises (spell_linked_spell -52010 -> -52192 / -51966). Carried
    /// on the endless disguise it ends: its remaining time becomes the instability's plus the 10 s. NOT KEPT: the "Scourge
    /// Disguise Failing!" whisper.
    void localScourgeDisguiseInstability(const LocalRealmPlayer& p) {
        const uint32_t ms=180000u+meleeRoll(120000u)+10000u; // urand(180000, 300000) inclusive
        for(auto& a:npcPeriodic)if(a.target==p.guid&&(a.spell==52192u||a.spell==51966u)&&a.durationMs==kLocalNpcEndlessAuraMs)a.durationMs=a.remaining=ms;
    }
    bool tickNpcPeriodic(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
        bool changed=tickHumanPeriodic(elapsedMs,players);
        if(!falconCalls.empty())tickFalconCalls(elapsedMs); // 4.1320
        for(auto& a:npcPeriodic) {
            if(a.humanPeriodicGeneration)continue; // Already advanced by the callback-safe human path.
            auto* target=player(a.target,players);
            if(!target||target->dead||target->ghost||!target->health||target->mapId!=a.mapId||target->instanceId!=a.instanceId||
               (a.humanMatch&&!humanControlLeaseReady(a,players))){
                if(a.remaining)npcControlEnded(a,target);
                // P14 F6 AURA_REMOVE_BY_DEATH (spell_black_temple_skeleton_shot_aura): the dead holder's own removal cast (npcRemovalSelfCastDeathOnly).
                if(a.remaining&&target&&target->dead&&target->mapId==a.mapId&&target->instanceId==a.instanceId)
                    if(const auto* d=content->spell(a.spell);d&&(d->npcRemovalSelfCastDeathOnly||d->npcRemovalSelfCastHolderSummon||d->npcRemovalCasterDeathOnly/* P14 F5r5 */))
                        npcRemovalSelfCasts.push_back({a.caster,a.target,a.spell,false,false,false,true});
                a.remaining=0;changed=true;continue;}
            // P14 R5 F1 Unit::setDeathState(JUST_DIED) -> RemoveAllControlled -> RemoveCharmAuras: the charmer's death (or despawn) frees an endless charm.
            if(a.remaining&&a.durationMs==kLocalNpcEndlessAuraMs)if(const auto* cd=content->spell(a.spell);cd&&cd->npcEndlessCharm) {
                const auto* charmer=npc(a.caster);
                if(!charmer||charmer->dead||!charmer->health||charmer->npcDespawned){a.remaining=0;npcControlEnded(a,target);npcAuraRemoved(a);changed=true;continue;}
            }
            if(!a.interval&&a.durationMs==kLocalNpcEndlessAuraMs)continue; // 4.1845 an endless character aura: no countdown
            // P4 spell_dk_chains_of_ice_aura's OnEffectUpdatePeriodic on a character: every amplitude the slow's amount rises by
            // the PERIODIC_DUMMY's, up to 0 (the creature snares' 4.32).
            if(!a.interval&&a.decayPct&&a.decayIntervalMs&&a.slowPercent) {
                a.decayElapsedMs+=std::min(a.remaining,elapsedMs);
                while(a.decayElapsedMs>=a.decayIntervalMs&&a.slowPercent){a.decayElapsedMs-=a.decayIntervalMs;a.slowPercent=a.slowPercent>a.decayPct?uint8_t(a.slowPercent-a.decayPct):0;}
            }
            // P14 F6 spell_auchenai_possess Update (every 2 s): a holder at or below 50 % health ends the charm (SetDuration(0)).
            if(!a.interval&&a.remaining)if(const auto* ends=content->spell(a.spell);ends&&ends->npcEndsBelowHealthPct) {
                a.decayElapsedMs+=elapsedMs;
                bool ended=false;
                while(a.decayElapsedMs>=kLocalNpcEndsBelowHealthIntervalMs&&!ended) {
                    a.decayElapsedMs-=kLocalNpcEndsBelowHealthIntervalMs;
                    ended=target->maxHealth&&uint64_t(target->health)*100<=uint64_t(ends->npcEndsBelowHealthPct)*target->maxHealth;
                }
                if(ended){a.remaining=0;npcControlEnded(a,target);npcAuraRemoved(a);changed=true;continue;}
            }
            if(!a.interval){a.remaining-=std::min(elapsedMs,a.remaining);if(!a.remaining){npcControlEnded(a,target);npcAuraRemoved(a);}changed=true;continue;}
            uint32_t budget=std::min(elapsedMs,a.remaining);
            bool died=false,due2=false;
            while(budget&&a.remaining) {
                const auto step=std::min({budget,a.next,a.next2?a.next2:UINT32_MAX});
                a.next-=step;a.remaining-=step;budget-=step;changed=true;
                if(a.next2){a.next2-=step;if(!a.next2){due2=true;a.next2=a.interval2;}} // P14 R5 F1
                if(!a.next) {
                    // HandlePeriodicDamageAurasTick: a wound finding its
                    // target at full health is removed instead of the tick.
                    if(const auto* wound=content->spell(a.spell);wound&&wound->npcRemovedAtFullHealth&&target->health>=target->maxHealth){a.remaining=0;break;}
                    if(a.spell==kLocalNpcCurseOfAgony&&a.interval&&a.durationMs) {
                        // spell_warl_curse_of_agony: the tick's amount by its number.
                        const uint32_t base=a.amount,tick=(a.durationMs-a.remaining+a.interval/2)/a.interval;
                        a.amount=tick<=4?base/2:tick<=8?base:tick<=12?(base+1)*3/2:base*2;
                        npcPeriodicTick(a,*target,players);a.amount=base;
                    } else {
                        // spell_mark_of_kazrogal_aura's OnEffectPeriodic (before the default tick): a holder whose mana is
                        // below the effect's base amount casts the mark's damage and the aura ends (SetDuration(0): its expiry).
                        // spell_gen_burn_brutallus's HandleEffectPeriodicUpdate (AuraEffect::Update: the tick number grows, the
                        // update hook runs, then the tick): every 11th tick doubles the periodic damage for good.
                        if(a.spell==kLocalNpcBrutallusBurn&&a.interval&&a.durationMs) {
                            const uint32_t tick=(a.durationMs-a.remaining+a.interval/2)/a.interval;
                            if(tick&&tick%11==0)a.amount=a.amount>UINT32_MAX/2?UINT32_MAX:a.amount*2;
                        }
                        // P14 F6 spell_optic_link_aura (boss_moragg.cpp): OnEffectPeriodic of Optic Link's PERIODIC_DAMAGE (before the default
                        // tick) SetAmount(BasePoints + int(distance to the caster) * 25 + tick number * 100) - the raw BasePoints (the amount
                        // is no per-level or scaled value); the tick number is 1 at the first tick.
                        if(a.spell==kLocalNpcOpticLink&&a.interval&&a.durationMs)
                            if(const auto* link=npc(a.caster)) {
                                const uint32_t tick=(a.durationMs-a.remaining+a.interval/2)/a.interval;
                                const float dx=target->x-link->x,dy=target->y-link->y,dz=target->z-link->z;
                                a.amount=uint32_t(int32_t(kLocalOpticLinkBase)+int32_t(std::sqrt(dx*dx+dy*dy+dz*dz))*25+int32_t(tick)*100);
                            }
                        const auto* periodicAura=content->spell(a.spell);
                        const bool manaBelow=periodicAura&&periodicAura->npcManaBelowCastSpellId&&localPlayerManaPower(*target)<periodicAura->npcManaBelowThreshold;
                        if(manaBelow)npcManaBelowCasts.push_back({a.caster,a.target,a.spell,false});
                        // spell_black_temple_curse_of_vitality_aura's OnEffectPeriodic (before the default tick): a holder
                        // below half health (HealthBelowPct(50)) drops the curse (SetDuration(0)) - the tick itself still lands.
                        const bool vitalityEnds=a.spell==kLocalNpcCurseOfVitality&&target->maxHealth&&uint64_t(target->health)*2<target->maxHealth;
                        // a stack decay script's OnEffectPeriodic (before the default tick): ModStackAmount(-1) - every amount
                        // follows the stack count (AuraEffect::CalculateAmount x stacks); at one stack the aura goes (Remove), the
                        // default tick still landing at that stack's amount.
                        const bool decayEnds=periodicAura&&periodicAura->npcStackDecayStacks&&a.stacks<=1;
                        if(periodicAura&&periodicAura->npcStackDecayStacks&&a.stacks>1)npcStackDecayStep(a);
                        npcPeriodicTick(a,*target,players);
                        if(decayEnds&&!target->dead){a.remaining=0;break;}
                        if(manaBelow){a.remaining=0;if(target->dead)died=true;break;}
                        if(vitalityEnds&&!target->dead){a.remaining=0;break;}
                    }
                    // P14 OnEffectUpdatePeriodic -> CalculatePeriodic: a new amplitude after every tick (npcTickRedraw).
                    if(const auto* redraw=content->spell(a.spell);redraw&&redraw->npcTickRedraw&&redraw->npcTickMaxMs)
                        a.interval=redraw->npcTickMinMs+(redraw->npcTickMaxMs>redraw->npcTickMinMs?meleeRoll(redraw->npcTickMaxMs-redraw->npcTickMinMs+1):0u);
                    a.next=a.interval;
                    // spell_gen_curse_of_pain: after the tick a character below half health drops the curse.
                    if(a.spell==kLocalNpcCurseOfPain&&!target->dead&&target->maxHealth&&uint64_t(target->health)*2<target->maxHealth){a.remaining=0;break;}
                    if(target->dead){a.remaining=0;died=true;break;}
                }
                // P14 R5 F1 the second periodic effect's tick (after the first's, as Aura::UpdateOwner runs the effects in order): its triggered spell alone.
                if(due2&&a.remaining&&!target->dead) {
                    NpcPeriodic second=a;second.triggerSpell=a.triggerSpell2;second.amount=0;
                    npcPeriodicTick(second,*target,players);
                    if(target->dead){a.remaining=0;died=true;break;}
                }
                due2=false;
            }
            // 3.20: the expiry is a removal (AURA_REMOVE_BY_EXPIRE), the death not.
            if(!a.remaining){npcControlEnded(a,target);if(!died&&!target->dead)npcAuraRemoved(a);}
        }
        const auto before=npcPeriodic.size();
        std::erase_if(npcPeriodic,[](const auto& a){return !a.remaining;});
        // P14 the full-stack and removal self casts too (npcMechanismCastsFlush): queued by an application, they waited for
        // the next removal link or the host's pass - spell_infected_worgen_bite_aura's third bite never cast Worgen's Call.
        if(!npcRemovalCasts.empty()||!npcMaxStackCasts.empty()||!npcRemovalSelfCasts.empty()){npcRemovalCastsFlush(players);changed=true;}
        if(!npcManaBelowCasts.empty()){npcManaBelowCastsFlush(players);changed=true;} // 4.1482
        if(!npcTickCasts.empty()){npcTickCastsFlush(players);changed=true;} // 4.1583
        return changed||before!=npcPeriodic.size();
    }
